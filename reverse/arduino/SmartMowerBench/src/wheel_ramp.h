#pragma once

// Sticky-state differential mixer, reconstructed from FUN_0800bae8,
// FUN_0800bb74, and FUN_0800b778. All three write the exact same two RAM
// slots consumed by FUN_0800bbfc (confirmed by resolving all of them to
// the same addresses: 0x2000028c/0x2000028e), but — unlike this project's
// earlier model — each takes only ONE real argument:
//
//   FUN_0800bae8(short steering)  sets a PERSISTENT "steering" global and
//                                 recomputes targets from it plus whatever
//                                 "base" currently holds.
//   FUN_0800bb74(short base)      sets a PERSISTENT "base" global and
//                                 recomputes targets from it plus whatever
//                                 "steering" currently holds.
//   FUN_0800b778(dir,rate,limit)  ramps "base" toward a one-sided target
//                                 and recomputes targets the same way;
//                                 it has no steering argument of its own
//                                 and reads whatever FUN_0800bae8 last set.
//
// Call sites almost always pass identical-looking "(value, trim)" pairs to
// adjacent calls, which looks like a two-argument function from the
// outside — it is not; the second value is dead at both call sites in
// every case this project has checked. The one confirmed exception is the
// bump-recovery sequencer's final pivot, which calls bae8(-100) and THEN
// a ramped base call in the same tick, so the ramped call's output
// includes that persisted -100 steering. See
// reverse/STM32_DRIVER_PIN_INFERENCE.md.

#include <stdint.h>

#include "wheel_mixer.h"

namespace mower_fw {

struct MixerState {
    int16_t base = 0;     // DAT_0800bb64 / DAT_0800bbe8 (same RAM slot)
    int16_t steering = 0; // DAT_0800bb60 / DAT_0800b8a0 (same RAM slot)
};

// Recomputes targets from the current base/steering, matching every mixer
// function's shared combine-and-clamp tail.
WheelTargets compute_targets(const MixerState& state);

// FUN_0800bae8 equivalent: sets steering, returns the recomputed targets.
WheelTargets set_steering(MixerState& state, int16_t steering);

// FUN_0800bb74 equivalent: sets base directly, returns the recomputed
// targets.
WheelTargets set_base(MixerState& state, int16_t base);

enum class RampDirection {
    TowardPositive, // ramps base toward [0, limit]
    TowardNegative, // ramps base toward [-limit, 0]
};

struct RampAccumulator {
    int16_t fraction = 0; // DAT_0800b898: sub-unit remainder
};

// FUN_0800b778 equivalent: ramps `state.base` toward the one-sided target
// at the given rate (added to the fractional accumulator each call,
// divided by 100 before affecting the integer base — the firmware's
// fixed-point slew), then recomputes targets using the current steering.
WheelTargets ramp_base(
    MixerState& state,
    RampAccumulator& accumulator,
    RampDirection direction,
    int16_t rate,
    int16_t limit
);

// FUN_0800be24 equivalent: ramps `state.steering` (not base) by the given
// rate using the same fixed-point accumulator pattern as ramp_base, but
// with a SYMMETRIC clamp to +/-(2*limit) instead of ramp_base's one-sided
// clamp. Used for in-place turns (manual Y3/Y4, and both sequencers'
// pivot phases) where base is usually 0 and steering alone drives
// left=base+steering / right=base-steering. Confirmed (not inferred): its
// four RAM slots resolve to the exact same addresses as set_steering's
// integrator and compute_targets' output pair, so this project's earlier
// claim that FUN_0800be24 was dead code was wrong — it was simply hiding
// in a Ghidra auto-analysis gap. See reverse/STM32_DRIVER_PIN_INFERENCE.md.
WheelTargets ramp_steering(
    MixerState& state,
    RampAccumulator& accumulator,
    int16_t rate,
    int16_t limit
);

// Tracks cumulative signed rotation (degrees, wrapped to +/-180 per tick)
// since the last reset, from FUN_0800bf98. `heading_degrees` must be in
// [0, 360); where it comes from (a compass sensor, in the real firmware,
// on the still-unidentified bit-banged PB6/PB7 bus) is the caller's
// responsibility — this module only reproduces the angle-tracking math.
struct HeadingTracker {
    int16_t cumulative_degrees = 0; // DAT_0800d0e0
    int16_t baseline_degrees = 0;   // DAT_0800bff4

    void reset(int16_t heading_degrees);
    void update(int16_t heading_degrees);
};

} // namespace mower_fw
