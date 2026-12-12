/*
 * Hardware-independent logic for the PD board voltage display.
 * Compiled for the ATtiny1616 and, unchanged, for the host unit tests (test_host.c).
 */
#ifndef DISPLAY_LOGIC_H
#define DISPLAY_LOGIC_H

#include <stdint.h>

/* Logical segment bits (1 = lit). main.c maps them to pins: A..G -> PA1..PA7, DP -> PB5. */
#define SEG_A  0x01u
#define SEG_B  0x02u
#define SEG_C  0x04u
#define SEG_D  0x08u
#define SEG_E  0x10u
#define SEG_F  0x20u
#define SEG_G  0x40u
#define SEG_DP 0x80u

#define GLYPH_BLANK 0x00u
#define GLYPH_DASH  SEG_G
#define GLYPH_O     (SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F)
#define GLYPH_L     (SEG_D | SEG_E | SEG_F)

extern const uint8_t seg_digit[10];

/*
 * Measurement chain: VDC -> R14 47k / R15 4.7k (exactly 1/11) -> PB1 (AIN10), 10-bit ADC,
 * 2.5 V internal reference, hardware accumulation of 64 samples (acc64 = sum, 0..65472).
 * Full scale is 2.5 V * 11 = 27.5 V.
 */
#define ADC_SAMPLES      64u
#define ADC_FULL_ACC     (1023u * ADC_SAMPLES)
#define VREF_MV          2500u
#define DIVIDER_RATIO    11u
#define GAIN_UNITY       10000u      /* calibration gain, 1.0000 */
#define GAIN_MIN         9000u       /* accepted EEPROM calibration range: +/-10 % */
#define GAIN_MAX         11000u

/* Sanitise a calibration word read from EEPROM (0xFFFF = erased). */
uint16_t gain_or_default(uint16_t stored);

/* Convert a 64-sample accumulation to millivolts at VDC, applying gain (x1e-4). */
uint16_t vdc_mv(uint32_t acc64, uint16_t gain_e4);

/* Display range with hysteresis so the decimal point does not flicker near 10 V. */
typedef struct {
    uint8_t range;          /* 0: "X.XX" (below 10 V), 1: "XX.X" */
} fmt_state_t;

#define RANGE_UP_MV   9995u   /* would round to "10.00": switch to XX.X */
#define RANGE_DOWN_MV 9900u   /* back to X.XX below 9.90 V */

/*
 * Render millivolts into three segment patterns (left to right).
 * overrange != 0 shows "OL " (ADC saturated, VDC above ~27.4 V).
 */
void format_mv(uint16_t mv, uint8_t overrange, fmt_state_t *st, uint8_t out[3]);

/* Moving average of the last 8 accumulations (0.4 s at the 20 Hz sample rate). */
typedef struct {
    uint16_t buf[8];
    uint32_t sum;
    uint8_t idx;
    uint8_t filled;
} avg8_t;

void avg8_init(avg8_t *a);
uint16_t avg8_push(avg8_t *a, uint16_t sample);   /* returns the current mean */

#endif
