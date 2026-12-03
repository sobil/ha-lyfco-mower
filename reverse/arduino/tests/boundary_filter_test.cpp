#include "boundary_filter.h"

#include <cassert>
#include <cstdio>

using namespace mower_fw;

int main() {
    // All zero samples average to zero.
    {
        uint16_t samples[kBoundaryFilterSamples] = {0};
        assert(boundary_filter_average(samples) == 0);
    }

    // 16 identical samples average back to that same value exactly.
    {
        uint16_t samples[kBoundaryFilterSamples];
        for (auto& s : samples) { s = 1234; }
        assert(boundary_filter_average(samples) == 1234);
    }

    // Matches FUN_08000d20's exact arithmetic: sum >> 4 (truncating, not
    // rounding division by 16).
    {
        uint16_t samples[kBoundaryFilterSamples] = {0};
        samples[0] = 17; // sum=17, 17>>4 = 1 (not 1.0625 rounded to 1; just confirming truncation)
        assert(boundary_filter_average(samples) == 1);
        samples[0] = 15; // sum=15, 15>>4 = 0 (truncates down, doesn't round to 1)
        assert(boundary_filter_average(samples) == 0);
    }

    // A realistic max-ADC-reading case (12-bit ADC, all 16 samples at
    // full scale 4095) doesn't overflow a 16-bit result.
    {
        uint16_t samples[kBoundaryFilterSamples];
        for (auto& s : samples) { s = 4095; }
        assert(boundary_filter_average(samples) == 4095); // sum=65520, >>4 = 4095
    }

    std::puts("boundary_filter_test: all assertions passed");
    return 0;
}
