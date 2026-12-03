#include "manual_drive.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // Forward ramps base toward +limit at kManualDriveRate/100 per tick.
    {
        MixerState mixer;
        ManualDriveDispatcher drive;
        drive.apply_action_code(1); // Y1 forward
        WheelTargets targets = {0, 0};
        for (int i = 0; i < 1000; ++i) {
            targets = drive.tick(mixer, /*suppressed=*/false, /*limit=*/300);
        }
        assert(mixer.base == 300);
        assert(mixer.steering == 0);
        assert(targets.left == 300 && targets.right == 300);
    }

    // Reverse ramps base toward -limit.
    {
        MixerState mixer;
        ManualDriveDispatcher drive;
        drive.apply_action_code(2); // Y2 reverse
        for (int i = 0; i < 1000; ++i) {
            drive.tick(mixer, false, 300);
        }
        assert(mixer.base == -300);
    }

    // Turn left ramps steering negative and automatically stops itself
    // after kManualTurnTicks ticks (a timed pivot, not held-while-pressed).
    {
        MixerState mixer;
        ManualDriveDispatcher drive;
        drive.apply_action_code(3); // Y3 left
        for (int i = 0; i < kManualTurnTicks; ++i) {
            drive.tick(mixer, false, 1000);
        }
        const int16_t steering_at_timeout = mixer.steering;
        assert(steering_at_timeout < 0);
        // One more tick: countdown is exhausted, steering snaps back to 0.
        const auto targets = drive.tick(mixer, false, 1000);
        assert(mixer.steering == 0);
        assert(targets.left == 0 && targets.right == 0);
    }

    // Turn right is the mirror image.
    {
        MixerState mixer;
        ManualDriveDispatcher drive;
        drive.apply_action_code(4); // Y4 right
        for (int i = 0; i < kManualTurnTicks; ++i) {
            drive.tick(mixer, false, 1000);
        }
        assert(mixer.steering > 0);
    }

    // A fresh Y3 command restarts the countdown even mid-turn.
    {
        MixerState mixer;
        ManualDriveDispatcher drive;
        drive.apply_action_code(3);
        for (int i = 0; i < kManualTurnTicks - 1; ++i) {
            drive.tick(mixer, false, 1000);
        }
        drive.apply_action_code(3); // re-press Y3: countdown restarts
        assert(drive.turn_left_ticks_remaining == kManualTurnTicks);
    }

    // suppressed (automatic/return-to-dock active) holds the mixer still
    // instead of advancing a drive/turn ramp.
    {
        MixerState mixer;
        set_base(mixer, 123);
        ManualDriveDispatcher drive;
        drive.apply_action_code(1);
        const auto targets = drive.tick(mixer, /*suppressed=*/true, 300);
        assert(mixer.base == 123); // untouched
        assert(targets.left == 123 && targets.right == 123);
    }

    // Stopped (Y0) zeroes both base and steering immediately, regardless
    // of whatever the mixer held before.
    {
        MixerState mixer;
        set_base(mixer, 400);
        set_steering(mixer, -50);
        ManualDriveDispatcher drive; // default-constructed: State::Stopped
        const auto targets = drive.tick(mixer, false, 1000);
        assert(mixer.base == 0 && mixer.steering == 0);
        assert(targets.left == 0 && targets.right == 0);
    }

    return 0;
}
