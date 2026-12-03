#include "home_bump_recovery.h"

#include <cassert>

using namespace mower_fw;

int main() {
    // Entry gate: resume_code 2 with trigger_a enters Reverse.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 2;
        in.trigger_a = true;
        in.limit = 300;
        in.limit_secondary = 300;
        WheelTargets targets;
        const bool active = r.step(mixer, in, targets);
        assert(active);
        assert(r.phase == HomeBumpPhase::Reverse);
    }

    // resume_code 5 enters ReverseAgain directly.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 5;
        in.trigger_b = true;
        in.limit = 300;
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::ReverseAgain);
    }

    // resume_code 10 with trigger_a enters SearchA; with trigger_b (and
    // no trigger_a) enters SearchB.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 10;
        in.trigger_a = true;
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::SearchA);
    }
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 10;
        in.trigger_b = true;
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::SearchB);
    }

    // No matching resume_code/trigger combination: stays inactive.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        WheelTargets targets;
        const bool active = r.step(mixer, in, targets);
        assert(!active);
        assert(r.phase == HomeBumpPhase::Inactive);
    }

    // Reverse ramps base negative until distance_counter crosses -limit,
    // then CASCADES into ReverseContinue in the same tick (plain `if`
    // chain, not a switch) — confirmed by checking tick_in_phase is
    // already 1 (ReverseContinue's own increment ran this same step()).
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 2;
        in.trigger_a = true;
        in.limit = 10; // small limit: distance_counter <= -10 trips immediately
        in.distance_counter = -20;
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::ReverseContinue);
        assert(r.tick_in_phase == 1); // ReverseContinue's ++tick_in_phase also ran
    }

    // ReverseAgain -> ReverseWithRotationTracking -> PivotContinue ->
    // PivotAway -> (exit, next_resume_code == 2) chain, driven entirely
    // by distance_counter/tick thresholds.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        HomeBumpRecoveryInputs in;
        in.resume_code = 5;
        in.trigger_a = true;
        in.limit = 300;
        in.distance_counter = -400; // immediately satisfies ReverseAgain's exit
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::ReverseWithRotationTracking);

        // Run past the 350-tick rotation-tracking timeout.
        for (int i = 0; i < 351; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::PivotContinue);
        in.trigger_a = false; // avoid PivotAway bouncing straight back to Reverse

        // Run past the 200-tick pivot-continue timeout.
        for (int i = 0; i < 201; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::PivotAway);
        assert(mixer.steering == 0x96); // kPivotAwaySteering, set (not ramped)

        // bump_flag_a trips PivotAway's exit condition.
        in.bump_flag_a = true;
        const bool active = r.step(mixer, in, targets);
        assert(!active);
        assert(r.phase == HomeBumpPhase::Inactive);
        assert(r.next_resume_code == 2);
        assert(mixer.steering == 0); // reset on exit
    }

    // PivotAway's heading-threshold exit (no bump flag, heading alone).
    {
        MixerState mixer;
        HomeBumpRecovery r;
        r.phase = HomeBumpPhase::PivotAway;
        r.active = true;
        r.heading.reset(40);
        HomeBumpRecoveryInputs in;
        in.limit = 300;
        // Move the heading further than the +35 degree threshold.
        in.heading_degrees = 0; // baseline(40) - 0 = +40 degrees of rotation
        WheelTargets targets;
        const bool active = r.step(mixer, in, targets);
        assert(!active);
    }

    // Reacquire track: SearchA -> CreepA after kSearchTicks(100), then
    // -> PivotA after kCreepTicks(100) more (no early bump exit).
    {
        MixerState mixer;
        HomeBumpRecovery r;
        r.phase = HomeBumpPhase::SearchA;
        r.active = true;
        HomeBumpRecoveryInputs in;
        in.limit = 300;
        WheelTargets targets;
        for (int i = 0; i < 100; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::CreepA);
        for (int i = 0; i < 101; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::PivotA);
    }

    // A bump flag seen during SearchA marks reacquire_pending_exit, which
    // accelerates CreepA's handoff to PivotA (300 ticks, or 200 if a bump
    // flag is still set, instead of the normal 100-tick timeout). The
    // bump flag also nudges steering while creeping, independent of that.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        r.phase = HomeBumpPhase::SearchA;
        r.active = true;
        HomeBumpRecoveryInputs in;
        in.limit = 300;
        in.bump_flag_a = true;
        WheelTargets targets;
        r.step(mixer, in, targets);
        assert(r.reacquire_pending_exit); // SearchA's bump_flag_a check set it

        for (int i = 0; i < 99; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::CreepA);

        r.step(mixer, in, targets); // first real CreepA tick
        assert(mixer.steering == -100); // bump_flag_a nudges steering while creeping

        for (int i = 0; i < 199; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::CreepA); // not yet at the 200-tick accelerated threshold
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::PivotA); // tripped at 200 ticks since bump flags are still set
    }

    // PivotA hands off directly to CreepB when trigger_b fires before the
    // 600-tick creep_ticks limit (wire-following correction).
    {
        MixerState mixer;
        HomeBumpRecovery r;
        r.phase = HomeBumpPhase::SearchA;
        r.active = true;
        HomeBumpRecoveryInputs in;
        in.limit = 300;
        WheelTargets targets;
        for (int i = 0; i < 201; ++i) {
            r.step(mixer, in, targets);
        }
        assert(r.phase == HomeBumpPhase::PivotA);
        in.trigger_b = true;
        r.step(mixer, in, targets);
        assert(r.phase == HomeBumpPhase::CreepB);
    }

    // Pause returns to Inactive after kPauseTimeoutTicks(200) with no
    // trigger.
    {
        MixerState mixer;
        HomeBumpRecovery r;
        r.phase = HomeBumpPhase::Pause;
        r.active = true;
        HomeBumpRecoveryInputs in;
        in.pause_limit = 300;
        WheelTargets targets;
        bool active = true;
        for (int i = 0; i < 201; ++i) {
            active = r.step(mixer, in, targets);
        }
        assert(!active);
        assert(r.phase == HomeBumpPhase::Inactive);
    }

    return 0;
}
