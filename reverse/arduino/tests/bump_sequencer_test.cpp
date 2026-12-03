#include "bump_sequencer.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // Inactive gate: no trigger, not active -> step() returns false and
    // leaves targets untouched.
    {
        MixerState mixer;
        BumpSequencer seq;
        WheelTargets targets = {7, 7};
        const bool running = seq.step(mixer, BumpSequencerInputs{}, targets);
        assert(!running);
        assert(targets.left == 7 && targets.right == 7);
    }

    // trigger_a with resume_code 0 cancels immediately (active stays
    // false), matching the firmware's "unrecognized resume code" branch.
    {
        MixerState mixer;
        BumpSequencer seq;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.resume_code = 0;
        const bool running = seq.step(mixer, in, targets);
        assert(running);
        assert(!seq.active);
    }

    // resume_code 1 enters InitialReverse and ramps toward -limit_primary.
    // reverse_rate must itself be negative to move the ramp that way from
    // a zero start (matching the automatic sequencer's confirmed -150
    // constant for the equivalent ramp; FUN_0800cdf4's own rate here is an
    // unresolved variable, DAT_0800d0d4, not a fixed literal).
    {
        MixerState mixer;
        BumpSequencer seq;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.resume_code = 1;
        in.reverse_rate = -500;
        in.limit_primary = 300;
        in.distance_counter = 0; // never satisfies the exit condition here
        seq.step(mixer, in, targets);
        assert(seq.phase == BumpPhase::InitialReverse);
        assert(targets.left < 0 && targets.right < 0);
    }

    // InitialReverse exits to ContinueReverse once distance_counter backs
    // past -limit_primary.
    {
        MixerState mixer;
        BumpSequencer seq;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.resume_code = 1;
        in.reverse_rate = -2000; // ramp fast so the limit is reached quickly
        in.limit_primary = 50;
        in.distance_counter = -100; // already past the limit
        seq.step(mixer, in, targets);
        assert(seq.phase == BumpPhase::ContinueReverse);
    }

    // ContinueReverse's own literal rates (500 then 400, both positive)
    // ease an already-negative base back toward zero rather than driving
    // it further negative — the clamp only forces positive results to 0,
    // so a positive rate against a value that starts at 0 never moves it,
    // exactly like a real deceleration ramp that only does something once
    // there's existing speed to decelerate from. This block starts the
    // shared mixer base already negative (as InitialReverse would have
    // left it) to exercise that for real, then confirms the tick-100
    // switch to ramping toward +limit_secondary and the eventual stop once
    // distance_counter catches up.
    {
        MixerState mixer;
        mixer.base = -300;
        BumpSequencer seq;
        seq.phase = BumpPhase::ContinueReverse;
        seq.active = true;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.limit_primary = 300;
        in.limit_secondary = 300;
        in.distance_counter = -1000; // never satisfies the stop condition yet
        for (int i = 0; i < 100; ++i) {
            seq.step(mixer, in, targets);
        }
        assert(seq.phase == BumpPhase::ContinueReverse);
        assert(mixer.base > -300); // eased back toward zero, not pinned at the start
        // Now let distance_counter catch up to limit_secondary so the next
        // tick's stop condition fires.
        in.distance_counter = 1000;
        const bool running = seq.step(mixer, in, targets);
        assert(running);
        assert(!seq.active);
        assert(seq.phase == BumpPhase::Inactive);
    }

    // SecondaryReverse (resume_code 5) resets the heading baseline and
    // ramps toward -limit_primary, same as InitialReverse.
    {
        MixerState mixer;
        BumpSequencer seq;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.resume_code = 5;
        in.reverse_rate = 500;
        in.limit_primary = 300;
        in.heading_degrees = 90;
        seq.step(mixer, in, targets);
        assert(seq.phase == BumpPhase::SecondaryReverse);
        assert(seq.heading.baseline_degrees == 90);
        assert(seq.heading.cumulative_degrees == 0);
    }

    // PivotAway (phase 6) sets steering to -100 and that steering persists
    // into the ramp call's own output — the one case where an earlier
    // mixer call's effect is NOT simply overwritten by the next.
    {
        MixerState mixer;
        BumpSequencer seq;
        seq.phase = BumpPhase::PivotAway;
        seq.active = true;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.limit_primary = 0; // keep the ramped base pinned at 0 this tick
        in.heading_degrees = 0;
        seq.step(mixer, in, targets);
        assert(mixer.steering == -100);
        // base is clamped to [0, limit_primary] = [0,0], so the final
        // targets are base(0) +/- steering(-100).
        assert(targets.left == -100);
        assert(targets.right == 100);
    }

    // PivotAway exits and requests resume_code 1 once the tracked heading
    // passes the -35 degree threshold.
    {
        MixerState mixer;
        BumpSequencer seq;
        seq.phase = BumpPhase::PivotAway;
        seq.active = true;
        WheelTargets targets;
        BumpSequencerInputs in;
        in.trigger_a = true;
        in.limit_primary = 100;
        in.heading_degrees = 0;
        seq.step(mixer, in, targets); // establishes baseline via update()
        in.heading_degrees = 40; // heading moved 40 degrees one way
        seq.step(mixer, in, targets);
        assert(!seq.active);
        assert(seq.next_resume_code == 1);
    }

    return 0;
}
