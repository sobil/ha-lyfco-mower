#!/usr/bin/env python3
"""Analyze an STM32 firmware candidate without modifying or flashing it."""

from __future__ import annotations

import argparse
import collections
import hashlib
import math
from pathlib import Path
import struct

try:
    import capstone
except ImportError:
    capstone = None


THUMB_PROLOGUES = (
    b"\x70\xb5",  # push
    b"\x2d\xe9",  # push.w
    b"\x10\xb5",  # push
    b"\x70\x47",  # bx lr
    b"\x00\xbf",  # nop
)


def entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = collections.Counter(data)
    size = len(data)
    return -sum(
        (count / size) * math.log2(count / size)
        for count in counts.values()
    )


def find_vector_table(data: bytes, start: int = 0, end: int | None = None):
    candidates = []
    end = len(data) if end is None else min(end, len(data))
    for offset in range(start, end - 8, 4):
        sp = struct.unpack_from("<I", data, offset)[0]
        reset = struct.unpack_from("<I", data, offset + 4)[0]
        if (
            0x20000000 <= sp <= 0x20040000
            and 0x08000000 <= (reset & ~1) <= 0x08100000
        ):
            candidates.append(
                {
                    "offset": offset,
                    "sp": sp,
                    "reset": reset & ~1,
                    "thumb": bool(reset & 1),
                }
            )
    return candidates


def rank_vector_candidates(data: bytes, candidates: list[dict[str, object]]):
    ranked = []
    for candidate in candidates:
        offset = int(candidate["offset"])
        score = 0
        if offset == 0:
            score += 100
        if offset % 0x400 == 0:
            score += 30
        if 0x20000000 <= int(candidate["sp"]) <= 0x20008000:
            score += 15
        if candidate["thumb"]:
            score += 20
        table = data[offset:offset + 128]
        flash_words = sum(
            0x08000000 <= struct.unpack_from("<I", table, index)[0] <= 0x08100000
            for index in range(0, len(table) - 3, 4)
        )
        score += min(flash_words, 30)
        ranked.append((score, candidate))
    ranked.sort(key=lambda item: (-item[0], int(item[1]["offset"])))
    return [candidate for _score, candidate in ranked]


def count_prologues(data: bytes) -> dict[str, int]:
    return {
        prologue.hex(): data.count(prologue)
        for prologue in THUMB_PROLOGUES
    }


def scan_flash_addresses(data: bytes, start: int = 0):
    hits = []
    for offset in range(start, len(data) - 4, 4):
        value = struct.unpack_from("<I", data, offset)[0]
        if 0x08000000 <= value <= 0x08100000:
            hits.append((offset, value))
    return hits


def analyze(path: Path) -> dict[str, object]:
    data = path.read_bytes()
    candidate_tables = find_vector_table(data)
    ranked_candidates = rank_vector_candidates(data, candidate_tables)
    preferred = ranked_candidates[0] if ranked_candidates else None
    return {
        "path": str(path),
        "size": len(data),
        "sha256": hashlib.sha256(data).hexdigest(),
        "entropy": entropy(data),
        "zero_blocks": sum(
            data[offset:offset + 16] == b"\x00" * 16
            for offset in range(0, len(data) - 15, 16)
        ),
        "ff_blocks": sum(
            data[offset:offset + 16] == b"\xff" * 16
            for offset in range(0, len(data) - 15, 16)
        ),
        "preferred_vector_table": preferred,
        "vector_candidates": candidate_tables[:20],
        "thumb_prologue_counts": count_prologues(data),
        "flash_address_hits": len(scan_flash_addresses(data, 0x400)),
    }


def split_image(path: Path, offset: int, output: Path) -> dict[str, object]:
    data = path.read_bytes()
    if offset < 0 or offset >= len(data):
        raise ValueError("Split offset is outside the file")
    image = data[offset:]
    output.write_bytes(image)
    return {
        "source": str(path),
        "offset": hex(offset),
        "output": str(output),
        "size": len(image),
        "sha256": hashlib.sha256(image).hexdigest(),
    }


def disassemble_thumb(
    path: Path,
    offset: int,
    length: int,
    flash_base: int,
    output: Path,
) -> dict[str, object]:
    if capstone is None:
        raise RuntimeError(
            "Capstone is required. Install it from the workspace dependency target."
        )
    data = path.read_bytes()
    if offset < 0 or offset >= len(data):
        raise ValueError("Disassembly offset is outside the file")
    code = data[offset:offset + length]
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
    md.detail = True
    lines = [
        "; Disassembly only. This is not decompiled C/C++ source.",
        f"; source={path}",
        f"; file_offset=0x{offset:X}",
        f"; flash_base=0x{flash_base:X}",
        f"; length=0x{len(code):X}",
        f"; sha256={hashlib.sha256(code).hexdigest()}",
    ]
    for instruction in md.disasm(code, flash_base):
        bytes_hex = " ".join(f"{byte:02x}" for byte in instruction.bytes)
        lines.append(
            f"0x{instruction.address:X}:  {bytes_hex:<20} "
            f"{instruction.mnemonic:<8} {instruction.op_str}"
        )
    output.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return {
        "source": str(path),
        "offset": hex(offset),
        "flash_base": hex(flash_base),
        "output": str(output),
        "instructions": len(lines) - 6,
    }


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Analyze, but never flash or execute, an STM32 firmware candidate."
    )
    parser.add_argument("path")
    parser.add_argument("--split-offset", type=lambda value: int(value, 0))
    parser.add_argument("--output")
    parser.add_argument("--disassemble-thumb")
    parser.add_argument("--length", type=lambda value: int(value, 0), default=0x1000)
    parser.add_argument(
        "--flash-base",
        type=lambda value: int(value, 0),
        default=0x08000000,
    )
    args = parser.parse_args()

    path = Path(args.path)
    if args.disassemble_thumb is not None:
        if args.output is None:
            print("error: --output is required with --disassemble-thumb", flush=True)
            return 2
        print(
            disassemble_thumb(
                path,
                int(args.disassemble_thumb, 0),
                args.length,
                args.flash_base,
                Path(args.output),
            )
        )
        return 0
    if args.split_offset is not None:
        if args.output is None:
            print("error: --output is required with --split-offset", flush=True)
            return 2
        print(split_image(path, args.split_offset, Path(args.output)))
        return 0

    print(analyze(path))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
