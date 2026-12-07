/***************************************************************************
 --                       N6 Chess - Touch panel driver
 --
 --           Copyright (C) 2026 By Ulrik Hørlyk Hjort
 --
 -- Permission is hereby granted, free of charge, to any person obtaining
 -- a copy of this software and associated documentation files (the
 -- "Software"), to deal in the Software without restriction, including
 -- without limitation the rights to use, copy, modify, merge, publish,
 -- distribute, sublicense, and/or sell copies of the Software, and to
 -- permit persons to whom the Software is furnished to do so, subject to
 -- the following conditions:
 --
 -- The above copyright notice and this permission notice shall be
 -- included in all copies or substantial portions of the Software.
 --
 -- THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 -- EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 -- MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 -- NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
 -- LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
 -- OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
 -- WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 ***************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include "main.h"
#include "touch.h"
#include "lcd.h"
#include "gfx.h"

#define XP_PORT GPIOD
#define XP_PIN  GPIO_PIN_12
#define YM_PORT GPIOD
#define YM_PIN  GPIO_PIN_7
#define XM_PORT GPIOF
#define XM_PIN  GPIO_PIN_6
#define YP_PORT GPIOA
#define YP_PIN  GPIO_PIN_2
#define XM_CH   ADC_CHANNEL_15
#define YP_CH   ADC_CHANNEL_14

#define Z_THRESHOLD 300

static ADC_HandleTypeDef hadc;

/* Default calibration (landscape). Replaced after an interactive calibration. */
static touch_cal_t cal = { 0, 300, 65536 * 480 / 3500, 300, 65536 * 320 / 3500 };

void touch_set_cal(const touch_cal_t *c) { cal = *c; }
const touch_cal_t *touch_get_cal(void) { return &cal; }

void touch_init(void) {
  RCC_PeriphCLKInitTypeDef clk = {0};
  ADC_MultiModeTypeDef mm = {0};

  HAL_PWREx_EnableVddA();

  /* RIF: ADC and the two analog pins secure + non-privileged (as ST's examples) */
  __HAL_RCC_RIFSC_CLK_ENABLE();
  HAL_RIF_RISC_SetSlaveSecureAttributes(RIF_RISC_PERIPH_INDEX_ADC12, RIF_ATTRIBUTE_SEC | RIF_ATTRIBUTE_NPRIV);
  HAL_GPIO_ConfigPinAttributes(YP_PORT, YP_PIN, GPIO_PIN_SEC | GPIO_PIN_NPRIV);
  HAL_GPIO_ConfigPinAttributes(XM_PORT, XM_PIN, GPIO_PIN_SEC | GPIO_PIN_NPRIV);

  clk.PeriphClockSelection = RCC_PERIPHCLK_ADC;
  clk.AdcClockSelection = RCC_ADCCLKSOURCE_TIMG;
  clk.AdcDivider = 16;
  if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK) Error_Handler();
  __HAL_RCC_ADC12_CLK_ENABLE();

  hadc.Instance = ADC1;
  hadc.Init.Resolution = ADC_RESOLUTION_12B;
  hadc.Init.GainCompensation = 0;
  hadc.Init.ScanConvMode = ADC_SCAN_DISABLE;
  hadc.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
  hadc.Init.LowPowerAutoWait = DISABLE;
  hadc.Init.ContinuousConvMode = DISABLE;
  hadc.Init.NbrOfConversion = 1;
  hadc.Init.DiscontinuousConvMode = DISABLE;
  hadc.Init.ExternalTrigConv = ADC_SOFTWARE_START;
  hadc.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_NONE;
  hadc.Init.ConversionDataManagement = ADC_CONVERSIONDATA_DR;
  hadc.Init.Overrun = ADC_OVR_DATA_OVERWRITTEN;
  hadc.Init.LeftBitShift = ADC_LEFTBITSHIFT_NONE;
  hadc.Init.OversamplingMode = DISABLE;
  if (HAL_ADC_Init(&hadc) != HAL_OK) Error_Handler();
  mm.Mode = ADC_MODE_INDEPENDENT;
  HAL_ADCEx_MultiModeConfigChannel(&hadc, &mm);
  HAL_ADCEx_Calibration_Start(&hadc, ADC_SINGLE_ENDED);
}

