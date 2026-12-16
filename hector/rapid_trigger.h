#pragma once

#include <stdint.h>
#include <stdbool.h>

// Firmware-side limits, mirrored by the ranges offered in the VIA UI.
// Every value is expressed in 0.1 mm units ("mm10"), derived from the
// per-key calibrated span and the configured switch travel length below.
#define RT_SENSITIVITY_MM10_MIN 1   // 0.1 mm
#define RT_SENSITIVITY_MM10_MAX 20  // 2.0 mm
#define STATIC_HYSTERESIS_MM10_MIN 1 // 0.1 mm
#define STATIC_HYSTERESIS_MM10_MAX 20 // 2.0 mm
#define ACTUATION_MM10_MIN 2        // 0.2 mm
#define ACTUATION_MM10_MAX 35       // 3.5 mm
#define FULL_TRAVEL_MM10_MIN 20     // 2.0 mm
#define FULL_TRAVEL_MM10_MAX 50     // 5.0 mm

// Compile-time defaults, used when no EEPROM word has been saved yet
#define DEFAULT_RAPID_TRIGGER_ENABLED false
#define DEFAULT_ACTUATION_MM10 20
#define DEFAULT_STATIC_HYSTERESIS_MM10 3 // 0.3 mm
#define DEFAULT_RT_PRESS_MM10 3
#define DEFAULT_RT_RELEASE_MM10 3
#define DEFAULT_FULL_TRAVEL_MM10 40

typedef struct {
    bool    enabled;          // rapid trigger on/off (static actuation when off)
    uint8_t actuation_mm10;   // static actuation point, 0.2..3.5 mm
    uint8_t static_hysteresis_mm10; // static-mode release hysteresis, 0.1..2.0 mm
    uint8_t rt_press_mm10;    // re-press travel, 0.1..2.0 mm
    uint8_t rt_release_mm10;  // release travel, 0.1..2.0 mm
    uint8_t full_travel_mm10; // switch travel length, 2.0..5.0 mm
} rapid_trigger_config_t;

extern rapid_trigger_config_t conf_rt;

// Forgets the tracked rapid trigger extremes, so that switching the mode or
// sensitivity at runtime cannot leave keys stuck in a stale press/release state.
void rapid_trigger_reset_states(void);

// Rapid trigger state machine (semantics ported from Keychron
// action_rapid_trigger.c): separate press/release sensitivities, anchors
// re-attached on every travel change, bottom-out flicker guard. Feed the
// current travel of a key; returns true while the key counts as pressed.
// Falls back to a static actuation point with fixed hysteresis when
// conf_rt.enabled == false.
bool rapid_trigger_update(uint8_t row, uint8_t col, uint16_t travel_mm10);
