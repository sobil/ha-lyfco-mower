#pragma once

// Arduino-facing glue for bump_debounce.h: polls GPIOE pins 8/9/10/11 once
// per call and maintains a 100-entry software ring buffer in place of the
// firmware's TIM1-triggered DMA capture of GPIOE_IDR (see bump_debounce.h
// for the full evidence chain). Call `bump_switch_input_tick()` once per
// loop() iteration; `bump_flag_a()`/`bump_flag_b()` reflect the same
// majority-vote debounce the real firmware applies before updating
// bump_flag_a/b.
//
// This project's real tick rate for this 100-sample window was not
// established (see reverse/STM32_DRIVER_PIN_INFERENCE.md); polling once
// per loop() iteration is this project's own choice, not a decompiled
// fact, same caveat as the other sensor-input modules.

#include "bump_debounce.h"

namespace mower_fw {

void bump_switch_input_init();

// Samples PE8-PE11 once and advances the debounce window. Call once per
// loop() iteration before reading bump_flag_a()/bump_flag_b() below.
void bump_switch_input_tick();

bool bump_switch_bump_flag_a();
bool bump_switch_bump_flag_b();

} // namespace mower_fw
