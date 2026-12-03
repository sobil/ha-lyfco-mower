#pragma once

// Differential wheel mixer, reconstructed from the candidate firmware image
// at 0x0800bae8 (mix_left_wheel) and 0x0800bb74 (mix_right_wheel). See
// reverse/STM32_DRIVER_PIN_INFERENCE.md for the decompiled evidence.

#include <stdint.h>

namespace mower_fw {

constexpr int16_t kWheelLimit = 650;
constexpr int16_t kWheelMinimum = -650;

struct WheelTargets {
    int16_t left;
    int16_t right;
};

WheelTargets clamp_wheel_targets(WheelTargets targets);

// left = base + steering, right = base - steering, each clamped to
// +/-650. Used here for forward/reverse (steering=0) and in-place turns
// (base=0); see mower_state.cpp for the exact per-command mapping.
WheelTargets mix_left_wheel(int16_t base_speed, int16_t steering);

} // namespace mower_fw
