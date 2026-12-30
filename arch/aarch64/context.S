/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — управление контекстом EL3 (arch/aarch64/context.S)
 *
 * Содержимое:
 *   1) газовые макросы save_frame / restore_frame: полный
 *      struct smc_frame (34 * 8 = 272 = 0x110 байт) вокруг обработчика;
 *   2) bl31_eret_to_el2 — фиксированная ABI-точка 0x48200804,
 *      переход EL3 -> NS-EL2 (никогда не возвращается).
 *
 * Макросы включаются текстово из arch/aarch64/vectors.S
 * (#define BL31_CONTEXT_MACROS_ONLY 1 + #include "context.S"), поэтому
 * раскладка кадра описана ровно один раз. Размер кадра проверяется жёстко
 * в обе стороны: .if здесь и _Static_assert в include/bl31.h.
 * Файл обрабатывается cpp (расширение .S).
 */

#ifndef BL31_CONTEXT_ASM
#define BL31_CONTEXT_ASM

/* ---- раскладка struct smc_frame (include/bl31.h) ---- */
.equ SMCFRAME_SIZE,   0x110
.equ SMCFRAME_X_OFF,  0x000  /* x0 .. x30 */
.equ SMCFRAME_LR_OFF, 0x0f0  /* x30 (pair с elr) */
.equ SMCFRAME_ELR_OFF, 0x0f8
.equ SMCFRAME_SPSR_OFF, 0x100

.if SMCFRAME_SIZE != 0x110
.error "smc_frame must be 0x110 bytes (see _Static_assert in include/bl31.h)"
.endif

/*
 * save_frame: положить struct smc_frame на текущий SP_EL3.
 * Портит только x9, x10 (перегружаются до первого использования кадра).
 */
.macro save_frame
    .if SMCFRAME_SIZE != 0x110
    .error "save_frame: smc_frame size must be 0x110"
    .endif
    sub  sp, sp, #SMCFRAME_SIZE
    stp  x0,  x1,  [sp, #0x00]
    stp  x2,  x3,  [sp, #0x10]
    stp  x4,  x5,  [sp, #0x20]
    stp  x6,  x7,  [sp, #0x30]
    stp  x8,  x9,  [sp, #0x40]
    stp  x10, x11, [sp, #0x50]
    stp  x12, x13, [sp, #0x60]
    stp  x14, x15, [sp, #0x70]
    stp  x16, x17, [sp, #0x80]
    stp  x18, x19, [sp, #0x90]
    stp  x20, x21, [sp, #0xa0]
    stp  x22, x23, [sp, #0xb0]
    stp  x24, x25, [sp, #0xc0]
    stp  x26, x27, [sp, #0xd0]
    stp  x28, x29, [sp, #0xe0]
    mrs  x9,  elr_el3
    mrs  x10, spsr_el3
    stp  x30, x9,  [sp, #SMCFRAME_LR_OFF]
    str  x10,      [sp, #SMCFRAME_SPSR_OFF]
.endm

/* restore_frame: восстановить кадр и eret (пара к save_frame) */
.macro restore_frame
    ldr  x10,      [sp, #SMCFRAME_SPSR_OFF]
    ldp  x30, x9,  [sp, #SMCFRAME_LR_OFF]
    msr  spsr_el3, x10
    msr  elr_el3,  x9
    ldp  x28, x29, [sp, #0xe0]
    ldp  x26, x27, [sp, #0xd0]
    ldp  x24, x25, [sp, #0xc0]
    ldp  x22, x23, [sp, #0xb0]
    ldp  x20, x21, [sp, #0xa0]
    ldp  x18, x19, [sp, #0x90]
    ldp  x16, x17, [sp, #0x80]
    ldp  x14, x15, [sp, #0x70]
    ldp  x12, x13, [sp, #0x60]
    ldp  x10, x11, [sp, #0x50]
    ldp  x8,  x9,  [sp, #0x40]
    ldp  x6,  x7,  [sp, #0x30]
    ldp  x4,  x5,  [sp, #0x20]
    ldp  x2,  x3,  [sp, #0x10]
    ldp  x0,  x1,  [sp, #0x00]
    add  sp, sp, #SMCFRAME_SIZE
.endm

#ifndef BL31_CONTEXT_MACROS_ONLY

.section .text

/*
 * void bl31_eret_to_el2(uint64_t pc=x0, uint64_t arg0=x1, uint64_t sp_el3_top=x2)
 * Фиксированная ABI-точка 0x48200804: используется и SPL (выход
 * в U-Boot), и bl31_secondary_c_entry (выход вторичного ядра в NS-EL2).
 * Никогда не возвращается.
 */
.global bl31_eret_to_el2
bl31_eret_to_el2:
    /* Switch SP_EL3 to resident per-CPU stack before ERET */
    mov  sp, x2

    /* SCR_EL3: RW(10)=1 | HCE(8)=1 | NS(0)=1, SMD(7)=0 (allow SMC) */
    mov  x3, #0x501
    msr  scr_el3, x3
    isb

    /* Preserve all unrelated implementation-defined controls.
     * Platform mask from the X676B handoff contract (see SOURCES.md). */
    .equ ACTLR_TSIDEN,       (1 << 10)
    .equ ACTLR_SMEN,         (1 << 11)
    .equ ACTLR_CLUSTERPMUEN, (1 << 12)
    .equ MT6789_ACTLR_ACCESS, ACTLR_TSIDEN | ACTLR_SMEN | ACTLR_CLUSTERPMUEN
    .irp level, el3, el2
        mrs x3, actlr_\level
        orr x3, x3, #MT6789_ACTLR_ACCESS
        msr actlr_\level, x3
    .endr
    isb

    /* Enable GICv3 system register access for EL3/EL2/EL1 (SRE|DFB|DIB|Enable) */
    mrs  x3, S3_6_C12_C12_5 /* ICC_SRE_EL3 */
    orr  x3, x3, #0xf
    msr  S3_6_C12_C12_5, x3
    isb

    mrs  x3, S3_4_C12_C9_5  /* ICC_SRE_EL2 */
    orr  x3, x3, #0xf
    msr  S3_4_C12_C9_5, x3
    isb

    /* CPTR_EL3 = 0 (no FP/SIMD trap to EL3) */
    msr  cptr_el3, xzr
    /* MDCR_EL3 = 0 */
    msr  mdcr_el3, xzr

    /* Initialize EL2 state for clean NS-EL2 entry */
    msr  sctlr_el2, xzr
    /* HCR_EL2: RW(31)=1 (AArch64 EL1) */
    mov  x3, #(1 << 31)
    msr  hcr_el2, x3
    /* CNTHCTL_EL2: EL1PCEN(1)=1 | EL1PCTEN(0)=1 */
    mov  x3, #3
    msr  cnthctl_el2, x3
    msr  cntvoff_el2, xzr
    msr  cptr_el2, xzr

    /* SPSR_EL3: EL2h (M=0b1001) + DAIF masked (0x3C0) = 0x3C9 */
    mov  x3, #0x3c9
    msr  spsr_el3, x3
    msr  elr_el3, x0
    isb

    mov  x0, x1
    mov  x1, xzr
    mov  x2, xzr
    mov  x3, xzr
    eret

#endif /* !BL31_CONTEXT_MACROS_ONLY */

#endif /* BL31_CONTEXT_ASM */
