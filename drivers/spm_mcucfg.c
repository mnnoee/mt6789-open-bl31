/* SPDX-License-Identifier: BSD-3-Clause */
#include "bl31.h"
#include "platform_mt6789.h"
#include "mmio.h"
#include "psci.h"

/* See SOURCES.md for the MT8186 comparison and MT6789-specific differences. */
static uint64_t ticks(void)
{
    uint64_t value;
    __asm__ volatile("mrs %0, cntpct_el0" : "=r"(value));
    return value;
}

void spm_mcucfg_smp_init_once(void)
{
    static unsigned ready;
    const uintptr_t domains[] = {MCUCFG_CLUSTER_PWR0, MCUCFG_CLUSTER_PWR1};

    if (!ready) {
        mmio_write32(SPM_POWERON_CONFIG_EN, SPM_POWERON_CONFIG_EN_INIT);
        for (unsigned i = 0; i < sizeof(domains) / sizeof(domains[0]); ++i)
            mmio_clrbits32(domains[i], MCUCFG_CLUSTER_PWR_SPARE);
        ready = 1;
    }
}

static void request_power(unsigned id, uintptr_t control)
{
    /* Upper CPU slots need the additional X676B prerequisite. */
    if (id >= 4)
        mmio_write32(MCUCFG_BIG_CORE_CTRL, 0);

    mmio_setbits32(MCUCFG_CPC_CTRL, MCUCFG_CPC_PWR_EN);
    mmio_setbits32(control, MCUCFG_CORE_PWR_BIT0);
    dsb_sy();
    mmio_setbits32(control, MCUCFG_CORE_PWR_BIT2);

    /* Limit the synchronous wait to 50 ms. Completion is asynchronous:
     * the secondary, not this poll, changes ON_PENDING to ON. */
    uint64_t begin = ticks();
    while (!(mmio_read32(MCUCFG_CPU_PWR_STATUS) & (1U << id))) {
        if (ticks() - begin >= MT6789_CNTFRQ_HZ / 20U)
            break;
    }
    mmio_clrbits32(MCUCFG_CPC_CTRL, MCUCFG_CPC_PWR_EN);
}

int64_t spm_mcucfg_cpu_power_on(uint32_t cpu, uint64_t entry)
{
    if (!cpu || cpu >= BL31_MAX_CPUS || entry > UINT32_MAX || (entry & 3))
        return PSCI_RET_INVALID_PARAMS;

    uintptr_t slot = MCUCFG_MP0_RVBAR_BASE + sizeof(uint64_t) * cpu;
    uintptr_t control = MCUCFG_CPU_PWR_BASE + sizeof(uint32_t) * cpu;

    /* Only the low word of the reset vector slot is writable here. */
    mmio_write32(slot, (uint32_t)entry);
    mmio_setbits32(MCUCFG_MP0_MISC_CFG3, MCUCFG_CFG3_AA64_BOOT(cpu));
    uint32_t powered = mmio_read32(MCUCFG_CPU_PWR_STATUS);
    mmio_clrbits32(control, MCUCFG_CORE_PWR_BIT5);
    if (!(powered & (1U << cpu)))
        request_power(cpu, control);
    dsb_sy();
    return PSCI_RET_SUCCESS;
}

static void wait_clear(uintptr_t port, uint32_t busy)
{
    for (unsigned budget = 100000; budget; --budget)
        if (!(mmio_read32(port) & busy))
            return;
}

void gicr_redist_init(uint32_t cpu)
{
    const uintptr_t rd = GICR_BASE_PA + GICR_STRIDE * cpu;
    const uintptr_t bank = rd + GICR_SGI_OFFSET;

    mmio_write32(rd + GICR_PWRR_OFF, 0);
    wait_clear(rd + GICR_PWRR_OFF, GICR_PWRR_RDGPO);
    mmio_clrbits32(rd + GICR_WAKER_OFF, GICR_WAKER_PROC_SLEEP);
    wait_clear(rd + GICR_WAKER_OFF, GICR_WAKER_CHILD_ASLEEP);

    /* Assign the 32 private interrupts to non-secure Group 1. */
    mmio_write32(bank + GICR_ICENABLER0_OFF, UINT32_MAX);
    wait_clear(rd + GICR_CTLR_OFF, GICR_CTLR_RWP);
    mmio_write32(bank + GICR_IGROUPR0_OFF, UINT32_MAX);
    mmio_write32(bank + GICR_IGRPMODR0_OFF, 0);
    for (unsigned offset = 0; offset < 32; offset += 4)
        mmio_write32(bank + GICR_IPRIORITYR_OFF + offset, 0x80808080U);
    mmio_write32(bank + GICR_ICFGR1_OFF, 0);
    dsb_sy();
    isb();
}
