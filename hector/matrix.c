#include <stdint.h>
#include "matrix.h"
#include "analog.h"
#include "timer.h"
#include "print.h"
// local:
#include "analog_dma.h"
#include "gpio.h"
#include "rapid_trigger.h"
#include "travel.h"
#include "utils.h"
#include "console_stream.h"

#define ROWS_PER_HAND (MATRIX_ROWS / 2)
static pin_t left_pins[ROWS_PER_HAND][MATRIX_COLS] = DIRECT_PINS;
static pin_t right_pins[ROWS_PER_HAND][MATRIX_COLS] = DIRECT_PINS_RIGHT;

static bool calibration_done = false;
static uint16_t calibration_start = 0;

bool check_key_press(uint8_t row, uint8_t col, pin_t pin) {
    if (pin == NO_PIN) return false;

    travel_feed(row, col, get_magnetic_strength_by_pin(pin));

    // keys report unpressed until the boot calibration window is over
    if (!calibration_done) return false;

    bool pressed = rapid_trigger_update(row, col, travel_mm10(row, col));
    // dia Key Tester [ANALOG] stream: no-op unless enabled over VIA
    console_stream_sample(row, col, pressed);
    return pressed;
}

void matrix_init_custom(void) {
    calibration_done = false;
    calibration_start = timer_read();

    analog_dma_init();
    travel_init();
    rapid_trigger_reset_states();

    const pin_t (*selected_pins)[MATRIX_COLS] = is_keyboard_left() ? left_pins : right_pins;

    for (uint8_t row = 0; row < ROWS_PER_HAND; row++) {
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            pin_t pin = selected_pins[row][col];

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
    // calibrating key baselines for a second
    if (!calibration_done && timer_elapsed(calibration_start) > 1000) calibration_done = true;

    bool matrix_has_changed = false;
    matrix_row_t row_state;

    // travel.c and rapid_trigger.c address the full 8x6 matrix, so the local
    // rows are shifted to their half's offset; the matrix bits themselves
    // stay local (the split transport merges the halves)
    const pin_t (*selected_pins)[MATRIX_COLS] = is_keyboard_left() ? left_pins : right_pins;
    uint8_t row_offset = is_keyboard_left() ? 0 : ROWS_PER_HAND;

    for (uint8_t row = 0; row < ROWS_PER_HAND; row++) {
        row_state = 0;
        for (uint8_t col = 0; col < MATRIX_COLS; col++) {
            if (check_key_press(row + row_offset, col, selected_pins[row][col])) {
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
