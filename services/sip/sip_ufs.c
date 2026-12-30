/* SPDX-License-Identifier: BSD-3-Clause */
#include "bl31.h"
#include "platform_mt6789.h"
#include "mmio.h"

/* Linux UFS SiP operation numbers. The bootloader ABI exposes reset only. */
enum ufs_request {
    VA09 = 1, DEVICE_RESET = 2, CRYPTO = 4, REF_CLOCK = 8,
    SRAM_POWER = 32, VCC_NUMBER = 64, DEVICE_POWER = 128
};

static uint32_t ref_clock;

static void drive_line(uint32_t line, uint64_t asserted)
{
    mmio_update(PERICFG_UFS_CTRL, line, asserted ? line : 0);
}

static void configure_host(void)
{
    if (!ref_clock || (mmio_read32(SECURITY_AO_UFS_REG) & SECURITY_AO_UFS_BIT28))
        return;

    mmio_clrbits32(PERICFG_UFS_CTRL, PERICFG_UFS_CRYPT_GATE);
    mmio_setbits32(UFSHCI_REG_34, UFSHCI_HCE_ENABLE);
    mmio_write32(UFSHCI_REG_130, 1);
    mmio_write32(UFSHCI_REG_134, 0);
}

int64_t mtk_sip_bl_ufs_control(uint64_t request, uint64_t arg)
{
    if (request != DEVICE_RESET)
        return -1;

    drive_line(PERICFG_UFS_DEVICE_RST, arg);
    return 0;
}

int64_t mtk_sip_ufs_control(uint64_t request, uint64_t arg, struct smc_frame *frame)
{
    switch (request) {
    case DEVICE_RESET:
        return mtk_sip_bl_ufs_control(request, arg);
    case VA09:
        drive_line(PERICFG_UFS_VA09_PWR, arg);
        break;
    case REF_CLOCK:
        ref_clock = arg != 0;
        break;
    case CRYPTO:
        configure_host();
        break;
    case VCC_NUMBER:
        frame->x[1] = 1;
        break;
    case DEVICE_POWER:
    case SRAM_POWER:
        break; /* Firmware acknowledges these without changing the rails. */
    default:
        return -1;
    }
    return 0;
}
