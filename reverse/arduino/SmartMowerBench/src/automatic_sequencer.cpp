#include "automatic_sequencer.h"

namespace mower_fw {

namespace {
constexpr uint16_t kBoundarySignalAThreshold = 0x47e;
constexpr uint16_t kBoundarySignalBThreshold = 0xb46;
constexpr uint16_t kSearchDebounceTicks = 500;
constexpr uint16_t kCruiseTimeoutTicks = 600;
constexpr uint16_t kReverseTicks = 35;
constexpr uint16_t kPauseTicks = 500;
constexpr uint16_t kAbortDurationLimit = 20;
constexpr uint16_t kAreaVisitLimit = 180;
constexpr int16_t kCruiseSpeed = 0x15e; // 350
constexpr int16_t kReverseRampRate = -150; // 0xffffff6a
} // namespace

WheelTargets AutomaticSequencer::step(
    MixerState& mixer,
    const AutoSequencerInputs& in,
    AutoEvent& event,
    int& notify_code
) {
    event = AutoEvent::None;
    WheelTargets targets = set_steering(mixer, 0);

    switch (phase) {
        case AutoPhase::Entry: {
            targets = set_base(mixer, 0);
            if (in.abort_requested || in.start_requested) {
                tick_in_phase = 0;
                area_visit_ticks = 0;
                phase = AutoPhase::Searching;
            } else {
                event = AutoEvent::Notify;
                notify_code = 1;
            }
            break;
        }

        case AutoPhase::Searching: {
            targets = set_base(mixer, 0);

            if (in.boundary_signal_b > kBoundarySignalBThreshold &&
                in.boundary_signal_a > kBoundarySignalAThreshold) {
                ++tick_in_phase;
                if (tick_in_phase > kSearchDebounceTicks) {
                    if (in.schedule_exhausted) {
                        tick_in_phase = 0;
                        phase = AutoPhase::Reversing;
                        reverse_ramp = RampAccumulator{};
                    } else {
                        event = AutoEvent::Notify;
                        notify_code = 2;
                        targets = set_base(mixer, 0);
                    }
                }
            }

            if (!in.abort_requested) {
                abort_duration = 0;
            } else {
                ++abort_duration;
            }
            if (abort_duration > kAbortDurationLimit) {
                tick_in_phase = 0;
                abort_duration = 0;
                phase = AutoPhase::Cruising;
            }

            if (in.area_changed) {
                ++area_visit_ticks;
                if (area_visit_ticks > kAreaVisitLimit) {
                    tick_in_phase = 0;
                    phase = AutoPhase::Reversing;
                    reverse_ramp = RampAccumulator{};
                }
            }
            break;
        }

        case AutoPhase::Cruising: {
            targets = set_base(mixer, kCruiseSpeed);
            if (in.abort_requested) {
                tick_in_phase = 0;
                phase = AutoPhase::Searching;
            }
            ++tick_in_phase;
            if (tick_in_phase > kCruiseTimeoutTicks) {
                // The firmware also writes alarm code 0xb here, immediately
                // before this notification.
                event = AutoEvent::Notify;
                notify_code = 5;
            }
            break;
        }

        case AutoPhase::Reversing: {
            targets = ramp_base(
                mixer, reverse_ramp, RampDirection::TowardNegative,
                kReverseRampRate, in.reverse_limit
            );
            ++tick_in_phase;
            if (tick_in_phase > kReverseTicks) {
                tick_in_phase = 0;
                phase = AutoPhase::Pausing;
                targets = set_base(mixer, 0);
            }
            if (in.abort_requested) {
                tick_in_phase = 0;
            }
            break;
        }

        case AutoPhase::Pausing: {
            targets = set_base(mixer, 0);
            ++tick_in_phase;
            if (tick_in_phase > kPauseTicks) {
                event = AutoEvent::Notify;
                notify_code = 0;
            }
            if (in.abort_requested) {
                tick_in_phase = 0;
                phase = AutoPhase::Reversing;
                reverse_ramp = RampAccumulator{};
            }
            break;
        }
    }

    return targets;
}

} // namespace mower_fw
