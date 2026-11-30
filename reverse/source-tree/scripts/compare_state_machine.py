#!/usr/bin/env python3
"""Compare a reconstructed function's machine bytes to the raw firmware."""

from __future__ import annotations

import argparse
import hashlib
from pathlib import Path
import subprocess


def compile_test(binary: str, source: Path, include: Path) -> bytes:
    output = Path("/tmp/reconstructed_state_machine.bin")
    command = [
        binary,
        "-mthumb",
        "-mcpu=cortex-m4",
        "-Os",
        "-ffreestanding",
        "-nostdlib",
        "-I",
        str(include),
        "-c",
        str(source),
        "-o",
        str(output),
    ]
    subprocess.run(command, check=True)
    objdump = subprocess.run(
        [
            "arm-none-eabi-objdump",
            "-s",
            "-j",
            ".text",
            str(output),
        ],
        capture_output=True,
        check=True,
    )
    return objdump.stdout


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("raw_firmware")
    parser.add_argument("--address", type=lambda value: int(value, 0), default=0x0800F528)
    parser.add_argument("--source", default="src/state_machine_inferred.cpp")
    parser.add_argument("--include", default="include")
    args = parser.parse_args()

    raw = Path(args.raw_firmware).read_bytes()
    split_offset = 0x400
    image_offset = args.address - 0x08000000 + split_offset
    raw_bytes = raw[image_offset:image_offset + 256]
    text = compile_test(
        "arm-none-eabi-gcc",
        Path(args.source),
        Path(args.include),
    )
    print("address:", hex(args.address))
    print("raw_sha256:", hashlib.sha256(raw_bytes).hexdigest())
    print("compiler_objdump_bytes:", len(text))
    print("result: byte comparison not possible until global symbols/linker layout are resolved")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
