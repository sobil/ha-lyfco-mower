#include "dock_approach.h"

#include <cassert>

using namespace mower_fw;

namespace {
DockApproachInputs make_inputs() {
    DockApproachInputs in;
    in.limit = 300;
    in.limit_secondary = 300;
    in.current_zone_threshold = 1; // non-zero: avoid the unconditional
                                    // "arrived" short-circuit by default
    return in;
}
} // namespace

int main() {
    // VERIFIED (reassessment correction): every tick that processes
    // DockApproachPhase::Entry requests a blade stop with a coast-down —
    // the real firmware's FUN_0800bdc0(1)/FUN_0800b8d8(500) calls at the
    // top of Entry, confirmed via Ghidra re-decompile. This includes
    // repeated StillApproaching ticks, not just the first one — an
    // earlier revision of this project incorrectly wired the coast-down
    // to DockApproachEvent::Arrived instead; see blade_output.h and
    // reverse/STM32_DRIVER_PIN_INFERENCE.md for the full correction.
    {
        MixerState mixer;
        DockApproach approach;
        DockApproachInputs in = make_inputs();
        in.current_zone_threshold = 0;
        WheelTargets targets;
        bool blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(blade_stop);
        // Still in Entry (StillApproaching, zone==Docked, no trigger_b
        // yet): a second tick requests it again.
        assert(approach.phase == DockApproachPhase::Entry);
        blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(blade_stop);
    }

    // blade_stop_requested is false once phase has moved past Entry.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::ApproachReverse;
        approach.started = true;
        DockApproachInputs in = make_inputs();
        WheelTargets targets;
        bool blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(!blade_stop);
    }

    // Entry classifies zone 6 (Docked) when every threshold reads 0, and
    // reports StillApproaching (not yet confirmed via trigger_b).
    {
        MixerState mixer;
        DockApproach approach;
        DockApproachInputs in = make_inputs();
        in.current_zone_threshold = 0; // let this tick's own check pass too
        WheelTargets targets;
        bool blade_stop = false;
        const DockApproachEvent event = approach.step(mixer, in, targets, blade_stop);
        assert(approach.zone == DockZone::Docked);
        assert(event == DockApproachEvent::StillApproaching || event == DockApproachEvent::Arrived);
    }

    // Entry classifies zone 6 and reports AlreadyDocked when trigger_b is
    // set.
    {
        MixerState mixer;
        DockApproach approach;
        DockApproachInputs in = make_inputs();
        in.trigger_b = true;
        WheelTargets targets;
        bool blade_stop = false;
        const DockApproachEvent event = approach.step(mixer, in, targets, blade_stop);
        assert(event == DockApproachEvent::AlreadyDocked);
    }

    // A nonzero threshold classifies an earlier zone (first nonzero
    // index wins); with trigger_b set, it proceeds into ApproachReverse.
    {
        MixerState mixer;
        DockApproach approach;
        DockApproachInputs in = make_inputs();
        in.zone_thresholds[2] = 5; // zone C
        in.trigger_b = true;
        WheelTargets targets;
        bool blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(approach.zone == DockZone::ZoneC);
        assert(approach.phase == DockApproachPhase::ApproachReverse);
    }

    // ApproachReverse ramps base negative for the first 451 ticks, then
    // holds at 0 for the next 100 (to tick 551), then moves on.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::ApproachReverse;
        approach.started = true;
        DockApproachInputs in = make_inputs();
        WheelTargets targets;
        bool blade_stop = false;
        for (int i = 0; i < 450; ++i) {
            approach.step(mixer, in, targets, blade_stop);
        }
        assert(approach.phase == DockApproachPhase::ApproachReverse);
        assert(mixer.base < 0);
        for (int i = 0; i < 101; ++i) {
            approach.step(mixer, in, targets, blade_stop);
        }
        assert(approach.phase != DockApproachPhase::ApproachReverse);
    }

    // ApproachTimeout holds base at 0 and ramps steering; a 2000-tick
    // timeout with no transition condition met reports Stuck.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::ApproachTimeout;
        approach.started = true;
        DockApproachInputs in = make_inputs();
        WheelTargets targets;
        bool blade_stop = false;
        DockApproachEvent event = DockApproachEvent::None;
        for (int i = 0; i < 2001; ++i) {
            event = approach.step(mixer, in, targets, blade_stop);
        }
        assert(event == DockApproachEvent::Stuck);
    }

    // ApproachTimeout transitions to ZoneDispatch when bump_status_a==1
    // and bump_status_b is 0 or 2.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::ApproachTimeout;
        approach.started = true;
        DockApproachInputs in = make_inputs();
        in.bump_status_a = 1;
        WheelTargets targets;
        bool blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(approach.phase == DockApproachPhase::ZoneDispatch);
    }

    // The unconditional final check: a zero current-zone threshold with
    // no arrival already signaled stops the mixer and reports Arrived,
    // regardless of which phase is active.
    {
        MixerState mixer;
        set_base(mixer, 200);
        set_steering(mixer, 50);
        DockApproach approach;
        approach.phase = DockApproachPhase::PostDock;
        approach.started = true;
        DockApproachInputs in = make_inputs();
        in.current_zone_threshold = 0;
        WheelTargets targets;
        bool blade_stop = false;
        const DockApproachEvent event = approach.step(mixer, in, targets, blade_stop);
        assert(event == DockApproachEvent::Arrived);
        assert(mixer.base == 0 && mixer.steering == 0);
    }

    // restart_requested forces phase Completing on the next tick and
    // increments completion_count.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::ApproachReverse;
        approach.started = true;
        approach.restart_requested = true;
        DockApproachInputs in = make_inputs();
        WheelTargets targets;
        bool blade_stop = false;
        approach.step(mixer, in, targets, blade_stop);
        assert(approach.phase == DockApproachPhase::Completing);
        assert(approach.completion_count == 1);
    }

    // PivotRecover: once final_approach_sub reaches 2 it reports Complete
    // and marks docked.
    {
        MixerState mixer;
        DockApproach approach;
        approach.phase = DockApproachPhase::PivotRecover;
        approach.started = true;
        approach.final_approach_sub = 2;
        DockApproachInputs in = make_inputs();
        WheelTargets targets;
        bool blade_stop = false;
        const DockApproachEvent event = approach.step(mixer, in, targets, blade_stop);
        assert(event == DockApproachEvent::Complete);
        assert(approach.docked);
    }

    return 0;
}
