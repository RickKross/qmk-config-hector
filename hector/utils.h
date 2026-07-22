#pragma once
#include <stdint.h>
#include <ch.h>
#include <hal.h>
#include "quantum.h"

// maps X from range [in_min; in_max] to range [out_min; out_max]
uint16_t map(uint16_t x, uint16_t in_min, uint16_t in_max, uint16_t out_min, uint16_t out_max);

// max and min of two given values
uint16_t min(uint16_t a, uint16_t b);
uint16_t max(uint16_t a, uint16_t b);

#ifdef CONSOLE_ENABLE
char* get_pin_name(pin_t pin);
#endif