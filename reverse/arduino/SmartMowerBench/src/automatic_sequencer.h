#pragma once

// Automatic-mode "search boundary wire, cruise, back off, pause, repeat"
// sequencer, reconstructed from FUN_0800c004. Phase structure, tick
// thresholds (500/600/35/20/180/500), and speed constants (350 cruise,
// -150 reverse ramp rate) are decompiled facts. The physical meaning of
// the two boundary-signal thresholds (0x47e/0xb46) and the exact "abort"
// bit are not confirmed — see reverse/STM32_DRIVER_PIN_INFERENCE.md.
//
// Every steering-setting call (FUN_0800bae8) in this function passes a
// literal 0 — confirmed by checking every call site in the decompiled
// corpus — so this sequencer never steers; it only ever sets or ramps
// "base". See wheel_ramp.h for why that is a meaningful fact rather than
// an oversight: steering is a persistent global shared with the
// bump-recovery sequencer, not a per-call argument.

#include "wheel_ramp.h"

namespace mower_fw {

enum class AutoPhase : uint8_t {
    Entry,
    Searching,
    Cruising,
    Reversing,
    Pausing,
};

struct AutoSequencerInputs {
    // DAT_0800c2c0 bit 6. Checked everywhere as an immediate abort/retry
    // condition; its physical source (stop button? lift sensor?) is not
    // confirmed.
    bool abort_requested = false;
    // DAT_0800c2c4: requests entry into Searching from Entry.
    bool start_requested = false;
    // DAT_0800c2d0+6 / +8, compared against 0x47e / 0xb46 respectively.
    // VERIFIED: boundary_signal_a is a 16-sample rolling average of ADC1
    // channel 1 (PA1); boundary_signal_b is the same for ADC1 channel 12
    // (PC2). Traced via FUN_08001088 (hidden inside Ghidra's mis-bounded
    // "FUN_08001034" output — the same truncated-decompile pattern
    // documented elsewhere in this project), which calls FUN_08000d20
    // (the averaging routine — see boundary_filter.h for its exact
    // arithmetic) once per ADC1 scan-rank channel and writes each result
    // into this exact struct (DAT_0800c2d0, 0x2000094c) at a fixed
    // offset. See reverse/STM32_DRIVER_PIN_INFERENCE.md. Implemented as
    // boundary_filter.h (pure averaging logic) + boundary_wire_input.h
    // (Arduino analogRead glue), wired into SmartMowerBench.ino.
    uint16_t boundary_signal_a = 0;
    uint16_t boundary_signal_b = 0;
    // True when every configured area has zero scheduled minutes left, or
    // a one-shot "skip" flag is set (DAT_0800c2d8).
    bool schedule_exhausted = false;
    // DAT_0800c2e0 change-detection: true when the active area index has
    // just changed.
    bool area_changed = false;
    // DAT_0800c2e8: the ramp's "limit" argument, used only in Reversing.
    int16_t reverse_limit = 0;
};

enum class AutoEvent : uint8_t {
    None,
    Notify, // FUN_0800c004 called FUN_0800f528(code); see `notify_code`.
};

struct AutomaticSequencer {
    AutoPhase phase = AutoPhase::Entry;
    uint16_t tick_in_phase = 0;
    uint16_t area_visit_ticks = 0;   // DAT_0800c2cc
    uint16_t abort_duration = 0;     // DAT_0800c2dc
    RampAccumulator reverse_ramp;

    // Advances the sequencer by one tick, updating the shared mixer state
    // and returning the wheel targets to apply. `event` receives
    // AutoEvent::Notify (with `notify_code` set to the exact 0/1/2/5
    // argument FUN_0800c004 would have passed to FUN_0800f528) when this
    // tick raised one, AutoEvent::None otherwise. This project does not
    // claim what each code means beyond "the original passed this number
    // to the outer mode state machine" — see
    // source-tree/include/state_machine_inferred.hpp for that function's
    // own reconstruction.
    WheelTargets step(
        MixerState& mixer,
        const AutoSequencerInputs& in,
        AutoEvent& event,
        int& notify_code
    );
};

} // namespace mower_fw
