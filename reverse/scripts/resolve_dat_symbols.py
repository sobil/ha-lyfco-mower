#!/usr/bin/env python3
"""Resolves Ghidra DAT_<addr> literal-pool symbols against the firmware
binary, so GPIO/timer/peripheral base addresses can be checked instead of
guessed from bitmask heuristics alone.

Ghidra's pseudo-C for this image frequently prints DAT_xxxxxxxx where the
decompiler could not propagate a PC-relative literal load into a constant.
In Thumb code those literals usually ARE the peripheral base address (or
another global's address) the function loads into a register; this script
reads the raw word at that file location and classifies it against the
STM32F103 (RM0008) peripheral base-address table, so the result can be
checked against the datasheet instead of trusted blindly.

Usage:
    python3 resolve_dat_symbols.py <firmware.AES> [src_dir]

See reverse/STM32_DRIVER_PIN_INFERENCE.md for how the results below were
used, and for which facts remain unresolved.
"""

import struct
import re
import os
import sys

HEADER_SHIFT = 0x400  # file_offset = (vma - 0x08000000) + 0x400; verified
                       # against the known vector table (SP=0x20000f60,
                       # reset=0x08006144) landing at file offset 0x400.

PERIPHERALS = {
    0x40000000: "TIM2", 0x40000400: "TIM3", 0x40000800: "TIM4", 0x40000C00: "TIM5",
    0x40001000: "TIM6", 0x40001400: "TIM7", 0x40001800: "TIM12", 0x40001C00: "TIM13",
    0x40002000: "TIM14", 0x40002800: "RTC", 0x40002C00: "WWDG", 0x40003000: "IWDG",
    0x40003800: "SPI2_I2S2", 0x40003C00: "SPI3_I2S3", 0x40004400: "USART2",
    0x40004800: "USART3", 0x40004C00: "UART4", 0x40005000: "UART5",
    0x40005400: "I2C1", 0x40005800: "I2C2", 0x40005C00: "USB_FS_CAN_SRAM",
    0x40006000: "BxCAN1", 0x40006400: "BxCAN2", 0x40006C00: "BKP", 0x40007000: "PWR",
    0x40007400: "DAC",
    0x40010000: "AFIO", 0x40010400: "EXTI", 0x40010800: "GPIOA", 0x40010C00: "GPIOB",
    0x40011000: "GPIOC", 0x40011400: "GPIOD", 0x40011800: "GPIOE", 0x40011C00: "GPIOF",
    0x40012000: "GPIOG", 0x40012400: "ADC1", 0x40012800: "ADC2", 0x40012C00: "TIM1",
    0x40013000: "SPI1", 0x40013400: "TIM8", 0x40013800: "USART1", 0x40013C00: "ADC3",
    0x40018000: "SDIO", 0x40020000: "DMA1", 0x40020400: "DMA2", 0x40021000: "RCC",
    0x40022000: "FLASH_IF", 0x40023000: "CRC",
}

GPIO_OFFSETS = {
    0x00: "CRL", 0x04: "CRH", 0x08: "IDR", 0x0C: "ODR", 0x10: "BSRR", 0x14: "BRR", 0x18: "LCKR",
}
RCC_OFFSETS = {
    0x00: "CR", 0x04: "CFGR", 0x08: "CIR", 0x0C: "APB2RSTR", 0x10: "APB1RSTR",
    0x14: "AHBENR", 0x18: "APB2ENR", 0x1C: "APB1ENR", 0x20: "BDCR", 0x24: "CSR",
}
TIM_OFFSETS = {
    0x00: "CR1", 0x04: "CR2", 0x0C: "DIER", 0x10: "SR", 0x14: "EGR",
    0x18: "CCMR1", 0x1C: "CCMR2", 0x20: "CCER", 0x24: "CNT", 0x28: "PSC",
    0x2C: "ARR", 0x34: "CCR1", 0x38: "CCR2", 0x3C: "CCR3", 0x40: "CCR4",
}


def vma_to_offset(vma):
    return (vma - 0x08000000) + HEADER_SHIFT


def read_u32(data, vma):
    off = vma_to_offset(vma)
    if off < 0 or off + 4 > len(data):
        return None
    return struct.unpack_from("<I", data, off)[0]


def classify(value):
    if value is None:
        return "UNREADABLE"
    if value in PERIPHERALS:
        return PERIPHERALS[value]
    for base, name in PERIPHERALS.items():
        if 0 < value - base <= 0x3FF and (value - base) % 4 == 0:
            off = value - base
            if name.startswith("GPIO") and off in GPIO_OFFSETS:
                return f"{name}+{GPIO_OFFSETS[off]}(0x{off:02x})"
            if name == "RCC" and off in RCC_OFFSETS:
                return f"RCC_{RCC_OFFSETS[off]}"
            if name.startswith("TIM") and off in TIM_OFFSETS:
                return f"{name}+{TIM_OFFSETS[off]}(0x{off:02x})"
            return f"{name}+0x{off:x}"
    if 0x20000000 <= value < 0x20010000:
        return "SRAM_VAR"
    if 0x08000000 <= value < 0x08020000:
        return "FLASH_CONST_OR_CODE"
    return "OTHER"


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    firmware_path = sys.argv[1]
    src_dir = sys.argv[2] if len(sys.argv) > 2 else "."

    with open(firmware_path, "rb") as f:
        data = f.read()

    symbols = set()
    for filename in os.listdir(src_dir):
        if not filename.endswith(".cpp"):
            continue
        with open(os.path.join(src_dir, filename)) as f:
            text = f.read()
        for match in re.finditer(r"DAT_([0-9a-fA-F]{8})", text):
            symbols.add(int(match.group(1), 16))

    rows = []
    for vma in sorted(symbols):
        value = read_u32(data, vma)
        rows.append((vma, value, classify(value)))

    interesting = [r for r in rows if r[2] not in ("SRAM_VAR", "OTHER", "UNREADABLE")]
    print(f"Total DAT_ symbols: {len(rows)}")
    print(f"Peripheral-address-like: {len(interesting)}")
    print()
    for vma, value, cls in interesting:
        print(f"DAT_{vma:08x}  = 0x{value:08x}  -> {cls}")


if __name__ == "__main__":
    main()
