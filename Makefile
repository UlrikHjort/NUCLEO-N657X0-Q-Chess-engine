# ***************************************************************************
#                             N6 Chess - Build
#
#           Copyright (C) 2026 By Ulrik Hørlyk Hjort
#
# Permission is hereby granted, free of charge, to any person obtaining
# a copy of this software and associated documentation files (the
# "Software"), to deal in the Software without restriction, including
# without limitation the rights to use, copy, modify, merge, publish,
# distribute, sublicense, and/or sell copies of the Software, and to
# permit persons to whom the Software is furnished to do so, subject to
# the following conditions:
#
# The above copyright notice and this permission notice shall be
# included in all copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
# EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
# MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
# NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE
# LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION
# OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION
# WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
# ***************************************************************************
# Chess for NUCLEO-N657X0-Q + MAR3501 display
#
#   make            build FSBL + application (signed images in build/)
#   make flash      program FSBL and application into the external NOR flash
#   make flash-app  program only the application (FSBL unchanged)
#   make run        dev boot mode: load FSBL to RAM via debugger and start it
#   make host       build the engine for the PC (tests / perft)
#   make clean
#
# Boot: BOOT1 switch 1-2 (boot from flash). For flashing either keep it there
# (the programmer connects under reset) or use dev mode (BOOT1 2-3).

TOOLCHAIN ?= $(HOME)/toolchains/arm-gnu-toolchain-14.2.rel1-x86_64-arm-none-eabi/bin
CUBEPROG  ?= /opt/st/stm32cubeide_2.0.0/plugins/com.st.stm32cube.ide.mcu.externaltools.cubeprogrammer.linux64_2.2.300.202508131133/tools/bin

CC      := $(TOOLCHAIN)/arm-none-eabi-gcc
OBJCOPY := $(TOOLCHAIN)/arm-none-eabi-objcopy
SIZE    := $(TOOLCHAIN)/arm-none-eabi-size
SIGN    := $(CUBEPROG)/STM32_SigningTool_CLI
PROG    := $(CUBEPROG)/STM32_Programmer_CLI
LOADER  := $(CUBEPROG)/ExternalLoader/MX25UM51245G_STM32N6570-NUCLEO.stldr

BUILD := build

# Third party code: git submodules pointing at the official ST / ARM repos
# (run "git submodule update --init" after cloning)
TP     := third_party
HALDIR := $(TP)/stm32n6xx-hal-driver
HAL    := $(HALDIR)/Src
DEV    := $(TP)/cmsis-device-n6
CORE   := $(TP)/CMSIS_6/CMSIS/Core/Include
EXTMEM := $(TP)/stm32-mw-extmem-mgr

ifeq ($(wildcard $(HALDIR)/Inc/stm32n6xx_hal.h),)
$(error third_party submodules missing - run: git submodule update --init)
endif

ARCH := -mcpu=cortex-m55 -mthumb -mfloat-abi=hard
COMMON_DEFS := -DSTM32N657xx -DUSE_HAL_DRIVER
COMMON_INC  := -Icommon -I$(CORE) -I$(DEV)/Include -I$(DEV)/Include/Templates -I$(HALDIR)/Inc \
               -I$(EXTMEM) -I$(EXTMEM)/nor_sfdp -I$(EXTMEM)/sal
CFLAGS_COMMON := $(ARCH) $(COMMON_DEFS) -std=gnu11 -Wall -Wextra -Wno-unused-parameter \
                 -ffunction-sections -fdata-sections -g3 -MMD -MP
LDFLAGS_COMMON := $(ARCH) --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections \
                  -Wl,--no-warn-rwx-segments -static

EXTMEM_SRC := $(EXTMEM)/stm32_extmem.c \
              $(EXTMEM)/nor_sfdp/stm32_sfdp_data.c \
              $(EXTMEM)/nor_sfdp/stm32_sfdp_driver.c \
              $(EXTMEM)/sal/stm32_sal_xspi.c

