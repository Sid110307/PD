#include "display_logic.h"

const uint8_t seg_digit[10] = {
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,          /* 0 */
    SEG_B | SEG_C,                                          /* 1 */
    SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,                  /* 2 */
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,                  /* 3 */
    SEG_B | SEG_C | SEG_F | SEG_G,                          /* 4 */
    SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,                  /* 5 */
    SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,          /* 6 */
    SEG_A | SEG_B | SEG_C,                                  /* 7 */
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,  /* 8 */
    SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,          /* 9 */
};

uint16_t gain_or_default(uint16_t stored)
{
    if (stored < GAIN_MIN || stored > GAIN_MAX)
        return GAIN_UNITY;
    return stored;
}

uint16_t vdc_mv(uint32_t acc64, uint16_t gain_e4)
{
    /* mv = acc * Vref * ratio / (1024 * 64), rounded.  acc <= 65472, so acc * 27500 < 2^31. */
    uint32_t mv = (acc64 * (uint32_t)(VREF_MV * DIVIDER_RATIO) + 32768u) >> 16;
    mv = (mv * gain_e4 + GAIN_UNITY / 2u) / GAIN_UNITY;
    if (mv > 65535u)
        mv = 65535u;
    return (uint16_t)mv;
}

void format_mv(uint16_t mv, uint8_t overrange, fmt_state_t *st, uint8_t out[3])
{
    if (overrange) {
        out[0] = GLYPH_O;
        out[1] = GLYPH_L;
        out[2] = GLYPH_BLANK;
        return;
    }
    if (st->range == 0 && mv >= RANGE_UP_MV)
        st->range = 1;
    else if (st->range == 1 && mv < RANGE_DOWN_MV)
        st->range = 0;

    if (st->range == 0) {                       /* X.XX */
        uint16_t cv = (uint16_t)((mv + 5u) / 10u);
        if (cv > 999u)
            cv = 999u;
        out[0] = seg_digit[cv / 100u] | SEG_DP;
        out[1] = seg_digit[(cv / 10u) % 10u];
        out[2] = seg_digit[cv % 10u];
    } else {                                    /* XX.X, leading blank below 10 V */
        uint16_t dv = (uint16_t)((mv + 50u) / 100u);
        if (dv > 999u)
            dv = 999u;
        out[0] = (dv >= 100u) ? seg_digit[dv / 100u] : GLYPH_BLANK;
        out[1] = seg_digit[(dv / 10u) % 10u] | SEG_DP;
        out[2] = seg_digit[dv % 10u];
    }
}

void avg8_init(avg8_t *a)
{
    uint8_t i;
    for (i = 0; i < 8u; i++)
        a->buf[i] = 0;
    a->sum = 0;
    a->idx = 0;
    a->filled = 0;
}

uint16_t avg8_push(avg8_t *a, uint16_t sample)
{
    a->sum -= a->buf[a->idx];
    a->buf[a->idx] = sample;
    a->sum += sample;
    a->idx = (uint8_t)((a->idx + 1u) & 7u);
    if (a->filled < 8u)
        a->filled++;
    return (uint16_t)((a->sum + a->filled / 2u) / a->filled);
}
