/*
 --                   N6 Chess - Application linker script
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
 */
/*
 * The FSBL copies the signed application image (0x400 byte header +
 * program) from flash to 0x34000000, so the vector table is at 0x34000400.
 * The image must end below 0x34180000, where the FSBL runs during the copy.
 *
 *   RAM      code, data, heap and the 512 KB stack (search: ~2.5 KB/ply)
 *   RAM_HI   AXISRAM2 upper half, free once the FSBL has finished
 *   RAM_EXT  AXISRAM3..6, powered on by board_init() before use
 *   ITCM     64 KB instruction TCM: the chess engine's code (zero wait states)
 *   DTCM     128 KB data TCM: the engine's hot tables
 * ITCM/DTCM contents are stored in the image after .data and copied there by
 * tcm_init() at the start of main().
 */
ENTRY(Reset_Handler)

MEMORY
{
  RAM     (xrw) : ORIGIN = 0x34000400, LENGTH = 1535K
  RAM_HI  (rw)  : ORIGIN = 0x34180000, LENGTH = 512K
  RAM_EXT (rw)  : ORIGIN = 0x34200000, LENGTH = 1792K
  ITCM    (rx)  : ORIGIN = 0x10000000, LENGTH = 64K
  DTCM    (rw)  : ORIGIN = 0x30000000, LENGTH = 128K
}

_Min_Heap_Size  = 0x10000;
_Min_Stack_Size = 0x80000;
_estack = ORIGIN(RAM) + LENGTH(RAM);
_sstack = _estack - _Min_Stack_Size;   /* the startup code puts this in MSPLIM */

SECTIONS
{
  .isr_vector : {
    . = ALIGN(4);
    KEEP(*(.isr_vector))
    . = ALIGN(4);
  } >RAM

  /* engine code, run from ITCM (loaded from the image, see tcm_init) */
  .itcm : {
    . = ALIGN(8);
    _sitcm = .;
    *engine/*.o(.text .text.*)
    . = ALIGN(8);
    _eitcm = .;
  } >ITCM AT>RAM
  _sitcm_load = LOADADDR(.itcm);

  /* engine tables in the data TCM; zero-initialised by tcm_init */
  .dtcm_bss (NOLOAD) : {
    . = ALIGN(8);
    _sdtcm_bss = .;
    *(.dtcm_bss .dtcm_bss.*)
    . = ALIGN(8);
    _edtcm_bss = .;
  } >DTCM

  .text : {
    . = ALIGN(4);
    *(.text .text.*)
    *(.glue_7 .glue_7t)
    *(.eh_frame)
    *(.RamFunc .RamFunc.*)
    KEEP(*(.init))
    KEEP(*(.fini))
    . = ALIGN(4);
    _etext = .;
  } >RAM

  .rodata : {
    . = ALIGN(4);
    *(.rodata .rodata.*)
    . = ALIGN(4);
  } >RAM

  .ARM.extab : { *(.ARM.extab* .gnu.linkonce.armextab.*) } >RAM
  .ARM : {
    __exidx_start = .;
    *(.ARM.exidx*)
    __exidx_end = .;
  } >RAM

  .preinit_array : {
    PROVIDE_HIDDEN(__preinit_array_start = .);
    KEEP(*(.preinit_array*))
    PROVIDE_HIDDEN(__preinit_array_end = .);
  } >RAM
  .init_array : {
    PROVIDE_HIDDEN(__init_array_start = .);
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    PROVIDE_HIDDEN(__init_array_end = .);
  } >RAM
  .fini_array : {
    PROVIDE_HIDDEN(__fini_array_start = .);
    KEEP(*(SORT(.fini_array.*)))
    KEEP(*(.fini_array*))
    PROVIDE_HIDDEN(__fini_array_end = .);
  } >RAM

  /* secure gateway veneers (CMSE entry functions of system_stm32n6xx_s.c) */
  .gnu.sgstubs : {
    . = ALIGN(32);
    *(.gnu.sgstubs*)
    . = ALIGN(32);
  } >RAM

  /* everything runs from RAM: .data is loaded in place, the startup code's
   * copy loop just copies it onto itself */
  _sidata = LOADADDR(.data);
  .data : {
    . = ALIGN(4);
    _sdata = .;
    *(.data .data.*)
    . = ALIGN(4);
    _edata = .;
  } >RAM

  .bss (NOLOAD) : {
    . = ALIGN(4);
    _sbss = .;
    __bss_start__ = _sbss;
    *(.bss .bss.*)
    *(COMMON)
    . = ALIGN(4);
    _ebss = .;
    __bss_end__ = _ebss;
  } >RAM

  /* heap starts at "end"; the stack is at the top of RAM. This section only
   * makes the link fail if both do not fit. */
  ._user_heap_stack (NOLOAD) : {
    . = ALIGN(8);
    PROVIDE(end = .);
    PROVIDE(_end = .);
    . = . + _Min_Heap_Size;
    . = . + _Min_Stack_Size;
    . = ALIGN(8);
  } >RAM

  /* big buffers that need no initialisation (screen copy, hash table) */
  .ram_hi (NOLOAD) : {
    . = ALIGN(32);
    *(.ram_hi*)
  } >RAM_HI

  .ram_ext (NOLOAD) : {
    . = ALIGN(32);
    *(.ram_ext*)
  } >RAM_EXT

  .ARM.attributes 0 : { *(.ARM.attributes) }
}
