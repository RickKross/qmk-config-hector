#pragma once

#include <stdint.h>
#include <stdbool.h>

// Raw -> travel conversion. The continuously calibrated per-key span is
// mapped linearly onto [0; conf_rt.full_travel_mm10]; a magnet-curve (1/d^3)
// correction is a planned follow-up behind the same API. Raw values are the
// polarity-folded 0..8192 scale produced by analog_dma.
//
// Rows/cols use full matrix coordinates (8x6); only the keys scanned by the
// local MCU hold live values, remote-half entries stay zeroed.

#define TRAVEL_NOISE_GATE 4 // raw deltas below this are treated as noise

typedef struct {
    uint16_t travel_mm10;  // 0..conf_rt.full_travel_mm10 (clamped)
    uint16_t raw;          // latest folded raw value
    uint16_t min_raw;      // calibrated released value
    uint16_t max_raw;      // calibrated (or assumed) bottomed value
    bool     span_assumed; // true while max_raw is still the fallback default
} travel_snapshot_t;

void     travel_init(void);
void     travel_feed(uint8_t row, uint8_t col, uint16_t raw); // call every scan
uint16_t travel_mm10(uint8_t row, uint8_t col);               // latest travel
void     travel_snapshot(uint8_t row, uint8_t col, travel_snapshot_t *out);
void     travel_reset_calibration(void); // forget learned spans, all keys
