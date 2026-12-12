/*
 * PD board voltage display firmware, ATtiny1616 (U2), avr-gcc.
 *
 * Pin map (from the PD schematic nets):
 *   PA1..PA7 -> R16..R22 -> segments A..G   (active LOW: the MCU sinks cathode current)
 *   PB5      -> R23      -> DP              (active LOW)
 *   PC0/PC1/PC2 -> R25/R27/R29 -> Q3/Q4/Q5 BSS84 gates -> digit anodes U3 (left) / U4 / U5 (right)
 *                  (active LOW; R24/R26/R28 100k pull-ups keep digits off while the MCU is in reset)
 *   PB1 = AIN10  <- R14 47k / R15 4.7k divider from VDC, C14 100 nF filter
 *   PA0 = UPDI on J3 (pin 1 +3V3, pin 2 UPDI, pin 3 GND)
 *   PB0, PB2, PB3, PB4, PC3: unused, pulled up.
 *
 * Clock: 20 MHz internal oscillator (factory OSCCFG) / 4 = 5 MHz, inside the 0-10 MHz
 * envelope for the 3.3 V rail. Display: 1.5 kHz multiplex interrupt, 500 Hz per digit.
 * Measurement: 64-sample hardware accumulation every 50 ms, 8-deep moving average,
 * display refreshed 4 times per second.
 * Calibration: optional uint16 gain (x1e-4) at EEPROM address 0; erased/out of range = 1.0000.
 */
#ifndef F_CPU
#define F_CPU 5000000UL
#endif

#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/eeprom.h>
#include <avr/sleep.h>
#include <avr/wdt.h>

#include "display_logic.h"

#define MUX_HZ        1500u
#define DIGIT_MASK    (PIN0_bm | PIN1_bm | PIN2_bm)
#define SEG_PORTA     0xFEu                 /* PA1..PA7; PA0 (UPDI) is never touched */
#define TICKS_PER_50MS (MUX_HZ / 20u)
#define LAMP_TEST_TICKS (MUX_HZ / 2u)      /* 0.5 s "8.8.8." at power-up */

static volatile uint8_t frame[3];
static volatile uint16_t ticks;

ISR(TCA0_OVF_vect)
{
    static uint8_t digit;
    uint8_t pattern;

    TCA0.SINGLE.INTFLAGS = TCA_SINGLE_OVF_bm;
    PORTC.OUTSET = DIGIT_MASK;              /* all digits off before changing segments */
    pattern = frame[digit];
    PORTA.OUTSET = SEG_PORTA;               /* all segments off */
    PORTA.OUTCLR = (uint8_t)((pattern & 0x7Fu) << 1);
    if (pattern & SEG_DP)
        PORTB.OUTCLR = PIN5_bm;
    else
        PORTB.OUTSET = PIN5_bm;
    PORTC.OUTCLR = (uint8_t)(1u << digit);  /* this digit on */
    if (++digit >= 3u)
        digit = 0;
    ticks++;
}

static uint16_t ticks_now(void)
{
    uint16_t t;
    cli();
    t = ticks;
    sei();
    return t;
}

static void show(const uint8_t p[3])
{
    cli();
    frame[0] = p[0];
    frame[1] = p[1];
    frame[2] = p[2];
    sei();
}

static void clock_init(void)
{
    _PROTECTED_WRITE(CLKCTRL.MCLKCTRLB, CLKCTRL_PDIV_4X_gc | CLKCTRL_PEN_bm);
}

static void io_init(void)
{
    PORTC.OUTSET = DIGIT_MASK;              /* drive digits off before enabling outputs */
    PORTC.DIRSET = DIGIT_MASK;
    PORTA.OUTSET = SEG_PORTA;
    PORTA.DIRSET = SEG_PORTA;
    PORTB.OUTSET = PIN5_bm;
    PORTB.DIRSET = PIN5_bm;

    PORTB.PIN1CTRL = PORT_ISC_INPUT_DISABLE_gc;   /* analog input: no digital buffer */
    PORTB.PIN0CTRL = PORT_PULLUPEN_bm;
    PORTB.PIN2CTRL = PORT_PULLUPEN_bm;
    PORTB.PIN3CTRL = PORT_PULLUPEN_bm;
    PORTB.PIN4CTRL = PORT_PULLUPEN_bm;
    PORTC.PIN3CTRL = PORT_PULLUPEN_bm;
}

static void timer_init(void)
{
    TCA0.SINGLE.PER = (uint16_t)(F_CPU / MUX_HZ - 1u);
    TCA0.SINGLE.INTCTRL = TCA_SINGLE_OVF_bm;
    TCA0.SINGLE.CTRLA = TCA_SINGLE_CLKSEL_DIV1_gc | TCA_SINGLE_ENABLE_bm;
}

static void adc_init(void)
{
    VREF.CTRLA = VREF_ADC0REFSEL_2V5_gc;
    ADC0.CTRLB = ADC_SAMPNUM_ACC64_gc;
    /* 5 MHz / 4 = 1.25 MHz ADC clock (10-bit limit 1.5 MHz); reduced sampling cap for Vref >= 1 V */
    ADC0.CTRLC = ADC_SAMPCAP_bm | ADC_REFSEL_INTREF_gc | ADC_PRESC_DIV4_gc;
    ADC0.CTRLD = ADC_INITDLY_DLY32_gc;
    ADC0.SAMPCTRL = 4;                      /* extra sample time; C14 makes the source stiff */
    ADC0.MUXPOS = ADC_MUXPOS_AIN10_gc;      /* PB1 */
    ADC0.CTRLA = ADC_ENABLE_bm;             /* 10-bit, single conversion */
}

static uint16_t adc_read_acc64(void)
{
    ADC0.INTFLAGS = ADC_RESRDY_bm;
    ADC0.COMMAND = ADC_STCONV_bm;
    while (!(ADC0.INTFLAGS & ADC_RESRDY_bm))
        wdt_reset();
    return ADC0.RES;                         /* sum of 64 conversions, 0..65472 */
}

int main(void)
{
    static const uint8_t lamp[3] = {0xFF, 0xFF, 0xFF};
    fmt_state_t fmt = {0};
    avg8_t avg;
    uint8_t out[3];
    uint16_t gain, last_sample, last_show;
    uint8_t samples_since_show = 0;

    clock_init();
    io_init();
    timer_init();
    adc_init();
    avg8_init(&avg);
    gain = gain_or_default(eeprom_read_word((const uint16_t *)0));
    _PROTECTED_WRITE(WDT.CTRLA, WDT_PERIOD_1KCLK_gc);   /* ~1 s watchdog */

    show(lamp);
    sei();
    set_sleep_mode(SLEEP_MODE_IDLE);

    last_sample = last_show = ticks_now();
    while ((uint16_t)(ticks_now() - last_show) < LAMP_TEST_TICKS) {
        wdt_reset();
        sleep_mode();
    }

    for (;;) {
        wdt_reset();
        if ((uint16_t)(ticks_now() - last_sample) >= TICKS_PER_50MS) {
            uint16_t acc, mean;
            last_sample += TICKS_PER_50MS;
            acc = adc_read_acc64();
            mean = avg8_push(&avg, acc);
            if (++samples_since_show >= 5u) {        /* 4 display updates per second */
                samples_since_show = 0;
                format_mv(vdc_mv(mean, gain), acc >= ADC_FULL_ACC - ADC_SAMPLES, &fmt, out);
                show(out);
            }
        }
        sleep_mode();
    }
}
