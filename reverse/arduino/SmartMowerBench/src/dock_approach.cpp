#include "dock_approach.h"

namespace mower_fw {

namespace {
constexpr int16_t kEntryRampRate = -100; // 0xffffff9c
constexpr uint16_t kApproachReverseSwitchA = 0x1c3; // 451
constexpr uint16_t kApproachReverseSwitchB = 0x227; // 551
constexpr int16_t kApproachReverseRate = -150; // 0xffffff6a
constexpr int16_t kApproachPivotRate = -600;    // DAT_0800e188
constexpr uint16_t kApproachPivotSwitchTick = 100;
constexpr int16_t kApproachPivotHeadingThreshold = 0x32; // 50 degrees
constexpr uint16_t kApproachTimeoutTicks = 2000;
constexpr int16_t kZoneSettleHeadingLow = -0x32;  // -50 degrees
constexpr int16_t kZoneSettleHeadingHigh = 0x33;  // 51 degrees
constexpr uint16_t kZonePivotTimeoutTicks = 2000;
constexpr uint16_t kZonePivotBackTimeoutTicks = 500;
constexpr int16_t kZonePivotBackHeadingThreshold = -0x19; // -25 degrees
constexpr uint16_t kZonePivotForwardTimeoutTicks = 200;
constexpr uint16_t kFinalApproachHeadingThreshold1 = 0x3c;  // 60 degrees
constexpr int16_t kFinalApproachHeadingThreshold2 = -0x3c;  // -60 degrees
constexpr int16_t kFinalApproachHeadingThreshold3 = -0x5a;  // -90 degrees
constexpr uint16_t kFinalApproachArriveTimeoutTicks = 800;
constexpr uint16_t kFinalApproachResetTimeoutTicks = 4000;
constexpr uint16_t kPostDockBoundarySignalThreshold = 0x3e9; // 1001
constexpr uint16_t kPostDockHoldTimeoutTicks = 800;
constexpr int16_t kTrackAccumulatorLow = 6;
constexpr int16_t kTrackAccumulatorHigh = -5;
constexpr int16_t kTrackAccumulatorClamp = 1000;
constexpr uint16_t kPostDockHoldHeadingSwitch = 0x168; // 360
constexpr int16_t kPostDockHoldDistanceThreshold = 0xb40; // 2880
constexpr uint16_t kPivotRecoverLowTicks = 0x3e9;  // 1001
constexpr uint16_t kPivotRecoverHighTicks = 0x577; // 1399
constexpr uint16_t kPivotRecoverResetTicks = 0x578; // 1400
constexpr uint16_t kPivotRecoverRampTicks = 1000;

DockZone classify_zone(const uint16_t (&thresholds)[6]) {
    for (int i = 0; i < 6; ++i) {
        if (thresholds[i] != 0) {
            return static_cast<DockZone>(i);
        }
    }
    return DockZone::Docked;
}

} // namespace

DockApproachEvent DockApproach::step(MixerState& mixer, const DockApproachInputs& in, WheelTargets& targets,
                                      bool& blade_stop_requested) {
    targets = compute_targets(mixer);
    DockApproachEvent event = DockApproachEvent::None;
    blade_stop_requested = false;

    started = true;
    if (restart_requested) {
        // FUN_0800bff8(1) (beep) is not modeled; this project has no
        // output primitive for it.
        ++completion_count;
        phase = DockApproachPhase::Completing;
    }

    if (phase == DockApproachPhase::Entry) {
        tick1 = 0;
        tick2 = 0;
        docked_notice = true;
        // VERIFIED (FUN_0800dd3c's real decompile, re-checked this
        // session): the firmware unconditionally disables the blade and
        // (re)arms its 500-tick coast-down counter here, every tick this
        // phase runs — see this field's doc comment in dock_approach.h.
        blade_stop_requested = true;
        targets = set_steering(mixer, 0);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, kEntryRampRate, in.limit);

        zone = classify_zone(in.zone_thresholds);

        if (zone == DockZone::Docked && arrival_signaled == 0) {
            if (in.trigger_b || pending_handoff_code != 0) {
                event = DockApproachEvent::AlreadyDocked;
                pending_handoff_code = 0;
                return event;
            }
            event = DockApproachEvent::StillApproaching;
            return event;
        }

        phase = DockApproachPhase::PostDock;
        if (in.bump_status_a == 0 && in.bump_status_b == 0 && arrival_signaled != 1) {
            if (in.trigger_b || pending_handoff_code == 1) {
                phase = DockApproachPhase::ApproachReverse;
            }
            pending_handoff_code = 0;
        } else {
            if (in.trigger_b && pending_handoff_code == 0) {
                event = DockApproachEvent::StillApproaching;
                return event;
            }
            phase = DockApproachPhase::ApproachReverse;
            pending_handoff_code = 0;
            // The firmware also pokes HomeBumpRecovery's phase byte to 1
            // (Reverse) directly here (DAT_0800e178) — a cross-module
            // nudge this project does not replicate, since HomeBumpRecovery
            // already owns its own entry gating via resume_code/triggers.
        }
    }

