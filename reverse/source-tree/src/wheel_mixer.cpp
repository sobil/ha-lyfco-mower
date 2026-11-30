#include "wheel_mixer.hpp"

namespace mower_reconstructed {

namespace {
std::int16_t clamp_wheel(std::int16_t value) {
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
    return {
        clamp_wheel(targets.left),
        clamp_wheel(targets.right),
    };
}

WheelTargets mix_left_wheel(
    std::int16_t base_speed,
    std::int16_t steering
) {
    // Reconstructed from FUN_0800bae8:
    // left  = base + steering
    // right = base - steering
    return clamp_wheel_targets({
        static_cast<std::int16_t>(base_speed + steering),
        static_cast<std::int16_t>(base_speed - steering),
    });
}

WheelTargets mix_right_wheel(
    std::int16_t base_speed,
    std::int16_t steering
) {
    // Reconstructed from FUN_0800bb74:
    // right = base + steering
    // left  = base - steering
    return clamp_wheel_targets({
        static_cast<std::int16_t>(base_speed - steering),
        static_cast<std::int16_t>(base_speed + steering),
    });
}

} // namespace mower_reconstructed
