#include "bump_sequencer.h"

// A note on the literal rate constants below: several phases ramp with a
// POSITIVE rate while in RampDirection::TowardNegative mode (or vice
// versa). That is not a bug — ramp_base's clamp only forces results of
// the wrong sign to 0, so a rate whose sign opposes its direction mode
// decelerates an already-signed base back toward zero instead of driving
// it further that way. Net effect genuinely depends on what the previous
// phase left `mixer.base` at; see wheel_ramp.h and
// reverse/STM32_DRIVER_PIN_INFERENCE.md.

namespace mower_fw {

namespace {
constexpr uint16_t kPhase2SwitchTick = 100;
constexpr uint16_t kPhase4TimeoutTicks = 0x15e; // 350
constexpr int16_t kPhase4HeadingThreshold = 0x32;  // 50 degrees
constexpr uint16_t kPhase5TimeoutTicks = 200;
constexpr int16_t kPhase6HeadingThreshold = -0x23; // -35 degrees
constexpr int16_t kPhase6Steering = -100; // 0xffffff9c
} // namespace

bool BumpSequencer::step(MixerState& mixer, const BumpSequencerInputs& in, WheelTargets& targets) {
    if (!in.trigger_a && !in.trigger_b && !active) {
        phase = BumpPhase::Inactive;
        return false;
    }

    if (phase == BumpPhase::Inactive) {
        active = true;
        tick_in_phase = 0;
        if (in.resume_code == 1) {
            phase = BumpPhase::InitialReverse;
        } else if (in.resume_code == 5) {
            phase = BumpPhase::SecondaryReverse;
        } else {
            active = false;
        }
    }

    if (phase == BumpPhase::InitialReverse) {
        set_steering(mixer, 0);
        targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, in.reverse_rate, in.limit_primary);
        if (in.distance_counter <= -static_cast<int>(in.limit_primary) ||
            in.bump_flag_a || in.bump_flag_b) {
            phase = BumpPhase::ContinueReverse;
        }
    }

    if (phase == BumpPhase::ContinueReverse) {
        ++tick_in_phase;
        if (tick_in_phase < kPhase2SwitchTick) {
            targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, 500, in.limit_primary);
        } else {
            targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, 400, in.limit_secondary);
            if (in.bump_flag_a || in.bump_flag_b ||
                in.distance_counter >= static_cast<int>(in.limit_secondary)) {
                phase = BumpPhase::Inactive;
                active = false;
                set_steering(mixer, 0);
                targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, 400, in.limit_secondary);
                return true;
            }
        }
    }

    if (phase == BumpPhase::SecondaryReverse) {
        heading.reset(in.heading_degrees);
        set_steering(mixer, 0);
        targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, in.reverse_rate, in.limit_primary);
        if (in.distance_counter <= -static_cast<int>(in.limit_primary)) {
            phase = BumpPhase::ContinuedReverseWithRotationTracking;
        }
    }

    if (phase == BumpPhase::ContinuedReverseWithRotationTracking) {
        ++tick_in_phase;
        heading.update(in.heading_degrees);
        targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, 500, in.limit_primary);
        if (tick_in_phase > kPhase4TimeoutTicks || heading.cumulative_degrees > kPhase4HeadingThreshold) {
            phase = BumpPhase::PivotContinue;
            tick_in_phase = 0;
        }
    }

    if (phase == BumpPhase::PivotContinue) {
        heading.update(in.heading_degrees);
        targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, 300, in.limit_primary);
        if (in.bump_flag_a) {
            tick_in_phase = 0;
        }
        ++tick_in_phase;
        if (tick_in_phase > kPhase5TimeoutTicks) {
            phase = BumpPhase::PivotAway;
            tick_in_phase = 0;
        }
    }

    if (phase == BumpPhase::PivotAway) {
        heading.update(in.heading_degrees);
        set_steering(mixer, kPhase6Steering);
        targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, 300, in.limit_primary);
        if (in.bump_flag_a || in.bump_flag_b || heading.cumulative_degrees < kPhase6HeadingThreshold) {
            phase = BumpPhase::Inactive;
            active = false;
            next_resume_code = 1;
            set_steering(mixer, 0);
            targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, 300, in.limit_primary);
            return true;
        }
        if (in.trigger_a || in.trigger_b) {
            phase = BumpPhase::Inactive;
            next_resume_code = 1;
        }
    }

    return true;
}

} // namespace mower_fw
