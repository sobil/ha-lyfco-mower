#pragma once

// Dock-arrival/proximity-classification state machine, reconstructed from
// FUN_0800dd3c — the part of the return-to-dock orchestrator beyond its
// unconditional call to FUN_0800ea34 (already covered by
// home_bump_recovery.h). Every one of its ~50 RAM addresses was resolved
// and cross-checked for aliasing (the same technique that corrected this
// project's earlier "lower confidence" call on home_bump_recovery/
// home_wire_sequencer); none of them are ambiguous. What remains
// genuinely unconfirmed is physical, not structural:
//
//   - The 6 `ushort` fields this function reads to classify the mower's
//     position into one of 7 "zones" (ZoneA..ZoneF, Docked) are entirely
//     unidentified sensors — exposed below as `zone_thresholds[6]`,
//     exactly like this project exposes AutomaticSequencer's boundary
//     signals without claiming a specific GPIO.
//   - `bump_status_a`/`bump_status_b` are NOT booleans in the original —
//     several comparisons check for specific values 1 or 2 of the same
//     byte, not just "nonzero" — so they are modeled here as small
//     integer codes, unlike HomeBumpRecovery's simpler boolean
//     bump_flag_a/bump_flag_b (a different RAM byte's simpler usage
//     pattern in that function, not an inconsistency between the two).
//   - State 0xd's indirect function-pointer call
//     (`(*(code*)*DAT_0800ea04)(...)`) targets a RAM slot whose contents
//     are set elsewhere at runtime — unresolvable by static analysis.
//     Modeled as an opaque `DockApproachEvent::Complete` notification,
//     the same pattern this project already uses for AutomaticSequencer's
//     FUN_0800f528 calls.
//
// Phase structure and every tick/distance/heading threshold below are
// decompiled facts. See reverse/STM32_DRIVER_PIN_INFERENCE.md for the
// full derivation and the address-resolution table.

#include "wheel_ramp.h"

