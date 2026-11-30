#pragma once

#include <cstdint>

namespace mower_reconstructed {

struct WheelTargets {
    std::int16_t left;
    std::int16_t right;
};

constexpr std::int16_t kWheelLimit = 650;
constexpr std::int16_t kWheelMinimum = -650;

WheelTargets mix_left_wheel(
    std::int16_t base_speed,
    std::int16_t steering
);

WheelTargets mix_right_wheel(
    std::int16_t base_speed,
    std::int16_t steering
);

WheelTargets clamp_wheel_targets(WheelTargets targets);

} // namespace mower_reconstructed
