/* SPDX-License-Identifier: BSD-3-Clause */
#include "bl31.h"
#include "mmio.h"
#include "platform_mt6789.h"
#include "psci.h"

/* Board-specific RGU transactions. The preloader interprets the retained
 * fields on the next boot. See SOURCES.md for the limits of public evidence. */
struct write {
    uintptr_t port;
    uint32_t data;
};

static void trigger(void)
{
    dsb_sy();
    mmio_write32(WDT_SWRST, WDT_SWRST_KEY);
    dsb_sy();
}

void wdt_sw_reset(void)
{
    /* Preserve the exception path's watchdog mode. */
    mmio_write32(WDT_MODE, WDT_MODE_KEY | 0x15U);
    trigger();
}

static __attribute__((noreturn)) void finish(void)
{
    trigger();
    for (;;)
        __asm__ volatile("wfi");
}

void psci_system_off(void)
{
    const uint32_t shutdown = 0x90U;

    mmio_write32(WDT_SW_REG0, 0);
    mmio_write32(WDT_SW_REG1, 0);
    mmio_update(WDT_CFG, 1U << 3, WDT_CFG_KEY);
    mmio_update(WDT_NONRST_REG2, 0xffU, WDT_NONRST2_KEY | shutdown);
    mmio_write32(WDT_MODE, WDT_MODE_KEY | WDT_MODE_EXRST | WDT_MODE_OFF);
    finish();
}

void psci_system_reset(void)
{
    static const struct write reboot[] = {
        {WDT_RESTART, WDT_RESTART_KEY},
        {WDT_EXT_CFG, 0x95000000U},
        {WDT_EXT_CFG, 0x9000002fU},
        {WDT_NONRST_REG2, WDT_NONRST2_KEY | 0x2000U},
        {WDT_MODE, WDT_MODE_KEY | WDT_MODE_EXRST},
        {WDT_CFG, WDT_CFG_KEY},
        {WDT_LENGTH, WDT_LENGTH_KEY | 8U},
        {WDT_RESTART, WDT_RESTART_KEY},
    };

    mmio_clrbits32(MCUCFG_CPC_CTRL, MCUCFG_CPC_BIT17);
    for (unsigned i = 0; i < sizeof(reboot) / sizeof(reboot[0]); ++i)
        mmio_write32(reboot[i].port, reboot[i].data);
    finish();
}
