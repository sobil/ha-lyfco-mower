#pragma once

// Bump/obstacle recovery sequencer, reconstructed from FUN_0800cdf4: back
// away, continue reversing while arcing, creep forward while pivoting,
// then rotate away from the obstacle by a compass-tracked amount. Phase
// structure, tick thresholds (100/350/200), speed/rate constants
// (400, -200, 200, 300), and the final pivot's steering value (-100) are
// decompiled facts. The entry "resume phase" codes (1, 5) are not
// confirmed — see reverse/STM32_DRIVER_PIN_INFERENCE.md. The two bump-
// flag bytes' physical source IS confirmed: see bump_debounce.h/
// bump_switch_input.h (GPIOE pins 8/9/10/11, majority-vote debounced).
//
// This sequencer and the automatic sequencer operate on the SAME
// persistent mixer state (wheel_ramp.h); only phase 6 here ever sets
// steering away from 0 (FUN_0800bae8(-100,...)), and that value persists
// into the ramp call immediately after it in the same tick — this is the
// one case in the whole decompiled corpus where the "last call wins"
// simplification would have been wrong, and is reproduced faithfully here
// via the shared MixerState's sticky steering.

#include "wheel_ramp.h"

namespace mower_fw {

enum class BumpPhase : uint8_t {
    Inactive,
    InitialReverse,
    ContinueReverse,
    SecondaryReverse,
    ContinuedReverseWithRotationTracking,
    PivotContinue,
    PivotAway,
};

struct BumpSequencerInputs {
    // DAT_0800d0bc bits 0/1, resolved to RAM 0x200000bf: VERIFIED NOT raw
    // switches — both bits are set/cleared together by FUN_08001ff0 (see
    // reverse/STM32_DRIVER_PIN_INFERENCE.md), a composite heading-drift/
    // boundary-threshold function: it sets them when either the compass
    // heading has sat outside an adaptive drift threshold for >400 ticks
    // (while a separate activity-status byte reads 1 or 2), or when a
    // separate accumulated-threshold counter drops below half the summed
    // boundary-signal average. The same function also tests GPIOD pins
    // 8/10/12 directly, writing other bits of this same byte (2, 4, 5,
    // 6) that neither this project nor any reader this session found use
    // — so they are not exposed here.
    bool trigger_a = false;
    bool trigger_b = false;
    // DAT_0800d0d8[0]/[1], checked "== 2": VERIFIED GPIOE pins 8/9/10/11,
    // majority-vote debounced — see bump_debounce.h for the full proof
    // (the call site into the debounce routine passes this exact RAM
    // address). bump_flag_a reflects PE10; bump_flag_b reflects PE8 (the
    // firmware's debounce state machine also tracks PE9/PE11 as a
    // distinct "weak" value this project found no other confirmed
    // reader for — see bump_debounce.h).
    bool bump_flag_a = false;
    bool bump_flag_b = false;
    // FUN_0800b8b0(): a single shared tick/distance counter, not
    // per-wheel; the real sensor behind it was not identified.
    int distance_counter = 0;
    // DAT_0800d0d4: the ramp rate used while reversing (phases 1 and 3).
    int16_t reverse_rate = 0;
    // DAT_0800d0d0 / DAT_0800d0dc: the two ramp limits used across phases.
    int16_t limit_primary = 0;
    int16_t limit_secondary = 0;
    // DAT_0800d0cc: 1 resumes directly into InitialReverse, 5 resumes
    // directly into SecondaryReverse; any other value cancels entry.
    uint8_t resume_code = 0;
    // Current compass heading in degrees [0, 360); see HeadingTracker.
    int16_t heading_degrees = 0;
};

struct BumpSequencer {
    BumpPhase phase = BumpPhase::Inactive;
    bool active = false;       // DAT_0800d0c0
    uint16_t tick_in_phase = 0; // DAT_0800d0c8
    HeadingTracker heading;     // DAT_0800d0e0 / DAT_0800bff4
    RampAccumulator ramp;
    // DAT_0800d0cc: which phase a later trigger should resume into (0 =
    // no preference / start from InitialReverse on next natural entry).
    // The caller should feed this back as the next call's `resume_code`.
    uint8_t next_resume_code = 0;

    // Advances the sequencer by one tick. Returns false (and leaves
    // `mixer` untouched) when the entry gate (trigger_a/trigger_b/active)
    // is closed, matching FUN_0800cdf4's own inactive return. Returns true
    // and updates `targets` otherwise, even on the tick that stops the
    // mower and deactivates.
    bool step(MixerState& mixer, const BumpSequencerInputs& in, WheelTargets& targets);
};

} // namespace mower_fw
