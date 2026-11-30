#include "state_machine_inferred.hpp"

#include <cassert>

int main() {
    using mower_reconstructed::StateMachineInferred;
    using mower_reconstructed::advance_state;

    StateMachineInferred machine;
    advance_state(machine, 1);
    assert(machine.state_phase == 1);
    advance_state(machine, 5);
    assert(machine.state_phase == 5);
    advance_state(machine, 6);
    assert(machine.state_phase == 0);
    return 0;
}
