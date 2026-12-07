/***************************************************************************
 --                     N6 Chess - MAR3501 display driver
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
/*
 * Reworked for the chess project:
 *   - each data byte is written with ONE BSRR store per port (the LUT holds
 *     both the reset bits in the upper half and the set bits in the lower)
 *   - WR low time is explicit (LCD_WR_LOW_LOOPS) instead of relying on -O0
 *
 * Arduino header mapping on NUCLEO-N657X0-Q:
 *   D0 PD12  D1 PD7  D2 PD0  D3 PE9  D4 PE0  D5 PE10  D6 PD5  D7 PE11
 *   RD PF5   RS PF6  CS PA2  WR PC10 RST PC12
 ***************************************************************************/
#include "main.h"
#include "lcd.h"
#include "board.h"

/* Shadow copy of the screen (the display itself cannot be read back);
 * used for screenshots over the serial port. */
static uint16_t shadow[LCD_WIDTH * LCD_HEIGHT] RAM_HI;

const uint16_t *lcd_shadow(void) {
  return shadow;
}

static void shadow_fill(int x, int y, int w, int h, uint16_t c) {
  for (int yy = y; yy < y + h && yy < LCD_HEIGHT; yy++) {
    uint16_t *row = &shadow[yy * LCD_WIDTH];
    for (int xx = x; xx < x + w && xx < LCD_WIDTH; xx++) row[xx] = c;
  }
}

static void shadow_blit(int x, int y, int w, int h, const uint16_t *px) {
  for (int yy = 0; yy < h && y + yy < LCD_HEIGHT; yy++)
    for (int xx = 0; xx < w && x + xx < LCD_WIDTH; xx++)
      shadow[(y + yy) * LCD_WIDTH + x + xx] = px[yy * w + xx];
}

#define PIN_WR   GPIO_PIN_10 /* PC10 */
#define PIN_RST  GPIO_PIN_12 /* PC12 */
#define PIN_RD   GPIO_PIN_5  /* PF5  */
#define PIN_RS   GPIO_PIN_6  /* PF6  */
#define PIN_CS   GPIO_PIN_2  /* PA2  */

#define MASK_D   ((1u << 12) | (1u << 7) | (1u << 0) | (1u << 5))
#define MASK_E   ((1u << 9) | (1u << 0) | (1u << 10) | (1u << 11))

#define WR_LOW()   (GPIOC->BRR = PIN_WR)
#define WR_HIGH()  (GPIOC->BSRR = PIN_WR)
#define CS_LOW()   (GPIOA->BRR = PIN_CS)
#define CS_HIGH()  (GPIOA->BSRR = PIN_CS)
#define RS_CMD()   (GPIOF->BRR = PIN_RS)
#define RS_DATA()  (GPIOF->BSRR = PIN_RS)

/* ILI9486 needs >= 15 ns WR low and >= 50 ns write cycle. GPIO stores go
 * through the AHB bridge so they are already slowish; tune on hardware. */
#ifndef LCD_WR_LOW_LOOPS
#define LCD_WR_LOW_LOOPS 2
#endif

static uint32_t lut_d[256];
static uint32_t lut_e[256];

static void build_luts(void) {
  for (int v = 0; v < 256; v++) {
    uint32_t d = 0, e = 0;
    if (v & 0x01) d |= 1u << 12; /* D0 */
    if (v & 0x02) d |= 1u << 7;  /* D1 */
    if (v & 0x04) d |= 1u << 0;  /* D2 */
    if (v & 0x08) e |= 1u << 9;  /* D3 */
    if (v & 0x10) e |= 1u << 0;  /* D4 */
    if (v & 0x20) e |= 1u << 10; /* D5 */
    if (v & 0x40) d |= 1u << 5;  /* D6 */
    if (v & 0x80) e |= 1u << 11; /* D7 */
    /* BSRR: upper 16 bits reset, lower 16 bits set */
    lut_d[v] = ((MASK_D & ~d) << 16) | d;
    lut_e[v] = ((MASK_E & ~e) << 16) | e;
  }
}

static inline __attribute__((always_inline)) void wr_byte(uint8_t b) {
  GPIOD->BSRR = lut_d[b];
  GPIOE->BSRR = lut_e[b];
  WR_LOW();
  for (int i = 0; i < LCD_WR_LOW_LOOPS; i++) {
    __asm volatile ("nop");
  }
  /* Make sure the data and WR-low stores are on the bus before WR goes high */
  __DMB();
  WR_HIGH();
}

static void lcd_cmd(uint8_t c) {
  RS_CMD();
  CS_LOW();
  wr_byte(c);
  CS_HIGH();
  RS_DATA();
}

static void lcd_data(uint8_t d) {
  CS_LOW();
  wr_byte(d);
  CS_HIGH();
}

