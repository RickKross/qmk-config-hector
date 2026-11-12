#include <stdint.h>
#include "timer.h"
// local:
#include "matrix.h"
#include "rapid_trigger.h"
#include "travel.h"
#include "utils.h"

// raw direction (verified against the previous matrix.c code): the folded
// value grows as the magnet approaches the sensor, so a pressed key reads
// HIGHER raw than a released one. min_raw is the released baseline (low),
// max_raw the bottomed value (high) and travel grows with raw.

// boot calibration window, ms: min_raw may climb freely toward the resting
// value while the dma buffers settle, then only recovers at 100 hz
#define CALIBRATION_WINDOW_MS 1000
// consecutive presses peaking well below max_raw before the learned span is
// shrunk; 3 keeps a few sloppy half-presses from shrinking the span at once
#define MAX_SHALLOW_PRESSES 3
// last_raw sentinel for a key that has never been fed (remote-half entries
// stay zeroed this way until their own mcu scans them)
#define RAW_UNSET 0xffff

typedef struct {
    uint16_t min_raw;            // released baseline, latches downward
    uint16_t max_raw;            // bottomed value, 0 until the first real press
    uint16_t last_raw;           // last raw that passed the noise gate
    uint16_t travel_mm10;        // 0..conf_rt.full_travel_mm10
    uint16_t min_recovery_timer; // scan counter pacing the slow min recovery
    uint16_t press_peak;         // highest raw of the ongoing press
    uint16_t shallow_peak;       // highest peak among the recent shallow presses
    uint8_t  shallow_count;      // consecutive presses shallower than max_raw
    bool     materially_pressed; // raw above min_raw + MIN_ACTUATION_DELTA
    bool     span_assumed;       // effective span comes from DEFAULT_SPAN_RAW
} travel_key_t;

static travel_key_t travel_keys[MATRIX_ROWS][MATRIX_COLS];
static uint16_t calibration_start = 0;
static bool     calibration_done  = false;

// while max_raw is not learned yet (max_raw <= min_raw + MIN_ACTUATION_DELTA)
// the span is assumed, so a never-pressed key still reports usable travel
// right after the boot window
static uint16_t effective_max(travel_key_t *key) {
    if (key->max_raw > key->min_raw + MIN_ACTUATION_DELTA) return key->max_raw;
    return key->min_raw + DEFAULT_SPAN_RAW;
}

void travel_init(void) {
    calibration_done  = false;
    calibration_start = timer_read();

    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            travel_key_t *key = &travel_keys[row][col];
            key->min_raw            = 0;
            key->max_raw            = 0;
            key->last_raw           = RAW_UNSET; // first feed latches the baseline
            key->travel_mm10        = 0;
            key->min_recovery_timer = 0;
            key->press_peak         = 0;
            key->shallow_peak       = 0;
            key->shallow_count      = 0;
            key->materially_pressed = false;
            key->span_assumed       = true;
        }
    }
}

void travel_reset_calibration(void) {
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            travel_key_t *key = &travel_keys[row][col];
            // spans are forgotten, assumed spans come back into effect; the
            // baseline re-latches from the very next sample
            key->max_raw            = 0;
            key->last_raw           = RAW_UNSET;
            key->min_recovery_timer = 0;
            key->press_peak         = 0;
            key->shallow_peak       = 0;
            key->shallow_count      = 0;
            key->materially_pressed = false;
            key->span_assumed       = true;
            // min_raw and travel_mm10 are recomputed on the next feed
        }
    }
}

