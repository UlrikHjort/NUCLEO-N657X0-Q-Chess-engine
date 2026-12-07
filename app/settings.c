/***************************************************************************
 --                        N6 Chess - Settings storage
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
 * Settings in the external NOR flash (MX25UM51245G, 64 MB on XSPI2).
 *
 * Layout: one 4 KB sector at SETTINGS_ADDR, far away from the FSBL
 * (0x000000) and the application image (0x100000). The sector is a log of
 * 16 byte records; the last valid record wins. A save appends a record and
 * only erases the sector when it is full, so the flash wears very slowly.
 *
 * The FSBL leaves XSPI2 in memory-mapped mode; we reset the peripheral and
 * bring it up again with the ExtMem manager in indirect mode.
 */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "settings.h"
#include "stm32_extmem_conf.h"

#define SETTINGS_ADDR   0x03FFF000u      /* last 4 KB sector of the 64 MB flash */
#define SECTOR_SIZE     0x1000u
#define REC_SIZE        16u
#define NREC            (SECTOR_SIZE / REC_SIZE)
#define REC_MAGIC       0x4E364353u      /* "SC6N" */

typedef struct {
  uint32_t magic;
  uint32_t seq;
  settings_t data;
  uint32_t check;
} record_t;

XSPI_HandleTypeDef hxspi2;
static int flash_ok;
static int next_slot = -1;   /* first erased record slot, NREC = full */
static uint32_t last_seq;
static settings_t current;
static int have_current;

static uint32_t rec_check(const record_t *r) {
  /* simple FNV-1a over the first 12 bytes */
  const uint8_t *b = (const uint8_t *)r;
  uint32_t h = 2166136261u;
  for (int i = 0; i < 12; i++) {
    h ^= b[i];
    h *= 16777619u;
  }
  return h;
}

void HAL_XSPI_MspInit(XSPI_HandleTypeDef *h) {
  GPIO_InitTypeDef g = {0};
  RCC_PeriphCLKInitTypeDef clk = {0};

  if (h->Instance != XSPI2) return;

  __HAL_RCC_PWR_CLK_ENABLE();
  HAL_PWREx_EnableVddIO3();
  HAL_PWREx_ConfigVddIORange(PWR_VDDIO3, PWR_VDDIO_RANGE_1V8);

  /* Conservative 50 MHz: works with or without the VDDIO3_HSLV OTP fuse.
   * PLL1 runs at 1200 MHz (600 MHz CPU) or 2400 MHz (800 MHz CPU). */
  clk.PeriphClockSelection = RCC_PERIPHCLK_XSPI2;
  clk.Xspi2ClockSelection = RCC_XSPI2CLKSOURCE_IC3;
  clk.ICSelection[RCC_IC3].ClockSelection = RCC_ICCLKSOURCE_PLL1;
  clk.ICSelection[RCC_IC3].ClockDivider = SystemCoreClock > 700000000u ? 48 : 24;
  if (HAL_RCCEx_PeriphCLKConfig(&clk) != HAL_OK) Error_Handler();

  __HAL_RCC_XSPIM_CLK_ENABLE();
  __HAL_RCC_XSPI2_CLK_ENABLE();
  __HAL_RCC_GPION_CLK_ENABLE();

  g.Pin = GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5 |
          GPIO_PIN_6 | GPIO_PIN_8 | GPIO_PIN_9 | GPIO_PIN_10 | GPIO_PIN_11;
  g.Mode = GPIO_MODE_AF_PP;
  g.Pull = GPIO_NOPULL;
  g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
  g.Alternate = GPIO_AF9_XSPIM_P2;
  HAL_GPIO_Init(GPION, &g);
}

static int flash_init(void) {
  XSPIM_CfgTypeDef mgr = {0};

  /* Leave the memory-mapped mode the FSBL set up: reset XSPI2 + XSPIM */
  __HAL_RCC_XSPI2_FORCE_RESET();
  __HAL_RCC_XSPIM_FORCE_RESET();
  __HAL_RCC_XSPI2_RELEASE_RESET();
  __HAL_RCC_XSPIM_RELEASE_RESET();

  hxspi2.Instance = XSPI2;
  hxspi2.Init.FifoThresholdByte = 4;
  hxspi2.Init.MemoryMode = HAL_XSPI_SINGLE_MEM;
  hxspi2.Init.MemoryType = HAL_XSPI_MEMTYPE_MACRONIX;
  hxspi2.Init.MemorySize = HAL_XSPI_SIZE_512MB;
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
  hxspi2.Init.MemorySelect = HAL_XSPI_CSSEL_NCS1;
  if (HAL_XSPI_Init(&hxspi2) != HAL_OK) return -1;
  mgr.nCSOverride = HAL_XSPI_CSSEL_OVR_NCS1;
  mgr.IOPort = HAL_XSPIM_IOPORT_2;
  mgr.Req2AckTime = 1;
  if (HAL_XSPIM_Config(&hxspi2, &mgr, HAL_XSPI_TIMEOUT_DEFAULT_VALUE) != HAL_OK) return -1;

  if (EXTMEM_Init(EXTMEMORY_1, HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_XSPI2)) != EXTMEM_OK) return -1;
  return 0;
}

static int is_erased(const record_t *r) {
  const uint32_t *w = (const uint32_t *)r;
  return w[0] == 0xFFFFFFFFu && w[1] == 0xFFFFFFFFu && w[2] == 0xFFFFFFFFu && w[3] == 0xFFFFFFFFu;
}

int settings_load(settings_t *s) {
  static record_t recs[NREC];
  int found = -1;

  if (!flash_ok) {
    if (flash_init() != 0) {
      printf("settings: flash init failed\n");
      return -1;
    }
    flash_ok = 1;
  }
  if (EXTMEM_Read(EXTMEMORY_1, SETTINGS_ADDR, (uint8_t *)recs, sizeof recs) != EXTMEM_OK) {
    printf("settings: read failed\n");
    return -1;
  }

  next_slot = NREC;
  last_seq = 0;
  for (int i = 0; i < (int)NREC; i++) {
    if (is_erased(&recs[i])) {
      next_slot = i;
      break;
    }
    if (recs[i].magic == REC_MAGIC && recs[i].check == rec_check(&recs[i]) && recs[i].seq >= last_seq) {
      last_seq = recs[i].seq;
      found = i;
    }
  }
  if (found < 0) return -1;
  current = recs[found].data;
  have_current = 1;
  *s = current;
  return 0;
}

int settings_save(const settings_t *s) {
  record_t r;

  if (!flash_ok || next_slot < 0) return -1;
  if (have_current && !memcmp(&current, s, sizeof current)) return 0;

  /* addresses we touch are strictly inside the settings sector */
  if (next_slot >= (int)NREC) {
    if (EXTMEM_EraseSector(EXTMEMORY_1, SETTINGS_ADDR, SECTOR_SIZE) != EXTMEM_OK) return -1;
    next_slot = 0;
  }
  memset(&r, 0, sizeof r);
  r.magic = REC_MAGIC;
  r.seq = ++last_seq;
  r.data = *s;
  r.check = rec_check(&r);
  if (EXTMEM_Write(EXTMEMORY_1, SETTINGS_ADDR + (uint32_t)next_slot * REC_SIZE, (const uint8_t *)&r, sizeof r) != EXTMEM_OK)
    return -1;
  next_slot++;
  current = *s;
  have_current = 1;
  return 0;
}
