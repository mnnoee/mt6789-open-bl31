/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — вход вторичного ядра (arch/aarch64/secondary.S)
 *
 * bl31_secondary_entry — цель RVBARADDR при PSCI CPU_ON
 * (MCUCFG_MP0_RVBAR_BASE + 8*n, см. services/psci/psci_cpu.c и
 * drivers/spm_mcucfg.c).
 * MT6789 MPIDR_EL1: Aff1 (bits 15:8) = CPU ID 0..7 (MT=1).
 */

.section .text

.global bl31_secondary_entry
bl31_secondary_entry:
    msr daifset, #0xf

    /* Install VBAR_EL3 */
    adrp x0, bl31_vectors
    add  x0, x0, :lo12:bl31_vectors
    msr  vbar_el3, x0
    isb

    /* Program CNTFRQ_EL0 = 13 MHz (0x00c65d40) */
    movz x0, #0x5d40
    movk x0, #0x00c6, lsl #16
    msr  cntfrq_el0, x0
    isb

    /* Extract CPU index from MPIDR_EL1 Aff1 (bits 15:8) */
    mrs  x0, mpidr_el1
    ubfx x0, x0, #8, #8
    and  x0, x0, #7

    /* Per-CPU EL3 stack: __bl31_stacks_start + (cpu + 1) * 0x2000 */
    adrp x1, __bl31_stacks_start
    add  x1, x1, :lo12:__bl31_stacks_start
    add  x2, x0, #1
    lsl  x2, x2, #13
    add  sp, x1, x2

    /* Jump into C setup (GICR + mailbox) -> ERET to NS-EL2 */
    bl   bl31_secondary_c_entry

1:  wfe
    b    1b
