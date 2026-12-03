#pragma once

// Drive-motor GPIO + PWM output, reproducing the exact register-level
// behavior resolved from SmartMowerPlusV3.0.7.AES's literal pool. See
// reverse/STM32_DRIVER_PIN_INFERENCE.md ("VERIFIED: motor driver") for the
// full derivation and reverse/scripts/resolve_dat_symbols.py to reproduce
// the address resolution against the firmware binary.
//
// VERIFIED (resolved peripheral addresses, cross-checked against the
// STM32F103 RM0008 register map):
//   - Motor A: enable PE3, direction PE4, PWM on TIM4 CH4 (PB9, no remap)
//   - Motor B: enable PE2, direction PD4, PWM on TIM4 CH3 (PB8, no remap)
//   - TIM4 PSC=3, ARR=720 (0x2d0); OC3M/OC4M = PWM mode 2 (both channels
//     configured identically, from the same {0x70,1,0,0} struct)
//   - CCR write: raw clamped speed when >= 0; speed+720 when negative, with
//     the direction GPIO set accordingly (FUN_0800bbfc)
//   - Both wheel_mixer entry points feed the SAME pair of RAM slots, so
//     "Motor A" always gets the wheel_mixer's `left` output and "Motor B"
//     always gets `right` (WheelTargets.left -> Motor A, .right -> Motor B)
//   - Direction sign convention confirmed (not just read off one function):
//     comparing multiple automatic-mode phases that are unambiguously
//     forward or reverse by context (FUN_0800c004, FUN_0800cdf4) shows
//     every forward phase uses a non-negative base speed and every
//     backing-away phase uses an explicitly negative one, consistently.
//     Negative = reverse = direction GPIO HIGH; non-negative = forward =
//     direction GPIO LOW, exactly as implemented below.
//
// NOT VERIFIED — bench-check before trusting this module:
//   - which physical side (left/right wheel) Motor A/B actually drives —
//     this is external wiring, not something decoded from firmware logic;
//     the one candidate signal that could have disambiguated it (the
//     odometer read, FUN_0800b8b0) turned out to be a single shared
//     counter, not per-wheel, so there is nothing left to trace in code.
//   - whether CCR *magnitude* is monotonic with speed (the CCxP polarity
//     bit could not be isolated from Ghidra's overlapping bit-shift
//     reconstruction of CCER). A shipped product with an inverted
//     speed/command relationship would not have passed basic testing, so
//     the intuitive mapping is the likely one, but that is plausibility,
//     not a read register value — this module reproduces the firmware's
//     CCR arithmetic verbatim and leaves polarity at the timer's default.
//
// Lift both wheels clear of the ground before the first test.

#include "wheel_mixer.h"

namespace mower_fw {

// Configures GPIOE2/3/4, PD4, and TIM4 CH3/CH4 PWM. Call once from setup().
void motor_output_init();

// Applies wheel_mixer targets to the drive motors. No ramping is applied;
// the firmware ramps in its own periodic update, which this project does
// not reproduce.
void motor_output_apply(WheelTargets targets);

} // namespace mower_fw
