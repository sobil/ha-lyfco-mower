#include "wheel_ramp.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // set_base / set_steering combine-and-clamp exactly like mix_left_wheel.
    {
        MixerState state;
        auto targets = set_base(state, 200);
        assert(targets.left == 200 && targets.right == 200);
        targets = set_steering(state, 50);
        assert(targets.left == 250 && targets.right == 150);
    }

    // set_steering/set_base are independent and sticky: setting one leaves
    // the other's last value in place.
    {
        MixerState state;
        set_base(state, 300);
        set_steering(state, -20);
        auto targets = set_base(state, 100);
        assert(targets.left == 80 && targets.right == 120);
    }

    // ramp_base accumulates toward the positive limit at the given rate
    // (rate/100 per tick) and clamps there.
    {
        MixerState state;
        RampAccumulator ramp;
        WheelTargets targets = {0, 0};
        for (int i = 0; i < 50; ++i) {
            targets = ramp_base(state, ramp, RampDirection::TowardPositive, 1000, 300);
        }
        assert(state.base == 300);
        assert(targets.left == 300 && targets.right == 300);
    }

    // ramp_base toward negative clamps at -limit (rate must itself be
    // negative to move the accumulator that way, exactly as the firmware's
    // own call sites always pass a negative rate alongside
    // RampDirection::TowardNegative).
    {
        MixerState state;
        RampAccumulator ramp;
        for (int i = 0; i < 50; ++i) {
            ramp_base(state, ramp, RampDirection::TowardNegative, -1000, 300);
        }
        assert(state.base == -300);
    }

    // A single low-rate tick moves the base by less than one unit's worth
    // until the fractional accumulator crosses 100.
    {
        MixerState state;
        RampAccumulator ramp;
        ramp_base(state, ramp, RampDirection::TowardPositive, 30, 1000);
        assert(state.base == 0); // 30/100 truncates to 0
        ramp_base(state, ramp, RampDirection::TowardPositive, 30, 1000);
        ramp_base(state, ramp, RampDirection::TowardPositive, 30, 1000);
        const auto targets = ramp_base(state, ramp, RampDirection::TowardPositive, 30, 1000);
        assert(state.base == 1); // accumulator reached 120 -> +1, remainder 20
        assert(targets.left == 1 && targets.right == 1);
    }

    // HeadingTracker accumulates signed degrees and wraps at +/-180.
    {
        HeadingTracker tracker;
        tracker.reset(10);
        assert(tracker.cumulative_degrees == 0);
        tracker.update(20); // moved +10 degrees; tracked as baseline-heading = -10
        assert(tracker.cumulative_degrees == -10);
        tracker.update(350); // wraps: baseline(20)-350 = -330 -> +30
        assert(tracker.cumulative_degrees == 20);
    }

    // ramp_steering (FUN_0800be24): ramps steering symmetrically and
    // recombines base+/-steering, clamped to +/-650 like any other mixer
    // output. Confirmed live (called from the real manual turn-in-place
    // dispatcher and both sequencers' pivot phases), not dead code.
    {
        MixerState state;
        RampAccumulator ramp;
        WheelTargets targets = {0, 0};
        for (int i = 0; i < 50; ++i) {
            targets = ramp_steering(state, ramp, 1000, 150);
        }
        assert(state.steering == 300); // clamps at 2*limit
        assert(targets.left == 300 && targets.right == -300);
    }

    // ramp_steering clamps symmetrically in both directions and leaves
    // base untouched (independent of ramp_base's field).
    {
        MixerState state;
        set_base(state, 50);
        RampAccumulator ramp;
        for (int i = 0; i < 50; ++i) {
            ramp_steering(state, ramp, -1000, 150);
        }
        assert(state.steering == -300);
        assert(state.base == 50);
        const auto targets = compute_targets(state);
        assert(targets.left == -250 && targets.right == 350);
    }

    return 0;
}
