#include "motor_output.h"

#include <Arduino.h>
#include <HardwareTimer.h>

namespace mower_fw {

namespace {

constexpr uint8_t kEnableA = PE3;
constexpr uint8_t kDirA = PE4;
constexpr uint32_t kPwmChannelA = 4; // TIM4 CH4 = PB9
constexpr uint8_t kEnableB = PE2;
constexpr uint8_t kDirB = PD4;
constexpr uint32_t kPwmChannelB = 3; // TIM4 CH3 = PB8

constexpr uint32_t kArr = 0x2d0; // 720; verified TIM4 ARR value

HardwareTimer motor_timer(TIM4);

void apply_channel(int16_t speed, uint8_t enable_pin, uint8_t dir_pin, uint32_t channel) {
    // Enable is asserted unconditionally on every update, matching
    // FUN_0800bbfc (it is never cleared by this function in either branch).
    digitalWrite(enable_pin, HIGH);
    if (speed < 0) {
        digitalWrite(dir_pin, HIGH);
        motor_timer.setCaptureCompare(channel, static_cast<uint32_t>(speed + kArr), TICK_COMPARE_FORMAT);
    } else {
        digitalWrite(dir_pin, LOW);
        motor_timer.setCaptureCompare(channel, static_cast<uint32_t>(speed), TICK_COMPARE_FORMAT);
    }
}

} // namespace

void motor_output_init() {
    pinMode(kEnableA, OUTPUT);
    digitalWrite(kEnableA, LOW);
    pinMode(kDirA, OUTPUT);
    digitalWrite(kDirA, LOW);
    pinMode(kEnableB, OUTPUT);
    digitalWrite(kEnableB, LOW);
    pinMode(kDirB, OUTPUT);
    digitalWrite(kDirB, LOW);

    // PSC=3, ARR=720: verified register values (FUN_080111ec's call in
    // FUN_0800b8e4). PWM mode 2 matches the decoded OC3M/OC4M bits; output
    // polarity (CCxP) is left at the timer's default — see motor_output.h.
    motor_timer.setPrescaleFactor(4); // PSC register value 3 = divide-by-4
    motor_timer.setOverflow(kArr + 1, TICK_FORMAT);
    motor_timer.setMode(kPwmChannelB, TIMER_OUTPUT_COMPARE_PWM2, PB8);
    motor_timer.setMode(kPwmChannelA, TIMER_OUTPUT_COMPARE_PWM2, PB9);
    motor_timer.setCaptureCompare(kPwmChannelB, 0, TICK_COMPARE_FORMAT);
    motor_timer.setCaptureCompare(kPwmChannelA, 0, TICK_COMPARE_FORMAT);
    motor_timer.resume();
}

void motor_output_apply(WheelTargets targets) {
    apply_channel(targets.left, kEnableA, kDirA, kPwmChannelA);
    apply_channel(targets.right, kEnableB, kDirB, kPwmChannelB);
}

} // namespace mower_fw