static int adc_read(uint32_t ch) {
  ADC_ChannelConfTypeDef c = {0};
  int sum = 0;
  c.Channel = ch;
  c.Rank = ADC_REGULAR_RANK_1;
  c.SamplingTime = ADC_SAMPLETIME_246CYCLES_5;
  c.SingleDiff = ADC_SINGLE_ENDED;
  c.OffsetNumber = ADC_OFFSET_NONE;
  /* the N6 HAL only accepts channel changes while the ADC is disabled */
  HAL_ADC_Stop(&hadc);
  {
    static int reported;
    HAL_StatusTypeDef st = HAL_ADC_ConfigChannel(&hadc, &c);
    if (st != HAL_OK && !reported) { reported = 1; printf("ADC ConfigChannel(%lx) failed: %d state %lx err %lx\n", (unsigned long)ch, st, (unsigned long)hadc.State, (unsigned long)hadc.ErrorCode); }
  }
  for (int i = 0; i < 4; i++) {
    HAL_ADC_Start(&hadc);
    HAL_ADC_PollForConversion(&hadc, 2);
    sum += (int)HAL_ADC_GetValue(&hadc);
  }
  HAL_ADC_Stop(&hadc);
  return sum / 4;
}

static void pin_mode(GPIO_TypeDef *port, uint16_t pin, uint32_t mode, int level) {
  GPIO_InitTypeDef g = {0};
  g.Pin = pin;
  g.Mode = mode;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  if (mode == GPIO_MODE_OUTPUT_PP) HAL_GPIO_WritePin(port, pin, level ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_Init(port, &g);
}

static void settle(void) {
  for (volatile int i = 0; i < 2000; i++) {}
}

static void restore_lcd_pins(void) {
  /* LCD idle: CS high, RS high (data), D0/D1 any */
  pin_mode(YP_PORT, YP_PIN, GPIO_MODE_OUTPUT_PP, 1);
  pin_mode(XM_PORT, XM_PIN, GPIO_MODE_OUTPUT_PP, 1);
  pin_mode(XP_PORT, XP_PIN, GPIO_MODE_OUTPUT_PP, 0);
  pin_mode(YM_PORT, YM_PIN, GPIO_MODE_OUTPUT_PP, 0);
}

int touch_read_raw(int *rx, int *ry, int *rz) {
  int x, y, z1, z2, z;

  /* pressure: XP low, YM high, measure XM and YP */
  pin_mode(XP_PORT, XP_PIN, GPIO_MODE_OUTPUT_PP, 0);
  pin_mode(YM_PORT, YM_PIN, GPIO_MODE_OUTPUT_PP, 1);
  pin_mode(XM_PORT, XM_PIN, GPIO_MODE_ANALOG, 0);
  pin_mode(YP_PORT, YP_PIN, GPIO_MODE_ANALOG, 0);
  settle();
  z1 = adc_read(XM_CH);
  z2 = adc_read(YP_CH);
  z = 4095 - (z2 - z1);

  /* X: drive across the X plate (XP high, XM low), sense on YP */
  pin_mode(YM_PORT, YM_PIN, GPIO_MODE_INPUT, 0);
  pin_mode(XP_PORT, XP_PIN, GPIO_MODE_OUTPUT_PP, 1);
  pin_mode(XM_PORT, XM_PIN, GPIO_MODE_OUTPUT_PP, 0);
  settle();
  x = adc_read(YP_CH);

  /* Y: drive across the Y plate (YP high, YM low), sense on XM */
  pin_mode(XP_PORT, XP_PIN, GPIO_MODE_INPUT, 0);
  pin_mode(YP_PORT, YP_PIN, GPIO_MODE_OUTPUT_PP, 1);
  pin_mode(YM_PORT, YM_PIN, GPIO_MODE_OUTPUT_PP, 0);
  pin_mode(XM_PORT, XM_PIN, GPIO_MODE_ANALOG, 0);
  settle();
  y = adc_read(XM_CH);

  restore_lcd_pins();

  *rx = x;
  *ry = y;
  *rz = z;
  return z > Z_THRESHOLD && z < 4000;
}

int touch_read(int *x, int *y) {
  int rx, ry, rz, a, b, sx, sy;
  /* require two consistent samples to reject glitches */
  if (!touch_read_raw(&rx, &ry, &rz)) return 0;
  {
    int rx2, ry2, rz2;
    if (!touch_read_raw(&rx2, &ry2, &rz2)) return 0;
    if (abs(rx2 - rx) > 60 || abs(ry2 - ry) > 60) return 0;
    rx = (rx + rx2) / 2;
    ry = (ry + ry2) / 2;
  }
  a = cal.swap ? ry : rx;
  b = cal.swap ? rx : ry;
  sx = (int)(((int64_t)(a - cal.x_off) * cal.x_scale) >> 16);
  sy = (int)(((int64_t)(b - cal.y_off) * cal.y_scale) >> 16);
  if (sx < 0) sx = 0;
  if (sx >= LCD_WIDTH) sx = LCD_WIDTH - 1;
  if (sy < 0) sy = 0;
  if (sy >= LCD_HEIGHT) sy = LCD_HEIGHT - 1;
  *x = sx;
  *y = sy;
  return 1;
}

/* Diagnostic: does the ADC follow the pins? */
void touch_adc_test(void) {
  static const uint32_t pulls[3] = { GPIO_PULLUP, GPIO_PULLDOWN, GPIO_NOPULL };
  static const char *names[3] = { "pull-up  ", "pull-down", "no pull  " };
  for (int i = 0; i < 3; i++) {
    GPIO_InitTypeDef g = {0};
    int a, b;
    /* let the pin float to the pull, then switch to analog and sample */
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = pulls[i];
    g.Pin = YP_PIN; HAL_GPIO_Init(YP_PORT, &g);
    g.Pin = XM_PIN; HAL_GPIO_Init(XM_PORT, &g);
    HAL_Delay(2);
    g.Mode = GPIO_MODE_ANALOG;
    g.Pin = YP_PIN; HAL_GPIO_Init(YP_PORT, &g);
    g.Pin = XM_PIN; HAL_GPIO_Init(XM_PORT, &g);
    a = adc_read(YP_CH);
    b = adc_read(XM_CH);
    printf("%s: PA2(ch14)=%4d PF6(ch15)=%4d  idr PA2=%d PF6=%d\n", names[i], a, b, 0, 0);
  }
  /* drive high / low as outputs and read back while still output */
  for (int lvl = 1; lvl >= 0; lvl--) {
    pin_mode(YP_PORT, YP_PIN, GPIO_MODE_OUTPUT_PP, lvl);
    pin_mode(XM_PORT, XM_PIN, GPIO_MODE_OUTPUT_PP, lvl);
    settle();
    printf("output %d (ADC on output pin): ch14=%4d ch15=%4d\n", lvl, adc_read(YP_CH), adc_read(XM_CH));
  }
  printf("VREFINT=%d VDDCORE=%d ch1(PA1)=%d ch5(PA8)=%d\n", adc_read(ADC_CHANNEL_VREFINT), adc_read(ADC_CHANNEL_VDDCORE),
         adc_read(ADC_CHANNEL_1), adc_read(ADC_CHANNEL_5));
  {
    GPIO_InitTypeDef g = {0};
    g.Mode = GPIO_MODE_ANALOG; g.Pin = YP_PIN; HAL_GPIO_Init(YP_PORT, &g);
    (void)adc_read(YP_CH);
    printf("GPIOA MODER=%08lx PUPDR=%08lx  CFGR1=%08lx CFGR2=%08lx SMPR1=%08lx SMPR2=%08lx CALFACT=%08lx OR=%08lx\n",
           (unsigned long)GPIOA->MODER, (unsigned long)GPIOA->PUPDR, (unsigned long)ADC1->CFGR1, (unsigned long)ADC1->CFGR2,
           (unsigned long)ADC1->SMPR1, (unsigned long)ADC1->SMPR2, (unsigned long)ADC1->CALFACT, (unsigned long)ADC1->OR);
    printf("CCR=%08lx SVMCR3=%08lx PWR SR?  RCC CCIPR1=%08lx\n", (unsigned long)ADC12_COMMON->CCR,
           (unsigned long)PWR->SVMCR3, (unsigned long)RCC->CCIPR1);
  }
  printf("ADC kernel clock: %lu Hz\n", (unsigned long)HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_ADC));
  printf("ADC1 CR=%08lx ISR=%08lx SQR1=%08lx PCSEL=%08lx\n", (unsigned long)ADC1->CR, (unsigned long)ADC1->ISR,
         (unsigned long)ADC1->SQR1, (unsigned long)ADC1->PCSEL);
  restore_lcd_pins();
}

