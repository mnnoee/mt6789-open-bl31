/* SPDX-License-Identifier: BSD-3-Clause */
#ifndef MT6789_OPEN_BL31_PLATFORM_MT6789_H
#define MT6789_OPEN_BL31_PLATFORM_MT6789_H

/*
 * MT6789 (Helio G99, Infinix X676B) — карта регистров, используемых open_bl31.
 *
 * Источники и границы проверки описаны в SOURCES.ru.md.
 * Метки ATF обозначают адреса в заводской прошивке X676B.
 * Часть битов известна только по наблюдаемому поведению.
 */

/* ------------------------------------------------------------------ */
/* UART0 — отладочная консоль 921600 8N1 (16550-совместимый MTK UART)  */
/* ------------------------------------------------------------------ */
#define UART0_BASE     0x11002000UL
#define UART_THR       (UART0_BASE + 0x00)   /* TX holding register      */
#define UART_LSR       (UART0_BASE + 0x14)   /* line status register     */
#define UART_LSR_THRE  (1U << 5)             /* THR empty                */

/* ------------------------------------------------------------------ */
/* WDT / RGU — 0x10007000                                              */
/* MMIO-трассы SYSTEM_OFF/SYSTEM_RESET atf_bl31.bin  */
/* Имена регистров 0x30/0x48/0x88/0x8C в mainline не подтверждены;     */
/* используемые значения — точные копии трасс.                         */
/* ------------------------------------------------------------------ */
#define WDT_BASE         0x10007000UL
#define WDT_MODE         (WDT_BASE + 0x00)  /* key 0x22000000 в [31:16]; EXRST=bit2, shutdown profile uses bit7 */
#define WDT_LENGTH       (WDT_BASE + 0x04)  /* key 0xF000 в [15:12]; низ — длительность  */
#define WDT_RESTART      (WDT_BASE + 0x08)  /* kick: 0x1971                              */
#define WDT_STATUS       (WDT_BASE + 0x0C)
#define WDT_SWRST        (WDT_BASE + 0x14)  /* software reset trigger: 0x1209            */
#define WDT_NONRST_REG   (WDT_BASE + 0x20)
#define WDT_NONRST_REG2  (WDT_BASE + 0x24)  /* key 0xE0000000 в [31:24]; низ — тип сброса */
#define WDT_CFG          (WDT_BASE + 0x30)  /* key 0x33000000 в [31:24]; bit3 очищается (имя не доказано) */
#define WDT_EXT_CFG      (WDT_BASE + 0x48)  /* только SYSTEM_RESET: 0x95000000 затем 0x9000002F (имя не доказано) */
#define WDT_SW_REG0      (WDT_BASE + 0x88)  /* SYSTEM_OFF обнуляет (имя не доказано)     */
#define WDT_SW_REG1      (WDT_BASE + 0x8C)  /* SYSTEM_OFF обнуляет (имя не доказано)     */

#define WDT_MODE_KEY     0x22000000U
#define WDT_MODE_EXRST      (1U << 2)
#define WDT_MODE_OFF   (1U << 7)
#define WDT_RESTART_KEY  0x00001971U
#define WDT_SWRST_KEY    0x00001209U
#define WDT_CFG_KEY      0x33000000U
#define WDT_NONRST2_KEY  0xE0000000U
#define WDT_LENGTH_KEY   0x0000F000U

/* ------------------------------------------------------------------ */
/* SPM (system power management) — база 0x10006000                     */
/* [ATF 0x4820d4b4] — разовая разблокировка SPM перед первым CPU_ON    */
/* ------------------------------------------------------------------ */
#define SPM_POWERON_CONFIG_EN       0x10006000UL
#define SPM_PWRON_KEY               (0x0B16U << 16) /* 0x0B16 в [31:16] */
#define SPM_PWRON_UNLOCK_EN         1U              /* bit0: access enable */
#define SPM_POWERON_CONFIG_EN_INIT  (SPM_PWRON_KEY | SPM_PWRON_UNLOCK_EN) /* 0x0B160001 */

/* ------------------------------------------------------------------ */
/* MCUCFG — база 0x0C530000                                            */
/* [ATF 0x4820d400 / 0x4820d43c / 0x4820d504]            */
/* ------------------------------------------------------------------ */
#define MCUCFG_BASE              0x0C530000UL
#define MCUCFG_MP0_RVBAR_BASE    0x0C53C900UL /* + 8*n: адрес входа ядра n  */
#define MCUCFG_MP0_MISC_CFG3     0x0C53C8E4UL /* bit(16+n): AArch64 boot mode ядра n */
#define MCUCFG_CPC_CTRL          0x0C53A814UL /* bit13: CPU power-on enable; bit17: очищается при SYSTEM_RESET */
#define MCUCFG_CPU_PWR_STATUS    0x0C53A840UL /* = CPC_CTRL + 44; bit n = "core n powered"  */
#define MCUCFG_BIG_CORE_CTRL     0x0C53AD8CUL /* = CPC_CTRL + 1400; пишется 0 перед включением cpu>=4 */
#define MCUCFG_CLUSTER_PWR0      0x0C53D200UL /* cluster0 power config; bit5 cleared при unlock */
#define MCUCFG_CLUSTER_PWR1      0x0C53D204UL /* cluster1 power config; bit5 cleared при unlock */
#define MCUCFG_CPU_PWR_BASE      0x0C53D208UL /* + 4*n: per-core power control (последовательность [ATF 0x4820d504]) */