void travel_feed(uint8_t row, uint8_t col, uint16_t raw) {
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) return;

    travel_key_t *key = &travel_keys[row][col];

    if (key->last_raw == RAW_UNSET) {
        // first sample of this key: the baseline starts here
        key->min_raw  = raw;
        key->last_raw = raw;
    }

    if (!calibration_done && timer_elapsed(calibration_start) > CALIBRATION_WINDOW_MS) {
        calibration_done = true;
    }

    // --- released baseline tracking (ported from the old matrix.c) ---
    if (!calibration_done) {
        // boot window: pull min_raw freely toward the resting value, the
        // very first samples may be low while the dma settles
        if (raw < key->min_raw) {
            key->min_raw = raw;
        } else if (raw > key->min_raw) {
            key->min_raw++;
        }
    } else if (raw >= key->min_raw && raw < key->min_raw + MIN_ACTUATION_DELTA) {
        // slow upward recovery of the baseline (temperature drift, re-seated
        // switches); paced at ~100 increments per second. runs on every scan,
        // noise-gated ones included, so the cadence tracks the scan rate
        if (++key->min_recovery_timer >= (get_matrix_scan_rate() / 100)) {
            key->min_recovery_timer = 0;
            if (key->min_raw < ANALOG_MAX) {
                key->min_raw++;
            }
        }
    }

    // noise gate: sub-gate wiggles keep the previous travel and press state
    uint16_t delta = raw > key->last_raw ? raw - key->last_raw : key->last_raw - raw;
    if (delta < TRAVEL_NOISE_GATE) return;
    key->last_raw = raw;

    if (raw < key->min_raw) {
        key->min_raw = raw;
    }

    // max_raw only grows on real presses, clearly above the baseline
    if (raw > key->max_raw && raw > key->min_raw + MIN_ACTUATION_DELTA) {
        key->max_raw = raw;
    }

    // --- downward span recovery (switch swapped for a shorter one) ---
    // simplified keychron deepest-press confidence: when several consecutive
    // presses peak well below the learned max, the switch no longer reaches
    // max_raw, so shrink the span to the highest of those peaks
    bool pressed_now = raw > key->min_raw + MIN_ACTUATION_DELTA;

    if (pressed_now) {
        key->materially_pressed = true;
        if (raw > key->press_peak) {
            key->press_peak = raw;
        }
    } else if (key->materially_pressed) {
        // the key just came back to the released baseline
        key->materially_pressed = false;
        if (key->max_raw > key->min_raw + MIN_ACTUATION_DELTA && key->press_peak + MIN_ACTUATION_DELTA < key->max_raw) {
            // shallow press: peaked below what max_raw promises
            key->shallow_count++;
            if (key->press_peak > key->shallow_peak) {
                key->shallow_peak = key->press_peak;
            }
            if (key->shallow_count >= MAX_SHALLOW_PRESSES) {
                uint16_t floor = key->min_raw + MIN_ACTUATION_DELTA;
                key->max_raw       = key->shallow_peak > floor ? key->shallow_peak : floor;
                key->shallow_count = 0;
                key->shallow_peak  = 0;
            }
        } else {
            // a press deep enough to be trusted resets the shrink tracking
            key->shallow_count = 0;
            key->shallow_peak  = 0;
        }
        key->press_peak = 0;
    }

    key->span_assumed = key->max_raw <= key->min_raw + MIN_ACTUATION_DELTA;

    uint16_t max_eff  = effective_max(key);
    uint16_t clamped  = min(max(raw, key->min_raw), max_eff);
    key->travel_mm10  = map(clamped, key->min_raw, max_eff, 0, conf_rt.full_travel_mm10);
}

uint16_t travel_mm10(uint8_t row, uint8_t col) {
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) return 0;
    return travel_keys[row][col].travel_mm10;
}

void travel_snapshot(uint8_t row, uint8_t col, travel_snapshot_t *out) {
    if (!out) return;

    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) {
        out->travel_mm10 = 0;
        out->raw         = 0;
        out->min_raw     = 0;
        out->max_raw     = 0;
        out->span_assumed = true;
        return;
    }

    travel_key_t *key = &travel_keys[row][col];
    if (key->last_raw == RAW_UNSET) {
        // never fed (remote half / not scanned): report a zeroed snapshot
        out->travel_mm10  = 0;
        out->raw          = 0;
        out->min_raw      = 0;
        out->max_raw      = 0;
        out->span_assumed = true;
        return;
    }
    out->travel_mm10 = key->travel_mm10;
    out->raw         = key->last_raw;
    out->min_raw     = key->min_raw;
    out->max_raw     = effective_max(key);
    out->span_assumed = key->span_assumed;
}
