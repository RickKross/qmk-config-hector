#include "analog_dma.h" 
#include "mcuconf.h"
#include "quantum.h"

#define ADC_SAMPLING_RATE ADC_SMPR_SMP_601P5

static volatile adcsample_t adc1_buffer[ADC1_NUM_CH * OVERSAMPLING_FACTOR];
static volatile adcsample_t adc2_buffer[ADC2_NUM_CH * OVERSAMPLING_FACTOR];
static volatile adcsample_t adc3_buffer[ADC3_NUM_CH * OVERSAMPLING_FACTOR];
static volatile adcsample_t adc4_buffer[ADC4_NUM_CH * OVERSAMPLING_FACTOR];

static const ADCConversionGroup adc1_group_cfg = {
    .circular     = TRUE,
    .num_channels = ADC1_NUM_CH,
    .end_cb       = NULL,
    .error_cb     = NULL,
    .cfgr         = ADC_RESOLUTION | ADC_CFGR_CONT,
    .smpr         = {
        [0] = ADC_SMPR1_SMP_AN1(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN2(ADC_SAMPLING_RATE) |
              ADC_SMPR1_SMP_AN3(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN4(ADC_SAMPLING_RATE) |
              ADC_SMPR1_SMP_AN8(ADC_SAMPLING_RATE)
    },

    .sqr          = {
        [0] = ADC_SQR1_SQ1_N(1) | ADC_SQR1_SQ2_N(2) | ADC_SQR1_SQ3_N(3) | ADC_SQR1_SQ4_N(4),
        [1] = ADC_SQR2_SQ5_N(8),
        [2] = 0,
        [3] = 0
    }
};


static const ADCConversionGroup adc2_group_cfg = {
    .circular     = TRUE,
    .num_channels = ADC2_NUM_CH,
    .end_cb       = NULL,
    .error_cb     = NULL,
    .cfgr         = ADC_RESOLUTION | ADC_CFGR_CONT,
    .smpr         = {
        [0] = ADC_SMPR1_SMP_AN1(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN2(ADC_SAMPLING_RATE) |
              ADC_SMPR1_SMP_AN3(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN4(ADC_SAMPLING_RATE) |
              ADC_SMPR1_SMP_AN5(ADC_SAMPLING_RATE),
        [1] = ADC_SMPR2_SMP_AN11(ADC_SAMPLING_RATE) | ADC_SMPR2_SMP_AN12(ADC_SAMPLING_RATE) |
              ADC_SMPR2_SMP_AN14(ADC_SAMPLING_RATE),
    },

    .sqr          = {
        [0] = ADC_SQR1_SQ1_N(1) | ADC_SQR1_SQ2_N(2) | ADC_SQR1_SQ3_N(3) | ADC_SQR1_SQ4_N(4),
        [1] = ADC_SQR2_SQ5_N(5) | ADC_SQR2_SQ6_N(11) | ADC_SQR2_SQ7_N(12) | ADC_SQR2_SQ8_N(14),
        [2] = 0,
        [3] = 0
    }
};


static const ADCConversionGroup adc3_group_cfg = {
    .circular     = TRUE,
    .num_channels = ADC3_NUM_CH,
    .end_cb       = NULL,
    .error_cb     = NULL,
    .cfgr         = ADC_RESOLUTION | ADC_CFGR_CONT,
    .smpr         = {
        [0] = ADC_SMPR1_SMP_AN1(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN5(ADC_SAMPLING_RATE),
        [1] = ADC_SMPR2_SMP_AN12(ADC_SAMPLING_RATE)
    },

    .sqr          = {
        [0] = ADC_SQR1_SQ1_N(1) | ADC_SQR1_SQ2_N(5) | ADC_SQR1_SQ3_N(12),
        [1] = 0,
        [2] = 0,
        [3] = 0
    }
};


static const ADCConversionGroup adc4_group_cfg = {
    .circular     = TRUE,
    .num_channels = ADC4_NUM_CH,
    .end_cb       = NULL,
    .error_cb     = NULL,
    .cfgr         = ADC_RESOLUTION | ADC_CFGR_CONT,
    .smpr         = {
        [0] = ADC_SMPR1_SMP_AN3(ADC_SAMPLING_RATE) | ADC_SMPR1_SMP_AN4(ADC_SAMPLING_RATE) |
              ADC_SMPR1_SMP_AN5(ADC_SAMPLING_RATE)
    },

    .sqr          = {
        [0] = ADC_SQR1_SQ1_N(3) | ADC_SQR1_SQ2_N(4) | ADC_SQR1_SQ3_N(5),
        [1] = 0,
        [2] = 0,
        [3] = 0
    }
};


void analog_dma_init(void) {
    adcStart(&ADCD1, NULL);
    adcStart(&ADCD2, NULL);
    adcStart(&ADCD3, NULL);
    adcStart(&ADCD4, NULL);

    adcStartConversion(&ADCD1, &adc1_group_cfg, (adcsample_t *)adc1_buffer, OVERSAMPLING_FACTOR);
    adcStartConversion(&ADCD2, &adc2_group_cfg, (adcsample_t *)adc2_buffer, OVERSAMPLING_FACTOR);
    adcStartConversion(&ADCD3, &adc3_group_cfg, (adcsample_t *)adc3_buffer, OVERSAMPLING_FACTOR);
    adcStartConversion(&ADCD4, &adc4_group_cfg, (adcsample_t *)adc4_buffer, OVERSAMPLING_FACTOR);
}

uint16_t get_oversampled_adc_value(const volatile adcsample_t *buffer, uint8_t total_channels, uint8_t channel_index) {
    uint32_t sum = 0;

    for (uint8_t i = 0; i < OVERSAMPLING_FACTOR; i++) {
        sum += buffer[i * total_channels + channel_index];
    }

    return (uint16_t)(sum >> 2);
}

uint16_t get_analog_value_by_pin(pin_t pin) {
    adc_mux mux = pinToMux(pin);


    switch (mux.adc) {
        case 0:
            switch (mux.input) {
            case ADC_CHANNEL_IN1: return get_oversampled_adc_value(adc1_buffer, ADC1_NUM_CH, 0);
            case ADC_CHANNEL_IN2: return get_oversampled_adc_value(adc1_buffer, ADC1_NUM_CH, 1);
            case ADC_CHANNEL_IN3: return get_oversampled_adc_value(adc1_buffer, ADC1_NUM_CH, 2);
            case ADC_CHANNEL_IN4: return get_oversampled_adc_value(adc1_buffer, ADC1_NUM_CH, 3);
            case ADC_CHANNEL_IN8: return get_oversampled_adc_value(adc1_buffer, ADC1_NUM_CH, 4);
            default: return 0;
            }
        case 1:
            switch (mux.input) {
            case ADC_CHANNEL_IN1: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 0);
            case ADC_CHANNEL_IN2: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 1);
            case ADC_CHANNEL_IN3: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 2);
            case ADC_CHANNEL_IN4: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 3);
            case ADC_CHANNEL_IN5: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 4);
            case ADC_CHANNEL_IN11: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 5);
            case ADC_CHANNEL_IN12: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 6);
            case ADC_CHANNEL_IN14: return get_oversampled_adc_value(adc2_buffer, ADC2_NUM_CH, 7);
            default: return 0;
            }
        case 2:
            switch (mux.input) {
            case ADC_CHANNEL_IN1: return get_oversampled_adc_value(adc3_buffer, ADC3_NUM_CH, 0);
            case ADC_CHANNEL_IN5: return get_oversampled_adc_value(adc3_buffer, ADC3_NUM_CH, 1);
            case ADC_CHANNEL_IN12: return get_oversampled_adc_value(adc3_buffer, ADC3_NUM_CH, 2);
            default: return 0;
            }
        case 3:
            switch (mux.input) {
            case ADC_CHANNEL_IN3: return get_oversampled_adc_value(adc4_buffer, ADC4_NUM_CH, 0);
            case ADC_CHANNEL_IN4: return get_oversampled_adc_value(adc4_buffer, ADC4_NUM_CH, 1);
            case ADC_CHANNEL_IN5: return get_oversampled_adc_value(adc4_buffer, ADC4_NUM_CH, 2);
            default: return 0;
            }

        default: return 0;
    }
}

uint16_t get_magnetic_strength_by_pin(pin_t pin) {
    uint16_t analog_value = get_analog_value_by_pin(pin);
    uint16_t middle_point = 1 << 13;

    return analog_value > middle_point? analog_value - middle_point : middle_point - analog_value;
}
