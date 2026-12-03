#pragma once

// Blade motor GPIO, resolved from SmartMowerPlusV3.0.7.AES's literal pool
// the same way the drive motor pins were: tracing the two register-level
// helper functions every GPIO write/read in this firmware goes through
// (FUN_08001612 writes `*(port+0x14)` = GPIOx_BSRR; FUN_08001616 writes
// `*(port+0x10)` = GPIOx_BRR — a set/reset pair; FUN_08001600 reads
// `*(port+8) & mask` = GPIOx_IDR). This is the exact technique the project
// had previously said required a schematic or oscilloscope to resolve —
// it did not; the firmware binary alone was sufficient, the same way
// every other VERIFIED pin in this project was found.
//
// VERIFIED: blade control is GPIOD pin 3 (PD3), found in FUN_08010e0c
// (confirmed, via a forced-disassembly pass on an address range Ghidra's
// auto-analysis had left un-disassembled — see
// reverse/STM32_DRIVER_PIN_INFERENCE.md). That function reads the exact
// same RAM flag (0x2000029c) this project's `blade_on`/`MowerState`
// reflects, confirmed by resolving FUN_0800bdc0's own write target to the
// identical address:
//
//   if (blade_flag == 0)        -> PD3 = HIGH (BSRR set,  bit 3 = 0x8)
//   else if (stop_delay == 0)   -> PD3 = LOW  (BRR reset, bit 3 = 0x8)
//   else { stop_delay--; PD3 = HIGH }
//
// i.e. PD3 HIGH drives the blade; setting the flag (FUN_0800bdc0(1)) does
// not cut PD3 instantly, it relies on a separate coast-down delay counter
// (`DAT_0800bdd4 + 2`, confirmed the same struct via `FUN_0800b8d8`,
// below) that holds PD3 HIGH until it reaches zero.
//
// VERIFIED: `FUN_0800b8d8(param)` writes this exact counter directly. Of
// its 4 confirmed call sites, 2 pass the literal 500: one inside
// `FUN_0800dd3c` (`DockApproach::step()`, dock_approach.cpp) at the top
// of `DockApproachPhase::Entry` — called *every tick* that phase stays
// Entry (including repeated `StillApproaching` ticks), not once — see
// `blade_stop_requested` in dock_approach.h. **Correction, caught on
// reassessment**: an earlier revision of this project wired the 500-tick
// coast-down to `DockApproachEvent::Arrived` instead, believing that was
// where `FUN_0800dd3c` set it. That was wrong on two counts: (1) the
// real `b8d8(500)` call is at `Entry`, not at the later `Arrived` event
// (whose own `FUN_0800bdc0(1)` call has no accompanying `b8d8` call at
// all — it relies on whatever the counter already decremented to since
// Entry last ran); (2) the earlier `blade_output_apply` implementation
// itself had a separate bug (see below) that would have cut the blade
// immediately on the very first "stop" call regardless of which event it
// was wired to. The other 2 confirmed `FUN_0800b8d8` call sites pass
// 500 (gated by a sustained low reading on ADC channel PC0, see
// `FUN_0800f224` in reverse/STM32_DRIVER_PIN_INFERENCE.md) and 800 (an
// untraced condition) respectively — so 500 is confirmed for dock
// approach specifically, not asserted as a universal blade-stop delay;
// Y0/Y6/Y7 and other transitions keep an immediate stop (0).
//
// `blade_output_apply`'s own `blade_on` parameter uses the intuitive,
// caller-facing polarity (true = spin) — the INVERSE of the raw firmware
// flag's 0-means-spin convention above — matching how this project's
// `MowerState::blade_on` is already used (toggled true/false by Y8 with
// no inversion anywhere else in this codebase).

#include <stdint.h>

namespace mower_fw {

// Configures PD3 as an output. Call once from setup().
void blade_output_init();

// Applies the blade command.
//
// `stop_delay_ticks` controls the coast-down countdown when `blade_on`
// is false: a nonzero value (re-)arms the countdown to that value; 0
// leaves whatever countdown is already running untouched (just
// decrements it, or holds PD3 LOW if it already reached 0). Pass the
// SAME nonzero value on every call for as long as the real firmware
// would keep re-arming it (e.g. every tick `DockApproach::step()`'s
// `blade_stop_requested` stays true) — passing it only once would cut
// the blade off after that one value's worth of ticks instead of
// holding it until the caller stops re-arming, same as the real
// firmware's behavior while `FUN_0800b8d8` keeps getting called.
//
// **Bug fixed on reassessment**: an earlier revision of this function
// set the countdown AND drove PD3 LOW in the same call whenever
// `stop_delay_remaining` was still at its rest value of 0 — meaning the
// very first "stop" call cut the blade immediately regardless of
// `stop_delay_ticks`, never actually coasting. No host test caught this
// (this module has no host test, consistent with the rest of this
// project's hardware-only modules — see README.md's Build verification
// section), so a careful manual re-check of the logic against the
// firmware's own described behavior was what caught it.
void blade_output_apply(bool blade_on, uint16_t stop_delay_ticks = 0);

} // namespace mower_fw