    if (phase == DockApproachPhase::ApproachReverse) {
        ++tick1;
        if (tick1 < kApproachReverseSwitchB) {
            if (tick1 < kApproachReverseSwitchA) {
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachReverseRate, in.limit);
            } else {
                targets = set_steering(mixer, 0);
                targets = set_base(mixer, 0);
            }
        } else {
            tick1 = 0;
            tick2 = 0;
            phase = (pending_handoff_code == 0) ? DockApproachPhase::ZonePivotForward : DockApproachPhase::FinalApproach;
            heading.reset(in.heading_degrees);
        }
    }

    if (phase == DockApproachPhase::ApproachPivot) {
        if (docked_notice) {
            docked_notice = false;
            heading.reset(in.heading_degrees);
        }
        heading.update(in.heading_degrees);
        targets = set_steering(mixer, static_cast<int16_t>(heading.cumulative_degrees * -10));
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 400, in.limit_secondary);
        if (in.trigger_b) {
            phase = DockApproachPhase::ApproachReverse;
            tick1 = 0;
        }
        if (in.bump_status_b == 2 || pivot_hold_ticks > kApproachPivotHeadingThreshold) {
            phase = DockApproachPhase::ApproachCreep;
            tick1 = 0;
            tick2 = 0;
        }
        if (in.bump_status_a == 2 && in.bump_status_b == 0) {
            ++pivot_hold_ticks;
        } else {
            pivot_hold_ticks = 0;
        }
    }

    if (phase == DockApproachPhase::ApproachCreep) {
        targets = set_steering(mixer, 0);
        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, kApproachPivotRate, in.limit);
        if (in.distance_counter > 0) {
            tick1 = 0;
        }
        ++tick1;
        if (tick1 > kApproachPivotSwitchTick) {
            heading.reset(in.heading_degrees);
            phase = DockApproachPhase::ZoneSettle;
        }
    }

    if (phase == DockApproachPhase::ApproachTimeout) {
        targets = ramp_steering(mixer, steering_ramp, 200, in.limit);
        targets = set_base(mixer, 0);
        if ((in.bump_status_a == 1 && in.bump_status_b == 2) || (in.bump_status_a == 1 && in.bump_status_b == 0)) {
            phase = DockApproachPhase::ZoneDispatch;
            tick1 = 0;
            tick2 = 0;
            heading.reset(in.heading_degrees);
            targets = set_steering(mixer, 0);
            targets = set_base(mixer, 0);
        }
        ++tick2;
        if (tick2 > kApproachTimeoutTicks) {
            event = DockApproachEvent::Stuck;
        }
    }

    // Zone-based fine approach (DAT_0800e598+1 / DAT_0800e9c4+1): a single
    // shared sub-phase byte, mutually exclusive (the original's `else if`
    // chain here, unlike phases Entry-ApproachTimeout above which mirror
    // the decompile's own structure one-for-one).
    switch (phase) {
        case DockApproachPhase::ZoneDispatch: {
            heading.update(in.heading_degrees);
            if (heading.cumulative_degrees < kZoneSettleHeadingLow) {
                track_state = 2;
                targets = ramp_steering(mixer, steering_ramp, 200, in.limit);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachPivotRate, in.limit);
            } else if (heading.cumulative_degrees < kZoneSettleHeadingHigh) {
                if (in.bump_status_b == 0) {
                    if (in.bump_status_a == 1) {
                        track_state = 0;
                        tick1 = 0;
                        targets = set_steering(mixer, 0);
                        targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 500, in.limit);
                    } else if (in.bump_status_a == 2) {
                        track_state = 2;
                        zone_sub_phase = 6;
                        tick1 = 0;
                        tick2 = 0;
                    } else if (track_state == 1) {
                        targets = ramp_steering(mixer, steering_ramp, kApproachPivotRate, in.limit);
                        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachPivotRate, in.limit);
                    } else if (track_state == 2) {
                        targets = ramp_steering(mixer, steering_ramp, 200, in.limit);
                        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachPivotRate, in.limit);
                    } else {
                        targets = ramp_steering(mixer, steering_ramp, kApproachPivotRate, in.limit);
                        targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachPivotRate, in.limit);
                    }
                }
            } else {
                track_state = 1;
                targets = ramp_steering(mixer, steering_ramp, kApproachPivotRate, in.limit);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachPivotRate, in.limit);
            }
            // bump_check_active (FUN_0800c480(2)) requested here, same
            // pattern as HomeWireSequencer/HomeBumpRecovery; left to the
            // caller.
            ++tick1;
            if (tick1 > kZonePivotTimeoutTicks) {
                zone_sub_phase = 6;
                tick1 = 0;
                tick2 = 0;
            }
            break;
        }
        case DockApproachPhase::ZoneSettle: {
            // zone_sub_phase == 6
            targets = ramp_steering(mixer, steering_ramp, kApproachPivotRate, in.limit);
            targets = set_base(mixer, 0);
            if ((in.bump_status_a == 1 && in.bump_status_b == 2) || (in.bump_status_a == 1 && in.bump_status_b == 0)) {
                zone_sub_phase = 5;
                tick1 = 0;
                tick2 = 0;
                heading.reset(in.heading_degrees);
                targets = set_steering(mixer, 0);
                targets = set_base(mixer, 0);
            }
            ++tick2;
            if (tick2 > kZonePivotTimeoutTicks) {
                event = DockApproachEvent::Stuck;
            }
            break;
        }
        case DockApproachPhase::ZonePivotBack: {
            // zone_sub_phase == 7 (ZoneSettle's successor 5 in the
            // decompile maps onto this project's ZonePivotBack).
            heading.update(in.heading_degrees);
            targets = ramp_steering(mixer, steering_ramp, kApproachReverseRate, in.limit);
            targets = set_base(mixer, 0);
            ++tick1;
            if (tick1 > kZonePivotBackTimeoutTicks || heading.cumulative_degrees < kZonePivotBackHeadingThreshold) {
                tick1 = 0;
                zone_sub_phase = 8;
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit_secondary);
                heading.reset(in.heading_degrees);
            }
            break;
        }
        case DockApproachPhase::ZonePivotForward: {
            targets = set_steering(mixer, 0);
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit_secondary);
            ++tick1;
            if (in.bump_status_a == 2) {
                tick1 = 0;
            }
            if (tick1 > kZonePivotForwardTimeoutTicks ||
                (in.bump_status_a == 2 && in.bump_status_b == 2)) {
                tick1 = 0;
                zone_sub_phase = 10;
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit_secondary);
                heading.reset(in.heading_degrees);
            }
            break;
        }
        case DockApproachPhase::FinalApproach: {
            // DAT_0800e9c4+1: the SAME shared sub-phase byte as above,
            // with its own embedded 4-state sub-dispatch
            // (final_approach_sub, DAT_0800e9cc).
            heading.update(in.heading_degrees);
            if (final_approach_sub == 0) {
                targets = ramp_steering(mixer, steering_ramp, 300, static_cast<int16_t>(in.limit / 2));
                targets = set_base(mixer, 0);
                if (heading.cumulative_degrees > kFinalApproachHeadingThreshold1) {
                    final_approach_sub = 1;
                }
            } else if (final_approach_sub == 1) {
                targets = set_steering(mixer, -100);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit);
                if (heading.cumulative_degrees < kFinalApproachHeadingThreshold2) {
                    final_approach_sub = 2;
                }
            } else if (final_approach_sub == 2) {
                targets = set_steering(mixer, kApproachPivotRate);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit);
                if (heading.cumulative_degrees < kFinalApproachHeadingThreshold3) {
                    final_approach_sub = 3;
                }
            } else {
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit);
            }
            if (final_approach_sub != 0 && tick2 > kFinalApproachArriveTimeoutTicks &&
                (in.trigger_a || in.trigger_b || in.bump_status_b != 0 || in.bump_status_a == 2)) {
                arrival_signaled = 0;
                docked = true;
                event = DockApproachEvent::Arrived;
                // FUN_0800bdc0(1): a second, redundant blade-disable call
                // here, confirmed via Ghidra re-decompile — not modeled
                // directly (the caller, SmartMowerBench.ino, already sets
                // state.blade_on = false on this event). CORRECTION:
                // unlike DockApproachPhase::Entry's own bdc0(1) (see
                // `blade_stop_requested` in dock_approach.h), this one has
                // NO accompanying FUN_0800b8d8 call — it relies on
                // whatever the coast-down counter already decremented to
                // since Entry last ran, so the caller should NOT request
                // a fresh 500-tick coast-down here. An earlier revision
                // of this project incorrectly believed this exact site
                // called FUN_0800b8d8(500); it does not — see
                // reverse/STM32_DRIVER_PIN_INFERENCE.md.
            }
            ++tick2;
            if (tick2 > kFinalApproachResetTimeoutTicks) {
                final_approach_sub = 0;
                tick2 = 0;
                zone_sub_phase = 10;
                arrival_signaled = 0;
                heading.reset(in.heading_degrees);
            }
            break;
        }
        case DockApproachPhase::PostDock: {
            docked = false;
            if (docked_notice) {
                docked_notice = false;
                heading.reset(in.heading_degrees);
            }
            heading.update(in.heading_degrees);
            targets = set_steering(mixer, static_cast<int16_t>(heading.cumulative_degrees * -10));
            targets = ramp_base(mixer, base_ramp, RampDirection::TowardPositive, 300, in.limit_secondary);
            // bump_check_active(0) requested here (FUN_0800c480(0)).
            if (in.boundary_signal_b < kPostDockBoundarySignalThreshold) {
                tick1 = 0;
            } else {
                ++tick1;
            }
            if (tick1 > kPostDockHoldTimeoutTicks) {
                tick1 = 0;
                zone_sub_phase = 11;
                targets = set_steering(mixer, 0);
                targets = set_base(mixer, 0);
            }
            if (heading.cumulative_degrees < kTrackAccumulatorHigh) {
                --track_accumulator;
            } else if (heading.cumulative_degrees >= kTrackAccumulatorLow) {
                ++track_accumulator;
            } else {
                track_accumulator = 0;
            }
            if (track_accumulator > kTrackAccumulatorClamp || track_accumulator < -kTrackAccumulatorClamp) {
                track_accumulator = 0;
            }
            break;
        }
        case DockApproachPhase::PostDockHold: {
            heading.update(in.heading_degrees);
            if (heading.cumulative_degrees < kPostDockHoldHeadingSwitch) {
                targets = ramp_steering(mixer, steering_ramp, 300, static_cast<int16_t>(in.limit / 2));
                targets = set_base(mixer, 0);
            } else {
                // Direct wheel override: bypasses the normal base/steering
                // combine entirely for this one tick.
                targets.right = static_cast<int16_t>(
                    ((heading.cumulative_degrees + (heading.cumulative_degrees < 0 ? 7 : 0)) >> 3) + 0x50
                );
                targets.left = in.limit_secondary;
            }
            if (heading.cumulative_degrees > kPostDockHoldDistanceThreshold ||
                (in.bump_status_a & 1) != 0 ||
                in.bump_status_a == 2 ||
                in.bump_status_b == 2) {
                tick1 = 0;
                zone_sub_phase = 10;
                heading.reset(in.heading_degrees);
            }
            break;
        }
        case DockApproachPhase::PivotRecover: {
            ++tick1;
            if (tick1 < kPivotRecoverRampTicks) {
                targets = set_steering(mixer, 0);
                targets = ramp_base(mixer, base_ramp, RampDirection::TowardNegative, kApproachReverseRate, in.limit);
            }
            if (final_approach_sub < 2) {
                if (tick1 < kPivotRecoverLowTicks || tick1 > kPivotRecoverHighTicks) {
                    if (tick1 > kPivotRecoverResetTicks) {
                        tick1 = 0;
                        zone_sub_phase = 10;
                    }
                } else {
                    targets = ramp_steering(mixer, steering_ramp, 200, in.limit);
                    targets = set_base(mixer, 0);
                }
            } else {
                docked = true;
                final_approach_sub = 0;
                event = DockApproachEvent::Complete;
                // The real firmware also calls an indirect function
                // pointer here (target unresolved) and may beep; not
                // modeled.
            }
            restart_requested = false;
            break;
        }
        default:
            break;
    }

    // Unconditional final check, every tick regardless of phase: if the
    // current zone's own threshold reads 0 and arrival hasn't already
    // been signaled, stop immediately.
    if (in.current_zone_threshold == 0 && arrival_signaled == 0) {
        targets = set_steering(mixer, 0);
        targets = set_base(mixer, 0);
        event = DockApproachEvent::Arrived;
        // FUN_0800bdc0(0): blade allowed again, not modeled here.
    }

    return event;
}

} // namespace mower_fw
