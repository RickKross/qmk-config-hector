#pragma once
#include <stdint.h>
#include "analog.h"

// key count per ADC channel
#define ADC1_NUM_CH   5
#define ADC2_NUM_CH   8
#define ADC3_NUM_CH   3
#define ADC4_NUM_CH   3

#define OVERSAMPLING_FACTOR 16

void analog_dma_init(void);
uint16_t get_magnetic_strength_by_pin(pin_t pin);
