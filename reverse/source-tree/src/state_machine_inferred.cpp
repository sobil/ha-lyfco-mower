#include "state_machine_inferred.hpp"

namespace mower_reconstructed {

void advance_state(StateMachineInferred& machine, int state) {
    machine.substate = 0;
    if (state >= 1 && state <= 5) {
        machine.state_phase =
            static_cast<std::uint8_t>((state == 1 ? 1 : state));
    } else if (state == 6) {
        machine.state_phase = 0;
    } else {
        machine.state_phase = 0;
    }
}

void advance_state(int state) {
    StateMachineInferred machine;
    advance_state(machine, state);
}

} // namespace mower_reconstructed
