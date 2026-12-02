#pragma once

// Ghidra pseudo-type aliases used by the decompiler output in
// src/fun_<address>.cpp. Declared only for readability, not for
// compilation. See docs/BUILD.md.

#include <stdint.h>

typedef uint8_t undefined1;
typedef uint16_t undefined2;
typedef uint32_t undefined4;
typedef uint64_t undefined8;
typedef uint8_t undefined;
typedef uint8_t byte;
typedef unsigned int uint;
typedef uint16_t ushort;
typedef void code;
