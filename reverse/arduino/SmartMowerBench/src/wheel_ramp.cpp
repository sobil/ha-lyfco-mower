#include "wheel_ramp.h"

namespace mower_fw {

WheelTargets compute_targets(const MixerState& state) {
    return mix_left_wheel(state.base, state.steering);
}

WheelTargets set_steering(MixerState& state, int16_t steering) {
    state.steering = steering;
    return compute_targets(state);
}

WheelTargets set_base(MixerState& state, int16_t base) {
    state.base = base;
    return compute_targets(state);
}

WheelTargets ramp_base(
    MixerState& state,
    RampAccumulator& accumulator,
    RampDirection direction,
    int16_t rate,
    int16_t limit
) {
    accumulator.fraction = static_cast<int16_t>(accumulator.fraction + rate);
    state.base = static_cast<int16_t>(state.base + accumulator.fraction / 100);
    accumulator.fraction = static_cast<int16_t>(accumulator.fraction % 100);

    if (direction == RampDirection::TowardPositive) {
        if (state.base < 0) {
            state.base = 0;
        }
        if (state.base > limit) {
            state.base = limit;
        }
    } else {
        if (state.base > 0) {
            state.base = 0;
        }
        if (state.base < -limit) {
            state.base = static_cast<int16_t>(-limit);
        }
    }

    return compute_targets(state);
}

WheelTargets ramp_steering(
    MixerState& state,
    RampAccumulator& accumulator,
    int16_t rate,
    int16_t limit
) {
    accumulator.fraction = static_cast<int16_t>(accumulator.fraction + rate);
    state.steering = static_cast<int16_t>(state.steering + accumulator.fraction / 100);
    accumulator.fraction = static_cast<int16_t>(accumulator.fraction % 100);

    const int16_t bound = static_cast<int16_t>(limit * 2);
    if (state.steering > bound) {
        state.steering = bound;
    }
    if (state.steering < -bound) {
        state.steering = static_cast<int16_t>(-bound);
    }

    return compute_targets(state);
}

namespace {
int16_t wrap_degrees(int16_t delta) {
    if (delta > 180) {
        return static_cast<int16_t>(delta - 360);
    }
    if (delta < -180) {
        return static_cast<int16_t>(delta + 360);
    }
    return delta;
}
} // namespace

void HeadingTracker::reset(int16_t heading_degrees) {
    cumulative_degrees = 0;
    baseline_degrees = heading_degrees;
}

void HeadingTracker::update(int16_t heading_degrees) {
    const int16_t delta = wrap_degrees(static_cast<int16_t>(baseline_degrees - heading_degrees));
    cumulative_degrees = static_cast<int16_t>(cumulative_degrees + delta);
    baseline_degrees = heading_degrees;
}

} // namespace mower_fw