#define MCUCFG_CFG3_AA64_BOOT(cpu)   (1U << (16U + (cpu)))
#define MCUCFG_CLUSTER_PWR_SPARE     (1U << 5)  /* bit5 обоих CLUSTER_PWR — разблокировка */
/* Биты per-core power control (имена не доказаны; порядок — точная копия [ATF 0x4820d504]) */
#define MCUCFG_CORE_PWR_BIT0         (1U << 0)  /* шаг 2: power-on enable   */
#define MCUCFG_CORE_PWR_BIT2         (1U << 2)  /* шаг 3: после dsb — set   */
#define MCUCFG_CORE_PWR_BIT5         (1U << 5)  /* подготовка: clear первым */
#define MCUCFG_CPC_PWR_EN            (1U << 13) /* ставится вокруг power-on */
#define MCUCFG_CPC_BIT17             (1U << 17) /* сбрасывается при SYSTEM_RESET */

/* ------------------------------------------------------------------ */
/* GIC-600 — Distributor 0x0C000000, Redistributors 0x0C040000         */
/* (проверка в Unicorn)                          */
/* ------------------------------------------------------------------ */
#define GICD_BASE_PA       0x0C000000UL
#define GICD_CTLR_OFF      0x0000UL
#define GICR_BASE_PA       0x0C040000UL
#define GICR_STRIDE        0x00020000UL
#define GICR_SGI_OFFSET    0x00010000UL /* SGI/PPI frame внутри редистрибьютора */
#define GICR_CTLR_OFF      0x0000UL
#define GICR_CTLR_RWP      (1U << 3)
#define GICR_WAKER_OFF     0x0014UL
#define GICR_WAKER_PROC_SLEEP   (1U << 1) /* 1 = редистрибьютор спит            */
#define GICR_WAKER_CHILD_ASLEEP (1U << 2) /* 1 = ещё не проснулся (ждём 0)      */
#define GICR_PWRR_OFF      0x0024UL
#define GICR_PWRR_RDGPO    (1U << 3)
#define GICR_IGROUPR0_OFF  0x0080UL  /* SGI/PPI -> Group 1 */
#define GICR_ICENABLER0_OFF 0x0180UL
#define GICR_IPRIORITYR_OFF 0x0400UL
#define GICR_ICFGR1_OFF    0x0C04UL
#define GICR_IGRPMODR0_OFF 0x0D00UL  /* bit=0 -> Group1 = Non-Secure */

/* ------------------------------------------------------------------ */
/* UFS-контур SIP-хендлеров                                            */
/* 0x100010AC = infracfg_ao (syscon@10001000) + 0xAC;    */
/* 0x10003448 = pericfg_ao (syscon@10003000) + 0x448;                  */
/* 0x112700xx — регистры UFSHCI (ufshci@11270000, DTS:1825).           */
/* ------------------------------------------------------------------ */
#define SECURITY_AO_UFS_REG   0x100010ACUL  /* bit28: crypto lock/fuse check */
#define SECURITY_AO_UFS_BIT28 (1U << 28)
#define PERICFG_UFS_CTRL      0x10003448UL
#define PERICFG_UFS_VA09_PWR  (1U << 1)     /* VA09_PWR_CTRL  (cmd 1)  */
#define PERICFG_UFS_DEVICE_RST (1U << 3)    /* DEVICE_RESET   (cmd 2)  */
#define PERICFG_UFS_CRYPT_GATE (1U << 4)    /* снимается перед crypto-enable (cmd 4) */
#define UFSHCI_REG_34         0x11270034UL  /* bit1: crypto HCI enable */
#define UFSHCI_REG_130        0x11270130UL  /* <- 1 при crypto-enable  */
#define UFSHCI_REG_134        0x11270134UL  /* <- 0 при crypto-enable  */
#define UFSHCI_HCE_ENABLE     (1U << 1)

/* ------------------------------------------------------------------ */
/* Таймер                                                              */
/* CNTFRQ_EL0 = 13 MHz на живом X676B                      */
/* ------------------------------------------------------------------ */
#define MT6789_CNTFRQ_HZ 13000000UL

#endif /* MT6789_OPEN_BL31_PLATFORM_MT6789_H */
