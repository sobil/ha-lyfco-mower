#include "blade_output.h"

#include <Arduino.h>

namespace mower_fw {

namespace {
constexpr uint8_t kBladePin = PD3;
uint16_t stop_delay_remaining = 0;
} // namespace

void blade_output_init() {
    pinMode(kBladePin, OUTPUT);
    digitalWrite(kBladePin, LOW);
}

void blade_output_apply(bool blade_on, uint16_t stop_delay_ticks) {
    if (blade_on) {
        stop_delay_remaining = 0;
        digitalWrite(kBladePin, HIGH);
        return;
    }
    // A nonzero stop_delay_ticks (re-)arms the coast-down countdown —
    // callers that keep passing the same nonzero value every tick (as
    // DockApproach::step()'s blade_stop_requested does while it stays
    // true across many ticks) keep the countdown pinned near that value,
    // matching the real firmware's own FUN_0800b8d8(500) being called
    // repeatedly rather than once. Passing 0 leaves the current countdown
    // alone (just decrements it), matching transitions that confirmed-ly
    // don't rearm anything (Y0/Y6/Y7 via FUN_0800a630).
    if (stop_delay_ticks > 0) {
        stop_delay_remaining = stop_delay_ticks;
    }
    if (stop_delay_remaining == 0) {
        digitalWrite(kBladePin, LOW);
    } else {
        --stop_delay_remaining;
        digitalWrite(kBladePin, HIGH);
    }
}

} // namespace mower_fw
