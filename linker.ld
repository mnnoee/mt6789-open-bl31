/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — скрипт линкера.
 *
 * Окно размещения: 0x48200000..0x48280000 (512 KiB, no-map регион DTB).
 * Раскладка (фиксированный ABI SPL — см. README.md):
 *   0x48200000  .vectors  VBAR_EL3 (16 входов по 0x80 + трамплин ABI)
 *   0x48200800  .vectors  b bl31_runtime_setup_cpu0
 *   0x48200804  .vectors  b bl31_eret_to_el2
 *   0x48200808  .vectors  .quad CPU0 SP_EL3 top = __bl31_stacks_start + 0x2000
 *   0x48200810  .text/.rodata/.data (модули core/, services/, drivers/)
 *   0x48203000  __bl31_stacks_start (анкер: бинарь обязан уложиться
 *               в 12 KiB до стеков, иначе ld выдаст ошибку "backwards")
 *   0x48203000..0x48213000  8 per-CPU EL3 стеков x 8 KiB = 64 KiB
 */

OUTPUT_FORMAT("elf64-littleaarch64")
OUTPUT_ARCH(aarch64)
ENTRY(bl31_vectors)

MEMORY {
    BL31_RAM (rwx) : ORIGIN = 0x48200000, LENGTH = 0x80000
}

PHDRS {
    code PT_LOAD FLAGS(5);
    state PT_LOAD FLAGS(6);
}

SECTIONS {
    . = 0x48200000;

    /* VBAR_EL3: аппаратное выравнивание 2 KiB (0x800) */
    .vectors ALIGN(0x800) : {
        KEEP(*(.vectors))
    } > BL31_RAM :code

    .text : {
        *(.text*)
    } > BL31_RAM :code

    .rodata : {
        *(.rodata*)
    } > BL31_RAM :code

    .data : ALIGN(16) {
        *(.data*)
    } > BL31_RAM :state

    . = ALIGN(16);
    __bl31_bss_start = .;
    .bss (NOLOAD) : {
        *(.bss*)
        *(COMMON)
        . = ALIGN(16);
    } > BL31_RAM :state
    __bl31_bss_end = .;

    /*
     * Стеки анкерятся на BL31_BASE + 0x3000: ABI-слово 0x48200808
     * (CPU0 SP_EL3 top) вычисляется как __bl31_stacks_start + 0x2000,
     * поэтому SPL всегда читает актуальное значение из 0x48200808.
     * ASSERT ниже — жёсткая проверка: .text/.rodata/.data/.bss обязаны
     * уложиться в 12 KiB до анкера стеков.
     */
    . = 0x48203000;
    __bl31_stacks_start = .;
    . += 8 * 0x2000;
    __bl31_stacks_end = .;

    ASSERT(. <= 0x48280000, "open_bl31 exceeds 512 KiB window")
    ASSERT((bl31_vectors & 0x7FF) == 0, "VBAR_EL3 must be 0x800-aligned")
    ASSERT(__bl31_bss_end <= __bl31_stacks_start,
           "open_bl31 .text/.rodata/.data/.bss exceed 12 KiB before 0x48203000 (stack anchor)")
}
