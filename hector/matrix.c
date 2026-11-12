#include <stdint.h>
#include "matrix.h"
#include "analog.h"
#include "timer.h"
#include "print.h"
// local:
#include "analog_dma.h"
#include "gpio.h"
#include "rapid_trigger.h"
#include "utils.h"

#define ROWS_PER_HAND (MATRIX_ROWS / 2)
static pin_t left_pins[ROWS_PER_HAND][MATRIX_COLS] = DIRECT_PINS;
static pin_t right_pins[ROWS_PER_HAND][MATRIX_COLS] = DIRECT_PINS_RIGHT;

rapid_trigger_config_t conf_rt = {
    .enabled = RAPID_TRIGGER_ENABLED,
    .sensitivity = RAPID_TRIGGER_SENSITIVITY,
    .actuation_percent = ACTUATION_PERCENT,
};

typedef struct {
    // pin address, e.g. PA10, or GP24
    pin_t pin;
    // pretty much raw value from sensor (or from dma)
    uint16_t value;
    uint16_t mapped_value;
    // for usage without rapidtrigger
    uint8_t percent;
    // absolute minimum value when key is pressed and released (individual key boundaries)
    uint16_t min_released_threshold;
    uint16_t max_pressed_threshold;
    uint16_t min_value_recovery_timer;
    bool is_pressed; // key state
    // for rapid trigger:
    uint16_t rt_last_valley; // value below is considered released
    uint16_t rt_last_peak; // value above is considered pressed
} analog_key_t;

static analog_key_t analog_keys[ROWS_PER_HAND][MATRIX_COLS];

static bool calibration_done = false;
static uint16_t calibration_start = 0;

void process_rapid_trigger(analog_key_t *key) {
    if (!key) return;

    uint16_t peak_deadzone = MAX_RANGE - DEADZONE_DELTA;
    uint16_t valley_deadzone = DEADZONE_DELTA;

    if (key->mapped_value >= key->rt_last_peak) {
        key->is_pressed = true;
        key->rt_last_peak = min(key->mapped_value, peak_deadzone);
        key->rt_last_valley = max(key->rt_last_peak - conf_rt.sensitivity, valley_deadzone);
    }

    if (key->mapped_value <= key->rt_last_valley && key->mapped_value <= peak_deadzone) {
        key->is_pressed = false;
        key->rt_last_valley = max(key->mapped_value, valley_deadzone);
        key->rt_last_peak = min(key->rt_last_valley + conf_rt.sensitivity, peak_deadzone);
    }
}

bool check_key_press(analog_key_t *key) {
    if (!key || key->pin == NO_PIN) return false;

    uint16_t pin_value = get_magnetic_strength_by_pin(key->pin);

    if (pin_value < key->min_released_threshold) {
        key->min_released_threshold = pin_value;
    }

    if (!calibration_done && pin_value > key->min_released_threshold) {
        key->min_released_threshold++;
    }
    // Slow recovery of the minimum
    else if (!key->is_pressed && pin_value >= key->min_released_threshold) {
        if (++key->min_value_recovery_timer >= (get_matrix_scan_rate() / 100)) { // 100 times per second
            key->min_value_recovery_timer = 0;
            if (key->min_released_threshold < ANALOG_MAX) {
                key->min_released_threshold++;
            }
        }
    }

    // Update max only if the value exceeds min + margin (actual press)
    if (pin_value > key->max_pressed_threshold &&
        pin_value > key->min_released_threshold + MIN_ACTUATION_DELTA) {
        key->max_pressed_threshold = pin_value;
    }

    // The range has not yet been defined — the key has not been pressed even once
    if (key->max_pressed_threshold <= key->min_released_threshold + MIN_ACTUATION_DELTA) {
        return false;
    }
    
    key->value = pin_value;
    key->mapped_value = map(
        pin_value,
        key->min_released_threshold,
        key->max_pressed_threshold,
        0, MAX_RANGE
    );
    key->percent = map(
        pin_value,
        key->min_released_threshold,
        key->max_pressed_threshold,
        0, 100
    );

    if (!calibration_done) return false;

    if (conf_rt.enabled) {
        process_rapid_trigger(key);
    } else {
        key->is_pressed = key->percent >= conf_rt.actuation_percent;
    }
    return key->is_pressed;
}

void rapid_trigger_reset_states(void) {
    for (uint16_t row = 0; row < ROWS_PER_HAND; row++) {
        for (uint16_t col = 0; col < MATRIX_COLS; col++) {
            analog_keys[row][col].rt_last_peak   = MAX_RANGE >> 1;
            analog_keys[row][col].rt_last_valley = DEADZONE_DELTA;
        }
    }
}

void matrix_init_custom(void) {
    calibration_done = false;
    calibration_start = timer_read();

    analog_dma_init();

    const pin_t (*selected_pins)[MATRIX_COLS] = is_keyboard_left() ? left_pins : right_pins;

    for (uint16_t row = 0; row < ROWS_PER_HAND; row++) {
        for (uint16_t col = 0; col < MATRIX_COLS; col++) {
            pin_t pin = selected_pins[row][col];
            analog_keys[row][col].pin = pin;
            analog_keys[row][col].min_released_threshold = ANALOG_MAX; // will recalculate itself later
            analog_keys[row][col].max_pressed_threshold = 0;
            analog_keys[row][col].is_pressed = false;
            analog_keys[row][col].rt_last_peak = MAX_RANGE >> 1;
            analog_keys[row][col].rt_last_valley = DEADZONE_DELTA;
            analog_keys[row][col].min_value_recovery_timer = 0;

            // Switch all involved pins to analog mode without pull-up.
            if (pin != NO_PIN) {
                palSetLineMode(pin, PAL_MODE_INPUT_ANALOG);
            }
        }
    }
}

bool matrix_scan_custom(matrix_row_t current_matrix[]) {
    // collecting data for DMA during the first 50 ms, making no calculations
    if (!calibration_done && timer_elapsed(calibration_start) < 50) return false;
    // calibrating analog_keys values for a second
    if (!calibration_done && timer_elapsed(calibration_start) > 1000) calibration_done = true;

    bool matrix_has_changed = false;
    matrix_row_t row_state;

    for (uint16_t row = 0; row < ROWS_PER_HAND; row++) {
        row_state = 0;
        for (uint16_t col = 0; col < MATRIX_COLS; col++) {
            analog_key_t *key = &analog_keys[row][col];

            if (check_key_press(key)) {
                row_state |= (1 << col);
            }
        }

        if (current_matrix[row] != row_state) {
            current_matrix[row] = row_state;
            matrix_has_changed = true;
        }
    }

    return matrix_has_changed;
}