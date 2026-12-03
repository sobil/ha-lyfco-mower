#include "boundary_wire_input.h"

#include <Arduino.h>

namespace mower_fw {

namespace {
constexpr uint8_t kPinA = PA1;
constexpr uint8_t kPinB = PC2;

uint16_t samples_a[kBoundaryFilterSamples] = {0};
uint16_t samples_b[kBoundaryFilterSamples] = {0};
uint8_t index = 0;
} // namespace

void boundary_wire_input_init() {
    pinMode(kPinA, INPUT_ANALOG);
    pinMode(kPinB, INPUT_ANALOG);
}

void boundary_wire_input_tick() {
    samples_a[index] = static_cast<uint16_t>(analogRead(kPinA));
    samples_b[index] = static_cast<uint16_t>(analogRead(kPinB));
    index = (index + 1) % kBoundaryFilterSamples;
}

uint16_t boundary_wire_signal_a() { return boundary_filter_average(samples_a); }
uint16_t boundary_wire_signal_b() { return boundary_filter_average(samples_b); }

} // namespace mower_fw
