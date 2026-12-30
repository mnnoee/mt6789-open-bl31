/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — PSCI 1.1, запросы без побочных эффектов (services/psci/psci_main.c)
 *
 * VERSION, MIGRATE_INFO_TYPE, AFFINITY_INFO, FEATURES + маршрутизация
 * остальных PSCI FID.
 */

#include <stdint.h>
#include "bl31.h"
#include "smccc.h"
#include "psci.h"
#include "uart0.h"

/*
 * Для CPU_SUSPEND и других неподдерживаемых функций возвращаем NOT_SUPPORTED.
 */
static int64_t psci_features(uint32_t fid)
{
    switch (fid) {
    case PSCI_VERSION_FID:
    case PSCI_CPU_OFF_FID:
    case PSCI_CPU_ON_32:
    case PSCI_CPU_ON_64:
    case PSCI_AFFINITY_INFO_32:
    case PSCI_AFFINITY_INFO_64:
    case PSCI_MIGRATE_INFO_TYPE_FID:
    case PSCI_SYSTEM_OFF_FID:
    case PSCI_SYSTEM_RESET_FID:
    case PSCI_FEATURES_FID:
        return PSCI_RET_SUCCESS;
    default:
        return PSCI_RET_NOT_SUPPORTED;
    }
}

/* AFFINITY_INFO: cpu0 (primary) всегда ON; MT6789: Aff1 = индекс 0..7 */
static int64_t psci_affinity_info(uint64_t target_mpidr)
{
    uint32_t cpu = (uint32_t)((target_mpidr >> 8) & 0xFFU);
    if (cpu >= BL31_MAX_CPUS)
        return PSCI_RET_INVALID_PARAMS;
    if (cpu == 0)
        return 0L; /* ON */

    uint32_t state = bl31_cpu_state_get(cpu);
    if (state == BL31_CPU_STATE_ON)
        return 0L; /* ON */
    if (state == BL31_CPU_STATE_ON_PENDING)
        return 2L; /* ON_PENDING */
    /* OFF (cold) or PARKED (WFE in EL3, still powered) — оба OFF по PSCI */
    return 1L;     /* OFF */
}

int64_t psci_smc_handler(uint32_t fid, struct smc_frame *f)
{
    switch (fid) {
    case PSCI_VERSION_FID:
        return PSCI_VERSION_1_1;
    case PSCI_MIGRATE_INFO_TYPE_FID:
        return PSCI_TOS_NOT_PRESENT_MP;
    case PSCI_FEATURES_FID:
        return psci_features((uint32_t)f->x[1]);
    case PSCI_CPU_ON_32:
    case PSCI_CPU_ON_64:
        return psci_cpu_on(f->x[1], f->x[2], f->x[3]);
    case PSCI_AFFINITY_INFO_32:
    case PSCI_AFFINITY_INFO_64:
        return psci_affinity_info(f->x[1]);
    case PSCI_CPU_OFF_FID:
        psci_cpu_off(); /* noreturn */
    case PSCI_SYSTEM_RESET_FID:
        uart_puts("\n[BL31] PSCI SYSTEM_RESET (ATF exact WDT)\n");
        psci_system_reset(); /* noreturn */
    case PSCI_SYSTEM_OFF_FID:
        uart_puts("\n[BL31] PSCI SYSTEM_OFF (ATF exact WDT)\n");
        psci_system_off(); /* noreturn */
    default:
        return smccc_report_unknown(fid, f);
    }
}
