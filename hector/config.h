#pragma once

#define DYNAMIC_KEYMAP_LAYER_COUNT 8

#define EE_HANDS

#define NO_AUTO_SHIFT_TAB
#define NO_AUTO_SHIFT_ALPHA
#define AUTO_SHIFT_REPEAT

#define TAPPING_TERM 200
#define AUTO_SHIFT_TIMEOUT TAPPING_TERM

// hold both shifts (home-row SFT_F + SFT_J) to turn on Caps Word
#define BOTH_SHIFTS_TURNS_ON_CAPS_WORD

// combo window shortened from the 50 ms default: misfires on fast same-hand bigrams like "df"
#define COMBO_TERM 35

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

// assumed raw span (min_raw + DEFAULT_SPAN_RAW) used until a key records its
// first real press, so a never-pressed key still actuates right after the
// boot calibration window; tunable, ~20% of the 8192 polarity-folded scale
#define DEFAULT_SPAN_RAW    1600

// static mode: release at actuation - STATIC_HYSTERESIS_MM10 (0.3 mm)
#define STATIC_HYSTERESIS_MM10 3
// rapid trigger: releases blocked within 0.3 mm of the full travel, so a key
// resting at the bottom cannot flicker released on sensor noise
#define BOTTOM_DEADZONE_MM10 3

#define DEBUG_MATRIX_SCAN_RATE // needed for the get_matrix_scan_rate() to work
