#include "wheel_mixer.h"

namespace mower_fw {

namespace {

int16_t clamp_wheel(int16_t value) {
    if (value > kWheelLimit) {
        return kWheelLimit;
    }
    if (value < kWheelMinimum) {
        return kWheelMinimum;
    }
    return value;
}

} // namespace

WheelTargets clamp_wheel_targets(WheelTargets targets) {
    WheelTargets clamped = {clamp_wheel(targets.left), clamp_wheel(targets.right)};
    return clamped;
}

WheelTargets mix_left_wheel(int16_t base_speed, int16_t steering) {
    WheelTargets targets = {
        static_cast<int16_t>(base_speed + steering),
        static_cast<int16_t>(base_speed - steering),
    };
    return clamp_wheel_targets(targets);
}

} // namespace mower_fw
