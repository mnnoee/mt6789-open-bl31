# SPDX-License-Identifier: BSD-3-Clause
CROSS_COMPILE ?= aarch64-linux-gnu-
PYTHON ?= python3
O ?= build
CC := $(CROSS_COMPILE)gcc
LD := $(CROSS_COMPILE)ld
OBJCOPY := $(CROSS_COMPILE)objcopy
CFLAGS := -Wall -Wextra -Os -ffreestanding -fno-builtin -nostdlib \
          -mgeneral-regs-only -fno-pie -fno-stack-protector \
          -ffunction-sections -fdata-sections -Iinclude

# Preserve link order for binary comparisons with the original monitor.
ASM := arch/aarch64/vectors.S arch/aarch64/context.S arch/aarch64/secondary.S
SRC := core/runtime.c core/smccc_dispatch.c core/cpu_state.c \
       services/psci/psci_main.c services/psci/psci_cpu.c services/psci/psci_system.c \
       services/sip/sip_dispatch.c services/sip/sip_ufs.c services/sip/sip_misc.c \
       drivers/uart0.c drivers/spm_mcucfg.c
OBJ := $(addprefix $(O)/,$(ASM:.S=.o) $(SRC:.c=.o))
BL31 := $(O)/open_bl31

.PHONY: all check
all: $(BL31).bin

$(O)/%.o: %.S Makefile
	@mkdir -p $(@D)
	$(CC) -pipe -MMD -MP -c $< -o $@

$(O)/%.o: %.c Makefile
	@mkdir -p $(@D)
	$(CC) -pipe -MMD -MP $(CFLAGS) -c $< -o $@

$(BL31).elf: $(OBJ) linker.ld
	$(LD) --gc-sections -nostdlib -T linker.ld -Map=$(BL31).map -o $@ $(OBJ)

$(BL31).bin: $(BL31).elf
	$(OBJCOPY) -O binary $< $@

check: all
	CROSS_COMPILE="$(CROSS_COMPILE)" $(PYTHON) -B tests/test_bl31_smc_unicorn.py --elf $(BL31).elf --check tests/expected.txt
	CROSS_COMPILE="$(CROSS_COMPILE)" $(PYTHON) -B tests/test_platform.py $(BL31).elf

-include $(OBJ:.o=.d)
