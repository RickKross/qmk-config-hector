#include "utils.h"
#include "config.h"
#include <stdint.h>
#include <ch.h>
#include <hal.h>
#include "quantum.h"

uint16_t map(uint16_t x, uint16_t in_min, uint16_t in_max, uint16_t out_min, uint16_t out_max) {
    if (in_min == in_max) return x < in_min ? out_min : out_max;

    uint16_t a = x < in_min ? 0 : x - in_min;
    uint32_t result = ((uint32_t)a * (out_max - out_min)) / (in_max - in_min) + out_min;

    return (result > out_max) ? out_max : (uint16_t)result;
}

uint16_t min(uint16_t a, uint16_t b){
    return (a < b) ? a : b;
}

uint16_t max(uint16_t a, uint16_t b){
    return (a > b) ? a : b;
}

#ifdef CONSOLE_ENABLE
char* get_pin_name(pin_t pin) {
    switch (pin) {
        case A0:  return "PA0";
        case A1:  return "PA1";
        case A2:  return "PA2";
        case A3:  return "PA3";
        case A4:  return "PA4";
        case A5:  return "PA5";
        case A6:  return "PA6";
        case A7:  return "PA7";
        case B0:  return "PB0";
        case B1:  return "PB1";
        case B2:  return "PB2";
        case B11: return "PB11";
        case B12: return "PB12";
        case B13: return "PB13";
        case B14: return "PB14";
        case B15: return "PB15";
        case C0:  return "PC0";
        case C1:  return "PC1";
        case C2:  return "PC2";
        case C3:  return "PC3";
        case C4:  return "PC4";
        case C5:  return "PC5";
        default: return "UNKNOWN";
    }
}
#endif