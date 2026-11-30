#pragma once

#include <cstdint>

namespace mower_reconstructed {

// Reconstructed from FUN_0800f528.
void advance_state(int state);

struct StateMachineInferred {
    std::uint8_t state_phase = 0;
    std::uint8_t substate = 0;
};

void advance_state(StateMachineInferred& machine, int state);

} // namespace mower_reconstructed
