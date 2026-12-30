/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_OPEN_BL31_SMCCC_H
#define MT6789_OPEN_BL31_SMCCC_H

/*
 * SMCCC 1.2 — разбор SMC function ID и коды возврата.
 * Маршрутизация по владельцу (OEN) выполняется в core/smccc_dispatch.c.
 */

#include <stdint.h>
#include "bl31.h" /* struct smc_frame в прототипах */

/* Поля SMC function ID (SMCCC 1.2, SMC64/SMC32) */
#define SMCCC_FAST_CALL  (1U << 31) /* 1 = fast call, 0 = yielding */
#define SMCCC_SMC64      (1U << 30) /* 1 = SMC64, 0 = SMC32 */
#define SMCCC_OEN_SHIFT  24
#define SMCCC_OEN_MASK   0x3FU

/* Owning Entity Numbers, задействованные open_bl31 */
#define SMCCC_OWNER_ARM_ARCH   0U /* Arm architecture: 0x80000000..0x80000001F  */
#define SMCCC_OWNER_CPU        1U /* CPU services                              */
#define SMCCC_OWNER_SIP        2U /* Silicon Provider (MTK): 0x8200xxxx/0xC200xxxx */
#define SMCCC_OWNER_OEM        3U
#define SMCCC_OWNER_STD_SECURE 4U /* Standard secure service (PSCI): 0x8400xxxx/0xC400xxxx */

static inline uint32_t smccc_get_owner(uint32_t fid)
{
    return (fid >> SMCCC_OEN_SHIFT) & SMCCC_OEN_MASK;
}

/* Arm Architecture calls */
#define SMCCC_VERSION_FID       0x80000000U
#define SMCCC_ARCH_FEATURES_FID 0x80000001U
#define SMCCC_VERSION_1_2       0x00010002L

/* Коды возврата (SMCCC 1.2 §5.2; значения совпадают с PSCI) */
#define SMCCC_RET_SUCCESS        0L
#define SMCCC_RET_NOT_SUPPORTED  (-1L)
#define SMCCC_RET_INVALID_PARAMS (-2L)
#define SMCCC_RET_DENIED         (-3L)
#define SMCCC_RET_NOT_PRESENT    (-4L)

/*
 * Единый формат диагностики неизвестных SMC:
 * "[BL31] Unknown SMC fid= x1= x2= x3= ELR= MPIDR=\n"
 * и возврат SMCCC_RET_NOT_SUPPORTED. Вызывается из default-веток
 * всех трёх сервисов (Arm arch / PSCI / MTK SIP).
 */
int64_t smccc_report_unknown(uint32_t fid, const struct smc_frame *f);

#endif /* MT6789_OPEN_BL31_SMCCC_H */
