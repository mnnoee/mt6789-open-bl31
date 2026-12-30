/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — состояние CPU и boot-mailbox (core/cpu_state.c)
 *
 * Таблица bl31_cpus[8] — контракт между PSCI CPU_ON (запись на
 * вызывающем ядре) и вторичным ядром (чтение в bl31_secondary_c_entry
 * после RVBAR-входа, см. arch/aarch64/secondary.S).
 *
 * Когерентность: MMU EL3 в open_bl31 не включается (SCTLR_EL3.M/C не
 * трогаются ни в runtime_setup_cpu0, ни в secondary_entry), поэтому D-cache
 * обычно выключен и обычный dsb sy достаточно. Тем не менее, по запросу
 * аудита добавлены явные cache maintenance (dc cvac/civac) при включённом
 * D-cache (SCTLR_EL3.C==1), чтобы исключить stale-read при будущих
 * изменениях MMU/кэшей.
 */

#include <stdint.h>
#include "bl31.h"
#include "mmio.h"

/* Резервируется в .bss; очищается bl31_runtime_setup_cpu0() */
struct bl31_cpu_ctx bl31_cpus[BL31_MAX_CPUS];

static inline uint32_t bl31_dcache_enabled(void)
{
    uint64_t sctlr;
    __asm__ volatile("mrs %0, sctlr_el3" : "=r"(sctlr));
    return (sctlr & (1ULL << 2)) != 0U; /* C bit */
}

static inline void bl31_cache_clean_range(const volatile void *p, unsigned long len)
{
    if (!bl31_dcache_enabled()) {
        dsb_sy();
        return;
    }
    uintptr_t line = 64UL; /* безопасный минимум для A55/A76 (CTR_EL0.DminLine >= 4 words) */
    uintptr_t start = ((uintptr_t)p) & ~(line - 1UL);
    uintptr_t end = (uintptr_t)p + len;
    for (uintptr_t a = start; a < end; a += line)
        __asm__ volatile("dc cvac, %0" : : "r"(a) : "memory");
    dsb_sy();
}

static inline void bl31_cache_inval_range(const volatile void *p, unsigned long len)
{
    if (!bl31_dcache_enabled()) {
        dsb_sy();
        return;
    }
    /*
     * civac (clean+invalidate) вместо ivac: безопасно при шаринге cache line
     * с соседними CPU mailboxes (struct bl31_cpu_ctx = 24 байта, line = 64).
     */
    uintptr_t line = 64UL;
    uintptr_t start = ((uintptr_t)p) & ~(line - 1UL);
    uintptr_t end = (uintptr_t)p + len;
    for (uintptr_t a = start; a < end; a += line)
        __asm__ volatile("dc civac, %0" : : "r"(a) : "memory");
    dsb_sy();
}

uint32_t bl31_cpu_state_get(uint32_t cpu)
{
    bl31_cache_inval_range(&bl31_cpus[cpu], sizeof(bl31_cpus[cpu]));
    return bl31_cpus[cpu].state;
}

void bl31_cpu_state_set(uint32_t cpu, uint32_t state)
{
    bl31_cpus[cpu].state = state;
    dsb_sy();
    bl31_cache_clean_range(&bl31_cpus[cpu].state, sizeof(bl31_cpus[cpu].state));
}

/* Подготовка mailbox перед включением ядра: entry/context + ON_PENDING */
void bl31_cpu_mailbox_set(uint32_t cpu, uint64_t entry_pc, uint64_t context_id)
{
    bl31_cpus[cpu].entry_pc   = entry_pc;
    bl31_cpus[cpu].context_id = context_id;
    bl31_cpus[cpu].state      = BL31_CPU_STATE_ON_PENDING;
    dsb_sy();
    bl31_cache_clean_range(&bl31_cpus[cpu], sizeof(bl31_cpus[cpu]));
}

/*
 * C-вход вторичного ядра: инициализация редистрибьютора GIC-600,
 * чтение mailbox, пометка ON и выход в NS-EL2 на entry_pc(context_id).
 */
void bl31_secondary_c_entry(uint64_t cpu_id)
{
    uint32_t cpu = (uint32_t)(cpu_id & 7U);
    gicr_redist_init(cpu);

    bl31_cache_inval_range(&bl31_cpus[cpu], sizeof(bl31_cpus[cpu]));
    uint64_t pc  = bl31_cpus[cpu].entry_pc;
    uint64_t ctx = bl31_cpus[cpu].context_id;
    bl31_cpus[cpu].state = BL31_CPU_STATE_ON; /* ON */
    dsb_sy();
    bl31_cache_clean_range(&bl31_cpus[cpu].state, sizeof(bl31_cpus[cpu].state));

    uint64_t sp_top = (uint64_t)(uintptr_t)__bl31_stacks_start +
                      ((uint64_t)(cpu + 1U) * BL31_STACK_SIZE);
    bl31_eret_to_el2(pc, ctx, sp_top);
}
