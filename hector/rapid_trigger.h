#pragma once

#include <stdint.h>
#include <stdbool.h>

// firmware-side limits, mirrored by the ranges offered in the VIA UI
#define RT_SENSITIVITY_MIN 50
#define RT_SENSITIVITY_MAX 500
// 15% deadzones at both edges: values outside this band are unreachable or
// would actuate on key weight alone, so they are clamped/rejected
#define ACTUATION_PERCENT_MIN 15
#define ACTUATION_PERCENT_MAX 85

typedef struct {
    bool enabled;
    uint16_t sensitivity;
    uint8_t actuation_percent;
} rapid_trigger_config_t;

extern rapid_trigger_config_t conf_rt;

// Forgets the tracked rapid trigger extremes, so that switching the mode or
// sensitivity at runtime cannot leave keys stuck in a stale press/release state.
void rapid_trigger_reset_states(void);