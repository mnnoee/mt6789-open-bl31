/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — таблица векторов EL3 (arch/aarch64/vectors.S)
 *
 * Линкуется на 0x48200000; VBAR_EL3 = bl31_vectors (выравнивание 0x800
 * требует аппаратура, гарантируется linker.ld и ASSERT'ится в нём же).
 *
 * Раскладка:
 *   +0x000..0x7FF — 16 векторных входов по 0x80 (каждый .balign 0x80);
 *   +0x800        — фиксированный ABI-трамплин для SPL:
 *                     0x48200800: b bl31_runtime_setup_cpu0
 *                     0x48200804: b bl31_eret_to_el2
 *                     0x48200808: .quad CPU0 SP_EL3 top
 *                                 (__bl31_stacks_start + 0x2000)
 */

/* макросы save_frame/restore_frame — единственный источник раскладки кадра */
#define BL31_CONTEXT_MACROS_ONLY 1
#include "context.S"
#undef BL31_CONTEXT_MACROS_ONLY

.section .vectors, "ax"
.balign 0x800
.global bl31_vectors
bl31_vectors:

.macro vec_entry label
    .balign 0x80
    b \label
.endm

/* Current EL with SP0 (0x000..0x180) */
    vec_entry vec_curr_sp0_sync
    vec_entry vec_curr_sp0_irq
    vec_entry vec_curr_sp0_fiq
    vec_entry vec_curr_sp0_serr

/* Current EL with SPx (0x200..0x380) */
    vec_entry vec_curr_spx_sync
    vec_entry vec_curr_spx_irq
    vec_entry vec_curr_spx_fiq
    vec_entry vec_curr_spx_serr

/* Lower EL using AArch64 (0x400..0x580) */
    vec_entry vec_lower64_sync
    vec_entry vec_lower64_irq
    vec_entry vec_lower64_fiq
    vec_entry vec_lower64_serr

/* Lower EL using AArch32 (0x600..0x780) */
    vec_entry vec_lower32_sync
    vec_entry vec_lower32_irq
    vec_entry vec_lower32_fiq
    vec_entry vec_lower32_serr

/* Fixed ABI entrypoints at BL31_BASE + 0x800 for SPL */
    .balign 0x800
    b bl31_runtime_setup_cpu0       /* 0x48200800 */
    b bl31_eret_to_el2              /* 0x48200804 */
    .quad __bl31_stacks_start + 0x2000  /* 0x48200808: CPU0 SP_EL3 top */

.section .text

/* Lower EL AArch64 synchronous: primary SMC path */
vec_lower64_sync:
    save_frame
    mov x0, sp
    bl  bl31_sync_lower64
    restore_frame
    eret

/* Unhandled vectors -> print diagnostics and halt/reset */
.macro unhandled_vec name, id
\name:
    save_frame
    mov x0, #\id
    mov x1, sp
    bl  bl31_unhandled_exc
1:  wfe
    b   1b
.endm

    unhandled_vec vec_curr_sp0_sync,  0
    unhandled_vec vec_curr_sp0_irq,   1
    unhandled_vec vec_curr_sp0_fiq,   2
    unhandled_vec vec_curr_sp0_serr,  3
    unhandled_vec vec_curr_spx_sync,  4
    unhandled_vec vec_curr_spx_irq,   5
    unhandled_vec vec_curr_spx_fiq,   6
    unhandled_vec vec_curr_spx_serr,  7
    unhandled_vec vec_lower64_irq,    9
    unhandled_vec vec_lower64_fiq,    10
    unhandled_vec vec_lower64_serr,   11
    unhandled_vec vec_lower32_sync,   12
    unhandled_vec vec_lower32_irq,    13
    unhandled_vec vec_lower32_fiq,    14
    unhandled_vec vec_lower32_serr,   15
