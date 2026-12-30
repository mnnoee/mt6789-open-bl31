/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_OPEN_BL31_H
#define MT6789_OPEN_BL31_H

/*
 * open_bl31 — открытый EL3-монитор для MT6789 (Infinix X676B / Helio G99).
 *
 * Базовые адреса, фиксированный ABI для SPL и общие типы.
 * Размещение: 0x48200000..0x48280000 (512 KiB, no-map регион в DTB
 * U-Boot/Linux).
 *
 * Фиксированный ABI-трамплин (используется SPL, см. README.md):
 *   +0x800 (0x48200800): b  bl31_runtime_setup_cpu0
 *   +0x804 (0x48200804): b  bl31_eret_to_el2
 *   +0x808 (0x48200808): .quad вершина стека CPU0 (__bl31_stacks_start + 0x2000)
 */

#include <stdint.h>

/* --- Размещение --- */
#define BL31_BASE_PA        0x48200000UL
#define BL31_WINDOW_SIZE    0x00080000UL /* 512 KiB, ASSERT в linker.ld */
#define BL31_END_PA         (BL31_BASE_PA + BL31_WINDOW_SIZE)
#define BL31_SETUP_CPU0_PA  (BL31_BASE_PA + 0x800UL)
#define BL31_ERET_EL2_PA    (BL31_BASE_PA + 0x804UL)
#define BL31_CPU0_SP_PTR    (BL31_BASE_PA + 0x808UL)
#define BL31_MAX_CPUS       8U
#define BL31_STACK_SIZE     0x2000UL

/* Состояния per-CPU mailbox (struct bl31_cpu_ctx.state) */
#define BL31_CPU_STATE_OFF        0U /* холодный/выключен, не припаркован в EL3 */
#define BL31_CPU_STATE_ON         1U /* выполняется в NS-EL1/EL2 */
#define BL31_CPU_STATE_ON_PENDING 2U /* CPU_ON запрошен, ядро ещё не вошло в NS */
#define BL31_CPU_STATE_PARKED     3U /* CPU_OFF: ядро припарковано в EL3 (WFE), питание не снято */

/* --- Linker-символы (linker.ld) --- */
extern char __bl31_bss_start[];
extern char __bl31_bss_end[];
extern char __bl31_stacks_start[];
extern char __bl31_stacks_end[];

/* arch/aarch64/vectors.S: база таблицы векторов = VBAR_EL3 (выравнивание 0x800) */
extern char bl31_vectors[];

/*
 * Сохранённый регистровый кадр на входе в EL3-исключение.
 * Раскладка обязана совпадать с save_frame/restore_frame в
 * arch/aarch64/context.S — проверка жёсткая, в обе стороны:
 * здесь (компиляция C) и там (.if в макросах, 0x110).
 */
struct smc_frame {
    uint64_t x[31];     /* x0 .. x30 */
    uint64_t elr_el3;
    uint64_t spsr_el3;
    uint64_t pad;
};

_Static_assert(sizeof(struct smc_frame) == 0x110,
               "smc_frame must match save_frame/restore_frame in arch/aarch64/context.S (0x110)");

/*
 * Per-CPU secondary boot mailbox
 * (записывается PSCI CPU_ON, читается вторичным ядром после RVBAR-входа).
 */
struct bl31_cpu_ctx {
    volatile uint64_t entry_pc;
    volatile uint64_t context_id;
    volatile uint32_t state;    /* BL31_CPU_STATE_* */
    uint32_t pad;
};

/* --- core/cpu_state.c --- */
extern struct bl31_cpu_ctx bl31_cpus[BL31_MAX_CPUS];
uint32_t bl31_cpu_state_get(uint32_t cpu);
void bl31_cpu_state_set(uint32_t cpu, uint32_t state);
void bl31_cpu_mailbox_set(uint32_t cpu, uint64_t entry_pc, uint64_t context_id);
void bl31_secondary_c_entry(uint64_t cpu_id) __attribute__((noreturn));

/* --- core/runtime.c --- */
void bl31_runtime_setup_cpu0(void);
void bl31_unhandled_exc(uint64_t vec_id, struct smc_frame *f);

/* --- core/smccc_dispatch.c (обработчик нижней половины вектора 0x480) --- */
void bl31_sync_lower64(struct smc_frame *f);

/* --- arch/aarch64/secondary.S: цель RVBAR при PSCI CPU_ON --- */
void bl31_secondary_entry(void) __attribute__((noreturn));

/* --- arch/aarch64/context.S: ABI-выход 0x48200804, EL3 -> NS-EL2 --- */
void bl31_eret_to_el2(uint64_t pc, uint64_t arg0, uint64_t sp_el3_top)
    __attribute__((noreturn));

/* --- drivers/spm_mcucfg.c --- */
void spm_mcucfg_smp_init_once(void);
int64_t spm_mcucfg_cpu_power_on(uint32_t cpu, uint64_t rvbar_addr);
void gicr_redist_init(uint32_t cpu);
void wdt_sw_reset(void);

#endif /* MT6789_OPEN_BL31_H */
