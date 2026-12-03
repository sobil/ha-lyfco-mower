#pragma once

// Mower-side activity model for the Y0-Y8 remote commands. The command set
// and its meanings come from the confirmed APK mapping in
// reverse/egrobot-6.1.1-command-map.md (Y1 forward, Y2 reverse, Y3 left,
// Y4 right, Y5 automatic, Y6 manual, Y7 home, Y8 blade toggle, Y0 stop).
//
// What Idle/Manual/Automatic/Returning mean, and that manual driving only
// applies in Manual mode, remains this project's policy, not a decompiled
// fact. Several things below ARE now confirmed against decompiled
// dispatchers rather than inferred: Y0/Y6/Y7 release the blade and Y8 is
// only accepted while in Manual mode (both via FUN_0800a630); Y5 enables
// the blade (via the real top-level activity dispatcher, FUN_0800f224,
// traced this session — see reverse/STM32_DRIVER_PIN_INFERENCE.md). That
// same dispatcher also confirms this project's activity names against
// its own internal status-byte values (0=boot-default, 1=unidentified,
// 2=Returning, 3=Manual, 4=Automatic, 5=Idle/stop) and that it calls
// exactly the sequencers this project already implements
// (FUN_0800c004/auto_sequencer, FUN_0800d7ec/manual_drive,
// FUN_0800dd3c/dock_approach) — but at a tick rate this project cannot
// reproduce exactly: the firmware appears to decimate dock_approach's
// calls behind an outer counter rather than running it every tick, which
// this project's tick_return_to_dock does not reproduce. See
// reverse/STM32_DRIVER_PIN_INFERENCE.md.

#include "wheel_mixer.h"
#include "wheel_ramp.h"
#include "automatic_sequencer.h"
#include "bump_sequencer.h"
#include "manual_drive.h"
#include "home_bump_recovery.h"
#include "dock_approach.h"
#include "mower_status.h"

namespace mower_fw {

enum class Activity : uint8_t {
    Idle,
    Manual,
    Automatic,
    Returning,
};

struct MowerState {
    MowerState();

    Activity activity = Activity::Idle;
    // VERIFIED hardware mapping (blade_output.h): true drives GPIOD pin 3
    // (PD3) HIGH, spinning the blade. Toggled by Y8; cleared by Y0/Y6/Y7
    // in apply_remote_action, matching FUN_0800a630's confirmed dispatcher
    // behavior. See reverse/STM32_DRIVER_PIN_INFERENCE.md.
    bool blade_on = false;
    WheelTargets wheels = {0, 0};

    MowerConfig config;
    MowerArea areas[6];
    MowerSchedule schedules[7];
    MowerTelemetry telemetry;
    MowerClock clock;

    // Shared sticky mixer state, the two automatic-mode sequencers
    // (automatic_sequencer.h, bump_sequencer.h), and the real manual-drive
    // dispatcher (manual_drive.h, confirmed from the decompiled firmware —
    // see its header for why this project's earlier "no manual-steering
    // consumer was found" conclusion was wrong). tick_automatic_mode()
    // drives the mixer via the sequencers in Activity::Automatic;
    // tick_manual_drive() drives it via manual_drive in Activity::Manual.
    MixerState mixer;
    AutomaticSequencer auto_sequencer;
    BumpSequencer bump_sequencer;
    ManualDriveDispatcher manual_drive;

    // Return-to-dock navigation (FUN_0800dd3c calling FUN_0800ea34
    // unconditionally before its own logic), driven by
    // tick_return_to_dock() in Activity::Returning. home_bump is ticked
    // first every cycle, exactly like the real firmware; dock_approach
    // (FUN_0800dd3c's own body: entry/zone-classification, approach, and
    // arrival detection) takes over whenever home_bump is inactive.
    HomeBumpRecovery home_bump;
    DockApproach dock_approach;
};

// Applies one Y command digit ('0'-'8'). Returns false for any other
// character, applying nothing.
bool apply_remote_action(MowerState& state, char digit);

// Bundles one tick's sensor inputs for whichever automatic-mode sequencer
// is active. `bump_requested` gates entry into bump recovery; see
// bump_sequencer.h for why the bump sequencer's own trigger flags are
// themselves insufficient to start it (resume_code must also be set).
struct AutoTickInputs {
    AutoSequencerInputs auto_inputs;
    BumpSequencerInputs bump_inputs;
};

// Advances whichever automatic-mode sequencer applies this tick
// (bump_sequencer when active or freshly triggered, auto_sequencer
// otherwise) and updates state.wheels from its output. Does nothing
// outside Activity::Automatic. A stuck notification (auto_sequencer
// notify_code 5) sets no alarm bit on its own — the firmware's own
// mapping from that internal code to a specific W-status alarm was not
// established; the caller can inspect the return value to decide.
int tick_automatic_mode(MowerState& state, const AutoTickInputs& inputs);

// Advances the manual-drive dispatcher (manual_drive.h) and updates
// state.wheels from its output. Does nothing outside Activity::Manual.
void tick_manual_drive(MowerState& state);

// Bundles one tick's sensor inputs for return-to-dock navigation. The
// trigger/bump fields are shared between home_bump and dock_approach
// exactly like the firmware shares one RAM register between FUN_0800ea34
// and FUN_0800dd3c (confirmed by resolving both to the same address).
struct ReturnToDockInputs {
    // VERIFIED source: FUN_08001ff0 (0x200000bf) — see bump_sequencer.h
    // and reverse/STM32_DRIVER_PIN_INFERENCE.md. NOT raw switches.
    bool trigger_a = false;
    bool trigger_b = false;
    bool bump_flag_a = false;
    bool bump_flag_b = false;
    int distance_counter = 0;
    int16_t limit = 0;
    int16_t limit_secondary = 0;
    int16_t pause_limit = 0;
    int16_t heading_degrees = 0;
    // dock_approach-specific inputs; see dock_approach.h for why these
    // carry more uncertainty than the fields above (unidentified
    // zone-classification sensors, and bump statuses that are multi-value
    // codes rather than plain booleans in that function specifically).
    uint16_t zone_thresholds[6] = {0, 0, 0, 0, 0, 0};
    uint16_t current_zone_threshold = 0;
    uint8_t bump_status_a = 0;
    uint8_t bump_status_b = 0;
    uint16_t boundary_signal_b = 0;
};

// Advances return-to-dock navigation and updates state.wheels. Does
// nothing outside Activity::Returning. Ticks home_bump first every cycle
// (matching FUN_0800dd3c calling FUN_0800ea34 unconditionally before its
// own logic); dock_approach takes over whenever home_bump is inactive,
// handling zone classification, the final approach, and arrival
// detection. Returns the DockApproachEvent dock_approach raised this
// tick (DockApproachEvent::None while home_bump owns the mixer, or if
// Activity isn't Returning).
//
// `blade_stop_requested` mirrors DockApproach::step()'s own out-param of
// the same name (see dock_approach.h) — true on every tick dock_approach
// processes DockApproachPhase::Entry, confirmed to be where the real
// firmware (re-)arms the blade's 500-tick coast-down. False (including
// while home_bump owns the mixer, or outside Activity::Returning) means
// this tick carries no such signal; it does NOT mean "the blade should
// be re-enabled."
DockApproachEvent tick_return_to_dock(MowerState& state, const ReturnToDockInputs& inputs,
                                       bool& blade_stop_requested);

} // namespace mower_fw
