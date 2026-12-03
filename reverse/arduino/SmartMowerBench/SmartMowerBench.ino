#include <Arduino.h>

#include "src/blade_output.h"
#include "src/boundary_wire_input.h"
#include "src/bump_switch_input.h"
#include "src/command_dispatch.h"
#include "src/motor_output.h"
#include "src/mower_state.h"
#include "src/uart_protocol.h"

// VERIFIED: the wireless link is USART3 (PB10 TX / PB11 RX, confirmed via
// FUN_08011718's GPIO_Init calls), not USART1 (PA9/PA10) — which is what
// STM32duino's unqualified `Serial` object defaults to on this board
// variant. FUN_08011718 also confirms the baud literal 0x1c200 = 115200,
// matching this project's existing Serial.begin(115200) call. `Serial3`
// is STM32duino's name for the fixed-pin USART3 HardwareSerial instance.
// See reverse/STM32_DRIVER_PIN_INFERENCE.md.
#define WirelessSerial Serial3

namespace {

mower_fw::FrameReader reader;
mower_fw::MowerState state;
mower_fw::CommandDispatcher dispatcher(state);
mower_fw::WheelTargets last_applied_wheels = {0, 0};
bool last_applied_blade_on = false;
// VERIFIED: FUN_0800b8d8(500) writes the exact RAM address blade_output.h
// documents as the blade's coast-down counter. Confirmed at the top of
// DockApproachPhase::Entry (dock_approach.cpp), called every tick that
// phase runs — see DockApproach::step()'s `blade_stop_requested` out-
// param in dock_approach.h, and blade_output.h for the full evidence and
// a correction: an earlier revision of this file wired this to
// DockApproachEvent::Arrived instead, which was wrong (see both headers).
constexpr uint16_t kDockApproachBladeCoastDownTicks = 500;

void emit_reply(const char* frame, size_t length) {
    WirelessSerial.write(reinterpret_cast<const uint8_t*>(frame), length);
}

} // namespace

void setup() {
    WirelessSerial.begin(115200);
    mower_fw::motor_output_init();
    mower_fw::blade_output_init();
    mower_fw::bump_switch_input_init();
    mower_fw::boundary_wire_input_init();
}

void loop() {
    while (WirelessSerial.available() > 0) {
        const int incoming = WirelessSerial.read();
        if (incoming < 0) {
            break;
        }
        if (reader.push(static_cast<char>(incoming))) {
            dispatcher.dispatch(reader.mark(), reader.body(), reader.body_length(), emit_reply);
        }
    }

    // VERIFIED: bump_flag_a/b (PE10/PE8, debounced) and boundary_signal_a/b
    // (PA1/PC2, 16-sample averaged) are real GPIO/ADC reads — see
    // bump_switch_input.h and boundary_wire_input.h. The exact wire-
    // following thresholds those feed are confirmed decompiled constants
    // (automatic_sequencer.h), but the compass heading and odometer pins
    // remain unidentified (see reverse/STM32_DRIVER_PIN_INFERENCE.md). The
    // real tick rate is also unconfirmed; this calls the sequencer once
    // per loop() iteration.
    mower_fw::bump_switch_input_tick();
    mower_fw::boundary_wire_input_tick();
    mower_fw::AutoTickInputs auto_inputs;
    auto_inputs.bump_inputs.bump_flag_a = mower_fw::bump_switch_bump_flag_a();
    auto_inputs.bump_inputs.bump_flag_b = mower_fw::bump_switch_bump_flag_b();
    auto_inputs.auto_inputs.boundary_signal_a = mower_fw::boundary_wire_signal_a();
    auto_inputs.auto_inputs.boundary_signal_b = mower_fw::boundary_wire_signal_b();
    tick_automatic_mode(state, auto_inputs);
    tick_manual_drive(state);

    // Same caveat as above: return-to-dock navigation (home_bump,
    // dock_approach) runs on the same unwired, "nothing detected" sensor
    // defaults for everything except bump_flag_a/b — notably all-zero
    // zone_thresholds, which DockApproach reads as "zone 6 (Docked)"
    // every tick. See reverse/STM32_DRIVER_PIN_INFERENCE.md.
    mower_fw::ReturnToDockInputs return_inputs;
    return_inputs.bump_flag_a = mower_fw::bump_switch_bump_flag_a();
    return_inputs.bump_flag_b = mower_fw::bump_switch_bump_flag_b();
    bool blade_stop_requested = false;
    const mower_fw::DockApproachEvent dock_event =
        tick_return_to_dock(state, return_inputs, blade_stop_requested);
    if (blade_stop_requested || dock_event == mower_fw::DockApproachEvent::Arrived) {
        // VERIFIED: blade_stop_requested is dock_approach's own confirmed
        // disable signal (see its doc comment above). Arrived also
        // disables the blade in the real firmware (a second, redundant
        // FUN_0800bdc0(1) call there — see dock_approach.cpp), but does
        // NOT re-arm the coast-down, so it's only included here for the
        // state.blade_on bookkeeping, not to request a fresh 500 below.
        state.blade_on = false;
    }

    if (state.wheels.left != last_applied_wheels.left ||
        state.wheels.right != last_applied_wheels.right) {
        mower_fw::motor_output_apply(state.wheels);
        last_applied_wheels = state.wheels;
    }
    // VERIFIED: call blade_output_apply on every tick blade_stop_requested
    // is true (not just on a state.blade_on edge) — the real firmware
    // re-arms its 500-tick counter every such tick too (see
    // blade_output.h), so a single edge-triggered call would cut the
    // blade early relative to the real firmware whenever Entry keeps
    // running for more than ~500 ticks.
    if (state.blade_on != last_applied_blade_on || blade_stop_requested) {
        const uint16_t stop_delay = blade_stop_requested ? kDockApproachBladeCoastDownTicks : 0;
        mower_fw::blade_output_apply(state.blade_on, stop_delay);
        last_applied_blade_on = state.blade_on;
    }
}
