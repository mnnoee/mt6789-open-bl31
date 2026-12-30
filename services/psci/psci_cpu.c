/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — PSCI CPU_ON / CPU_OFF (services/psci/psci_cpu.c)
 *
 * CPU_ON: подготовка mailbox, разовая разблокировка SPM и включение ядра
 * через MCUCFG (последовательность — в drivers/spm_mcucfg.c, источник
 * atf_bl31.bin 0x4820d400/0x4820d43c/0x4820d504).
 *
 * CPU_OFF/COLD CPU_ON:
 * stock ATF делает power-down через полноразмерный PSCI power-domain
 * state machine (0x48212b30 -> ... -> platform hooks 0x48202b1c/0x4821c07c),
 * но явная самодостаточная MCUCFG-последовательность снятия питания в
 * atf_bl31.bin не выделена без SPM/MCUPM-контекста.
 * Поэтому open_bl31 не гейтит питание ядра: CPU_OFF паркует ядро в EL3
 * (WFE-loop, состояние PARKED) с сохранённым питанием. Повторный CPU_ON
 * для припаркованного ядра будит его через mailbox + SEV (без MCUCFG pulse),
 * что даёт рабочий hotplug-цикл OFF->ON без MCUPM.
 */

#include <stdint.h>
#include "bl31.h"
#include "mmio.h"
#include "platform_mt6789.h"
#include "psci.h"
#include "uart0.h"

static void bl31_cpu_park_loop(uint32_t cpu) __attribute__((noreturn));

int64_t psci_cpu_on(uint64_t target_mpidr, uint64_t entry_pc, uint64_t ctx_id)
{
    /* MT6789: Aff1 (bits 15:8) = CPU index 0..7 */
    uint32_t cpu = (uint32_t)((target_mpidr >> 8) & 0xFFU);
    if (cpu == 0 || cpu >= BL31_MAX_CPUS)
        return PSCI_RET_INVALID_PARAMS;

    uint32_t state = bl31_cpu_state_get(cpu);
    if (state == BL31_CPU_STATE_ON)
        return PSCI_RET_ALREADY_ON;
    if (state == BL31_CPU_STATE_ON_PENDING)
        return PSCI_RET_ON_PENDING;

    /*
     * Паркованное ядро (CPU_OFF -> WFE в EL3, питание сохранено): будим
     * через mailbox + SEV. MCUCFG power-pulse не нужен и вреден (ядро уже
     * powered; stock 0x4820d504 пропустил бы pulse и вернул бы успех,
     * не разбудив WFE-loop).
     */
    if (state == BL31_CPU_STATE_PARKED) {
        bl31_cpu_mailbox_set(cpu, entry_pc, ctx_id);
        dsb_sy();
        __asm__ volatile("sev" : : : "memory");
        return PSCI_RET_SUCCESS;
    }

    /*
     * Холодный старт (state == OFF). Если MCUCFG_CPU_PWR_STATUS уже
     * показывает powered-bit (артефакт warm-reboot / не нами управляемое
     * состояние) — не отказываем DENIED: выполняем штатный cold-path
     * (RVBAR+AA64 boot mode+power sequence). spm_mcucfg_cpu_power_on()
     * сам пропустит pulse, если бит уже выставлен (как stock 0x4820d504),
     * но RVBAR/boot mode всё равно будут запрограммированы.
     */
    if (mmio_read32(MCUCFG_CPU_PWR_STATUS) & (1U << cpu)) {
        uart_puts("[BL31] CPU_ON warn: cpu");
        uart_putdec(cpu);
        uart_puts(" powered while OFF (warm-reboot artifact?), trying cold path\n");
    }

    /* entry_pc / context_id / state=ON_PENDING, dsb */
    bl31_cpu_mailbox_set(cpu, entry_pc, ctx_id);

    /* One-time SPM/cluster power unlock (atf_bl31.bin 0x4820d4b4) */
    spm_mcucfg_smp_init_once();

    /* RVBAR -> AArch64 boot mode -> core power-on ([ATF 0x4820d504]) */
    return spm_mcucfg_cpu_power_on(cpu, (uint64_t)(uintptr_t)bl31_secondary_entry);
}

/*
 * Парковка ядра в EL3: WFE-loop на свежем стеке ядра.
 * Выход только по ON_PENDING (пишет CPU_ON на другом ядре + SEV).
 */
static void bl31_cpu_park_loop(uint32_t cpu)
{
    /* Гарантируем маскированные прерывания в EL3 во время парковки. */
    __asm__ volatile("msr daifset, #0xf" : : : "memory");

    for (;;) {
        __asm__ volatile("wfe" : : : "memory");
        uint32_t state = bl31_cpu_state_get(cpu); /* inval+dsb внутри */
        if (state == BL31_CPU_STATE_ON_PENDING) {
            /*
             * bl31_secondary_c_entry(): GICR init, читает mailbox,
             * ставит ON, dsb+clean, затем bl31_eret_to_el2() — который
             * выставляет SCR_EL3/EL2 state/CNTHCTL/CNTVOFF/SPSR_EL3 и
             * делает ERET на entry_pc(context_id). VBAR_EL3/CNTFRQ_EL0
             * сохранены с холодного старта/первой парковки.
             */
            bl31_secondary_c_entry((uint64_t)cpu);
        }
        /* Спурионный/event wake: остаёмся в парковке. */
    }
}

static void bl31_cpu_park_enter(uint32_t cpu) __attribute__((noreturn));

static void bl31_cpu_park_enter(uint32_t cpu)
{
    uint64_t sp_top = (uint64_t)(uintptr_t)__bl31_stacks_start +
                      ((uint64_t)(cpu + 1U) * BL31_STACK_SIZE);
    /*
     * Сбрасываем SP_EL3 на вершину per-CPU стека, чтобы кадры SMC/PSCI
     * не накапливались при многократных CPU_OFF->CPU_ON. Затем уходим в
     * C-цикл парковки (noreturn).
     */
    register uint64_t x0 __asm__("x0") = (uint64_t)cpu;
    __asm__ volatile(
        "mov sp, %1\n"
        "br  %2\n"
        :
        : "r"(x0), "r"(sp_top), "r"(bl31_cpu_park_loop)
        : "memory");
    __builtin_unreachable();
}

/*
 * CPU_OFF: припарковать текущее ядро в EL3 (WFE) вместо вечного WFI.
 * Питание не снимается (нет безопасной MCUCFG-only seq без MCUPM) —
 * CPU_ON разбудит через mailbox+SEV.
 */
void psci_cpu_off(void)
{
    uint64_t mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));
    uint32_t cpu = (uint32_t)((mpidr >> 8) & 0xFFU);
    if (cpu == 0 || cpu >= BL31_MAX_CPUS) {
        /* CPU0 не должен OFF-иться в этой модели; CPU_OFF недопустим. */
        for (;;)
            __asm__ volatile("wfi");
    }

    bl31_cpu_state_set(cpu, BL31_CPU_STATE_PARKED);
    dsb_sy();
    isb();
    bl31_cpu_park_enter(cpu);
}