# ---------------------------------------------------------------- FSBL ----
BOOT_SRC := $(wildcard boot/*.c) common/irq.c common/syscalls.c \
            $(EXTMEM_SRC) $(EXTMEM)/boot/stm32_boot_lrun.c \
            $(DEV)/Source/Templates/system_stm32n6xx_fsbl.c \
            $(addprefix $(HAL)/, stm32n6xx_hal.c stm32n6xx_hal_cortex.c stm32n6xx_hal_rcc.c \
              stm32n6xx_hal_rcc_ex.c stm32n6xx_hal_gpio.c stm32n6xx_hal_pwr.c stm32n6xx_hal_pwr_ex.c \
              stm32n6xx_hal_xspi.c stm32n6xx_hal_bsec.c stm32n6xx_hal_dma.c stm32n6xx_hal_dma_ex.c \
              stm32n6xx_hal_exti.c)
BOOT_ASM := $(DEV)/Source/Templates/gcc/startup_stm32n657xx_fsbl.s
BOOT_CFLAGS := $(CFLAGS_COMMON) -Iboot $(COMMON_INC) -DN6_FSBL -mcmse -Os \
               -Wno-unused-variable -Wno-sign-compare
BOOT_OBJ := $(patsubst %,$(BUILD)/boot/%.o,$(BOOT_SRC) $(BOOT_ASM))

# --------------------------------------------------------- Application ----
APP_SRC := $(wildcard app/*.c) $(wildcard engine/*.c) common/irq.c common/syscalls.c \
           $(EXTMEM_SRC) \
           $(DEV)/Source/Templates/system_stm32n6xx_s.c \
           $(addprefix $(HAL)/, stm32n6xx_hal.c stm32n6xx_hal_cortex.c stm32n6xx_hal_rcc.c \
             stm32n6xx_hal_rcc_ex.c stm32n6xx_hal_gpio.c stm32n6xx_hal_pwr.c stm32n6xx_hal_pwr_ex.c \
             stm32n6xx_hal_uart.c stm32n6xx_hal_uart_ex.c stm32n6xx_hal_dma.c stm32n6xx_hal_dma_ex.c \
             stm32n6xx_hal_exti.c stm32n6xx_hal_ramcfg.c stm32n6xx_hal_adc.c stm32n6xx_hal_adc_ex.c \
             stm32n6xx_hal_rif.c stm32n6xx_hal_xspi.c)
APP_ASM := $(DEV)/Source/Templates/gcc/startup_stm32n657xx.s
APP_OPT ?= -O2
# CPU clock set by the app: 600 or 800 (800 needs the overdrive core voltage)
CPU_MHZ ?= 800
APP_CFLAGS := $(CFLAGS_COMMON) -Iapp -Iengine $(COMMON_INC) -mcmse $(APP_OPT) -DCPU_MHZ=$(CPU_MHZ) \
              '-DENGINE_FAST_DATA=__attribute__((section(".dtcm_bss")))'
APP_OBJ := $(patsubst %,$(BUILD)/app/%.o,$(APP_SRC) $(APP_ASM))

.PHONY: all clean flash flash-app flash-boot host run
all: $(BUILD)/fsbl-trusted.bin $(BUILD)/app-trusted.bin

# ---- compile rules
$(BUILD)/boot/%.c.o: %.c
	@mkdir -p $(dir $@)
	@echo "CC(boot) $<"
	@$(CC) $(BOOT_CFLAGS) -c $< -o $@

$(BUILD)/boot/%.s.o: %.s
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH) -x assembler-with-cpp -c $< -o $@

$(BUILD)/app/%.c.o: %.c
	@mkdir -p $(dir $@)
	@echo "CC(app)  $<"
	@$(CC) $(APP_CFLAGS) -c $< -o $@

$(BUILD)/app/%.s.o: %.s
	@mkdir -p $(dir $@)
	@$(CC) $(ARCH) -x assembler-with-cpp -c $< -o $@

# ---- link
$(BUILD)/fsbl.elf: $(BOOT_OBJ) boot/boot.ld
	$(CC) $(LDFLAGS_COMMON) -Tboot/boot.ld -Wl,-Map=$(BUILD)/fsbl.map $(BOOT_OBJ) -o $@
	$(SIZE) $@

$(BUILD)/app.elf: $(APP_OBJ) app/app.ld
	$(CC) $(LDFLAGS_COMMON) -Tapp/app.ld -Wl,-Map=$(BUILD)/app.map -u _printf_float $(APP_OBJ) -lm -o $@
	$(SIZE) -A $@ | grep -E "^\.(isr|text|rodata|data|bss|ram_)|Total"

%.bin: %.elf
	$(OBJCOPY) -O binary $< $@

# ---- sign (adds the 0x400 byte boot header; no keys, "-nk")
$(BUILD)/%-trusted.bin: $(BUILD)/%.bin
	$(SIGN) -s -bin $< -nk -of 0x80000000 -t fsbl -hv 2.3 -align -o $@ > $(BUILD)/$*-sign.log 2>&1 \
	  || (cat $(BUILD)/$*-sign.log; false)
	@echo "signed $@"

# ---- flash (external NOR: FSBL at 0x70000000, app at 0x70100000)
PROG_CONNECT := -c port=SWD mode=HOTPLUG -el $(LOADER)

flash: all
	$(PROG) $(PROG_CONNECT) -w $(BUILD)/fsbl-trusted.bin 0x70000000 -w $(BUILD)/app-trusted.bin 0x70100000 -hardRst

flash-app: $(BUILD)/app-trusted.bin
	$(PROG) $(PROG_CONNECT) -w $(BUILD)/app-trusted.bin 0x70100000 -hardRst

flash-boot: $(BUILD)/fsbl-trusted.bin
	$(PROG) $(PROG_CONNECT) -w $(BUILD)/fsbl-trusted.bin 0x70000000 -hardRst

run: $(BUILD)/fsbl.elf
	GDB=$(TOOLCHAIN)/arm-none-eabi-gdb tools/run.sh

# ---- host build of the engine
host:
	$(MAKE) -C host

clean:
	rm -rf $(BUILD)
	-$(MAKE) -C host clean

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
