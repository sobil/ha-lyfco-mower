#include "mower_state.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // Areas and schedule days are pre-numbered on construction.
    {
        MowerState state;
        for (uint8_t i = 0; i < 6; ++i) {
            assert(state.areas[i].number == i + 1);
        }
        for (uint8_t i = 0; i < 7; ++i) {
            assert(state.schedules[i].day == i);
        }
        assert(state.activity == Activity::Idle);
    }

    // Y1-Y4 are ignored outside Manual mode.
    {
        MowerState state;
        assert(apply_remote_action(state, '1'));
        tick_manual_drive(state);
        assert(state.wheels.left == 0);
        assert(state.wheels.right == 0);
    }

    // Y6 (manual) then Y1 (forward) ramps both wheels up to full speed
    // over time (FUN_0800d7ec is ticked every cycle, not applied once).
    {
        MowerState state;
        apply_remote_action(state, '6');
        assert(state.activity == Activity::Manual);
        apply_remote_action(state, '1');
        for (int i = 0; i < 1000; ++i) {
            tick_manual_drive(state);
        }
        assert(state.wheels.left == 650);
        assert(state.wheels.right == 650);
    }

    // Y3/Y4 pivot in opposite directions and are TIMED (stop themselves
    // after kManualTurnTicks ticks rather than being held open). Tested
    // independently since steering is shared mixer state and carries over
    // between turns exactly like the real firmware's single RAM slot.
    {
        MowerState state;
        apply_remote_action(state, '6');
        apply_remote_action(state, '3');
        for (int i = 0; i < kManualTurnTicks; ++i) {
            tick_manual_drive(state);
        }
        assert(state.wheels.left < 0);
        assert(state.wheels.right > 0);
    }
    {
        MowerState state;
        apply_remote_action(state, '6');
        apply_remote_action(state, '4');
        for (int i = 0; i < kManualTurnTicks; ++i) {
            tick_manual_drive(state);
        }
        assert(state.wheels.left > 0);
        assert(state.wheels.right < 0);
    }

    // Y0 stops the wheels and releases the blade.
    {
        MowerState state;
        apply_remote_action(state, '6');
        apply_remote_action(state, '1');
        apply_remote_action(state, '8');
        assert(state.blade_on);
        apply_remote_action(state, '0');
        assert(state.activity == Activity::Idle);
        assert(state.wheels.left == 0);
        assert(state.wheels.right == 0);
        assert(!state.blade_on);
    }

    // Y5 and Y7 set Automatic/Returning and stop host-directed wheel targets.
    {
        MowerState state;
        apply_remote_action(state, '5');
        assert(state.activity == Activity::Automatic);
        apply_remote_action(state, '7');
        assert(state.activity == Activity::Returning);
    }

    // Y5 enables the blade, confirmed against the real top-level activity
    // dispatcher (FUN_0800f224, status==4 branch calls FUN_0800bdc0(0)
    // immediately before driving FUN_0800c004/AutomaticSequencer).
    {
        MowerState state;
        assert(!state.blade_on);
        apply_remote_action(state, '5');
        assert(state.blade_on);
    }

    // Y6 and Y7 also release the blade, confirmed against FUN_0800a630's
    // dispatcher (the same source that confirmed Y0's release).
    {
        MowerState state;
        apply_remote_action(state, '6');
        apply_remote_action(state, '8');
        assert(state.blade_on);
        apply_remote_action(state, '6');
        assert(!state.blade_on);

        apply_remote_action(state, '6');
        apply_remote_action(state, '8');
        assert(state.blade_on);
        apply_remote_action(state, '7');
        assert(!state.blade_on);
    }

    // Y8 only toggles the blade in Manual mode, confirmed against
    // FUN_0800a630's status==3 gate.
    {
        MowerState state;
        assert(!state.blade_on);
        apply_remote_action(state, '8');
        assert(!state.blade_on); // ignored outside Manual mode
        apply_remote_action(state, '6');
        apply_remote_action(state, '8');
        assert(state.blade_on);
        apply_remote_action(state, '8');
        assert(!state.blade_on);
    }

    // Unknown digits apply nothing and report failure.
    {
        MowerState state;
        assert(!apply_remote_action(state, '9'));
    }

    // tick_automatic_mode does nothing outside Activity::Automatic.
    {
        MowerState state;
        AutoTickInputs inputs;
        assert(tick_automatic_mode(state, inputs) == -1);
        assert(state.wheels.left == 0 && state.wheels.right == 0);
    }

    // Y5 enters Automatic with a fresh sequencer; ticking it drives the
    // confirmed 350 cruise speed once the auto_sequencer is already in
    // Cruising.
    {
        MowerState state;
        apply_remote_action(state, '5');
        assert(state.activity == Activity::Automatic);
        state.auto_sequencer.phase = AutoPhase::Cruising;
        AutoTickInputs inputs;
        tick_automatic_mode(state, inputs);
        assert(state.wheels.left == 0x15e);
        assert(state.wheels.right == 0x15e);
    }

    // A bump trigger takes over from the automatic sequencer while active,
    // and tick_automatic_mode reports no auto-sequencer notification while
    // it does.
    {
        MowerState state;
        apply_remote_action(state, '5');
        AutoTickInputs inputs;
        inputs.bump_inputs.trigger_a = true;
        inputs.bump_inputs.resume_code = 1;
        inputs.bump_inputs.reverse_rate = 500;
        inputs.bump_inputs.limit_primary = 300;
        const int notify = tick_automatic_mode(state, inputs);
        assert(notify == -1);
        assert(state.bump_sequencer.active);
        assert(state.wheels.left <= 0 && state.wheels.right <= 0);
    }

    // Y7 (return to charger) drives the mixer through dock_approach once
    // home_bump is inactive (the default): a zone classification and
    // ApproachReverse ramp, exactly like DockApproach's own tests.
    {
        MowerState state;
        apply_remote_action(state, '7');
        assert(state.activity == Activity::Returning);
        ReturnToDockInputs inputs;
        inputs.trigger_b = true;
        inputs.zone_thresholds[1] = 5; // a non-docked zone
        inputs.current_zone_threshold = 1;
        inputs.limit = 300;
        inputs.limit_secondary = 300;
        bool blade_stop = false;
        tick_return_to_dock(state, inputs, blade_stop);
        assert(state.dock_approach.phase == DockApproachPhase::ApproachReverse);
        for (int i = 0; i < 100; ++i) {
            tick_return_to_dock(state, inputs, blade_stop);
        }
        assert(state.wheels.left < 0 && state.wheels.right < 0);
    }

    // VERIFIED (reassessment correction): tick_return_to_dock's
    // blade_stop_requested out-param mirrors DockApproach::step()'s own
    // — true while dock_approach processes Entry (see dock_approach_test
    // for the underlying behavior), confirming the wiring threads
    // through MowerState correctly.
    {
        MowerState state;
        apply_remote_action(state, '7');
        ReturnToDockInputs inputs;
        inputs.current_zone_threshold = 0;
        bool blade_stop = false;
        tick_return_to_dock(state, inputs, blade_stop);
        assert(blade_stop);
    }

    // tick_return_to_dock does nothing outside Activity::Returning, and
    // reports no blade-stop request.
    {
        MowerState state;
        ReturnToDockInputs inputs;
        inputs.trigger_a = true;
        bool blade_stop = true; // deliberately pre-set, to confirm it's cleared
        const DockApproachEvent event = tick_return_to_dock(state, inputs, blade_stop);
        assert(event == DockApproachEvent::None);
        assert(!blade_stop);
        assert(state.dock_approach.phase == DockApproachPhase::Entry);
        assert(state.wheels.left == 0 && state.wheels.right == 0);
    }

    return 0;
}
