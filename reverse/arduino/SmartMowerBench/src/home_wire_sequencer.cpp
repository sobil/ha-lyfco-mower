#include "home_wire_sequencer.h"

namespace mower_fw {

namespace {
constexpr uint16_t kSearchTicks = 100;
constexpr uint16_t kCreepTicks = 100;
constexpr uint16_t kCreepHandoffLimit = 600;
constexpr uint16_t kPivotTimeoutTicks = 1000;
constexpr uint16_t kPivotHeadingThreshold = 0x32; // 50 degrees
constexpr uint16_t kPauseSearchTicks = 100;
constexpr uint16_t kPauseTimeoutTicks = 200;
constexpr int16_t kSearchRampRate = -600;  // DAT_0800dd2c, a literal
constexpr int16_t kCreepRampRate = -500;   // kSearchRampRate + 100
constexpr int16_t kPivotTurnRate = 200;
constexpr int16_t kPivotBaseDecelRate = 500;
constexpr int16_t kPauseBaseRampRate = 500;
} // namespace

bool HomeWireSequencer::step(
    MixerState& mixer,
    const HomeWireSequencerInputs& in,
    WheelTargets& targets,
    bool& bump_check_active
) {
    bump_check_active = false;

    if (phase == HomeWirePhase::Inactive) {
        if (in.trigger_a) {
            phase = HomeWirePhase::SearchA;
        } else if (in.trigger_b) {
            phase = HomeWirePhase::SearchB;
        } else {
            tick_in_phase = 0;
            targets = compute_targets(mixer);
            return false;
        }
    }

    switch (phase) {
        case HomeWirePhase::SearchA:
        case HomeWirePhase::SearchB: {
            ++tick_in_phase;
            if (tick_in_phase < kSearchTicks) {
                targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, kSearchRampRate, in.limit);
            } else {
                tick_in_phase = 0;
                phase = (phase == HomeWirePhase::SearchA) ? HomeWirePhase::CreepA : HomeWirePhase::CreepB;
                targets = compute_targets(mixer);
            }
            break;
        }

        case HomeWirePhase::CreepA:
        case HomeWirePhase::CreepB: {
            ++tick_in_phase;
            ++creep_ticks;
            set_steering(mixer, 0);
            targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, kCreepRampRate, in.limit);
            if (tick_in_phase > kCreepTicks) {
                tick_in_phase = 0;
                phase = (phase == HomeWirePhase::CreepA) ? HomeWirePhase::PivotA : HomeWirePhase::PivotB;
                heading.reset(in.heading_degrees);
            }
            bump_check_active = true;
            break;
        }

        case HomeWirePhase::PivotA:
        case HomeWirePhase::PivotB: {
            const bool is_a = phase == HomeWirePhase::PivotA;
            ++tick_in_phase;
            heading.update(in.heading_degrees);
            targets = ramp_steering(mixer, ramp, is_a ? kPivotTurnRate : static_cast<int16_t>(-kPivotTurnRate), in.limit);
            targets = ramp_base(mixer, ramp, RampDirection::TowardNegative, kPivotBaseDecelRate, in.limit);
            if (creep_ticks < kCreepHandoffLimit) {
                if (in.trigger_a) {
                    tick_in_phase = 0;
                    phase = HomeWirePhase::CreepA;
                }
                if (in.trigger_b) {
                    tick_in_phase = 0;
                    phase = HomeWirePhase::CreepB; // hand off to the other track directly
                }
            }
            const bool heading_tripped = is_a
                ? heading.cumulative_degrees > static_cast<int16_t>(kPivotHeadingThreshold)
                : heading.cumulative_degrees < static_cast<int16_t>(-kPivotHeadingThreshold);
            if (tick_in_phase > kPivotTimeoutTicks || heading_tripped) {
                tick_in_phase = 0;
                phase = HomeWirePhase::Pause;
            }
            break;
        }

        case HomeWirePhase::Pause: {
            ++tick_in_phase;
            creep_ticks = 0;
            set_steering(mixer, 0);
            targets = ramp_base(mixer, ramp, RampDirection::TowardPositive, kPauseBaseRampRate, in.pause_limit);
            bump_check_active = false;
            if (tick_in_phase > kPauseSearchTicks) {
                if (in.trigger_a) {
                    tick_in_phase = 0;
                    phase = HomeWirePhase::SearchA;
                }
                if (in.trigger_b) {
                    tick_in_phase = 0;
                    phase = HomeWirePhase::SearchB;
                }
            }
            if (tick_in_phase > kPauseTimeoutTicks) {
                phase = HomeWirePhase::Inactive;
                tick_in_phase = 0;
                targets = compute_targets(mixer);
                return false;
            }
            break;
        }

        case HomeWirePhase::Inactive:
            // Unreachable: handled above before the switch.
            targets = compute_targets(mixer);
            return false;
    }

    return true;
}

} // namespace mower_fw
