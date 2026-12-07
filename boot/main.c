/***************************************************************************
 --                    N6 Chess - First stage boot loader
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
 * The boot ROM loads this FSBL from the start of the external NOR flash
 * into AXISRAM2 (0x34180400) and starts it. The FSBL then
 *   1. re-opens the debug port (the boot ROM closes it when booting from flash)
 *   2. sets the clocks: PLL1 1200 MHz, CPU 600 MHz, system bus 400 MHz
 *   3. brings up XSPI2 and the octal NOR flash through the ExtMem manager
 *   4. copies the signed application image from flash offset 0x100000 to
 *      internal RAM at 0x34000000 and jumps to it (stm32_boot_lrun.c).
 * It never programs OTP fuses.
 */
#include "main.h"
#include "stm32_extmem_conf.h"

XSPI_HandleTypeDef hxspi2;

/* ------------------------------------------------------------ errors ---- */
void Error_Handler(void) {
  __disable_irq();
  for (;;) {
  }
}

/* ------------------------------------------------------------- debug ---- */
static void debug_open(void) {
  BSEC_HandleTypeDef bsec = {0};
  BSEC_DebugCfgTypeDef dbg = {0};

  __HAL_RCC_BSEC_CLK_ENABLE();
  bsec.Instance = BSEC;
  dbg.HDPL_Open_Dbg = HAL_BSEC_OPEN_DBG_LEVEL_1;   /* the FSBL and the app run at HDPL1 */
  dbg.Sec_Dbg_Auth = HAL_BSEC_SEC_DBG_AUTH;
  dbg.NonSec_Dbg_Auth = HAL_BSEC_NONSEC_DBG_AUTH;
  HAL_BSEC_UnlockDebug(&bsec);
  HAL_BSEC_ConfigDebug(&bsec, &dbg);
}

/* ------------------------------------------------------------ clocks ---- */
static void clocks_init(void) {
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};

  if (HAL_PWREx_ConfigSupply(PWR_EXTERNAL_SOURCE_SUPPLY) != HAL_OK) Error_Handler();
  if (HAL_PWREx_ControlVoltageScaling(PWR_REGULATOR_VOLTAGE_SCALE1) != HAL_OK) Error_Handler();

  /* make sure the 64 MHz HSI runs and that nothing uses PLL1 while we set it up */
  osc.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  osc.HSIState = RCC_HSI_ON;
  osc.HSIDiv = RCC_HSI_DIV1;
  osc.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  osc.PLL1.PLLState = RCC_PLL_NONE;
  osc.PLL2.PLLState = RCC_PLL_NONE;
  osc.PLL3.PLLState = RCC_PLL_NONE;
  osc.PLL4.PLLState = RCC_PLL_NONE;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

  clk.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK;
  clk.CPUCLKSource = RCC_CPUCLKSOURCE_HSI;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
  if (HAL_RCC_ClockConfig(&clk) != HAL_OK) Error_Handler();

  /* PLL1 = 64 MHz / 4 * 75 = 1200 MHz */
  osc.OscillatorType = RCC_OSCILLATORTYPE_NONE;
  osc.PLL1.PLLState = RCC_PLL_ON;
  osc.PLL1.PLLSource = RCC_PLLSOURCE_HSI;
  osc.PLL1.PLLM = 4;
  osc.PLL1.PLLN = 75;
  osc.PLL1.PLLFractional = 0;
  osc.PLL1.PLLP1 = 1;
  osc.PLL1.PLLP2 = 1;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

  /* CPU = IC1 = 600 MHz, system bus = IC2 = 400 MHz, IC6 = 300 MHz, IC11 = 400 MHz,
   * HCLK = 200 MHz, all APB buses = HCLK */
  clk.ClockType = RCC_CLOCKTYPE_CPUCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                  RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2 | RCC_CLOCKTYPE_PCLK4 | RCC_CLOCKTYPE_PCLK5;
  clk.CPUCLKSource = RCC_CPUCLKSOURCE_IC1;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_IC2_IC6_IC11;
  clk.IC1Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC1Selection.ClockDivider = 2;
  clk.IC2Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC2Selection.ClockDivider = 3;
  clk.IC6Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC6Selection.ClockDivider = 4;
  clk.IC11Selection.ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.IC11Selection.ClockDivider = 3;
  clk.AHBCLKDivider = RCC_HCLK_DIV2;
  clk.APB1CLKDivider = RCC_APB1_DIV1;
  clk.APB2CLKDivider = RCC_APB2_DIV1;
  clk.APB4CLKDivider = RCC_APB4_DIV1;
  clk.APB5CLKDivider = RCC_APB5_DIV1;
  if (HAL_RCC_ClockConfig(&clk) != HAL_OK) Error_Handler();
}

/* --------------------------------------------------------- XSPI2/NOR ---- */
/* Is the VDDIO3 high-speed OTP fuse set? Only read here, never written. */
static int vddio3_hslv_fused(void) {
  BSEC_HandleTypeDef bsec = {0};
  uint32_t word = 0;
  bsec.Instance = BSEC;
  if (HAL_BSEC_OTP_Read(&bsec, 124, &word) != HAL_OK) return 0;
  return (word & (1u << 15)) != 0;
}

