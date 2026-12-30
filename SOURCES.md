# Implementation notes and source provenance

[Русский](SOURCES.ru.md)

The monitor was developed for the X676B using hardware observations, disassembly and emulation of stock firmware.
This was not a clean-room implementation.
The BSD-3-Clause notice applies to the project contributors’ work. Each linked reference retains its own terms.
The repository does not distribute stock firmware, a disassembly, or external source trees.

## Public evidence

- **Processor controls.** The [Cortex-A55 manual](https://documentation-service.arm.com/static/5e7e09f6a3736a0d2e862d2f) and [Cortex-A76 manual, B2.6–B2.7](https://documentation-service.arm.com/static/5f562083235b3560a01e03bc#page=146) describe TSIDEN, SMEN and CLUSTERPMUEN in ACTLR_EL2 and ACTLR_EL3. The board policy enables these three fields while preserving the other bits. The manuals define the fields, not the board policy.
- **Register map.** The [MT6789 device tree](https://github.com/techyminati/android_kernel_gigaset_mt6789/blob/849e194690fe97c1511ca50f3d51681e50d729c5/arch/arm64/boot/dts/mediatek/mt6789.dts) identifies the GIC, MCUCFG, SPM, RGU, UART, PERICFG and UFS regions. The [SPM definitions](https://github.com/techyminati/android_kernel_gigaset_mt6789/blob/849e194690fe97c1511ca50f3d51681e50d729c5/drivers/misc/mediatek/lpm/modules/include/mt6789/spm_reg.h) place POWERON_CONFIG_EN at offset zero.
- **Power and interrupts.** Compare MediaTek’s [MT8186 SPMC driver](https://github.com/ARM-software/arm-trusted-firmware/blob/4ec2948fe3f65dba2f19e691e702f7de2949179c/plat/mediatek/mt8186/drivers/spmc/mtspmc.c) and [field definitions](https://github.com/ARM-software/arm-trusted-firmware/blob/4ec2948fe3f65dba2f19e691e702f7de2949179c/plat/mediatek/mt8186/drivers/spmc/mtspmc_private.h) for reset, power request and CPC arbitration. This is a related SoC. Its power status offset is not used here. See also Arm’s [GIC-600 support](https://github.com/ARM-software/arm-trusted-firmware/blob/4ec2948fe3f65dba2f19e691e702f7de2949179c/drivers/arm/gic/v3/gic-x00.c).
- **Console and I/O.** Compare the [16550 console](https://github.com/ARM-software/arm-trusted-firmware/blob/4ec2948fe3f65dba2f19e691e702f7de2949179c/drivers/ti/uart/aarch64/16550_console.S) and [MMIO primitives](https://github.com/ARM-software/arm-trusted-firmware/blob/4ec2948fe3f65dba2f19e691e702f7de2949179c/include/lib/mmio.h) in TF-A. The project implements its own polling, formatting and volatile access helpers.
- **Watchdog.** The [MediaTek driver](https://github.com/techyminati/android_kernel_gigaset_mt6789/blob/849e194690fe97c1511ca50f3d51681e50d729c5/drivers/watchdog/mtk_wdt.c) documents the mode, reload and reset keys. Bit 2 selects external reset. Bit 0 enables the timer.
- **UFS.** The [Linux v6.12 SiP header](https://github.com/torvalds/linux/blob/v6.12/drivers/ufs/host/ufs-mediatek-sip.h) documents the kernel command numbers and VCC numbering. Linux sources were used to check interface facts. They are not build inputs.

## What remains board-specific

Public references above do not establish the entire MT6789 CPU start sequence, the upper CPU slot prerequisite, the RGU extended configuration, the preloader’s retained reset values or the UFS host programming sequence.
Those details come from prior X676B research, including stock firmware behavior. The bootloader UFS service is distinct from the Linux ABI.
The ACTLR policy and these board details were known before the public reference comparison.

The 43 reference records come from the earlier project monitor running under Unicorn. They are not vendor firmware logs.
Reproducing them does not establish hardware equivalence or rights in third-party material.
Before distribution, verify rights to the earlier contributions and the permitted use of firmware-derived information.
