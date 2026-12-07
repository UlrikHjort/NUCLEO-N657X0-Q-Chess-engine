/***************************************************************************
 --                       N6 Chess - Exception handlers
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
/* Core exception handlers shared by the FSBL and the application.
 * Peripheral interrupt handlers live next to their drivers. */
#include "stm32n6xx_hal.h"

void SysTick_Handler(void) {
  HAL_IncTick();
}

/* Faults stop here so a debugger shows where it happened
 * (look at the stacked PC and at SCB->CFSR / SCB->HFSR). */
void HardFault_Handler(void) {
  for (;;) {
  }
}

void MemManage_Handler(void) {
  for (;;) {
  }
}

void BusFault_Handler(void) {
  for (;;) {
  }
}

void UsageFault_Handler(void) {
  for (;;) {
  }
}

void SecureFault_Handler(void) {
  for (;;) {
  }
}

void NMI_Handler(void) {
  for (;;) {
  }
}

void SVC_Handler(void) {
}

void DebugMon_Handler(void) {
}

void PendSV_Handler(void) {
}
