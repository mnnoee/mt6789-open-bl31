/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — маршрутизатор MTK SIP (services/sip/sip_dispatch.c)
 *
 * owner == 2 (Silicon Provider): FID 0x8200xxxx (SMC32) / 0xC200xxxx (SMC64).
 */

#include <stdint.h>
#include "bl31.h"
#include "smccc.h"

/* MTK SIP SMC IDs (SMC32 / SMC64) */
#define MTK_SIP_GET_RND_32        0x8200026AU
#define MTK_SIP_GET_RND_64        0xC200026AU
#define MTK_SIP_UFS_CONTROL_32    0x82000276U
#define MTK_SIP_UFS_CONTROL_64    0xC2000276U
#define MTK_SIP_BL_UFS_CONTROL_32 0x8200040DU
#define MTK_SIP_BL_UFS_CONTROL_64 0xC200040DU
#define MTK_SIP_AUDIO_CONTROL_32  0x82000517U
#define MTK_SIP_AUDIO_CONTROL_64  0xC2000517U

/* services/sip/sip_ufs.c */
extern int64_t mtk_sip_bl_ufs_control(uint64_t cmd, uint64_t val);
extern int64_t mtk_sip_ufs_control(uint64_t cmd, uint64_t arg, struct smc_frame *f);

/* services/sip/sip_misc.c */
extern int64_t mtk_sip_audio_control(void);
extern int64_t mtk_sip_get_rnd(struct smc_frame *f);

int64_t mtk_sip_smc_handler(uint32_t fid, struct smc_frame *f)
{
    switch (fid) {
    case MTK_SIP_BL_UFS_CONTROL_32:
    case MTK_SIP_BL_UFS_CONTROL_64:
        return mtk_sip_bl_ufs_control(f->x[1], f->x[2]);
    case MTK_SIP_UFS_CONTROL_32:
    case MTK_SIP_UFS_CONTROL_64:
        return mtk_sip_ufs_control(f->x[1], f->x[2], f);
    case MTK_SIP_AUDIO_CONTROL_32:
    case MTK_SIP_AUDIO_CONTROL_64:
        return mtk_sip_audio_control();
    case MTK_SIP_GET_RND_32:
    case MTK_SIP_GET_RND_64:
        return mtk_sip_get_rnd(f);
    default:
        return smccc_report_unknown(fid, f);
    }
}
