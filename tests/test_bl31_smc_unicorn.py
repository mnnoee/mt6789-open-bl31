#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
"""
SMC-level behavioral harness for open_bl31 (Unicorn).

Loads an open_bl31 image, calls bl31_sync_lower64() directly with a synthetic
smc_frame for a fixed scenario list, and prints for each scenario:
  return code (x0), frame x1, UART bytes, ordered MMIO write trace.

Run it on the pre-refactor reference ELF and on the new ELF, then diff the
reports: only the exercised paths and recorded effects are compared.

Emulation notes:
  - Unicorn cannot take EL3 exceptions, so ESR_EL3/MPIDR_EL1/CNTPCT_EL0 reads
    and the VBAR_EL3 write are patched IN THE LOADED COPY (same transformation
    for both binaries): esr_el3 -> 0x5C000000 (EC=0x17 SMC64),
    mpidr_el1 -> 0x81000000, cntpct_el0 -> simulated ticks, msr vbar_el3 -> nop.
  - System state reset between scenarios goes through the real
    bl31_runtime_setup_cpu0() (BSS clear), not a Python shortcut.
  - The vector table / ABI trampoline are outside this test.

Usage:
  test_bl31_smc_unicorn.py --elf build/open_bl31.elf [--out report.txt]
"""
import argparse
import os
import struct
import subprocess
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_MEM_WRITE, UC_HOOK_MEM_READ
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_SP, UC_ARM64_REG_PC, UC_ARM64_REG_LR

BL31_PA   = 0x48200000
BL31_SIZE = 0x80000
FRAME_PA  = 0x48270000
MAGIC_RET = 0x4827FFF0
SP0       = 0x48204F00  # inside CPU0 stack, below the top (stacks_start=0x48203000, cpu0 top=0x48205000)

UART0 = 0x11002000
WFI_INSN  = 0xD503207F
WFE_INSN  = 0xD503205F
NOP_INSN  = 0xD503201F

# Sysreg instruction classes (verified by scanning both binaries):
#   bits[31:20] == 0xD53 -> MRS (L=1), 0xD51 -> MSR. Rt = insn & 0x1F.
# Encodings confirmed in-image:
#   esr_el3    MRS base 0xD53E5200 (S3_6_C5_2_0)
#   far_el3    MRS base 0xD53E6000 (S3_6_C6_0_0)
#   mpidr_el1  MRS base 0xD53800A0 (S3_0_C0_0_5)
#   cntpct_el0 MRS base 0xD53BE020 (S3_3_C14_0_1)
#   vbar_el3   MSR base 0xD51EC000 (S3_6_C12_0_0)
ESR_MRS    = 0xD53E5200   # esr_el3    -> 0x5C000000 (EC=0x17 SMC64, IL=0, ISS=0)
FAR_MRS    = 0xD53E6000   # far_el3    -> 0
MPIDR_MRS  = 0xD53800A0   # mpidr_el1  -> 0x81000000 (cpu 0)
CNTPCT_MRS = 0xD53BE020   # cntpct_el0 -> hook-driven monotonic counter (13 ticks/us)

MMIO = [
    (0x0C040000, 0x20000),  # GICR
    (0x0C530000, 0x10000),  # MCUCFG
    (0x10001000, 0x1000),   # infracfg_ao (SECURITY_AO_UFS_REG)
    (0x10003000, 0x1000),   # pericfg_ao (PERICFG_UFS_CTRL)
    (0x10006000, 0x1000),   # SPM
    (0x10007000, 0x1000),   # WDT/RGU
    (0x11002000, 0x1000),   # UART0
    (0x11270000, 0x1000),   # UFSHCI
]
SEEDS = [
    (0x10007000, 0x22000000),  # WDT_MODE
    (0x10007004, 0x00000000),  # WDT_LENGTH
    (0x10007024, 0xE0000123),  # WDT_NONRST_REG2
    (0x10007030, 0x330000AA),  # WDT_CFG
    (0x100010AC, 0x00000000),  # SECURITY_AO_UFS_REG (bit28 = 0)
    (0x10003448, 0x00000010),  # PERICFG_UFS_CTRL (bit4 set)
    (0x11270034, 0x00000000),
    (0x11270130, 0x00000000),
    (0x11270134, 0x00000000),
    (0x0C53A814, 0x00020000),  # MCUCFG_CPC_CTRL (bit17 set)
    (0x0C53A840, 0x00000000),  # MCUCFG_CPU_PWR_STATUS (all cores off)
    (0x0C53C900, 0xFFFFFFFF),  # RVBAR cpu0
    (0x0C53C8E4, 0x0000FFFF),  # MP0_MISC_CFG3
    (0x0C53AD8C, 0xFFFFFFFF),  # BIG_CORE_CTRL
    (0x0C53D200, 0xFFFFFFFF),  # CLUSTER_PWR0
    (0x0C53D204, 0xFFFFFFFF),  # CLUSTER_PWR1
    (0x0C53D208, 0xFFFFFFFF),  # CPU_PWR_BASE (cpu0 entry; per-cpu +4*n)
    (0x10006000, 0x00000000),  # SPM_POWERON_CONFIG_EN
]


