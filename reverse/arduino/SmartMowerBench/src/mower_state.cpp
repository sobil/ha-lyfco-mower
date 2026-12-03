#include "mower_state.h"

namespace mower_fw {

MowerState::MowerState() {
    for (uint8_t i = 0; i < 6; ++i) {
        areas[i].number = static_cast<uint8_t>(i + 1);
    }
    for (uint8_t i = 0; i < 7; ++i) {
        schedules[i].day = i;
    }
}

bool apply_remote_action(MowerState& state, char digit) {
    switch (digit) {
        case '0': // stop/pause
            state.activity = Activity::Idle;
            state.wheels = WheelTargets{0, 0};
            state.blade_on = false;
            return true;
        case '1': // forward
            if (state.activity == Activity::Manual) {
                state.manual_drive.apply_action_code(1);
            }
            return true;
        case '2': // reverse
            if (state.activity == Activity::Manual) {
                state.manual_drive.apply_action_code(2);
            }
            return true;
        case '3': // left (timed pivot turn, confirmed: FUN_0800d7ec state 3,
                   // a 200-tick steering ramp that stops itself, not a
                   // held-while-pressed turn)
            if (state.activity == Activity::Manual) {
                state.manual_drive.apply_action_code(3);
            }
            return true;
        case '4': // right (timed pivot turn, mirror of Y3)
            if (state.activity == Activity::Manual) {
                state.manual_drive.apply_action_code(4);
            }
            return true;
        case '5': // automatic mowing — confirmed enables the blade: the
                  // real top-level activity dispatcher (traced this
                  // session, see reverse/STM32_DRIVER_PIN_INFERENCE.md)
                  // calls FUN_0800bdc0(0) immediately before driving
                  // FUN_0800c004 (this project's AutomaticSequencer).
            state.activity = Activity::Automatic;
            state.wheels = WheelTargets{0, 0};
            state.auto_sequencer = AutomaticSequencer{};
            state.blade_on = true;
            return true;
        case '6': // manual mode — confirmed releases the blade (FUN_0800a630)
            state.activity = Activity::Manual;
            state.wheels = WheelTargets{0, 0};
            state.blade_on = false;
            return true;
        case '7': // return to charger — confirmed releases the blade (FUN_0800a630)
            state.activity = Activity::Returning;
            state.wheels = WheelTargets{0, 0};
            state.blade_on = false;
            return true;
        case '8': // toggle cutting blade — confirmed gated to Manual mode:
                  // FUN_0800a630 only applies Y8 while a status byte reads 3
                  // (the same value Y6/manual entry sets).
            if (state.activity == Activity::Manual) {
                state.blade_on = !state.blade_on;
            }
            return true;
        default:
            return false;
    }
}

int tick_automatic_mode(MowerState& state, const AutoTickInputs& inputs) {
    if (state.activity != Activity::Automatic) {
        return -1;
    }

    WheelTargets targets;
    const bool bump_running = state.bump_sequencer.active ||
        inputs.bump_inputs.trigger_a || inputs.bump_inputs.trigger_b;
    if (bump_running && state.bump_sequencer.step(state.mixer, inputs.bump_inputs, targets)) {
        state.wheels = targets;
        return -1;
    }

    AutoEvent event;
    int notify_code = -1;
    targets = state.auto_sequencer.step(state.mixer, inputs.auto_inputs, event, notify_code);
    state.wheels = targets;
    return event == AutoEvent::Notify ? notify_code : -1;
}

void tick_manual_drive(MowerState& state) {
    if (state.activity != Activity::Manual) {
        return;
    }
    state.wheels = state.manual_drive.tick(state.mixer, /*suppressed=*/false);
}

DockApproachEvent tick_return_to_dock(MowerState& state, const ReturnToDockInputs& inputs,
                                       bool& blade_stop_requested) {
    blade_stop_requested = false;
    if (state.activity != Activity::Returning) {
        return DockApproachEvent::None;
    }

    HomeBumpRecoveryInputs bump_in;
    bump_in.resume_code = state.home_bump.next_resume_code;
    bump_in.trigger_a = inputs.trigger_a;
    bump_in.trigger_b = inputs.trigger_b;
    bump_in.bump_flag_a = inputs.bump_flag_a;
    bump_in.bump_flag_b = inputs.bump_flag_b;
    bump_in.distance_counter = inputs.distance_counter;
    bump_in.limit = inputs.limit;
    bump_in.limit_secondary = inputs.limit_secondary;
    bump_in.pause_limit = inputs.pause_limit;
    bump_in.heading_degrees = inputs.heading_degrees;

    WheelTargets targets;
    if (state.home_bump.step(state.mixer, bump_in, targets)) {
        state.wheels = targets;
        return DockApproachEvent::None;
    }

    DockApproachInputs dock_in;
    dock_in.trigger_a = inputs.trigger_a;
    dock_in.trigger_b = inputs.trigger_b;
    dock_in.bump_status_a = inputs.bump_status_a;
    dock_in.bump_status_b = inputs.bump_status_b;
    dock_in.distance_counter = inputs.distance_counter;
    dock_in.boundary_signal_b = inputs.boundary_signal_b;
    dock_in.limit = inputs.limit;
    dock_in.limit_secondary = inputs.limit_secondary;
    dock_in.heading_degrees = inputs.heading_degrees;
    for (int i = 0; i < 6; ++i) {
        dock_in.zone_thresholds[i] = inputs.zone_thresholds[i];
    }
    dock_in.current_zone_threshold = inputs.current_zone_threshold;

    const DockApproachEvent event = state.dock_approach.step(state.mixer, dock_in, targets, blade_stop_requested);
    state.wheels = targets;
    return event;
}

} // namespace mower_fw
