#include "home_wire_sequencer.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // Inactive stays inactive with no trigger.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        WheelTargets targets;
        bool bump = true;
        const bool active = seq.step(mixer, in, targets, bump);
        assert(!active);
        assert(seq.phase == HomeWirePhase::Inactive);
        assert(!bump);
    }

    // trigger_a enters SearchA; after kSearchTicks(100) ticks it moves to
    // CreepA and starts requesting bump checks.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        in.trigger_a = true;
        in.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 101; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::CreepA);
        assert(bump); // CreepA requests the bump check every tick
    }

    // trigger_b takes SearchB instead, mirroring SearchA.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        in.trigger_b = true;
        in.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 101; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::CreepB);
    }

    // CreepA ramps base negative (backing toward the dock); after 100
    // ticks it moves into PivotA and resets the heading tracker.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        in.trigger_a = true;
        in.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 101; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::CreepA);
        assert(mixer.base < 0);
        for (int i = 0; i < 100; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::PivotA);
        assert(seq.heading.cumulative_degrees == 0);
    }

    // PivotA turns steering one way; its mirror PivotB turns the other.
    {
        MixerState mixer_a;
        HomeWireSequencer seq_a;
        HomeWireSequencerInputs in_a;
        in_a.trigger_a = true;
        in_a.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 201; ++i) {
            seq_a.step(mixer_a, in_a, targets, bump);
        }
        assert(seq_a.phase == HomeWirePhase::PivotA);
        in_a.trigger_a = false; // avoid bouncing straight back to CreepA
        for (int i = 0; i < 50; ++i) {
            seq_a.step(mixer_a, in_a, targets, bump);
        }
        assert(mixer_a.steering > 0);

        MixerState mixer_b;
        HomeWireSequencer seq_b;
        HomeWireSequencerInputs in_b;
        in_b.trigger_b = true;
        in_b.limit = 300;
        for (int i = 0; i < 201; ++i) {
            seq_b.step(mixer_b, in_b, targets, bump);
        }
        assert(seq_b.phase == HomeWirePhase::PivotB);
        in_b.trigger_b = false;
        for (int i = 0; i < 50; ++i) {
            seq_b.step(mixer_b, in_b, targets, bump);
        }
        assert(mixer_b.steering < 0);
    }

    // PivotA hands off directly to CreepB if trigger_b fires before
    // creep_ticks reaches 600 (wire-following correction, not a full
    // Pause round-trip).
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        in.trigger_a = true;
        in.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 201; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::PivotA);
        in.trigger_a = false;
        in.trigger_b = true;
        seq.step(mixer, in, targets, bump);
        assert(seq.phase == HomeWirePhase::CreepB);
    }

    // PivotA times out after kPivotTimeoutTicks(1000) ticks (no heading
    // trip, no handoff trigger) and moves to Pause.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        HomeWireSequencerInputs in;
        in.trigger_a = true;
        in.limit = 300;
        WheelTargets targets;
        bool bump = false;
        for (int i = 0; i < 201; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::PivotA);
        in.trigger_a = false; // stop re-triggering CreepA via the handoff path
        for (int i = 0; i < 1001; ++i) {
            seq.step(mixer, in, targets, bump);
        }
        assert(seq.phase == HomeWirePhase::Pause);
    }

    // Pause re-enters SearchA/SearchB after kPauseSearchTicks(100), or
    // goes fully Inactive after kPauseTimeoutTicks(200) with no trigger.
    {
        MixerState mixer;
        HomeWireSequencer seq;
        seq.phase = HomeWirePhase::Pause;
        HomeWireSequencerInputs in;
        in.pause_limit = 300;
        WheelTargets targets;
        bool bump = true;
        bool active = true;
        for (int i = 0; i < 201; ++i) {
            active = seq.step(mixer, in, targets, bump);
        }
        assert(!active);
        assert(seq.phase == HomeWirePhase::Inactive);
        assert(!bump); // Pause never requests a bump check
    }

    return 0;
}
