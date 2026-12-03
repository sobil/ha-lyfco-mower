#pragma once

// Arduino-facing glue for boundary_filter.h: reads PA1 (ADC1 channel 1)
// and PC2 (ADC1 channel 12) via analogRead() and maintains a 16-sample
// software rolling buffer for each, in place of the firmware's TIM-
// triggered continuous ADC1+DMA scan (see boundary_filter.h for the full
// evidence chain). Call `boundary_wire_input_tick()` once per loop()
// iteration; `boundary_signal_a()`/`boundary_signal_b()` return the same
// 16-sample average automatic_sequencer.cpp's AutoSequencerInputs expects.
//
// This project's real ADC scan rate was not established (see
// reverse/STM32_DRIVER_PIN_INFERENCE.md); polling once per loop()
// iteration is this project's own choice, not a decompiled fact, same
// caveat as bump_switch_input.h. STM32duino's analogRead() also defaults
// to a different resolution (commonly 10-bit) than this firmware's 12-bit
// ADC1 reads unless explicitly configured with analogReadResolution(12).

#include "boundary_filter.h"

namespace mower_fw {

void boundary_wire_input_init();

// Samples PA1 and PC2 once and advances each channel's 16-sample window.
// Call once per loop() iteration before reading boundary_signal_a()/
// boundary_signal_b() below.
void boundary_wire_input_tick();

uint16_t boundary_wire_signal_a();
uint16_t boundary_wire_signal_b();

} // namespace mower_fw