namespace mower_fw {

enum class DockApproachPhase : uint8_t {
    Entry = 0,
    ApproachReverse = 1,
    ApproachPivot = 2,
    ApproachCreep = 3,
    ApproachTimeout = 4,
    ZoneDispatch = 5,      // DAT_0800e150+1 stays 5; sub-state in zone_sub_phase
    ZoneSettle = 6,
    ZonePivotBack = 7,
    ZonePivotForward = 8,  // DAT_0800e9c4+1 == 9 in the decompile; see note below
    FinalApproach = 9,
    PostDock = 0xa,
    PostDockHold = 0xb,
    PivotRecover = 0xc,
    Completing = 0xd,
};

enum class DockZone : uint8_t {
    ZoneA = 0,
    ZoneB = 1,
    ZoneC = 2,
    ZoneD = 3,
    ZoneE = 4,
    ZoneF = 5,
    Docked = 6, // every zone_thresholds[] entry read 0
};

enum class DockApproachEvent : uint8_t {
    None,
    AlreadyDocked,     // FUN_0800f528(0): zone 6, trigger_b/flag set
    StillApproaching,  // FUN_0800f528(1): zone 6, not yet confirmed
    Stuck,             // FUN_0800f528(5): a 2000/4000-tick timeout fired
    Arrived,           // FUN_0800f528(4): the final per-tick arrival check
    Complete,          // FUN_0800f528(5) + the unresolved indirect callback
                       // at the end of state 0xd ("docking fully finished")
};

struct DockApproachInputs {
    // DAT_0800e15c+0xc/0xe/0x10/0x12/0x14/0x16: six zone-classification
    // thresholds, checked in order, first nonzero wins (see DockZone).
    // Physical sensor unidentified.
    uint16_t zone_thresholds[6] = {0, 0, 0, 0, 0, 0};
    // DAT_0800e15c+0x28 + zone*2: the CURRENT zone's own threshold,
    // re-read every tick by the unconditional final arrival check. In
    // practice this is zone_thresholds[zone] for zone < 6, and some
    // separate "docked zone" threshold for zone == Docked; exposed
    // directly since the array layout is only inferred, not confirmed.
    uint16_t current_zone_threshold = 0;
    // DAT_0800e168 bit 0 / bit 1 (trigger_a/trigger_b): the SAME shared
    // trigger register as HomeWireSequencer/HomeBumpRecovery, resolved to
    // RAM 0x200000bf. VERIFIED source: FUN_08001ff0, a composite heading-
    // drift/boundary-threshold function, NOT raw switches — see
    // bump_sequencer.h and reverse/STM32_DRIVER_PIN_INFERENCE.md.
    bool trigger_a = false;
    bool trigger_b = false;
    // DAT_0800e174: NOT a boolean pair in the original — several checks
    // compare for the specific value 1 or 2, not just "set". Modeled as
    // small integer codes (0 = clear).
    uint8_t bump_status_a = 0;
    uint8_t bump_status_b = 0;
    // FUN_0800b8b0(): the same shared tick/distance counter
    // BumpSequencer/HomeBumpRecovery already expose as `distance_counter`.
    int distance_counter = 0;
    // DAT_0800e9ec+4 (DAT_0800c2d0+8 in AutomaticSequencer — the SAME
    // boundary-signal struct): compared against 0x3e9 (1001).
    uint16_t boundary_signal_b = 0;
    // DAT_0800e160/e5a0/e9d0: the ramp "limit" used throughout.
    int16_t limit = 0;
    // DAT_0800e180/e5b8/e9e8/ea30: the secondary limit (same RAM slot as
    // ManualDriveDispatcher's/HomeWireSequencer's own "limit"/
    // "pause_limit" — heavily shared across this firmware).
    int16_t limit_secondary = 0;
    // Current compass heading in degrees [0, 360); see HeadingTracker.
    int16_t heading_degrees = 0;
};

struct DockApproach {
    DockApproachPhase phase = DockApproachPhase::Entry;
    bool started = false;        // DAT_0800e140
    uint16_t tick1 = 0;           // DAT_0800e154 / DAT_0800e594 / DAT_0800e9cc
    uint16_t tick2 = 0;           // DAT_0800e158 / DAT_0800e59c / DAT_0800e9bc
    DockZone zone = DockZone::ZoneA; // DAT_0800e15c+10
    bool docked_notice = false;   // DAT_0800e144 / DAT_0800e9e4
    bool restart_requested = false; // DAT_0800e148 / DAT_0800ea08: forces
                                     // phase Completing on the next tick
    uint8_t completion_count = 0; // DAT_0800e14c: how many times a forced
                                   // restart has happened
    uint8_t pending_handoff_code = 0; // DAT_0800e16c: NOT boolean in the
                                   // original (compared against both 0
                                   // and 1 explicitly) — kept as the raw
                                   // byte rather than reinterpreted.
    uint8_t zone_sub_phase = 0;   // DAT_0800e598+1 (phases 5-8's own
                                   // sub-dispatch, values 4/5/6/7/8)
    uint8_t track_state = 0;      // DAT_0800e190 / DAT_0800e5a8
    uint16_t pivot_hold_ticks = 0; // DAT_0800e184
    uint8_t final_approach_sub = 0; // DAT_0800e9cc while phase ==
                                     // FinalApproach (9): 0-3
    uint8_t arrival_signaled = 0;   // DAT_0800e9dc; also DAT_0800e164 in
                                     // Entry, where it's compared against
                                     // the literal 1 specifically (`!= 1`)
                                     // as well as plain zero/nonzero —
                                     // kept as a byte-exact uint8_t here,
                                     // not reinterpreted as a plain bool.
    bool docked = false;           // DAT_0800ea00
    int16_t track_accumulator = 0; // DAT_0800e9f0, clamped +/-1000
    HeadingTracker heading;        // DAT_0800e17c / DAT_0800e5b0 / DAT_0800e9c8
    RampAccumulator base_ramp;
    RampAccumulator steering_ramp;

    // Advances the dock approach by one tick. Returns the event this tick
    // raised (DockApproachEvent::None most ticks). The caller should
    // treat `Complete` as "stop calling this and consider the mower
    // docked" (the real firmware would route this to a connector/charger
    // handler this project has no evidence for).
    //
    // `blade_stop_requested` is set true whenever this tick processes
    // DockApproachPhase::Entry (every tick phase stays Entry, not just
    // once) — VERIFIED: the real firmware unconditionally calls
    // FUN_0800bdc0(1) (blade disable) and FUN_0800b8d8(500) (the blade's
    // confirmed 500-tick coast-down counter, see blade_output.h) at the
    // very top of Entry's body, before any of its AlreadyDocked/
    // StillApproaching/fall-through branches. The caller should apply an
    // immediate blade_on=false with a 500-tick coast-down whenever this
    // is true, and leave the blade alone otherwise — this is NOT the
    // same as `DockApproachEvent::Arrived` (an earlier revision of this
    // project wired the coast-down to that event instead, which was
    // wrong: Arrived fires once, much later, in FinalApproach — Entry
    // fires on every tick of the approach, including repeated
    // StillApproaching ticks, which is why the real firmware keeps
    // re-arming the same 500-tick counter until the phase moves on).
    DockApproachEvent step(MixerState& mixer, const DockApproachInputs& in, WheelTargets& targets,
                           bool& blade_stop_requested);
};

} // namespace mower_fw
