/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — диспетчер SMCCC (core/smccc_dispatch.c)
 *
 * bl31_sync_lower64 — обработчик вектора Lower64 Sync (0x480):
 *   1) проверка EC == 0x17 (SMC в AArch64);
 *   2) разбор function ID по владельцу (OEN [29:24]):
 *        OEN 0 -> Arm Architecture (SMCCC_VERSION / ARCH_FEATURES);
 *        OEN 4 -> PSCI (standard secure service, services/psci/);
 *        OEN 2 -> MTK SIP (services/sip/);
 *        прочее -> единый лог неизвестного SMC + NOT_SUPPORTED.
 * Тип вызова (SMC32/SMC64) разбирается внутри сервисов по точным FID.
 */

#include <stdint.h>
#include "bl31.h"
#include "smccc.h"
#include "psci.h"
#include "uart0.h"

/* services/sip/sip_dispatch.c */
extern int64_t mtk_sip_smc_handler(uint32_t fid, struct smc_frame *f);

/* OEN 0: Arm Architecture calls */
static int64_t smccc_arch_smc_handler(uint32_t fid, struct smc_frame *f)
{
    switch (fid) {
    case SMCCC_VERSION_FID:
        return SMCCC_VERSION_1_2;
    case SMCCC_ARCH_FEATURES_FID:
        return (f->x[1] == SMCCC_VERSION_FID)
            ? SMCCC_RET_SUCCESS
            : SMCCC_RET_NOT_SUPPORTED;
    default:
        return smccc_report_unknown(fid, f);
    }
}

/*
 * Единый формат логирования неизвестных SMC (вызывается из default-веток
 * всех сервисов): FID, x1..x3, ELR_EL3, MPIDR текущего ядра.
 */
int64_t smccc_report_unknown(uint32_t fid, const struct smc_frame *f)
{
    uint64_t mpidr;
    __asm__ volatile("mrs %0, mpidr_el1" : "=r"(mpidr));

    uart_puts("[BL31] Unknown SMC fid=");
    uart_puthex32(fid);
    uart_puts(" x1=");
    uart_puthex64(f->x[1]);
    uart_puts(" x2=");
    uart_puthex64(f->x[2]);
    uart_puts(" x3=");
    uart_puthex64(f->x[3]);
    uart_puts(" ELR=");
    uart_puthex64(f->elr_el3);
    uart_puts(" MPIDR=");
    uart_puthex64(mpidr);
    uart_puts("\n");

    return SMCCC_RET_NOT_SUPPORTED;
}

void bl31_sync_lower64(struct smc_frame *f)
{
    uint64_t esr;
    __asm__ volatile("mrs %0, esr_el3" : "=r"(esr));
    uint32_t ec = (uint32_t)((esr >> 26) & 0x3FU);

    /* EC = 0x17: SMC instruction execution in AArch64 state */
    if (ec != 0x17U) {
        uart_puts("\n[BL31] Unexpected Lower64 Sync EC=");
        uart_puthex32(ec);
        uart_puts(" ESR=");
        uart_puthex64(esr);
        uart_puts(" ELR=");
        uart_puthex64(f->elr_el3);
        uart_puts("\n");
        wdt_sw_reset();
    }

    uint32_t fid = (uint32_t)f->x[0];
    int64_t ret;

    switch (smccc_get_owner(fid)) {
    case SMCCC_OWNER_ARM_ARCH:
        ret = smccc_arch_smc_handler(fid, f);
        break;
    case SMCCC_OWNER_STD_SECURE: /* PSCI standard secure service */
        ret = psci_smc_handler(fid, f);
        break;
    case SMCCC_OWNER_SIP: /* MediaTek SIP */
        ret = mtk_sip_smc_handler(fid, f);
        break;
    default:
        ret = smccc_report_unknown(fid, f);
        break;
    }

    f->x[0] = (uint64_t)ret;
}
