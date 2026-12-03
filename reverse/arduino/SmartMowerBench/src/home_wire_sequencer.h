#pragma once

// Return-to-dock boundary-wire-following sequencer, reconstructed from
// FUN_0800d9e8. Structurally similar to AutomaticSequencer
// (FUN_0800c004) — search/creep/pivot/pause — but this one follows the
// wire bidirectionally: two symmetric tracks (A and B) exist depending on
// which of two trigger bits fired, and the pivot phase of either track
// can hand off directly into the creep phase of the OTHER track if its
// trigger fires first, letting the mower correct itself without
// returning through Pause — a real wire-following behavior, not just
// "find it once and back off" like the mowing sequencer.
//
// Phase structure, tick thresholds (100/600/1000/200), and rates (-600
// search decel, -500 creep, 500 pivot/pause decel, +-200 turn) are
// decompiled facts, confirmed via the same literal-pool resolution
// technique used throughout this project. This sequencer shares the
// mixer, RampAccumulator pattern, and HeadingTracker with
// AutomaticSequencer/BumpSequencer (wheel_ramp.h).
//
// What's confirmed but not explained: the two trigger bits (DAT_0800dd1c
// bits 0/1) that select which track is active, and gate pivot->creep
// hand-off; plausibly left/right boundary-wire signal polarity, not
// established. `active` (DAT_0800dd18) is the SAME RAM flag this
// project's manual_drive.h models as `suppressed` — confirmed by
// resolving both to address 0x20000036 — so this sequencer running is
// exactly what disables manual driving in the real firmware.
//
// See reverse/STM32_DRIVER_PIN_INFERENCE.md for the full derivation.

#include "wheel_ramp.h"

namespace mower_fw {

enum class HomeWirePhase : uint8_t {
    Inactive,
    SearchA,
    CreepA,
    PivotA,
    SearchB,
    CreepB,
    PivotB,
    Pause,
};

struct HomeWireSequencerInputs {
    // DAT_0800dd1c bit 0 / bit 1, resolved to RAM 0x200000bf — the SAME
    // shared trigger byte BumpSequencer/HomeBumpRecovery use. VERIFIED
    // source: FUN_08001ff0, a composite heading-drift/boundary-threshold
    // function, NOT raw switches — see bump_sequencer.h and
    // reverse/STM32_DRIVER_PIN_INFERENCE.md for the full evidence.
    // Selects/continues track A or B.
    bool trigger_a = false;
    bool trigger_b = false;
    // DAT_0800dd28: the ramp "limit" argument used in every phase except
    // Pause.
    int16_t limit = 0;
    // DAT_0800dd38: the separate ramp "limit" argument used only in
    // Pause. Confirmed to be a different RAM slot than `limit` above.
    int16_t pause_limit = 0;
    // Current compass heading in degrees [0, 360); see HeadingTracker.
    int16_t heading_degrees = 0;
};

struct HomeWireSequencer {
    HomeWirePhase phase = HomeWirePhase::Inactive;
    uint16_t tick_in_phase = 0;  // DAT_0800dd24
    uint16_t creep_ticks = 0;    // DAT_0800dd30: counts ticks since the
                                 // last Pause, gates the pivot->creep
                                 // hand-off at 600.
    HeadingTracker heading;      // DAT_0800dd34 / shared baseline
    RampAccumulator ramp;

    // Advances the sequencer by one tick. Returns true (and updates
    // `targets`) while active; false once Pause's 200-tick timeout
    // returns it to Inactive, matching FUN_0800d9e8's own `return 0`.
    // `bump_check_active` mirrors the real firmware's FUN_0800c480(1)
    // (Creep/Pivot phases) vs FUN_0800c480(0) (Pause) calls — the caller
    // decides what to do with that, since this project's BumpSequencer
    // already owns that integration point for Automatic mode.
    bool step(
        MixerState& mixer,
        const HomeWireSequencerInputs& in,
        WheelTargets& targets,
        bool& bump_check_active
    );
};

} // namespace mower_fw