/* Find which pins share a touch plate: drive one pin high, all other
 * candidates as inputs with pull-down, and sense the analog pins. A plate
 * (a few hundred ohms) overrides the 40k pull-down. */
void touch_probe(void) {
  static GPIO_TypeDef *const port[] = { GPIOD, GPIOD, GPIOA, GPIOF, GPIOD, GPIOE, GPIOE, GPIOE, GPIOD, GPIOE };
  static const uint16_t pin[] = { GPIO_PIN_12, GPIO_PIN_7, GPIO_PIN_2, GPIO_PIN_6, GPIO_PIN_0, GPIO_PIN_9,
                                  GPIO_PIN_0, GPIO_PIN_10, GPIO_PIN_5, GPIO_PIN_11 };
  static const char *name[] = { "D0 PD12", "D1 PD7", "CS PA2", "RS PF6", "D2 PD0", "D3 PE9",
                                "D4 PE0", "D5 PE10", "D6 PD5", "D7 PE11" };
  const int n = 10;
  for (int d = 0; d < n; d++) {
    GPIO_InitTypeDef g = {0};
    int a, b;
    for (int k = 0; k < n; k++) {
      g.Pin = pin[k];
      g.Mode = GPIO_MODE_INPUT;
      g.Pull = GPIO_PULLDOWN;
      HAL_GPIO_Init(port[k], &g);
    }
    pin_mode(port[d], pin[d], GPIO_MODE_OUTPUT_PP, 1);
    g.Pull = GPIO_NOPULL;
    g.Mode = GPIO_MODE_ANALOG;
    if (d != 2) { g.Pin = YP_PIN; HAL_GPIO_Init(YP_PORT, &g); }
    if (d != 3) { g.Pin = XM_PIN; HAL_GPIO_Init(XM_PORT, &g); }
    settle();
    a = d != 2 ? adc_read(YP_CH) : -1;
    b = d != 3 ? adc_read(XM_CH) : -1;
    printf("drive %-8s high: CS/PA2 = %4d  RS/PF6 = %4d   digital in:", name[d], a, b);
    for (int k = 0; k < n; k++)
      if (k != d && k != 2 && k != 3) printf(" %c", HAL_GPIO_ReadPin(port[k], pin[k]) ? '1' : '0');
    printf("\n");
  }
  /* back to LCD bus outputs */
  for (int k = 0; k < n; k++) pin_mode(port[k], pin[k], GPIO_MODE_OUTPUT_PP, 0);
  restore_lcd_pins();
}

