# SPDX-License-Identifier: BSD-3-Clause
"""Platform regression tests for the standalone AArch64 image."""
import struct
import sys
from pathlib import Path

from unicorn import Uc, UC_ARCH_ARM64, UC_MODE_ARM
from unicorn.arm64_const import UC_ARM64_REG_X0, UC_ARM64_REG_X1, UC_ARM64_REG_X3
from test_bl31_smc_unicorn import Session, BL31_PA


def check(actual, expected):
    if actual != expected:
        raise AssertionError(f"{actual!r} != {expected!r}")


def check_access(elf, symbols):
    # Test the two compiled mask operations. Privileged register accesses
    # are checked by encoding only; the ERET path needs EL3 integration.
    blob = elf.with_suffix(".bin").read_bytes()
    start = symbols["bl31_eret_to_el2"] - BL31_PA
    cpu = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
    cpu.mem_map(0x1000, 0x1000)
    for index, read in enumerate((0xd53e1023, 0xd53c1023)):
        pos = blob.index(struct.pack("<I", read), start, start + 64)
        check(struct.unpack_from("<I", blob, pos + 8)[0], read - 0x200000)
        if index:
            check(pos, previous + 12)
        previous = pos
        pc = 0x1000 + 4 * index
        cpu.mem_write(pc, blob[pos + 4:pos + 8])
        for seed in (0, 0xffffffffffffffff, 0xa5a5000000000235):
            cpu.reg_write(UC_ARM64_REG_X3, seed)
            cpu.emu_start(pc, pc + 4)
            check(cpu.reg_read(UC_ARM64_REG_X3), seed | 0x1c00)
    check(struct.unpack_from("<I", blob, pos + 12)[0], 0xd5033fdf)


def main(elf):
    s = Session(elf)
    check_access(elf, s.sym)
    s.reset_state()
    for fn, value, expected in (
        ("uart_putc", 10, b"\r\n"),
        ("uart_putdec", 0, b"0"),
        ("uart_putdec", 2**64 - 1, b"18446744073709551615"),
        ("uart_puthex32", 10, b"0x0000000a"),
        ("uart_puthex64", 0xabc, b"0x0000000000000abc"),
    ):
        s.uart.clear()
        check(s.call(s.sym[fn], value), None)
        check(bytes(s.uart), expected)

    for cpu, entry in ((0, 4), (8, 4), (2, 1 << 32), (1, 3)):
        s.writes.clear()
        s.uc.reg_write(UC_ARM64_REG_X1, entry)
        check(s.call(s.sym["spm_mcucfg_cpu_power_on"], cpu), None)
        check(s.uc.reg_read(UC_ARM64_REG_X0), (1 << 64) - 2)
        check(s.writes, [])

    for fid, line in ((0xc200040d, 8), (0xc2000276, 8), (0xc2000276, 2)):
        for enable in (0, 1):
            seed = 0xa5a50000 | (0 if enable else line)
            s.set_mmio32(0x10003448, seed)
            ret, _, _, writes, _ = s.smc(fid, 2 if line == 8 else 1, enable)
            check(ret, 0)
            check(writes, [(0x10003448, seed ^ line, 4)])

    s.reset_state()
    check(s.smc(0xc2000276, 4)[3], [])
    check(s.smc(0xc2000276, 8, 1)[0], 0)
    s.set_mmio32(0x100010ac, 1 << 28)
    check(s.smc(0xc2000276, 4)[3], [])
    s.reset_state()
    s.set_mmio32(0x10007024, 0x12345678)
    s.set_mmio32(0x10007030, 0x8000000f)
    ret, _, _, writes, _ = s.smc(0x84000008)
    check(writes[2:4], [(0x10007030, 0xb3000007, 4),
                        (0x10007024, 0xf2345690, 4)])
    check(writes[-1], (0x10007014, 0x1209, 4))
    print("PLATFORM_PASS ACTLR UART MCUCFG UFS WDT")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
