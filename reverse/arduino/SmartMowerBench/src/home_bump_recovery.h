#pragma once

// Home-journey bump/obstacle recovery and wire-reacquisition, reconstructed
// from FUN_0800ea34. Resolving every one of its RAM addresses (including
// the ones Ghidra renamed partway through the function, behind its own
// "globals overlap" warning) confirms they are fully consistent — that
// warning was a cosmetic artifact of a large function needing a second
// literal-pool copy of the same constants, not a sign of unreliable
// decompilation, so this is implemented with the same confidence as
// AutomaticSequencer/BumpSequencer, not a lower tier.
//
// This single state machine covers two independent recovery strategies,
// selected by which `resume_code` the caller passes in — they share one
// `phase` byte and one "overall active" flag in the firmware, but neither
// ever transitions into the other:
//
//   - Phases 1-6 (Reverse/..../PivotAway) are the SAME 7-phase shape as
//     this project's existing BumpSequencer (FUN_0800cdf4) — identical
//     tick thresholds (100/350/200) confirm it — but re-tuned: fixed
//     -300 reverse rate instead of an input, and the final pivot steers
//     +150 (not BumpSequencer's -100) past a +35 degree heading threshold
//     (not -35), i.e. the mirror-image rotation direction, consistent
//     with recovering back onto a wire you were already following in a
//     specific sense rather than resuming free mowing.
//   - Phases 0xa/0xb/0xc/0x14/0x15/0x16/0x1e are the SAME shape as this
//     project's HomeWireSequencer (FUN_0800d9e8) — search/creep/pivot on
//     two symmetric tracks, same -600/-500/+-200/500 rates and 100/600/
//     1000/200 thresholds — with one addition: creep's base-setting call
//     also nudges steering by +-100 when a bump flag is set, which
//     HomeWireSequencer's own creep phase never does. Implemented
//     separately here (not by extending HomeWireSequencer) rather than
//     changing that already-tested module's contract for a feature only
//     this caller needs.
//
// Unlike every other sequencer in this project, phases 1 through 6 are
// each gated by a PLAIN `if`, not a `switch`/`else if` chain, in the
// decompiled source — meaning a single tick CAN cascade through more than
// one phase's logic (e.g. entering fresh at phase 1 and immediately
// satisfying its exit condition runs phase 2's logic in that same tick
// too). This is reproduced faithfully below; phases 0xa-0x1e, by
// contrast, are mutually exclusive in the original (an `else if` chain),
// matching ordinary switch semantics.
//
// See reverse/STM32_DRIVER_PIN_INFERENCE.md for the full derivation.

#include "wheel_ramp.h"

namespace mower_fw {

enum class HomeBumpPhase : uint8_t {
    Inactive = 0,
    Reverse = 1,
    ReverseContinue = 2,
    ReverseAgain = 3,
    ReverseWithRotationTracking = 4,
    PivotContinue = 5,
    PivotAway = 6,
    SearchA = 0xa,
    CreepA = 0xb,
    PivotA = 0xc,
    SearchB = 0x14,
    CreepB = 0x15,
    PivotB = 0x16,
    Pause = 0x1e,
};

struct HomeBumpRecoveryInputs {
    // DAT_0800ee38+1 / DAT_0800f204 (same address): 2 enters at Reverse,
    // 5 enters at ReverseAgain, 10 enters at SearchA (if trigger_a or
    // bump_flag_a), otherwise SearchB. Any other value stays inactive.
    uint8_t resume_code = 0;
    // DAT_0800ee3c bit 0 / bit 1 (same RAM address as BumpSequencer's
    // trigger_a/trigger_b, 0x200000bf — VERIFIED source: FUN_08001ff0,
    // see bump_sequencer.h and reverse/STM32_DRIVER_PIN_INFERENCE.md).
    bool trigger_a = false;
    bool trigger_b = false;
    // DAT_0800ee40 byte 0 / byte 1: resolves to the same RAM address as
    // BumpSequencer's DAT_0800d0d8 (0x200000c0) — VERIFIED GPIOE pins
    // 8/9/10/11, majority-vote debounced; see bump_debounce.h.
    // bump_flag_a reflects PE10, bump_flag_b reflects PE8.
    bool bump_flag_a = false;
    bool bump_flag_b = false;
    // FUN_0800b8b0(): the same shared tick/distance counter BumpSequencer
    // already exposes as `distance_counter`.
    int distance_counter = 0;
    // DAT_0800ee4c: the ramp "limit" used throughout phases 1-5 and
    // 0xa-0x1e.
    int16_t limit = 0;
    // DAT_0800ee54: a second, separate limit used only by phase 2's
    // second half and phase 6's exit.
    int16_t limit_secondary = 0;
    // DAT_0800f21c: the ramp limit used only by Pause.
    int16_t pause_limit = 0;
    // Current compass heading in degrees [0, 360); see HeadingTracker.
    int16_t heading_degrees = 0;
};

struct HomeBumpRecovery {
    HomeBumpPhase phase = HomeBumpPhase::Inactive;
    bool active = false;        // DAT_0800ee34 / DAT_0800f220
    uint16_t tick_in_phase = 0;  // DAT_0800ee48 / DAT_0800f200
    uint16_t creep_ticks = 0;    // DAT_0800ee64 / DAT_0800f210 (confirmed
                                 // the same RAM slot under both names)
    bool reacquire_pending_exit = false; // DAT_0800ee5c / DAT_0800f1f8
    HeadingTracker heading;
    RampAccumulator base_ramp;     // FUN_0800b778's fractional accumulator
    RampAccumulator steering_ramp; // FUN_0800be24's fractional accumulator
    // DAT_0800ee38+1 / DAT_0800f204: the resume code this recovery will
    // ask to be re-entered with on its next activation (set at PivotAway
    // exit and at the reacquire phases' internal hand-offs). The caller
    // should feed this back as the next call's `resume_code`, exactly
    // like BumpSequencer's `next_resume_code`.
    uint8_t next_resume_code = 0;

    // Advances the recovery by one tick. Returns false (mixer untouched)
    // when the entry gate is closed, true (with `targets` updated)
    // otherwise — including the tick that stops the mower and
    // deactivates, matching FUN_0800ea34's own `return 0`/`return 1`.
    bool step(MixerState& mixer, const HomeBumpRecoveryInputs& in, WheelTargets& targets);
};

} // namespace mower_fw
