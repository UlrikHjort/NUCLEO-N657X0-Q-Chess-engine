/***************************************************************************
 --                       N6 Chess - Application entry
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
/* Chess for NUCLEO-N657X0-Q + MAR3501 display */
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "board.h"
#include "lcd.h"
#include "ui.h"

/* Copy the code that runs from the tightly coupled memory out of the image
 * (see app/app.ld) and clear the engine tables in the data TCM. Must run
 * before any engine function.
 * The TCMs have ECC: ITCM per 64-bit word, so it is written with aligned
 * 64-bit stores. Read-modify-write is switched on for both TCMs so that
 * narrower writes keep the ECC valid too. */
#define TCMCR_RMW (1u << 1)   /* ITCMCR/DTCMCR.RMW (Cortex-M55 TRM) */

static void tcm_init(void) {
  extern uint32_t _sitcm, _eitcm, _sitcm_load, _sdtcm_bss, _edtcm_bss;
  volatile uint64_t *dst = (volatile uint64_t *)&_sitcm;
  const uint32_t *src = &_sitcm_load;

  MEMSYSCTL->ITCMCR |= TCMCR_RMW;
  MEMSYSCTL->DTCMCR |= TCMCR_RMW;
  __DSB();
  while ((uintptr_t)dst < (uintptr_t)&_eitcm) {
    *dst++ = (uint64_t)src[0] | ((uint64_t)src[1] << 32);
    src += 2;
  }
  /* zero the DTCM tables (this also gives every word a valid ECC) */
  for (volatile uint64_t *p = (volatile uint64_t *)&_sdtcm_bss; (uintptr_t)p < (uintptr_t)&_edtcm_bss; p++) *p = 0;
  __DSB();
  __ISB();
}

int main(void) {
  tcm_init();
  /* Clocks were configured by the FSBL */
  SystemCoreClockUpdate();
  SCB_EnableICache();
  SCB_EnableDCache();
  HAL_Init();

  board_init();
  printf("\nchess: booted, CPU %lu MHz\n", SystemCoreClock / 1000000);
  lcd_init();
  ui_run();
  return 0;
}

void Error_Handler(void) {
  __disable_irq();
  while (1) {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line) {
  (void)file;
  (void)line;
}
#endif