/* called by HAL_XSPI_Init(): clock, power and pins of XSPI2 (port 2 = PN0..PN11) */
void HAL_XSPI_MspInit(XSPI_HandleTypeDef *h) {
  RCC_PeriphCLKInitTypeDef pclk = {0};
  GPIO_InitTypeDef pins = {0};

  if (h->Instance != XSPI2) return;

  __HAL_RCC_SYSCFG_CLK_ENABLE();
  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWREx_EnableVddIO3();
  HAL_PWREx_ConfigVddIORange(PWR_VDDIO3, PWR_VDDIO_RANGE_1V8);

  /* 200 MHz with the high-speed IO fuse, otherwise a safe 50 MHz */
  pclk.PeriphClockSelection = RCC_PERIPHCLK_XSPI2;
  pclk.Xspi2ClockSelection = RCC_XSPI2CLKSOURCE_IC3;
  pclk.ICSelection[RCC_IC3].ClockSelection = RCC_ICCLKSOURCE_PLL1;
  pclk.ICSelection[RCC_IC3].ClockDivider = vddio3_hslv_fused() ? 6 : 24;
  if (HAL_RCCEx_PeriphCLKConfig(&pclk) != HAL_OK) Error_Handler();

  __HAL_RCC_XSPIM_CLK_ENABLE();
  __HAL_RCC_XSPI2_CLK_ENABLE();
  __HAL_RCC_GPION_CLK_ENABLE();

  pins.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 |
             GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11;
  pins.Mode = GPIO_MODE_AF_PP;
  pins.Pull = GPIO_NOPULL;
  pins.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  pins.Alternate = GPIO_AF9_XSPIM_P2;
  HAL_GPIO_Init(GPION, &pins);
}

static void flash_init(void) {
  XSPIM_CfgTypeDef port = {0};

  hxspi2.Instance = XSPI2;
  hxspi2.Init.MemoryMode = HAL_XSPI_SINGLE_MEM;
  hxspi2.Init.MemoryType = HAL_XSPI_MEMTYPE_MACRONIX;
  hxspi2.Init.MemorySize = HAL_XSPI_SIZE_512MB;        /* 512 Mbit = 64 MB */
  hxspi2.Init.MemorySelect = HAL_XSPI_CSSEL_NCS1;
  hxspi2.Init.FifoThresholdByte = 4;
  hxspi2.Init.ChipSelectHighTimeCycle = 2;
  hxspi2.Init.FreeRunningClock = HAL_XSPI_FREERUNCLK_DISABLE;
  hxspi2.Init.ClockMode = HAL_XSPI_CLOCK_MODE_0;
  hxspi2.Init.WrapSize = HAL_XSPI_WRAP_NOT_SUPPORTED;
  hxspi2.Init.ClockPrescaler = 0;
  hxspi2.Init.SampleShifting = HAL_XSPI_SAMPLE_SHIFT_NONE;
  hxspi2.Init.DelayHoldQuarterCycle = HAL_XSPI_DHQC_ENABLE;
  hxspi2.Init.ChipSelectBoundary = HAL_XSPI_BONDARYOF_NONE;
  hxspi2.Init.MaxTran = 0;
  hxspi2.Init.Refresh = 0;
  if (HAL_XSPI_Init(&hxspi2) != HAL_OK) Error_Handler();

  /* the flash sits on XSPIM port 2, chip select NCS1 */
  port.nCSOverride = HAL_XSPI_CSSEL_OVR_NCS1;
  port.IOPort = HAL_XSPIM_IOPORT_2;
  port.Req2AckTime = 1;
  if (HAL_XSPIM_Config(&hxspi2, &port, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK) Error_Handler();

  if (EXTMEM_Init(EXTMEMORY_1, HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_XSPI2)) != EXTMEM_OK) Error_Handler();
}

/* ------------------------------------------------------- application ---- */
/* The signing tool puts a 0x400 byte header in front of the image:
 * "STM2" magic at offset 0, image length at offset 0x6C. Overrides the
 * fixed size in stm32_boot_lrun.c so we copy exactly the image. */
#define IMAGE_MAGIC     0x324D5453u
#define IMAGE_LEN_OFF   0x6Cu
#define IMAGE_MAX_SIZE  (0x34180000u - 0x34000000u)   /* must not overwrite this FSBL */

uint32_t BOOT_GetApplicationSize(uint32_t img_addr) {
  const volatile uint32_t *hdr = (const volatile uint32_t *)img_addr;
  uint32_t size;

  if (hdr[0] != IMAGE_MAGIC) return 0;   /* no image: nothing is copied, the jump fails */
  size = EXTMEM_HEADER_OFFSET + hdr[IMAGE_LEN_OFF / 4];
  return size > IMAGE_MAX_SIZE ? IMAGE_MAX_SIZE : size;
}

int main(void) {
  debug_open();
  SCB_EnableICache();
  SCB_EnableDCache();
  HAL_Init();
  clocks_init();
  flash_init();

  BOOT_Application();     /* does not return when the image is valid */

  Error_Handler();
  return 0;
}
