#include "home_bump_recovery.h"

namespace mower_fw {

namespace {
constexpr uint16_t kReverseContinueSwitchTick = 100;
constexpr uint16_t kRotationTrackingTimeoutTicks = 0x15e; // 350
constexpr int16_t kRotationHeadingThreshold = -0x32;      // -50 degrees
constexpr uint16_t kPivotContinueTimeoutTicks = 200;
constexpr int16_t kPivotAwayHeadingThreshold = 0x23;      // +35 degrees
constexpr int16_t kPivotAwaySteering = 0x96;              // +150

constexpr int16_t kReverseRate = -300;         // DAT_0800ee50
constexpr int16_t kReverseContinueTurnRate1 = -400; // kReverseRate - 100
constexpr int16_t kReverseContinueTurnRate2 = 200;
constexpr int16_t kRotationTurnRate = -200;

constexpr uint16_t kSearchTicks = 100;
constexpr uint16_t kCreepTicks = 100;
constexpr uint16_t kCreepHandoffLimit = 600;
constexpr uint16_t kPivotTimeoutTicks = 1000;
constexpr int16_t kPivotHeadingThreshold = 0x32; // 50 degrees
constexpr uint16_t kPauseSearchTicks = 100;
constexpr uint16_t kPauseTimeoutTicks = 200;
constexpr int16_t kReacquireSearchRate = -600; // DAT_0800ee60
constexpr int16_t kReacquireCreepRate = -500;  // kReacquireSearchRate + 100
constexpr int16_t kReacquireTurnRate = 200;
constexpr int16_t kReacquireBaseDecelRate = 500;
constexpr int16_t kPauseBaseRampRate = 500;
} // namespace

bool HomeBumpRecovery::step(MixerState& mixer, const HomeBumpRecoveryInputs& in, WheelTargets& targets) {
    if (!active) {
        HomeBumpPhase entry_phase = HomeBumpPhase::Inactive;
        if (in.resume_code == 2 && (in.trigger_a || in.trigger_b)) {
            entry_phase = HomeBumpPhase::Reverse;
        } else if (in.resume_code == 5 && (in.trigger_a || in.trigger_b)) {
            entry_phase = HomeBumpPhase::ReverseAgain;
        } else if (in.resume_code == 10 && (in.trigger_a || in.bump_flag_a)) {
            entry_phase = HomeBumpPhase::SearchA;
        } else if (in.resume_code == 10 && (in.trigger_b || in.bump_flag_b)) {
            entry_phase = HomeBumpPhase::SearchB;
        } else {
            targets = compute_targets(mixer);
            return false;
        }
        tick_in_phase = 0;
        active = true;
        phase = entry_phase;
    }

    targets = compute_targets(mixer);

    // Phases 1-6 cascade via plain `if` in the original, not a switch —
    // see the header comment. Reproduced faithfully: a phase's exit
    // condition being met lets the NEXT phase's block also run this tick.
    if (phase == HomeBumpPhase::Reverse) {
        targets = set_steering(mixer, 0);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kReverseRate, in.limit);
        if (in.bump_flag_a || in.bump_flag_b || in.distance_counter <= -in.limit) {
            phase = HomeBumpPhase::ReverseContinue;
        }
    }
    if (phase == HomeBumpPhase::ReverseContinue) {
        ++tick_in_phase;
        if (tick_in_phase < kReverseContinueSwitchTick) {
            targets = ramp_steering(mixer, steering_ramp, kReverseContinueTurnRate1, in.limit);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, 500, in.limit);
        } else {
            targets = ramp_steering(mixer, steering_ramp, kReverseContinueTurnRate2, in.limit_secondary);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 400, in.limit_secondary);
            if (in.bump_flag_a || in.bump_flag_b || in.distance_counter <= in.limit_secondary) {
                phase = HomeBumpPhase::Inactive;
                active = false;
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 400, in.limit_secondary);
                return false;
            }
        }
    }
    if (phase == HomeBumpPhase::ReverseAgain) {
        heading.reset(in.heading_degrees);
        targets = set_steering(mixer, 0);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kReverseRate, in.limit);
        if (in.distance_counter <= -in.limit) {
            phase = HomeBumpPhase::ReverseWithRotationTracking;
        }
    }
    if (phase == HomeBumpPhase::ReverseWithRotationTracking) {
        ++tick_in_phase;
        heading.update(in.heading_degrees);
        targets = ramp_steering(mixer, steering_ramp, kRotationTurnRate, in.limit);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, 500, in.limit);
        if (tick_in_phase > kRotationTrackingTimeoutTicks || heading.cumulative_degrees < kRotationHeadingThreshold) {
            phase = HomeBumpPhase::PivotContinue;
            tick_in_phase = 0;
        }
    }
    if (phase == HomeBumpPhase::PivotContinue) {
        heading.update(in.heading_degrees);
        targets = set_steering(mixer, 0);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit);
        if (in.bump_flag_a) {
            tick_in_phase = 0;
        }
        ++tick_in_phase;
        if (tick_in_phase > kPivotContinueTimeoutTicks) {
            phase = HomeBumpPhase::PivotAway;
            tick_in_phase = 0;
        }
    }
    if (phase == HomeBumpPhase::PivotAway) {
        heading.update(in.heading_degrees);
        targets = set_steering(mixer, kPivotAwaySteering);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit);
        if (in.bump_flag_a || in.bump_flag_b || heading.cumulative_degrees > kPivotAwayHeadingThreshold) {
            phase = HomeBumpPhase::Inactive;
            active = false;
            next_resume_code = 2;
            targets = set_steering(mixer, 0);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 400, in.limit);
            return false;
        }
        if (in.trigger_a || in.trigger_b) {
            phase = HomeBumpPhase::Reverse;
            tick_in_phase = 0;
            next_resume_code = 2;
        }
    }

    // Phases 0xa/0xb/0xc/0x14/0x15/0x16/0x1e are mutually exclusive in the
    // original (an `else if` chain) — ordinary switch semantics.
    switch (phase) {
        case HomeBumpPhase::SearchA: {
            ++tick_in_phase;
            if (in.bump_flag_a) {
                reacquire_pending_exit = true;
            }
            if (tick_in_phase < kSearchTicks) {
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, kReacquireSearchRate, in.limit);
            } else {
                tick_in_phase = 0;
                phase = HomeBumpPhase::CreepA;
            }
            break;
        }
        case HomeBumpPhase::SearchB: {
            ++tick_in_phase;
            if (in.bump_flag_b) {
                reacquire_pending_exit = true;
            }
            if (tick_in_phase < kSearchTicks) {
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, kReacquireSearchRate, in.limit);
            } else {
                tick_in_phase = 0;
                phase = HomeBumpPhase::CreepB;
            }
            break;
        }
        case HomeBumpPhase::CreepA:
        case HomeBumpPhase::CreepB: {
            const bool is_a = phase == HomeBumpPhase::CreepA;
            ++tick_in_phase;
            ++creep_ticks;
            if (in.bump_flag_a) {
                targets = set_steering(mixer, -100);
            } else if (in.bump_flag_b) {
                targets = set_steering(mixer, 100);
            } else {
                targets = set_steering(mixer, 0);
            }
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kReacquireCreepRate, in.limit);
            if (!reacquire_pending_exit) {
                if (tick_in_phase > kCreepTicks) {
                    tick_in_phase = 0;
                    phase = is_a ? HomeBumpPhase::PivotA : HomeBumpPhase::PivotB;
                    reacquire_pending_exit = false;
                    heading.reset(in.heading_degrees);
                }
            } else if (tick_in_phase > 300 ||
                       ((in.bump_flag_a || in.bump_flag_b) && tick_in_phase > 200)) {
                tick_in_phase = 0;
                phase = is_a ? HomeBumpPhase::PivotA : HomeBumpPhase::PivotB;
                reacquire_pending_exit = false;
                heading.reset(in.heading_degrees);
            }
            // bump_check_active would be requested here (FUN_0800c480(1));
            // left to the caller, same as HomeWireSequencer.
            break;
        }
        case HomeBumpPhase::PivotA:
        case HomeBumpPhase::PivotB: {
            const bool is_a = phase == HomeBumpPhase::PivotA;
            ++tick_in_phase;
            heading.update(in.heading_degrees);
            targets = ramp_steering(mixer, steering_ramp, is_a ? kReacquireTurnRate : static_cast<int16_t>(-kReacquireTurnRate), in.limit);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kReacquireBaseDecelRate, in.limit);
            if (creep_ticks < kCreepHandoffLimit) {
                if (in.trigger_a || in.bump_flag_a) {
                    tick_in_phase = 0;
                    phase = HomeBumpPhase::CreepA;
                    if (in.bump_flag_a) {
                        reacquire_pending_exit = true;
                    }
                }
                if (in.trigger_b || in.bump_flag_b) {
                    tick_in_phase = 0;
                    phase = HomeBumpPhase::CreepB;
                    if (in.bump_flag_b) {
                        reacquire_pending_exit = true;
                    }
                }
            }
            const bool heading_tripped = is_a
                ? heading.cumulative_degrees > static_cast<int16_t>(kPivotHeadingThreshold)
                : heading.cumulative_degrees < static_cast<int16_t>(-kPivotHeadingThreshold);
            if (tick_in_phase > kPivotTimeoutTicks || heading_tripped) {
                tick_in_phase = 0;
                phase = HomeBumpPhase::Pause;
            }
            break;
        }
        case HomeBumpPhase::Pause: {
            ++tick_in_phase;
            creep_ticks = 0;
            targets = set_steering(mixer, 0);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, kPauseBaseRampRate, in.pause_limit);
            if (tick_in_phase > kPauseSearchTicks) {
                if (in.trigger_a || in.bump_flag_a) {
                    tick_in_phase = 0;
                    phase = HomeBumpPhase::SearchA;
                }
                if (in.trigger_b || in.bump_flag_b) {
                    tick_in_phase = 0;
                    phase = HomeBumpPhase::SearchB;
                }
            }
            if (tick_in_phase > kPauseTimeoutTicks) {
                phase = HomeBumpPhase::Inactive;
                tick_in_phase = 0;
                active = false;
                return false;
            }
            break;
        }
        default:
            break;
    }

    return true;
}

} // namespace mower_fw
