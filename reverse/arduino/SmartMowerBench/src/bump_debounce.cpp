#include "bump_debounce.h"

namespace mower_fw {

void bump_debounce_step(BumpDebounceState& state, const uint16_t samples[100]) {
    uint8_t count_pe9 = 0;
    uint8_t count_pe10 = 0;
    uint8_t count_pe11 = 0;
    uint8_t count_pe8 = 0;
    for (int i = 0; i < 100; ++i) {
        if (samples[i] & 0x200) { ++count_pe9; }
        if (samples[i] & 0x400) { ++count_pe10; }
        if (samples[i] & 0x800) { ++count_pe11; }
        if (samples[i] & 0x100) { ++count_pe8; }
    }

    if (state.field0 != 1 && count_pe9 > 7) {
        state.field0 = 1;
    }
    if (state.field0 != 2 && count_pe10 > 7) {
        state.field0 = 2;
    }
    if (count_pe9 == 0 && count_pe10 == 0 && state.field0 != 0) {
        state.field2 = state.field0;
        state.field0 = 0;
    }

    if (state.field1 != 1 && count_pe11 > 7) {
        state.field1 = 1;
    }
    if (state.field1 != 2 && count_pe8 > 7) {
        state.field1 = 2;
    }
    if (count_pe11 == 0 && count_pe8 == 0 && state.field1 != 0) {
        state.field3 = state.field1;
        state.field1 = 0;
    }
}

} // namespace mower_fw
