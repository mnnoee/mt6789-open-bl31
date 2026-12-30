/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_OPEN_BL31_PSCI_H
#define MT6789_OPEN_BL31_PSCI_H

/*
 * PSCI 1.1 — контракты open_bl31 (совпадают со стоковым atf_bl31.bin:
 * PSCI_VERSION = 0x10001).
 */

#include <stdint.h>
#include "bl31.h"
#include "smccc.h"

/* Function IDs (SMC32 / SMC64) */
#define PSCI_VERSION_FID            0x84000000U
#define PSCI_CPU_SUSPEND_32         0x84000001U
#define PSCI_CPU_OFF_FID            0x84000002U
#define PSCI_CPU_ON_32              0x84000003U
#define PSCI_AFFINITY_INFO_32       0x84000004U
#define PSCI_MIGRATE_32             0x84000005U
#define PSCI_MIGRATE_INFO_TYPE_FID  0x84000006U
#define PSCI_MIGRATE_INFO_UP_CPU_32 0x84000007U
#define PSCI_SYSTEM_OFF_FID         0x84000008U
#define PSCI_SYSTEM_RESET_FID       0x84000009U
#define PSCI_FEATURES_FID           0x8400000AU

#define PSCI_CPU_SUSPEND_64         0xC4000001U
#define PSCI_CPU_ON_64              0xC4000003U
#define PSCI_AFFINITY_INFO_64       0xC4000004U

/* Значения VERSION / MIGRATE_INFO_TYPE */
#define PSCI_VERSION_1_1            0x00010001L /* stock ATF отвечает 0x10001 */
#define PSCI_TOS_NOT_PRESENT_MP     2L          /* Trusted OS отсутствует на MP */

/* Коды возврата (значения идентичны SMCCC) */
#define PSCI_RET_SUCCESS            SMCCC_RET_SUCCESS
#define PSCI_RET_NOT_SUPPORTED      SMCCC_RET_NOT_SUPPORTED
#define PSCI_RET_INVALID_PARAMS     SMCCC_RET_INVALID_PARAMS
#define PSCI_RET_DENIED             SMCCC_RET_DENIED
#define PSCI_RET_ALREADY_ON         (-4L)
#define PSCI_RET_ON_PENDING         (-7L)

/* services/psci/psci_main.c */
int64_t psci_smc_handler(uint32_t fid, struct smc_frame *f);

/* services/psci/psci_cpu.c */
int64_t psci_cpu_on(uint64_t target_mpidr, uint64_t entry_pc, uint64_t ctx_id);
void psci_cpu_off(void) __attribute__((noreturn));

/* services/psci/psci_system.c — точные WDT-последовательности atf_bl31.bin */
void psci_system_off(void) __attribute__((noreturn));
void psci_system_reset(void) __attribute__((noreturn));

#endif /* MT6789_OPEN_BL31_PSCI_H */
