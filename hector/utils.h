#pragma once
#include <stdint.h>
#include <ch.h>
#include <hal.h>
#include "quantum.h"

// maps X from range [in_min; in_max] to range [out_min; out_max]
uint16_t map(uint16_t x, uint16_t in_min, uint16_t in_max, uint16_t out_min, uint16_t out_max);

// max and min of two given values
uint8_t min(uint8_t a, uint8_t b);
uint8_t max(uint8_t a, uint8_t b);

char* get_pin_name(pin_t pin);