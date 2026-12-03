#pragma once

// Pure-logic reimplementation of FUN_08001f30: a majority-vote (>7-of-100
// samples) debounce over a 16-bit GPIO snapshot history, confirmed to be
// the real source of BumpSequencerInputs::bump_flag_a/bump_flag_b and
// HomeBumpRecoveryInputs/DockApproachInputs' equivalents — see
// reverse/STM32_DRIVER_PIN_INFERENCE.md for the full call-chain proof:
// FUN_08001f30's only caller (an un-named function at 0x0800f224, found
// via a raw Thumb BL-instruction scan after Ghidra's own call-graph
// attributed it to the wrong, unrelated function across another
// un-disassembled gap) passes the exact same RAM address this project's
// `bump_sequencer.cpp` already resolved for `DAT_0800d0d8` (0x200000c0).
//
// The 100-sample history itself is confirmed to come from GPIOE's IDR
// (input data register), continuously copied by TIM1-triggered DMA into a
// RAM ring buffer (0x20000a30, resolved from FUN_08001f30's own literal
// pool) — this project's `bump_switch_input.*` substitutes a polled
// software ring buffer of the same size for that DMA mechanism, since
// reproducing hardware DMA is unnecessary to match the algorithm's
// observable behavior.
//
// FUN_08002404 (the firmware's startup peripheral-init routine, force-
// disassembled the same way) confirms the four polled bits are GPIOE
// pins 8/9/10/11, configured GPIO_Mode_IN_FLOATING:
//   bit 0x200 (PE9)  -> field[0] = 1 (bump_flag_a's "weak" state)
//   bit 0x400 (PE10) -> field[0] = 2 (bump_flag_a's confirmed "== 2" state)
//   bit 0x800 (PE11) -> field[1] = 1 (bump_flag_b's "weak" state)
//   bit 0x100 (PE8)  -> field[1] = 2 (bump_flag_b's confirmed "== 2" state)
// field[0]/[1] reset to 0 (stashing the prior value in field[2]/[3],
// which this project found no reader for) once both of a pair's bits
// have read inactive for a full 100-sample window.

#include <stdint.h>

namespace mower_fw {

struct BumpDebounceState {
    uint8_t field0 = 0;
    uint8_t field1 = 0;
    uint8_t field2 = 0; // last value of field0 before it reset to 0; unread by any confirmed consumer
    uint8_t field3 = 0; // last value of field1 before it reset to 0; unread by any confirmed consumer
};

// `samples` is a 100-entry window of raw GPIOE IDR-equivalent snapshots
// (bits 8/9/10/11 meaningful, matching FUN_08001f30's own mask tests).
void bump_debounce_step(BumpDebounceState& state, const uint16_t samples[100]);

// Convenience accessors matching this project's existing bool-shaped
// BumpSequencerInputs::bump_flag_a/b (the firmware itself only ever tests
// these fields "== 2", never "== 1" — see bump_sequencer.cpp).
inline bool bump_flag_a(const BumpDebounceState& state) { return state.field0 == 2; }
inline bool bump_flag_b(const BumpDebounceState& state) { return state.field1 == 2; }

} // namespace mower_fw
