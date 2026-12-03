#pragma once

// FUN_0800d7ec: the real manual-drive dispatcher for Y1 (forward), Y2
// (reverse), Y3 (left turn), and Y4 (right turn). This project's earlier
// sessions searched the decompiled corpus for this consumer, found
// nothing, and declared it absent ("the manual Y3/Y4 steering consumer:
// ... no function anywhere ... reads it back"). That conclusion was
// wrong: the consumer was hiding in a ~9KB address range
// (0x0800d1c0-0x0800d7ec and beyond) that Ghidra's auto-analysis never
// disassembled at all — not a hole in this project's searching, a hole in
// the tool's function-start heuristics, found and forced open with a
// targeted disassembly pass. See reverse/STM32_DRIVER_PIN_INFERENCE.md
// for the full account, including how it was found.
//
// Unlike this project's earlier one-shot model (jump straight to full
// speed on the Y command), the real dispatcher runs every tick:
// forward/reverse ramp the sticky mixer's base through ramp_base at a
// fixed rate (150 units per 100 ticks either direction — confirmed
// literals 0x96/-0x96 at the two call sites), and left/right are TIMED
// pivot turns via ramp_steering (FUN_0800be24) that automatically stop
// themselves after a fixed tick countdown (200, confirmed literal) rather
// than being held open while a button is pressed. Every tick in
// forward/reverse state also re-bases from whatever the wheels are
// currently doing (the smaller of the two current outputs) before
// resuming the ramp — this is a no-op once the ramp has settled, but
// gives a smooth transition when switching directly from a turn or the
// other direction, exactly like the firmware.
//
// What remains uncertain: the shared "limit" argument every call in this
// function passes (*DAT_0800d9e0, RAM 0x200002a4) is read at runtime in
// the firmware and was never resolved to a literal default anywhere this
// project has decompiled — this project defaults it to kWheelLimit (the
// hardware's own absolute clamp) rather than guessing a smaller
// configured value, and exposes it as a parameter so a real default can
// be substituted once found.

#include <stdint.h>

#include "wheel_ramp.h"

namespace mower_fw {

constexpr uint16_t kManualTurnTicks = 200;  // DAT_0800d9d4 / DAT_0800d9d8 initial countdown
constexpr int16_t kManualDriveRate = 150;   // 0x96: forward/turn-right rate magnitude

struct ManualDriveDispatcher {
    enum class State : uint8_t {
        Stopped = 0,
        Forward = 1,
        Reverse = 2,
        TurnLeft = 3,
        TurnRight = 4,
    };

    State state = State::Stopped;
    uint16_t turn_left_ticks_remaining = 0;  // DAT_0800d9d4
    uint16_t turn_right_ticks_remaining = 0; // DAT_0800d9d8
    RampAccumulator drive_ramp;              // forward/reverse base accumulator
    RampAccumulator turn_ramp;               // turn-left/right steering accumulator (separate RAM slot in the firmware)

    // Applies a pending Y1/Y2/Y3/Y4 action code (1-4); any other value is
    // ignored. Restarts the relevant turn countdown exactly like the
    // firmware's mailbox consumer. Y0 (stop) and Y8 (blade) are handled
    // by the caller — see mower_state.cpp — since they affect activity
    // and blade state outside this dispatcher's scope.
    void apply_action_code(uint8_t action_code);

    // One tick of drive dispatch. `suppressed` matches *DAT_0800d9e4
    // (true while automatic/return-to-dock navigation owns the mixer),
    // which disables forward/reverse/turn but not Stopped. Returns the
    // resulting wheel targets.
    WheelTargets tick(MixerState& mixer, bool suppressed, int16_t limit = kWheelLimit);
};

} // namespace mower_fw
