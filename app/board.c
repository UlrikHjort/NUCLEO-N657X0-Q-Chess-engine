/***************************************************************************
 --                         N6 Chess - Board support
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
/* Board support for NUCLEO-N657X0-Q */
#include <stdio.h>
#include "board.h"

static UART_HandleTypeDef huart;

/* LEDs are active low on PG8 (blue), PG10 (red), PG0 (green) */
static const uint16_t led_pin[3] = { GPIO_PIN_0, GPIO_PIN_8, GPIO_PIN_10 };

/* Small RX ring buffer filled from the UART interrupt */
static volatile uint8_t rx_buf[256];
static volatile uint8_t rx_head, rx_tail;

static void sram_init(void) {
  /* AXISRAM3..6 are clock-gated and shut down after reset. */
  RAMCFG_HandleTypeDef h = {0};

  __HAL_RCC_RAMCFG_CLK_ENABLE();
  __HAL_RCC_AXISRAM3_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM4_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM5_MEM_CLK_ENABLE();
  __HAL_RCC_AXISRAM6_MEM_CLK_ENABLE();

  h.Instance = RAMCFG_SRAM3_AXI; HAL_RAMCFG_EnableAXISRAM(&h);
  h.Instance = RAMCFG_SRAM4_AXI; HAL_RAMCFG_EnableAXISRAM(&h);
  h.Instance = RAMCFG_SRAM5_AXI; HAL_RAMCFG_EnableAXISRAM(&h);
  h.Instance = RAMCFG_SRAM6_AXI; HAL_RAMCFG_EnableAXISRAM(&h);
}

static void gpio_init(void) {
  GPIO_InitTypeDef g = {0};

  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();

  HAL_GPIO_WritePin(GPIOG, GPIO_PIN_0 | GPIO_PIN_8 | GPIO_PIN_10, GPIO_PIN_SET);
  g.Pin = GPIO_PIN_0 | GPIO_PIN_8 | GPIO_PIN_10;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOG, &g);

  g.Pin = GPIO_PIN_13;
  g.Mode = GPIO_MODE_INPUT;
  g.Pull = GPIO_PULLDOWN;
  HAL_GPIO_Init(GPIOC, &g);
}

/* LPUART1 on PE5/PE6 is routed to the ST-LINK virtual COM port */
static void uart_init(void) {
  GPIO_InitTypeDef g = {0};
  RCC_PeriphCLKInitTypeDef clk = {0};

  clk.PeriphClockSelection = RCC_PERIPHCLK_LPUART1;
  clk.Lpuart1ClockSelection = RCC_LPUART1CLKSOURCE_PCLK4;
  if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK) {
    Error_Handler();
  }
  __HAL_RCC_LPUART1_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();

  g.Pin = GPIO_PIN_5 | GPIO_PIN_6;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  g.Alternate = GPIO_AF3_LPUART1;
  HAL_GPIO_Init(GPIOE, &g);

  huart.Instance = LPUART1;
  huart.Init.BaudRate = 115200;
  huart.Init.WordLength = UART_WORDLENGTH_8B;
  huart.Init.StopBits = UART_STOPBITS_1;
  huart.Init.Parity = UART_PARITY_NONE;
  huart.Init.Mode = UART_MODE_TX_RX;
  huart.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart.Init.OneBitSampling = UART_ONE_BIT_SAMPLE_DISABLE;
  huart.Init.ClockPrescaler = UART_PRESCALER_DIV1;
  huart.AdvancedInit.AdvFeatureInit = UART_ADVFEATURE_NO_INIT;
  if (HAL_UART_Init(&huart) != HAL_OK) {
    Error_Handler();
  }

  /* Receive with a plain RXNE interrupt into our ring buffer */
  SET_BIT(LPUART1->CR1, USART_CR1_RXNEIE_RXFNEIE);
  HAL_NVIC_SetPriority(LPUART1_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(LPUART1_IRQn);
}

void LPUART1_IRQHandler(void) {
  uint32_t isr = LPUART1->ISR;

  if (isr & USART_ISR_RXNE_RXFNE) {
    uint8_t c = (uint8_t)LPUART1->RDR;
    uint8_t next = (uint8_t)(rx_head + 1);
    if (next != rx_tail) {
      rx_buf[rx_head] = c;
      rx_head = next;
    }
  }
  /* Clear overrun / framing / noise errors so we keep receiving */
  LPUART1->ICR = USART_ICR_ORECF | USART_ICR_FECF | USART_ICR_NECF | USART_ICR_PECF;
}

int console_getc(void) {
  int c;
  if (rx_head == rx_tail) {
    return -1;
  }
  c = rx_buf[rx_tail];
  rx_tail = (uint8_t)(rx_tail + 1);
  return c;
}

