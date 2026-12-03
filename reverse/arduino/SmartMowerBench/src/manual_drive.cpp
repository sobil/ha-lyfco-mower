#include "manual_drive.h"

namespace mower_fw {

void ManualDriveDispatcher::apply_action_code(uint8_t action_code) {
    switch (action_code) {
        case 1:
            state = State::Forward;
            break;
        case 2:
            state = State::Reverse;
            break;
        case 3:
            state = State::TurnLeft;
            turn_left_ticks_remaining = kManualTurnTicks;
            break;
        case 4:
            state = State::TurnRight;
            turn_right_ticks_remaining = kManualTurnTicks;
            break;
        default:
            break;
    }
}

WheelTargets ManualDriveDispatcher::tick(MixerState& mixer, bool suppressed, int16_t limit) {
    if (suppressed && state != State::Stopped) {
        return compute_targets(mixer);
    }

    switch (state) {
        case State::Stopped: {
            set_steering(mixer, 0);
            return set_base(mixer, 0);
        }
        case State::Forward:
        case State::Reverse: {
            // Re-base from whatever the wheels are currently doing (a
            // no-op once the ramp has settled, but smooths a transition
            // straight from a turn or the other direction), then resume
            // ramping toward the selected direction.
            const WheelTargets current = compute_targets(mixer);
            const int16_t picked = current.left < current.right ? current.left : current.right;
            set_steering(mixer, 0);
            set_base(mixer, picked);
            const bool forward = state == State::Forward;
            return ramp_base(
                mixer,
                drive_ramp,
                forward ? RampDirection::TowardPositive : RampDirection::TowardNegative,
                forward ? kManualDriveRate : static_cast<int16_t>(-kManualDriveRate),
                limit
            );
        }
        case State::TurnLeft: {
            if (turn_left_ticks_remaining == 0) {
                return set_steering(mixer, 0);
            }
            --turn_left_ticks_remaining;
            return ramp_steering(mixer, turn_ramp, static_cast<int16_t>(-kManualDriveRate), limit);
        }
        case State::TurnRight: {
            if (turn_right_ticks_remaining == 0) {
                return set_steering(mixer, 0);
            }
            --turn_right_ticks_remaining;
            return ramp_steering(mixer, turn_ramp, kManualDriveRate, limit);
        }
    }
    return compute_targets(mixer);
}

} // namespace mower_fw
