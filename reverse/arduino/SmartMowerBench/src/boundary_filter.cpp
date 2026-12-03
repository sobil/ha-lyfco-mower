#include "boundary_filter.h"

namespace mower_fw {

uint16_t boundary_filter_average(const uint16_t samples[kBoundaryFilterSamples]) {
    uint32_t sum = 0;
    for (int i = 0; i < kBoundaryFilterSamples; ++i) {
        sum += samples[i];
    }
    return static_cast<uint16_t>(sum >> 4);
}

} // namespace mower_fw
