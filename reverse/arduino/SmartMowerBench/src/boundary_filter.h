#pragma once

// Pure-logic reimplementation of FUN_08000d20: a 16-sample rolling average
// over one channel of ADC1's continuous 6-channel DMA scan buffer. This is
// the confirmed final hop connecting automatic_sequencer.cpp's
// `boundary_signal_a`/`boundary_signal_b` (and the compass-trim
// subsystem, FUN_08000f88/FUN_08001034) to real ADC1 pins — see
// reverse/STM32_DRIVER_PIN_INFERENCE.md for the full derivation.
//
// The chain: FUN_08002404 (peripheral init) configures ADC1 for a
// continuous 6-channel scan (PA1, PA2, PC0, PC1, PC2, PC3, in that rank
// order) DMA'd into a 192-byte circular RAM buffer (16 complete scans x 6
// channels x 2 bytes = 0x60 halfwords, matching the DMA_InitTypeDef
// BufferSize field decoded from that same function). FUN_08000d20(k)
// sums all 16 historical samples of channel `k` (k=0..5, the scan rank,
// so k=0 is PA1 and k=4 is PC2) at stride 12 bytes (one full 6-channel
// scan) apart, then right-shifts by 4 (divides by 16) for the mean.
// FUN_08001088 (hidden inside Ghidra's mis-bounded "FUN_08001034" output
// — the same truncated-decompile pattern documented elsewhere in this
// project) calls this once per channel and writes the results into the
// shared struct at 0x2000094c at fixed offsets:
//
//   channel 0 (PA1, ADC1 channel 1)   -> offset +6  = boundary_signal_a
//   channel 4 (PC2, ADC1 channel 12)  -> offset +8  = boundary_signal_b
//   channel 1 (PA2, ADC1 channel 2)   -> offset +10
//   channel 2 (PC0, ADC1 channel 10)  -> offset +4
//   channel 3 (PC1, ADC1 channel 11)  -> offset +0
//   channel 5 (PC3, ADC1 channel 13)  -> offset +2
//
// Only +6 and +8 have a confirmed reader (automatic_sequencer.cpp's
// boundary_signal_a/b); the other four offsets' readers were not traced
// this session.

#include <stdint.h>

namespace mower_fw {

constexpr int kBoundaryFilterSamples = 16;

// Sums `samples[0..15]` (one ADC channel's last 16 raw 12-bit readings,
// oldest/newest order not confirmed — FUN_08000d20 does not distinguish,
// it is a plain unweighted rolling sum) and divides by 16, matching
// FUN_08000d20 exactly (including its truncating, not rounding, shift).
uint16_t boundary_filter_average(const uint16_t samples[kBoundaryFilterSamples]);

} // namespace mower_fw
