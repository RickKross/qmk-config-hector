#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool enabled;
    uint16_t sensitivity;
    uint8_t actuation_percent;
} rapid_trigger_config_t;

extern rapid_trigger_config_t conf_rt;