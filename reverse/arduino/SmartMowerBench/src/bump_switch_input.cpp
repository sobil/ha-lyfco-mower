#include "bump_switch_input.h"

#include <Arduino.h>

namespace mower_fw {

namespace {
constexpr uint8_t kPinPE8 = PE8;
constexpr uint8_t kPinPE9 = PE9;
constexpr uint8_t kPinPE10 = PE10;
constexpr uint8_t kPinPE11 = PE11;

uint16_t samples[100] = {0};
uint8_t index = 0;
BumpDebounceState state;
} // namespace

void bump_switch_input_init() {
    pinMode(kPinPE8, INPUT);
    pinMode(kPinPE9, INPUT);
    pinMode(kPinPE10, INPUT);
    pinMode(kPinPE11, INPUT);
}

void bump_switch_input_tick() {
    uint16_t snapshot = 0;
    if (digitalRead(kPinPE8)) { snapshot |= 0x100; }
    if (digitalRead(kPinPE9)) { snapshot |= 0x200; }
    if (digitalRead(kPinPE10)) { snapshot |= 0x400; }
    if (digitalRead(kPinPE11)) { snapshot |= 0x800; }

    samples[index] = snapshot;
    index = (index + 1) % 100;
    bump_debounce_step(state, samples);
}

bool bump_switch_bump_flag_a() { return bump_flag_a(state); }
bool bump_switch_bump_flag_b() { return bump_flag_b(state); }

} // namespace mower_fw
