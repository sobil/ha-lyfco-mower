#include "automatic_sequencer.h"

#include <cassert>

using namespace mower_fw;

namespace {

AutoSequencerInputs idle_inputs() {
    return AutoSequencerInputs{};
}

} // namespace

int main() {
    // Entry: stays put and reports notify_code 1 every tick until
    // triggered.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        AutoEvent event;
        int notify = -1;
        const auto targets = seq.step(mixer, idle_inputs(), event, notify);
        assert(targets.left == 0 && targets.right == 0);
        assert(event == AutoEvent::Notify);
        assert(notify == 1);
        assert(seq.phase == AutoPhase::Entry);
    }

    // start_requested moves Entry -> Searching with no notification.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.start_requested = true;
        seq.step(mixer, in, event, notify);
        assert(event == AutoEvent::None);
        assert(seq.phase == AutoPhase::Searching);
    }

    // Searching: both boundary signals above threshold for > 500 ticks,
    // with a schedule still active, raises notify_code 2 and stays in
    // Searching (not Reversing).
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Searching;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.boundary_signal_a = 0x47f;
        in.boundary_signal_b = 0xb47;
        for (int i = 0; i <= 500; ++i) {
            seq.step(mixer, in, event, notify);
        }
        assert(event == AutoEvent::Notify);
        assert(notify == 2);
        assert(seq.phase == AutoPhase::Searching);
    }

    // Same, but with schedule_exhausted: transitions straight to
    // Reversing with no notification.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Searching;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.boundary_signal_a = 0x47f;
        in.boundary_signal_b = 0xb47;
        in.schedule_exhausted = true;
        for (int i = 0; i <= 500; ++i) {
            seq.step(mixer, in, event, notify);
        }
        assert(seq.phase == AutoPhase::Reversing);
    }

    // abort_requested held for > 20 ticks in Searching forces Cruising.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Searching;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.abort_requested = true;
        for (int i = 0; i <= 20; ++i) {
            seq.step(mixer, in, event, notify);
        }
        assert(seq.phase == AutoPhase::Cruising);
    }

    // Cruising drives at the confirmed 350 (0x15e) cruise speed.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Cruising;
        AutoEvent event;
        int notify = -1;
        const auto targets = seq.step(mixer, idle_inputs(), event, notify);
        assert(targets.left == 0x15e);
        assert(targets.right == 0x15e);
    }

    // Cruising for > 600 ticks raises the stuck notification (code 5).
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Cruising;
        AutoEvent event;
        int notify = -1;
        for (int i = 0; i <= 600; ++i) {
            seq.step(mixer, idle_inputs(), event, notify);
        }
        assert(event == AutoEvent::Notify);
        assert(notify == 5);
    }

    // Reversing ramps toward -limit and switches to Pausing after 35
    // ticks, stopped.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Reversing;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.reverse_limit = 200;
        WheelTargets last = {0, 0};
        for (int i = 0; i <= 35; ++i) {
            last = seq.step(mixer, in, event, notify);
        }
        assert(seq.phase == AutoPhase::Pausing);
        assert(last.left == 0 && last.right == 0);
    }

    // Reversing's ramp never exceeds the supplied limit.
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Reversing;
        AutoEvent event;
        int notify = -1;
        AutoSequencerInputs in = idle_inputs();
        in.reverse_limit = 50;
        for (int i = 0; i < 20; ++i) {
            const auto targets = seq.step(mixer, in, event, notify);
            assert(targets.left >= -50 && targets.right >= -50);
        }
    }

    // Pausing for > 500 ticks notifies code 0 (idle).
    {
        MixerState mixer;
        AutomaticSequencer seq;
        seq.phase = AutoPhase::Pausing;
        AutoEvent event;
        int notify = -1;
        for (int i = 0; i <= 500; ++i) {
            seq.step(mixer, idle_inputs(), event, notify);
        }
        assert(event == AutoEvent::Notify);
        assert(notify == 0);
    }

    return 0;
}
