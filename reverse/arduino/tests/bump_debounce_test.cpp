#include "bump_debounce.h"

#include <cassert>
#include <cstdio>

using namespace mower_fw;

namespace {

void fill(uint16_t (&samples)[100], uint16_t value, int active_count) {
    for (int i = 0; i < 100; ++i) {
        samples[i] = (i < active_count) ? value : 0;
    }
}

} // namespace

int main() {
    // 7-of-100 active is NOT enough (threshold is "> 7", i.e. 8+).
    {
        BumpDebounceState state;
        uint16_t samples[100];
        fill(samples, 0x400, 7); // PE10
        bump_debounce_step(state, samples);
        assert(!bump_flag_a(state));
        assert(state.field0 == 0);
    }

    // 8-of-100 PE10 active sets bump_flag_a (field0 == 2).
    {
        BumpDebounceState state;
        uint16_t samples[100];
        fill(samples, 0x400, 8);
        bump_debounce_step(state, samples);
        assert(bump_flag_a(state));
        assert(!bump_flag_b(state));
    }

    // PE9 alone sets field0 to 1, not 2 - bump_flag_a() (== 2) stays false,
    // matching the firmware's own "== 2" test everywhere it reads this
    // field (see bump_sequencer.cpp).
    {
        BumpDebounceState state;
        uint16_t samples[100];
        fill(samples, 0x200, 8);
        bump_debounce_step(state, samples);
        assert(state.field0 == 1);
        assert(!bump_flag_a(state));
    }

    // PE8 (8+/100) sets bump_flag_b (field1 == 2); PE11 alone sets field1
    // to 1 only.
    {
        BumpDebounceState state;
        uint16_t samples[100];
        fill(samples, 0x100, 10);
        bump_debounce_step(state, samples);
        assert(bump_flag_b(state));
        assert(!bump_flag_a(state));
    }
    {
        BumpDebounceState state;
        uint16_t samples[100];
        fill(samples, 0x800, 10);
        bump_debounce_step(state, samples);
        assert(state.field1 == 1);
        assert(!bump_flag_b(state));
    }

    // Once set, the field resets to 0 (stashing the prior value) only
    // after a full window with BOTH of its pair's bits inactive.
    {
        BumpDebounceState state;
        uint16_t active[100];
        fill(active, 0x400, 50); // sets field0 = 2
        bump_debounce_step(state, active);
        assert(state.field0 == 2);

        uint16_t idle[100];
        fill(idle, 0, 0);
        bump_debounce_step(state, idle);
        assert(state.field0 == 0);
        assert(state.field2 == 2); // stashed prior value
    }

    // Both channels of a pair simultaneously active: per FUN_08001f30's
    // execution order, the second check (PE10 -> 2) runs after the first
    // (PE9 -> 1) every tick, so the field settles on 2 each time both
    // stay above threshold.
    {
        BumpDebounceState state;
        uint16_t samples[100];
        for (int i = 0; i < 100; ++i) {
            samples[i] = 0x200 | 0x400; // PE9 and PE10 both active
        }
        bump_debounce_step(state, samples);
        assert(state.field0 == 2);
        bump_debounce_step(state, samples); // stays settled on repeat ticks
        assert(state.field0 == 2);
    }

    std::puts("bump_debounce_test: all assertions passed");
    return 0;
}
