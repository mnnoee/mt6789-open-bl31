# mt6789-open-bl31

[Русский](README.ru.md)

An experimental AArch64 EL3 monitor for MediaTek MT6789 (Helio G99). It hands control to U-Boot proper and stays resident to handle SMC calls from the bootloader and operating system.

~~~text
BootROM → MediaTek preloader → U-Boot SPL (EL3)
                                  ↓
                              open_bl31 (EL3)
                                  ↓
                              U-Boot proper (NS-EL2) → Linux
~~~

**Tested on the Infinix NOTE 12 PRO (X676B).** The board booted through SPL and open_bl31 into U-Boot proper, then loaded Linux 7.4 from UFS.
Linux detected PSCI 1.1, brought all eight CPUs online and initialized KVM in VHE mode.
A software reboot returned the board to U-Boot.
Other MT6789 devices remain untested.

This repository builds the monitor alone. **Do not flash the raw binary to an LK partition.** SPL, U-Boot proper, the emergency AEE handler and the image packer belong to the board project.

## Build

Use GNU Make and an AArch64 GNU cross toolchain. The reference build used GCC 16.2.0 and binutils 2.47. No U-Boot tree, device tree compiler or vendor firmware is needed to compile the monitor.

~~~sh
make -j4
sha256sum build/open_bl31.bin
~~~

The [Makefile](Makefile) produces the raw payload `open_bl31.bin`, the symbolized `open_bl31.elf` and the linker map `open_bl31.map`. Use `make O=build/other CROSS_COMPILE=aarch64-none-elf-` to select another output directory and toolchain. Use the same options for tests.

## Handoff from SPL

The loader must enter in AArch64 EL3 with working DRAM and a valid stack. Copy the raw image to **0x48200000** and keep the entire 512 KiB window [0x48200000, 0x48280000) reserved across boot. The base is the exception vector table. Jumping there does not initialize the monitor.

| Physical address | Loader action |
| --- | --- |
| `0x48200800` | Call once on CPU0 to clear BSS, install VBAR_EL3 and initialize the GIC interface. |
| `0x48200808` | Read the 64-bit CPU0 stack top into x2. |
| `0x48200804` | Branch with the target PC in x0, its first argument in x1 and stack top in x2. ERET enters NS-EL2h. |

The first 12 KiB hold the image and BSS. Eight 8 KiB stacks start at 0x48203000. See [ABI constants](include/bl31.h), [linker layout](linker.ld) and [EL2 transition](arch/aarch64/context.S). ELF segment flags alone do not configure hardware memory protection.

## Runtime services and limits

- [SMCCC dispatch](core/smccc_dispatch.c) routes calls to [PSCI](services/psci) and [MediaTek SiP](services/sip). Unknown calls return NOT_SUPPORTED. The vendor KERNEL_BOOT call is absent. The caller must handle this result.
- PSCI reports 1.1 and implements CPU_ON, CPU_OFF, AFFINITY_INFO, feature queries, reset and shutdown. CPU_OFF parks the core in WFE with power applied.
- [UFS](services/sip/sip_ufs.c) covers selected power and reset operations. Some requests only return success. [AUDIO_CONTROL and GET_RND](services/sip/sip_misc.c) are stubs. **GET_RND derives its output from a counter. Never use it as entropy.**

This research firmware has no trusted OS and has not undergone a production security review. It does not claim full vendor ATF compatibility.

## Unicorn regression tests

**Coverage is partial.** A passing run confirms that the 43 scenarios match the reference trace.
The harness does not exercise EL3 exception entry, the SPL-to-U-Boot transition, physical multicore operation, board power management or Linux boot.

~~~sh
python3 -m venv .venv
.venv/bin/python -m pip install unicorn==2.1.4
make check PYTHON=.venv/bin/python
~~~

The [Unicorn harness](tests/test_bl31_smc_unicorn.py) runs 43 scenarios against the compiled AArch64 code and compares the trace with the [original monitor](tests/expected.txt). It calls the synchronous handler directly with synthetic frames and substitutes selected system register accesses in memory. It checks return values, UART output and MMIO writes.

[Additional tests](tests/test_platform.py) cover ACTLR masks, UART, invalid CPU entry addresses, UFS and preserved RGU bits.
The tests inspect privileged ACTLR instruction encodings and emulate only the mask operations.

## License and provenance

The contributors license their work under the [BSD 3-Clause License](LICENSE) (`BSD-3-Clause`).
Keep the copyright notice, conditions and disclaimer in source redistributions.
For binary releases, include them in the accompanying documentation or other distribution materials.
Using the copyright holder’s or contributors’ names to endorse or promote derived products requires prior written permission.

It originated in research on X676B stock firmware.
[Source notes](SOURCES.md) distinguish public specifications from board-specific observations.
