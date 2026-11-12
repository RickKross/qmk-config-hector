#pragma once

#define DYNAMIC_KEYMAP_LAYER_COUNT 8

#define EE_HANDS

#define NO_AUTO_SHIFT_TAB
#define NO_AUTO_SHIFT_ALPHA
#define AUTO_SHIFT_REPEAT

#define USB_MAX_POWER_CONSUMPTION 500

#define SERIAL_USART_DRIVER SD1
#define SERIAL_USART_FULL_DUPLEX
#define SERIAL_USART_PIN_SWAP
#define SERIAL_USART_SPEED 921600
#define SERIAL_USART_TIMEOUT 100

#define SPLIT_USB_TIMEOUT 500

// Keyboard-level split transaction: pushes the magnetic switch settings from
// the master half to the slave, since each half runs its own key detection.
#define SPLIT_TRANSACTION_IDS_KB RPC_ID_MAGNETIC_CONFIG

#define ANALOG_MAX          10000
#define MIN_ACTUATION_DELTA 200
#define MAX_RANGE           4095 // 12 bit

#define DEADZONE_DELTA      400
#define ACTUATION_PERCENT   50    // percent, for non-rapid-trigger-press-checking

#define RAPID_TRIGGER_ENABLED false
// how much in absolute value (0..MAX_RANGE) you should move key to release or press it again
// lower = more sensitively and also may be noisy
// TODO: test carefully
#define RAPID_TRIGGER_SENSITIVITY 100

#define DEBUG_MATRIX_SCAN_RATE // needed for the get_matrix_scan_rate() to work
