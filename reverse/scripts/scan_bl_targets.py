#!/usr/bin/env python3
"""Finds every real Thumb-2 BL/BLX call site in the firmware image by
decoding raw instruction bytes, independent of Ghidra entirely.

Ghidra's decompiled C text is not reliable for answering "is this function
ever called" for every function in this image — the function at the reset
vector, FUN_08006144, decompiles to nonsensical pointer arithmetic (a
pointer compared against small integers like 0xd/0xe/0x110), a clear sign
its function-boundary analysis broke down there. Textually grepping the
decompiled corpus for "FUN_xxxxxxxx(" therefore cannot prove a function is
dead; it can only show what Ghidra *managed* to recognize as a call.

This script instead decodes the standard 32-bit Thumb-2 BL encoding
(S/J1/J2/imm10/imm11, PC = instruction address + 4) directly from the raw
firmware bytes, for every halfword-aligned offset in the file. This finds
literally every BL/BLX instruction in the image and its exact call target,
regardless of whether Ghidra decompiled the containing function cleanly.

Usage:
    python3 scan_bl_targets.py <firmware.AES> [ghidra-c.txt] [target_addr ...]

With no target addresses, prints summary stats (total BL count, unique
target count). With target addresses (hex, e.g. 0800c004), prints every
caller address found for each, and — if a ghidra-c.txt decompiled corpus is
given as the second argument — which named FUN_ function each caller falls
inside (by nearest preceding "// Address:"/"// Ghidra name:" pair), so a
caller can be followed back another hop.

See reverse/STM32_DRIVER_PIN_INFERENCE.md "VERIFIED: call-graph
reachability" for how this was used, and reverse/scripts/resolve_dat_symbols.py
for the matching Ghidra-independent technique used on literal-pool data.
"""

import bisect
import re
import struct
import sys

HEADER_SHIFT = 0x400
BASE = 0x08000000


def off_to_vma(off):
    return off - HEADER_SHIFT + BASE


def scan_bl_targets(data):
    """Returns {target_vma: [caller_vma, ...]} for every BL/BLX in data."""
    targets = {}
    n = len(data)
    for off in range(0, n - 4, 2):
        hw1 = struct.unpack_from("<H", data, off)[0]
        if (hw1 & 0xF800) != 0xF000:
            continue
        hw2 = struct.unpack_from("<H", data, off + 2)[0]
        if ((hw2 >> 14) & 0x3) != 0b11:
            continue
        j1 = (hw2 >> 13) & 1
        j2 = (hw2 >> 11) & 1
        s = (hw1 >> 10) & 1
        imm10 = hw1 & 0x3FF
        imm11 = hw2 & 0x7FF
        i1 = 1 ^ j1 ^ s
        i2 = 1 ^ j2 ^ s
        imm32 = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
        if imm32 & (1 << 24):
            imm32 -= 1 << 25
        src_vma = off_to_vma(off)
        target = (src_vma + 4 + imm32) & 0xFFFFFFFE
        targets.setdefault(target, []).append(src_vma)
    return targets


def load_func_starts(src_dir):
    text = open(src_dir).read()
    pairs = re.findall(r"// Address: ([0-9a-fA-F]+)\n// Ghidra name: (FUN_[0-9a-fA-F]+)", text)
    return sorted((int(a, 16), name) for a, name in pairs)


def addr_to_func(func_starts, addrs_only, addr):
    i = bisect.bisect_right(addrs_only, addr) - 1
    if i < 0:
        return None
    return func_starts[i]


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    firmware_path = sys.argv[1]
    src_file = sys.argv[2] if len(sys.argv) > 2 else None
    watch = [int(a, 16) for a in sys.argv[3:]]

    with open(firmware_path, "rb") as f:
        data = f.read()

    targets = scan_bl_targets(data)
    total_bl = sum(len(v) for v in targets.values())
    print(f"Total BL instructions: {total_bl}")
    print(f"Unique call targets: {len(targets)}")

    func_starts = None
    if src_file:
        func_starts = load_func_starts(src_file)
        addrs_only = [a for a, _ in func_starts]

    if not watch:
        return

    print()
    for addr in watch:
        callers = targets.get(addr, [])
        print(f"0x{addr:08x}: {len(callers)} caller(s)")
        for c in callers:
            if func_starts:
                found = addr_to_func(func_starts, addrs_only, c)
                where = f" in {found[1]} (+0x{c - found[0]:x})" if found else ""
            else:
                where = ""
            print(f"    0x{c:08x}{where}")


if __name__ == "__main__":
    main()
