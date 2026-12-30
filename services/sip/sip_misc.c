/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * open_bl31 — прочие MTK SIP-хендлеры (services/sip/sip_misc.c)
 *
 * AUDIO_CONTROL (0x82000517/0xC2000517) и GET_RND (0x8200026A/0xC200026A).
 */

#include <stdint.h>
#include "bl31.h"

int64_t mtk_sip_audio_control(void)
{
    /* AFE DRAM request/release stub */
    return 0L;
}

int64_t mtk_sip_get_rnd(struct smc_frame *f)
{
    /*
     * Заглушка вместо HW TRNG: 32-битное
     * значение из счётчика с рассеиванием. Достаточно для RPC модема.
     */
    uint64_t cnt;
    __asm__ volatile("mrs %0, cntpct_el0" : "=r"(cnt));
    f->x[1] = (cnt ^ (cnt >> 17) ^ 0x9E3779B97F4A7C15ULL) & 0xFFFFFFFFULL;
    return 0L;
}