def movz(rd, imm16, hw):
    return 0xD2800000 | (hw << 21) | ((imm16 & 0xFFFF) << 5) | rd


def syms(elf: Path):
    out = subprocess.check_output([os.getenv("CROSS_COMPILE", "aarch64-linux-gnu-") + "nm", "-n", str(elf)], text=True)
    s = {}
    for line in out.splitlines():
        parts = line.split()
        if len(parts) == 3:
            s[parts[2]] = int(parts[0], 16)
    return s


def image_bytes(elf: Path) -> bytes:
    bin_path = elf.with_suffix(".bin")
    return bin_path.read_bytes()


class Session:
    def __init__(self, elf: Path):
        self.sym = syms(elf)
        uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        self.uc = uc
        uc.mem_map(BL31_PA, BL31_SIZE)
        for base, size in MMIO:
            uc.mem_map(base, size)

        blob = bytearray(image_bytes(elf))
        assert len(blob) <= BL31_SIZE, f"image too big: {len(blob)}"
        uc.mem_write(BL31_PA, bytes(blob))

        # Patch unsupported sysreg accesses (identical transformation for
        # every binary): all MSR -> nop; MRS routed per sysreg. The one
        # interesting read is cntpct_el0: replaced by a placeholder and
        # driven by a code hook so udelay() loops stay bounded and
        # deterministic (13 ticks per call = 1us @ 13 MHz).
        self.cnt_sites = []  # (pa, rd)
        self.mpidr_sites = []  # (pa, rd)
        patched = {"msr": 0, "esr": 0, "far": 0, "mpidr": 0, "cntpct": 0, "other_mrs": 0}
        for off in range(0, len(blob) - 3, 4):
            insn = struct.unpack_from("<I", blob, off)[0]
            pa = BL31_PA + off
            cls = insn >> 20
            rd = insn & 0x1F
            low = insn & 0xFFFFFFE0
            if cls == 0xD51:  # MSR -> nop
                uc.mem_write(pa, struct.pack("<I", NOP_INSN)); patched["msr"] += 1
            elif cls == 0xD53:  # MRS -> routed value
                if low == ESR_MRS:
                    uc.mem_write(pa, struct.pack("<I", movz(rd, 0x5C00, 1))); patched["esr"] += 1
                elif low == MPIDR_MRS:
                    uc.mem_write(pa, struct.pack("<I", NOP_INSN)); patched["mpidr"] += 1
                    self.mpidr_sites.append((pa, rd))
                elif low == CNTPCT_MRS:
                    # NOP here; the code hook below sets rd before the NOP executes.
                    # (MOVZ would overwrite the hook's value because UC_HOOK_CODE fires pre-insn.)
                    uc.mem_write(pa, struct.pack("<I", NOP_INSN)); patched["cntpct"] += 1
                    self.cnt_sites.append((pa, rd))
                elif low == FAR_MRS:
                    uc.mem_write(pa, struct.pack("<I", movz(rd, 0, 0))); patched["far"] += 1
                else:
                    uc.mem_write(pa, struct.pack("<I", movz(rd, 0, 0))); patched["other_mrs"] += 1
        print(f"[harness] sysreg patches: {patched}", file=sys.stderr)

        # Deterministic fake counter: 13 ticks per read (1us @ 13 MHz).
        self._ticks = [0]
        for pa, rd in self.cnt_sites:
            def make_hook(rd):
                def h(u, address, size, ud):
                    self._ticks[0] += 13
                    u.reg_write(UC_ARM64_REG_X0 + rd, self._ticks[0])
                return h
            uc.hook_add(UC_HOOK_CODE, make_hook(rd), begin=pa, end=pa)

        # MPIDR_EL1: configurable per-scenario (default cpu0 = 0x81000000).
        self._mpidr_val = 0x81000000
        for pa, rd in self.mpidr_sites:
            def make_mpidr_hook(rd):
                def h(u, address, size, ud):
                    u.reg_write(UC_ARM64_REG_X0 + rd, self._mpidr_val)
                return h
            uc.hook_add(UC_HOOK_CODE, make_mpidr_hook(rd), begin=pa, end=pa)

        for addr, val in SEEDS:
            uc.mem_write(addr, struct.pack("<I", val))

        self.uart = bytearray()
        self.writes = []

        def hook_write(u, access, address, size, value, ud):
            if address == UART0:
                self.uart.append(value & 0xFF)
                return
            if BL31_PA <= address < BL31_PA + BL31_SIZE:
                return  # stack/frame traffic inside the image window: ignore
            entry = self.sym.get("bl31_secondary_entry")
            # RVBAR entries legitimately relocate with code layout: normalize
            # the written entry-point address so reports stay comparable.
            if entry and 0x0C53C900 <= address < 0x0C53C940 and value == entry:
                value = "ENTRY"
            self.writes.append((address, value, size))

        def hook_read(u, access, address, size, value, ud):
            if address == UART0 + 0x14:
                u.mem_write(address, struct.pack("<I", 0x60))  # LSR: THRE|TEMT

        def hook_code(u, address, size, ud):
            insn = struct.unpack("<I", u.mem_read(address, 4))[0]
            if address == MAGIC_RET or insn in (WFI_INSN, WFE_INSN):
                u.emu_stop()

        uc.hook_add(UC_HOOK_MEM_WRITE, hook_write)
        uc.hook_add(UC_HOOK_MEM_READ, hook_read, begin=UART0, end=UART0 + 0x100)
        uc.hook_add(UC_HOOK_CODE, hook_code)

    def call(self, fn, x0=0):
        uc = self.uc
        uc.reg_write(UC_ARM64_REG_SP, SP0)
        uc.reg_write(UC_ARM64_REG_X0, x0)
        uc.reg_write(UC_ARM64_REG_LR, MAGIC_RET)
        try:
            uc.emu_start(fn, MAGIC_RET, count=30_000_000)
            pc = uc.reg_read(UC_ARM64_REG_PC)
            if pc != MAGIC_RET and int.from_bytes(uc.mem_read(pc, 4), "little") not in (WFE_INSN, WFI_INSN):
                return "InstructionBudgetExceeded"
            err = None
        except Exception as e:  # unicorn.UcError
            err = f"{e.__class__.__name__}"
        return err

    def reset_state(self):
        """bl31_runtime_setup_cpu0(): real BSS clear inside the image under test."""
        # Restore MMIO seeds so scenarios are isolated (MMIO persists across calls).
        for addr, val in SEEDS:
            self.uc.mem_write(addr, struct.pack("<I", val))
        self._mpidr_val = 0x81000000
        self.writes = []
        self.uart = bytearray()
        err = self.call(self.sym["bl31_runtime_setup_cpu0"])
        if err:
            raise RuntimeError(f"bl31_runtime_setup_cpu0 failed: {err}")
        self.writes = []
        self.uart = bytearray()

    def smc(self, fid, x1=0, x2=0, x3=0):
        """One SMC through bl31_sync_lower64 -> (ret, frame_x1, uart, writes, halted)."""
        frame = struct.pack("<34Q", fid, x1, x2, x3, *([0] * 27), 0xDEAD0000, 0x3C9, 0)
        self.uc.mem_write(FRAME_PA, frame)
        self.writes = []
        self.uart = bytearray()
        err = self.call(self.sym["bl31_sync_lower64"], FRAME_PA)
        if err:
            return (err, None, bytes(self.uart), list(self.writes), False)
        fr = bytes(self.uc.mem_read(FRAME_PA, 0x110))
        fr_x0 = struct.unpack_from("<Q", fr, 0)[0]
        fx1 = struct.unpack_from("<Q", fr, 8)[0]
        return (fr_x0, fx1, bytes(self.uart), list(self.writes), True)

    def set_cpu_state(self, cpu, state):
        base = self.sym["bl31_cpus"] + cpu * 24 + 16
        self.uc.mem_write(base, struct.pack("<I", state))

    def get_cpu_state(self, cpu):
        base = self.sym["bl31_cpus"] + cpu * 24 + 16
        return struct.unpack("<I", bytes(self.uc.mem_read(base, 4)))[0]

    def set_mmio32(self, addr, val):
        self.uc.mem_write(addr, struct.pack("<I", val))

    def set_mpidr(self, cpu):
        # MT6789: Aff1 = cpu index (bits 15:8)
        self._mpidr_val = 0x81000000 | ((cpu & 0xFF) << 8)


