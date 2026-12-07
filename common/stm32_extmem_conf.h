/***************************************************************************
 --                 N6 Chess - External memory configuration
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
 * Configuration of the STM32 ExtMem manager (third_party/stm32-mw-extmem-mgr)
 * for the NUCLEO-N657X0-Q: one octal NOR flash (MX25UM51245G) on XSPI2,
 * discovered through JEDEC SFDP.
 *
 * The FSBL build defines N6_FSBL and additionally gets the load-and-run
 * (LRUN) settings: the application image is copied from flash offset
 * 0x100000 to internal RAM at 0x34000000.
 */
#ifndef STM32_EXTMEM_CONF_H
#define STM32_EXTMEM_CONF_H

/* drivers and access layers used */
#define EXTMEM_DRIVER_NOR_SFDP 1
#define EXTMEM_DRIVER_PSRAM    0
#define EXTMEM_SAL_XSPI        1

#include "stm32n6xx_hal.h"
#include "stm32_extmem.h"
#include "stm32_extmem_type.h"

/* the XSPI handle is defined by the FSBL (boot/main.c) or the app (app/settings.c) */
extern XSPI_HandleTypeDef hxspi2;

/* memory index used with the EXTMEM_xxx() calls */
enum {
  EXTMEMORY_1 = 0
};

#if defined(N6_FSBL)
#include "boot/stm32_boot_lrun.h"
#define EXTMEM_LRUN_DESTINATION_INTERNAL
#define EXTMEM_LRUN_DESTINATION_ADDRESS 0x34000000
#define EXTMEM_LRUN_SOURCE              EXTMEMORY_1
#define EXTMEM_LRUN_SOURCE_ADDRESS      0x00100000
#define EXTMEM_LRUN_SOURCE_SIZE         0x00010000  /* unused: boot/main.c reads the size from the image header */
#define EXTMEM_HEADER_OFFSET            0x400       /* signing header in front of the vector table */
#endif

/* the memory list itself is instantiated once, inside stm32_extmem.c */
extern EXTMEM_DefinitionTypeDef extmem_list_config[1];
#if defined(EXTMEM_C)
EXTMEM_DefinitionTypeDef extmem_list_config[1] = {
  {
    .MemType = EXTMEM_NOR_SFDP,
    .Handle = (void *)&hxspi2,
    .ConfigType = EXTMEM_LINK_CONFIG_8LINES,
    .NorSfdpObject = { { 0 } }
  }
};
#endif

/* no debug traces */
#define EXTMEM_DEBUG_LEVEL                 0
#define EXTMEM_DRIVER_NOR_SFDP_DEBUG_LEVEL 0
#define EXTMEM_DRIVER_PSRAM_DEBUG_LEVEL    0
#define EXTMEM_SAL_XSPI_DEBUG_LEVEL        0

#endif
