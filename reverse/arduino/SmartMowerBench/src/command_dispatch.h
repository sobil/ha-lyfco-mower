#pragma once

// Dispatches one verified inner-UART frame to the mower state and emits any
// reply frame(s). Mapping of which marks reply, how many replies, and which
// marks are silent writes is confirmed against
// custom_components/lyfco_mower/protocol.py's LyfcoMowerClient (it sends W/F
// empty-body reads expecting one reply, a single R read expecting six area
// replies, S<day> expecting one schedule reply, and sends Y/T/F-write/S-write
// without waiting for a reply).
//
// O (password) and N (new password) are documented only as command
// *marks* in reverse/egrobot-6.1.1-command-map.md; no body format has been
// confirmed against a real mower, so they are intentionally left
// unhandled rather than guessed.

#include <stddef.h>

#include "mower_state.h"

namespace mower_fw {

using EmitFrame = void (*)(const char* frame, size_t length);

class CommandDispatcher {
public:
    explicit CommandDispatcher(MowerState& state) : state_(state) {}

    // mark/body/body_length come from a FrameReader that has already
    // verified the frame's checksum.
    void dispatch(char mark, const char* body, size_t body_length, EmitFrame emit);

private:
    void reply(char mark, const char* body, size_t body_length, EmitFrame emit);

    MowerState& state_;
};

} // namespace mower_fw
