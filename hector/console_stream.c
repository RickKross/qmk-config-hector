#include <stdint.h>
#include <string.h>

#include "matrix.h"
#include "print.h"

#include "console_stream.h"
#include "rapid_trigger.h"
#include "travel.h"

// Toggled over VIA (custom value id 7, "Console stream" in the UI, binding
// name id_kbd_debug_analog in via/hector.json; dia's "Enable Analog Stream"
// button flips the same control). Runtime-only on purpose: a diagnostics
// stream must not survive a reboot into unconditional USB traffic, so the
// flag lives in RAM and is never packed into the EEPROM word
// (magnetic_config_pack) nor pushed to the slave half: only the USB'd
// master can print anyway.
static bool stream_on = false;

// Throttle, ported from the DMK HHKB reference (keyboards/hhkb/modules/ec/
// ec_settings.c, hhkb_debug_feed_sample): print on every press/release
// transition; while a state holds, only when raw moved by more than
// CONSOLE_STREAM_RAW_STEP counts; a released key below
// CONSOLE_STREAM_IDLE_PCT percent of travel gets one final travel=0% UP
// line (dia clears the keycap fill on it) and then stays quiet. dia's line
// parser (see console_stream.h) tolerates dropped lines, so a busy console
// losing a sample degrades nothing.
#define CONSOLE_STREAM_RAW_STEP 40
#define CONSOLE_STREAM_IDLE_PCT 5

// last state actually reported per key; RAW_UNSET marks "report afresh"
#define RAW_UNSET 0xffff
static uint16_t last_raw[MATRIX_ROWS][MATRIX_COLS];
static bool     last_down[MATRIX_ROWS][MATRIX_COLS];
static bool     at_rest[MATRIX_ROWS][MATRIX_COLS];

bool console_stream_enabled(void) {
    return stream_on;
}

void console_stream_set_enabled(bool on) {
    if (stream_on == on) return;
    stream_on = on;
    // forget what was already sent: a re-enabled stream reports moving keys
    // immediately (idle keys park silently on their baseline)
    memset(last_raw, 0xff, sizeof(last_raw));
    memset(last_down, 0, sizeof(last_down));
    memset(at_rest, 0, sizeof(at_rest));
}

void console_stream_sample(uint8_t row, uint8_t col, bool pressed) {
    if (!stream_on || row >= MATRIX_ROWS || col >= MATRIX_COLS) return;

    travel_snapshot_t snap;
    travel_snapshot(row, col, &snap);
    // never-fed entries (remote half) report an all-zero snapshot, and a
    // fed key always has an effective max of min_raw + span > 0
    if (snap.max_raw == 0) return;

    // press depth as a percent of the configured switch travel length
    uint32_t pct = conf_rt.full_travel_mm10 ? (uint32_t)snap.travel_mm10 * 100 / conf_rt.full_travel_mm10 : 0;
    if (pct > 100) pct = 100;

    if (pressed == last_down[row][col]) {
        if (!pressed && pct < CONSOLE_STREAM_IDLE_PCT) {
            if (at_rest[row][col]) return;
            bool fresh = last_raw[row][col] == RAW_UNSET;
            at_rest[row][col]  = true;
            // park the raw reference on the baseline; report one final rest
            // line unless the stream was just enabled on an idle key
            last_raw[row][col] = snap.min_raw;
            if (fresh) return;
            snap.raw = snap.min_raw;
            uprintf("[ANALOG] R%d C%d : raw=%d base=%d peak=%d travel=0%% UP\n",
                    row, col, snap.raw, snap.min_raw, snap.max_raw);
            return;
        }
        uint16_t delta = snap.raw > last_raw[row][col] ? snap.raw - last_raw[row][col] : last_raw[row][col] - snap.raw;
        if (delta <= CONSOLE_STREAM_RAW_STEP) return;
    }

    at_rest[row][col]   = false;
    last_raw[row][col]  = snap.raw;
    last_down[row][col] = pressed;

    uprintf("[ANALOG] R%d C%d : raw=%d base=%d peak=%d travel=%d%% %s\n",
            row, col, snap.raw, snap.min_raw, snap.max_raw, (int)pct, pressed ? "DN" : "UP");
}