/* newlib hook used by printf (see syscalls.c) */
int __io_putchar(int ch) {
  uint8_t c = (uint8_t)ch;
  if (c == '\n') {
    uint8_t cr = '\r';
    HAL_UART_Transmit(&huart, &cr, 1, 100);
  }
  HAL_UART_Transmit(&huart, &c, 1, 100);
  return ch;
}

int __io_getchar(void) {
  int c;
  while ((c = console_getc()) < 0) {
  }
  return c;
}

void console_write(const void *buf, uint32_t len) {
  const uint8_t *b = (const uint8_t *)buf;
  while (len) {
    uint16_t n = len > 60000 ? 60000 : (uint16_t)len;
    HAL_UART_Transmit(&huart, (uint8_t *)b, n, 10000);
    b += n;
    len -= n;
  }
}

void console_set_baud(uint32_t baud) {
  /* wait for the last byte to leave, then change the rate */
  while (!(LPUART1->ISR & USART_ISR_TC)) {
  }
  huart.Init.BaudRate = baud;
  CLEAR_BIT(LPUART1->CR1, USART_CR1_UE);
  UART_SetConfig(&huart);
  SET_BIT(LPUART1->CR1, USART_CR1_UE | USART_CR1_RXNEIE_RXFNEIE);
}

void led_set(int led, int on) {
  HAL_GPIO_WritePin(GPIOG, led_pin[led], on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

void led_toggle(int led) {
  HAL_GPIO_TogglePin(GPIOG, led_pin[led]);
}

int button_pressed(void) {
  return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_SET;
}

uint32_t millis(void) {
  return HAL_GetTick();
}

/*
 * Raise the CPU from the FSBL's 600 MHz to 800 MHz.
 * 800 MHz needs the overdrive core voltage: the Nucleo's external SMPS is
 * switched to overdrive with PB12, then the regulator scale is set to VOS0.
 * PLL1: 64 MHz HSI / 2 * 75 = 2400 MHz
 *   IC1  /3 = 800 MHz CPU
 *   IC2  /6 = 400 MHz, IC6 /8 = 300 MHz, IC11 /6 = 400 MHz (bus clocks unchanged)
 */
static void clock_800mhz(void) {
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  GPIO_InitTypeDef g = {0};

  __HAL_RCC_GPIOB_CLK_ENABLE();
  g.Pin = GPIO_PIN_12;
  g.Mode = GPIO_MODE_OUTPUT_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_WritePin(GPIOB, GPIO_PIN_12, GPIO_PIN_SET);   /* SMPS overdrive */
  HAL_GPIO_Init(GPIOB, &g);
  HAL_Delay(2);
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE0) != HAL_OK) Error_Handler();
  HAL_Delay(1);

  /* run from HSI while PLL1 is reprogrammed */
  clk.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK;
  clk.CPUCLKSource = RCC_CPUCLKSOURCE_HSI;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  if (HAL_RCC_ClockConfig(&clk) != HAL_OK) Error_Handler();

  osc.OscillatorType = RCC_OSCILLATORTYPE_NONE;
  osc.PLL1.PLLState = RCC_PLL_ON;
  osc.PLL1.PLLSource = RCC_PLLSOURCE_HSI;
  osc.PLL1.PLLM = 2;
  osc.PLL1.PLLN = 75;
  osc.PLL1.PLLFractional = 0;
  osc.PLL1.PLLP1 = 1;
  osc.PLL1.PLLP2 = 1;
  osc.PLL2.PLLState = RCC_PLL_NONE;
  osc.PLL3.PLLState = RCC_PLL_NONE;
  osc.PLL4.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

  clk.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_PCLK5 | RCC_CLOCKTYPE_PCLK4;
  clk.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
  clk.AHBCLKDivider = RCC_HCLK_DIV2;
  clk.APB1CLKDivider = RCC_APB1_DIV1;
  clk.APB2CLKDivider = RCC_APB2_DIV1;
  clk.APB4CLKDivider = RCC_APB4_DIV1;
  clk.APB5CLKDivider = RCC_APB5_DIV1;
  clk.IC1Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC1Selection.ClockDivider = 3;
  clk.IC2Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC2Selection.ClockDivider = 6;
  clk.IC6Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC6Selection.ClockDivider = 8;
  clk.IC11Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC11Selection.ClockDivider = 6;
  if (HAL_RCC_ClockConfig(&clk) != HAL_OK) Error_Handler();
  SystemCoreClockUpdate();
}

void board_init(void) {
  /* Cycle counter for profiling */
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  /* IO supplies used by the Arduino header / UART pins */
  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWREx_EnableVddIO4();
  HAL_PWREx_EnableVddIO5();

#if defined(CPU_MHZ) && CPU_MHZ == 800
  clock_800mhz();
#endif
  sram_init();
  gpio_init();
  uart_init();
  setvbuf(stdout, NULL, _IONBF, 0);
}