static void lcd_cmd_args(uint8_t c, const uint8_t *args, int n) {
  lcd_cmd(c);
  for (int i = 0; i < n; i++) {
    lcd_data(args[i]);
  }
}

static void set_window(int x0, int y0, int x1, int y1) {
  const uint8_t col[4] = { (uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1 };
  const uint8_t row[4] = { (uint8_t)(y0 >> 8), (uint8_t)y0, (uint8_t)(y1 >> 8), (uint8_t)y1 };
  lcd_cmd_args(0x2A, col, 4);
  lcd_cmd_args(0x2B, row, 4);
  lcd_cmd(0x2C); /* memory write; RS stays high (data) afterwards */
}

static void gpio_init(void) {
  GPIO_InitTypeDef g = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();

  /* Idle levels: CS, WR, RD, RS, RST high */
  GPIOA->BSRR = PIN_CS;
  GPIOC->BSRR = PIN_WR | PIN_RST;
  GPIOF->BSRR = PIN_RD | PIN_RS;
  GPIOD->BRR = MASK_D;
  GPIOE->BRR = MASK_E;

  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

  g.Pin = PIN_CS;              HAL_GPIO_Init(GPIOA, &g);
  g.Pin = PIN_WR | PIN_RST;    HAL_GPIO_Init(GPIOC, &g);
  g.Pin = PIN_RD | PIN_RS;     HAL_GPIO_Init(GPIOF, &g);
  g.Pin = MASK_D;              HAL_GPIO_Init(GPIOD, &g);
  g.Pin = MASK_E;              HAL_GPIO_Init(GPIOE, &g);
}

void lcd_init(void) {
  static const uint8_t f1[] = { 0x36, 0x04, 0x00, 0x3C, 0x0F, 0x8F };
  static const uint8_t f2[] = { 0x18, 0xA3, 0x12, 0x02, 0xB2, 0x12, 0xFF, 0x10, 0x00 };
  static const uint8_t f8[] = { 0x21, 0x04 };
  static const uint8_t f9[] = { 0x00, 0x08 };
  static const uint8_t c5[] = { 0x00, 0x91, 0x80, 0x00 };
  static const uint8_t e0[] = { 0x0F, 0x1F, 0x1C, 0x0C, 0x0F, 0x08, 0x48, 0x98,
                                0x37, 0x0A, 0x13, 0x04, 0x11, 0x0D, 0x00 };
  static const uint8_t e1[] = { 0x0F, 0x32, 0x2E, 0x0B, 0x0D, 0x05, 0x47, 0x75,
                                0x37, 0x06, 0x10, 0x03, 0x24, 0x20, 0x00 };
  uint8_t a;

  build_luts();
  gpio_init();

  GPIOC->BRR = PIN_RST;
  HAL_Delay(100);
  GPIOC->BSRR = PIN_RST;
  HAL_Delay(150);

  lcd_cmd_args(0xF1, f1, sizeof f1);
  lcd_cmd_args(0xF2, f2, sizeof f2);
  lcd_cmd_args(0xF8, f8, sizeof f8);
  lcd_cmd_args(0xF9, f9, sizeof f9);
  a = 0x00; lcd_cmd_args(0xB4, &a, 1);
  a = 0x41; lcd_cmd_args(0xC1, &a, 1);
  lcd_cmd_args(0xC5, c5, sizeof c5);
  lcd_cmd_args(0xE0, e0, sizeof e0);
  lcd_cmd_args(0xE1, e1, sizeof e1);
  a = 0x55; lcd_cmd_args(0x3A, &a, 1); /* 16 bit / pixel */
  lcd_cmd(0x11);                         /* sleep out */
  HAL_Delay(120);
  a = 0x28; lcd_cmd_args(0x36, &a, 1);   /* landscape, BGR */
  HAL_Delay(120);
  lcd_cmd(0x29);                         /* display on */
}

void lcd_fill(int x, int y, int w, int h, uint16_t color) {
  uint32_t n;
  uint8_t hi = (uint8_t)(color >> 8), lo = (uint8_t)color;

  if (w <= 0 || h <= 0) {
    return;
  }
  shadow_fill(x, y, w, h, color);
  set_window(x, y, x + w - 1, y + h - 1);
  n = (uint32_t)w * (uint32_t)h;
  CS_LOW();
  while (n--) {
    wr_byte(hi);
    wr_byte(lo);
  }
  CS_HIGH();
}

void lcd_blit(int x, int y, int w, int h, const uint16_t *pixels) {
  uint32_t n;

  if (w <= 0 || h <= 0) {
    return;
  }
  shadow_blit(x, y, w, h, pixels);
  set_window(x, y, x + w - 1, y + h - 1);
  n = (uint32_t)w * (uint32_t)h;
  CS_LOW();
  while (n--) {
    uint16_t c = *pixels++;
    wr_byte((uint8_t)(c >> 8));
    wr_byte((uint8_t)c);
  }
  CS_HIGH();
}