/* ------------------------------------------------------ calibration ---- */
static void cross(int x, int y, uint16_t c) {
  lcd_fill(x - 10, y, 21, 1, c);
  lcd_fill(x, y - 10, 1, 21, c);
}

static void wait_tap(int *rx, int *ry) {
  int x, y, z, n = 0, sx = 0, sy = 0;
  /* wait for release, then a stable press, then release */
  while (touch_read_raw(&x, &y, &z)) HAL_Delay(10);
  HAL_Delay(50);
  while (n < 16) {
    if (touch_read_raw(&x, &y, &z)) {
      sx += x;
      sy += y;
      n++;
    }
    HAL_Delay(10);
  }
  *rx = sx / n;
  *ry = sy / n;
  while (touch_read_raw(&x, &y, &z)) HAL_Delay(10);
}

int touch_calibrate(void) {
  static const int px[3] = { 40, LCD_WIDTH - 40, 40 };
  static const int py[3] = { 40, 40, LCD_HEIGHT - 40 };
  int rx[3], ry[3];
  uint16_t bg = rgb565(30, 30, 40), fg = rgb565(255, 255, 255);

  lcd_fill(0, 0, LCD_WIDTH, LCD_HEIGHT, bg);
  gfx_text_box(0, 140, LCD_WIDTH, 40, &font_large, "Touch calibration: tap the crosses", fg, bg, 1);
  for (int i = 0; i < 3; i++) {
    cross(px[i], py[i], rgb565(255, 80, 80));
    wait_tap(&rx[i], &ry[i]);
    cross(px[i], py[i], bg);
    printf("cal point %d: raw %d,%d\n", i, rx[i], ry[i]);
  }

  /* screen x changes between point 0 and 1; find which raw axis follows it */
  {
    touch_cal_t c;
    int dxa = abs(rx[1] - rx[0]), dya = abs(ry[1] - ry[0]);
    int a0, a1, b0, b2;
    c.swap = dya > dxa;
    a0 = c.swap ? ry[0] : rx[0];
    a1 = c.swap ? ry[1] : rx[1];
    b0 = c.swap ? rx[0] : ry[0];
    b2 = c.swap ? rx[2] : ry[2];
    if (a1 == a0 || b2 == b0) return -1;
    /* screen = (raw - off) * scale >> 16 */
    c.x_scale = (int)(((int64_t)(px[1] - px[0]) << 16) / (a1 - a0));
    c.x_off = a0 - (int)(((int64_t)px[0] << 16) / c.x_scale);
    c.y_scale = (int)(((int64_t)(py[2] - py[0]) << 16) / (b2 - b0));
    c.y_off = b0 - (int)(((int64_t)py[0] << 16) / c.y_scale);
    cal = c;
    printf("touch cal: { %d, %d, %d, %d, %d }\n", c.swap, c.x_off, c.x_scale, c.y_off, c.y_scale);
  }
  return 0;
}
