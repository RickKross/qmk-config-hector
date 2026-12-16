#include <stdint.h>
// local:
#include "matrix.h"
#include "rapid_trigger.h"

// runtime configuration, compiled from the defaults; via builds overwrite
// the fields from eeprom / the split sync (see via_config.c)
rapid_trigger_config_t conf_rt = {
    .enabled                = DEFAULT_RAPID_TRIGGER_ENABLED,
    .actuation_mm10         = DEFAULT_ACTUATION_MM10,
    .static_hysteresis_mm10 = DEFAULT_STATIC_HYSTERESIS_MM10,
    .rt_press_mm10          = DEFAULT_RT_PRESS_MM10,
    .rt_release_mm10        = DEFAULT_RT_RELEASE_MM10,
    .full_travel_mm10       = DEFAULT_FULL_TRAVEL_MM10,
};

typedef enum {
    RT_REGULAR_RELEASED, // static actuation mode, key up
    RT_REGULAR_PRESSED,  // static actuation mode, key down
    RT_RAPID_RELEASED,   // rapid trigger released between static points
    RT_RAPID_PRESSED,    // rapid trigger pressed between static points
} rt_state_t;

typedef struct {
    rt_state_t state;
    uint8_t    actn_pt;   // rapid press anchor: travel re-presses at/above it
    uint8_t    deactn_pt; // rapid release anchor: travel releases at/below it
} rt_key_t;

static rt_key_t rt_keys[MATRIX_ROWS][MATRIX_COLS];

// static-mode release point: actuation minus the configured hysteresis.
// Hard gates keep it usable whatever got stored: it must stay strictly
// below the actuation point (otherwise the key chatters), and a key must
// still release before reaching rest, so it is floored at ~5% of the full
// travel (the ceiling wins when the actuation point itself is at its
// 0.2 mm minimum).
static uint8_t static_release_pt(void) {
    uint8_t floor = (uint8_t)((uint32_t)conf_rt.full_travel_mm10 * 5 / 100);
    if (floor < 1) floor = 1;
    uint8_t release = conf_rt.actuation_mm10 > conf_rt.static_hysteresis_mm10
        ? conf_rt.actuation_mm10 - conf_rt.static_hysteresis_mm10 : 0;
    uint8_t ceiling = conf_rt.actuation_mm10 > 0 ? conf_rt.actuation_mm10 - 1 : 0;
    if (release < floor) release = floor;
    if (release > ceiling) release = ceiling;
    return release;
}

// rapid releases are blocked within BOTTOM_DEADZONE_MM10 of the full travel,
// so a key resting at the bottom cannot flicker released on sensor noise.
// (keychron scales its dead zone with the full travel; we keep a flat 0.3 mm)
static uint8_t bottom_guard_pt(void) {
    return conf_rt.full_travel_mm10 > BOTTOM_DEADZONE_MM10 ? conf_rt.full_travel_mm10 - BOTTOM_DEADZONE_MM10 : 0;
}

void rapid_trigger_reset_states(void) {
    for (uint8_t row = 0; row < MATRIX_ROWS; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            // anchors are re-attached on the next press transition anyway
            rt_keys[row][col].state     = RT_REGULAR_RELEASED;
            rt_keys[row][col].actn_pt   = 0;
            rt_keys[row][col].deactn_pt = 0;
        }
    }
}

bool rapid_trigger_update(uint8_t row, uint8_t col, uint16_t travel) {
    if (row >= MATRIX_ROWS || col >= MATRIX_COLS) return false;

    rt_key_t *key    = &rt_keys[row][col];
    uint8_t   t      = travel > 255 ? 255 : (uint8_t)travel;
    int8_t    update_rapid_pts = 0;

    if (!conf_rt.enabled) {
        // static actuation with a fixed hysteresis only
        if (key->state == RT_REGULAR_PRESSED) {
            if (t <= static_release_pt()) {
                key->state = RT_REGULAR_RELEASED;
            }
        } else if (t >= conf_rt.actuation_mm10) {
            key->state = RT_REGULAR_PRESSED;
        }
        return key->state == RT_REGULAR_PRESSED;
    }

    switch (key->state) {
        case RT_REGULAR_RELEASED:
            // the first actuation is always gated by the static actuation point
            if (t >= conf_rt.actuation_mm10) {
                key->state = RT_REGULAR_PRESSED;
                update_rapid_pts = 1;
            }
            break;

        case RT_REGULAR_PRESSED:
            if (t <= static_release_pt()) {
                key->state = RT_REGULAR_RELEASED;
            } else if (t <= key->deactn_pt && t <= bottom_guard_pt()) {
                key->state = RT_RAPID_RELEASED;
                update_rapid_pts = -1;
            } else if (t > key->actn_pt) {
                // continue pressing: follow the new deepest point
                update_rapid_pts = 1;
            }
            break;

        case RT_RAPID_RELEASED:
            if (t <= static_release_pt()) {
                // fell back below the static release point: regular mode again
                key->state = RT_REGULAR_RELEASED;
            } else if (t >= key->actn_pt && t >= conf_rt.actuation_mm10) {
                key->state = RT_RAPID_PRESSED;
                update_rapid_pts = 1;
            } else if (t < key->deactn_pt) {
                // continue releasing: follow the new shallowest point
                update_rapid_pts = -1;
            }
            break;

        case RT_RAPID_PRESSED:
            // (keychron also skips all processing above the nominal full
            // travel; our travel is clamped to full_travel_mm10 by travel.c,
            // so that branch is unreachable here)
            if (t <= static_release_pt()) {
                key->state = RT_REGULAR_RELEASED;
            } else if (t <= key->deactn_pt && t <= bottom_guard_pt()) {
                key->state = RT_RAPID_RELEASED;
                update_rapid_pts = -1;
            } else if (t > key->actn_pt) {
                update_rapid_pts = 1;
            }
            break;
    }

    if (update_rapid_pts) {
        if (update_rapid_pts > 0) {
            // pressing: re-attach the anchors around the new deepest point
            key->deactn_pt = t > conf_rt.rt_release_mm10 ? t - conf_rt.rt_release_mm10 : 0;
            key->actn_pt   = t;
        } else {
            // releasing: re-attach the anchors around the new shallowest point
            key->deactn_pt = t;
            key->actn_pt   = t + conf_rt.rt_press_mm10;
        }
    }

    return key->state == RT_REGULAR_PRESSED || key->state == RT_RAPID_PRESSED;
}