def fmt_writes(ws):
    out = []
    for a, v, _ in ws:
        vs = v if isinstance(v, str) else f"{v:x}"
        out.append(f"{a:x}={vs}")
    return " ".join(out)


SCENARIOS = [
    # name, fid, x1, x2, x3, options
    ("smccc_version",          0x80000000, 0, 0, 0, {"reset": True}),
    ("arch_features_ok",       0x80000001, 0x80000000, 0, 0, {"reset": True}),
    ("arch_features_bad",      0x80000001, 0x84000000, 0, 0, {"reset": True}),
    ("psci_version",           0x84000000, 0, 0, 0, {"reset": True}),
    ("psci_migrate_info_type", 0x84000006, 0, 0, 0, {"reset": True}),
    ("psci_features_cpu_on64", 0x8400000A, 0xC4000003, 0, 0, {"reset": True}),
    ("psci_features_cpu_susp", 0x8400000A, 0xC4000001, 0, 0, {"reset": True}),
    ("psci_features_migrate",  0x8400000A, 0x84000005, 0, 0, {"reset": True}),
    ("aff_info_cpu0",          0xC4000004, 0x81000000, 0, 0, {"reset": True}),
    ("aff_info_cpu1_off",      0xC4000004, 0x81000100, 0, 0, {"reset": True}),
    ("aff_info_cpu8_bad",      0xC4000004, 0x81000800, 0, 0, {"reset": True}),
    ("cpu_on3_first",          0xC4000003, 0x81000300, 0x50F00000, 0x1234, {"reset": True}),
    ("cpu_on3_on_pending",     0xC4000003, 0x81000300, 0x50F00000, 0x1234, {"reset": False}),
    ("cpu_on5_big",            0xC4000003, 0x81000500, 0x50F00000, 0x5678, {"reset": True}),
    ("cpu_on0_invalid",        0xC4000003, 0x81000000, 0x50F00000, 0, {"reset": True}),
    ("cpu_on8_invalid",        0xC4000003, 0x81000800, 0x50F00000, 0, {"reset": True}),
    ("cpu_on1_already_on",     0xC4000003, 0x81000100, 0x50F00000, 0, {"reset": True, "pre": ("cpu1_on",)}),
    ("cpu_on3_warm_off",       0xC4000003, 0x81000300, 0x50F00000, 0x1234, {"reset": True, "pre": ("cpu3_hw_on",)}),
    ("cpu_off_cpu3_park",      0x84000002, 0, 0, 0, {"reset": True, "mpidr_cpu": 3}),
    ("cpu_on3_after_park",     0xC4000003, 0x81000300, 0x60000000, 0xABCD, {"reset": True, "pre": ("cpu3_parked_hw_on",)}),
    ("aff_info_cpu3_parked",   0xC4000004, 0x81000300, 0, 0, {"reset": True, "pre": ("cpu3_parked_hw_on",)}),
    ("bl_ufs_reset_1",         0xC200040D, 2, 1, 0, {"reset": True}),
    ("bl_ufs_cmd3_unk",        0xC200040D, 3, 0, 0, {"reset": True}),
    ("bl_ufs_reset_32bit",     0x8200040D, 2, 0, 0, {"reset": True}),
    ("ufs_va09_on",            0xC2000276, 1, 1, 0, {"reset": True}),
    ("ufs_dev_reset_off",      0xC2000276, 2, 0, 0, {"reset": True}),
    ("ufs_ref_clk_on",         0xC2000276, 8, 1, 0, {"reset": True}),
    ("ufs_crypto_ctrl",        0xC2000276, 4, 0, 0, {"reset": False}),  # after ref_clk_on
    ("ufs_sram_pwr",           0xC2000276, 0x20, 1, 0, {"reset": True}),
    ("ufs_dev_pwr",            0xC2000276, 0x80, 1, 0, {"reset": True}),
    ("ufs_get_vcc",            0xC2000276, 0x40, 0, 0, {"reset": True}),
    ("ufs_cmd5_unk",           0xC2000276, 5, 0, 0, {"reset": True}),
    ("audio_control",          0xC2000517, 1, 0, 0, {"reset": True}),
    ("audio_control_32bit",    0x82000517, 2, 0, 0, {"reset": True}),
    ("get_rnd",                0xC200026A, 0x74726E67, 0, 0, {"reset": True}),
    ("get_rnd_32bit",          0x8200026A, 0x74726E67, 0, 0, {"reset": True}),
    ("unknown_ccci",           0xC2000505, 5, 0, 0, {"reset": True}),
    ("unknown_psci_migrate",   0x84000005, 0, 0, 0, {"reset": True}),
    ("unknown_cpu_suspend64",  0xC4000001, 0, 0, 0, {"reset": True}),
    ("unknown_std_oem",        0xC3000001, 0, 0, 0, {"reset": True}),
    ("system_off",             0x84000008, 0, 0, 0, {"reset": True}),
    ("system_reset",           0x84000009, 0, 0, 0, {"reset": True}),
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", type=Path, required=True)
    ap.add_argument("--out", type=Path, default=None)
    ap.add_argument("--check", type=Path)
    args = ap.parse_args()

    s = Session(args.elf)
    lines = []

    # sanity: bl31_runtime_setup_cpu0 must clear the mailbox (via patched VBAR write)
    s.set_cpu_state(1, 1)
    s.reset_state()
    lines.append(f"SCN {'setup_clears_bss':24s} ret=state1_after_reset={s.get_cpu_state(1)}")

    for name, fid, x1, x2, x3, opt in SCENARIOS:
        if opt.get("reset", True):
            s.reset_state()
        if "mpidr_cpu" in opt:
            s.set_mpidr(opt["mpidr_cpu"])
        if "pre" in opt:
            for p in opt["pre"]:
                if p == "cpu1_on":
                    s.set_cpu_state(1, 1)
                elif p == "cpu3_hw_on":
                    # Core 3 is hardware-powered but mailbox is OFF (cold/warm artifact case).
                    s.set_mmio32(0x0C53A840, 1 << 3)
                elif p == "cpu3_parked_hw_on":
                    # Core 3 parked in EL3 (CPU_OFF WFE loop) and still hardware-powered.
                    s.set_cpu_state(3, 3)  # PARKED
                    s.set_mmio32(0x0C53A840, 1 << 3)
        ret, fx1, uart, writes, halted = s.smc(fid, x1, x2, x3)
        # GET_RND depends on the (patched) counter; normalize fx1
        fx1_s = "*" if fid in (0xC200026A, 0x8200026A) else (f"{fx1:x}" if fx1 is not None else "?")
        extra = ""
        if name == "cpu_off_cpu3_park":
            extra = f" cpu3_state={s.get_cpu_state(3)}"
        if name == "cpu_on3_after_park":
            base = s.sym["bl31_cpus"] + 3 * 24
            entry = struct.unpack("<Q", bytes(s.uc.mem_read(base, 8)))[0]
            ctx = struct.unpack("<Q", bytes(s.uc.mem_read(base + 8, 8)))[0]
            extra = f" cpu3_state={s.get_cpu_state(3)} entry={hex(entry)} ctx={hex(ctx)}"
        lines.append(
            f"SCN {name:24s} ret={ret if isinstance(ret, str) else f'{ret:#x}'} "
            f"fx1={fx1_s} halt={int(bool(halted))} "
            f"uart={uart!r} writes=[{fmt_writes(writes)}]{extra}"
        )

    report = "\n".join(lines) + "\n"
    if args.out:
        with args.out.open("x") as stream:
            stream.write(report)
    if args.check and report != args.check.read_text():
        sys.exit("SMC trace differs from " + str(args.check))
    print(report, end="")


if __name__ == "__main__":
    main()
