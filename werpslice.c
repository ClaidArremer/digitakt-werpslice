/* SPDX-License-Identifier: GPL-3.0-or-later */
/* WERPSLICE for the Digitakt mk1 (OS 1.54): an SRC machine that plays a sample as WERP does, stretched
 * to the tempo in segments, and adds the SLICE machine's slice grid. A trig starts the loop at a slice
 * (SLIC) instead of its beginning, plays LEN slices of it in time and stops, or loops them in the LOOP
 * play modes. GRID cuts the loop into 4, 8, 16, 32 or 64 even slices, as SLICE's GRID does.
 *
 * It is WERP underneath (render 1): the stock renderer plays it, and two stock routines are wrapped:
 *  - 0x400ece8e moves each WERP track's position once a block and says which tracks start a segment.
 *    WERPSLICE's tracks are taken out of it and moved here instead, inside their slice region.
 *  - 0x40074ebe gives a segment's start and end frames from the sample's 256-point table. For a
 *    WERPSLICE track the segment is never longer than a slice and never runs past the region's end.
 *
 * One page: TUNE MODE SLIC SAMP LEN GRID BARS LEV (0.2; PLAY, SEG and BR are fixed).  SLIC, LEN and GRID take MIDI CC
 * 24, 25 and 26 on the track's channel; the rest keep the stock CCs (16-23). */
#include "digitakt-mk1/core3.h"

#ifndef GFX_TEXT_Y
#define GFX_TEXT_Y  1
#endif

#define WS_ID       42
#define T_TOTAL     1382400000          /* WERP's position range: 256 units of 5,400,000 */
#define UNIT        5400000
#define TABLE       ((const uint32_t *)0x402fa380)  /* 256 points a sample slot */

struct wst { int32_t P, Q, X, bnd, active; };      /* the stock WERP state, 20 bytes a track */
#define WST         ((volatile struct wst *)0x439cc948)

/* the knobs: fw_voice_params[53 t + k], k = slot - 17 */
#define K_PLAY      1
#define K_BR        2
#define K_SEG       4
#define K_BARS      6
#define K_SLIC      29                  /* extra 0, slot 46 */
#define K_LEN       30                  /* extra 1, slot 47 */
#define K_GRID      31                  /* extra 2, slot 48 */

extern uint32_t ws_stock_update(const void *a2, const uint8_t *machines, int32_t inc, uint32_t trig);
extern uint64_t ws_stock_seg(const void *params, uint32_t x, uint32_t len);

static int16_t cur[8], us[8], ue[8];    /* the segment playing, the region [us, ue), in units */
static uint8_t su[8], esh[8];           /* units a slice; the segment's shift (span 1 << esh) */
static uint8_t mine;                    /* the tracks WERPSLICE moves */

static int clamp(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static int hi8(int16_t v)               /* a value's whole part, as the stock reads it (signed byte) */
{
    return (int8_t)((uint16_t)v >> 8);
}

/* The last segment start in the region, for the reverse modes. */
static int last_start(int t, int shift)
{
    return us[t] + ((((int)ue[t] - us[t] - 1) >> shift) << shift);
}

static uint32_t ws_tracks(uint32_t tracks, int32_t inc, uint32_t trig)
{
    uint32_t out = 0;
    for (int t = 0; t < 8; t++) {
        uint32_t bit = 1u << t;
        if (!(tracks & bit))
            continue;
        volatile struct wst *s = &WST[t];
        volatile int16_t *p = &fw_voice_params[53 * t];
        /* 0.2: PLAY, SEG and BR are off the page and fixed: FORWARD, 1/16, no reduction. Written into the
         * render's copy every block, so an old sound, an LFO or Randomize cannot move them. */
        p[K_PLAY] = 0x300;
        p[K_BR] = 0;
        p[K_SEG] = 0x100;
        const int rev = 0, loop = 0, seg = 1;
        int bars = clamp(hi8(p[K_BARS]), 0, 3);
        int shift = seg + 3 - bars;                     /* span 1 << shift units */
        if (trig & bit) {
            s->active = 1;
            int grid = clamp(hi8(p[K_GRID]), 0, 4);
            int slices = 4 << grid;
            int slic = (uint8_t)((uint16_t)p[K_SLIC] >> 8);
            int len = clamp(hi8(p[K_LEN]), 0, 63) + 1;
            int idx;
            su[t] = 64 >> grid;
            if (slic == 0) {                            /* NOTE: the note picks it, as SLICE's does */
                idx = ((fw_voice_note[t] >> 16) - 12) & (slices - 1);
                fw_voice_note[t] = 60 << 16;            /* and the slice plays at its own pitch */
            } else
                idx = (slic > slices ? slices : slic) - 1;
            us[t] = idx * su[t];
            ue[t] = us[t] + len * su[t] > 256 ? 256 : us[t] + len * su[t];
        }
        if (!s->active)
            continue;
        s->bnd = 0;
        int e = shift;
        while ((1 << e) > su[t])                        /* never longer than a slice */
            e--;
        esh[t] = e;
        int span = 1 << e;
        int32_t q = (inc << 13) >> (e + bars);          /* the stock's (inc << 13) >> (SEG + 3) */
        int32_t Q = (trig & bit) ? 0 : s->Q;
        int bnd = 0;
        Q += q;
        if (Q > T_TOTAL - 1) {
            if (q >= 0) {
                Q -= T_TOTAL;
                bnd = 1;
            } else
                Q += T_TOTAL;
        }
        if (trig & bit) {
            cur[t] = rev ? last_start(t, e) : us[t];
            bnd = 1;
        } else if (bnd) {
            int c = cur[t];
            if (!rev) {
                c += span;
                if (c >= ue[t]) {
                    if (loop)
                        c = us[t];
                    else
                        s->active = 0, bnd = 0;
                }
            } else {
                c -= span;
                if (c < us[t]) {
                    if (loop)
                        c = last_start(t, e);
                    else
                        s->active = 0, bnd = 0;
                }
            }
            cur[t] = c;
        }
        s->Q = Q;
        s->P = cur[t] * UNIT;
        if (bnd) {
            s->bnd = 1;
            s->X = (int32_t)cur[t] << 23;
            out |= bit;
        }
    }
    return out;
}

/* 0x400ece8e's place: the stock moves the WERP tracks that are not WERPSLICE's, this the rest. */
uint32_t ws_update(const void *a2, const uint8_t *machines, int32_t inc, uint32_t trig)
{
    uint8_t m[8];
    uint32_t tracks = 0;
    for (int t = 0; t < 8; t++) {
        m[t] = machines[t];
        if (m[t] == 1 && core_track_machine[t] == WS_ID) {
            m[t] = 0;
            tracks |= 1u << t;
        }
    }
    mine = tracks;
    if (!tracks)
        return ws_stock_update(a2, machines, inc, trig);
    return ws_stock_update(a2, m, inc, trig) | ws_tracks(tracks, inc, trig);
}

/* 0x40074ebe's place: (from << 32) | to, the frames a segment plays from and to. */
uint64_t ws_seg(const void *params, uint32_t x, uint32_t len)
{
    int t, off = (const volatile int16_t *)params - fw_voice_params;
    for (t = 0; t < 8 && off != 53 * t; t++)
        ;
    if (t == 8 || !(mine & (1u << t)))
        return ws_stock_seg(params, x, len);
    const uint8_t *b = (const uint8_t *)params;
    int segrev = (uint16_t)(int8_t)b[10] < 2;          /* MODE: REVERSE, REVERSE LOOP */
    uint32_t slot = b[6], from, to;
    if (slot > 127) {
        from = segrev ? len : 0;
        to = segrev ? 0 : len;
    } else {
        int unit = (x + 0x400000) >> 23;
        int end = unit + (1 << esh[t]);
        if (end > ue[t])
            end = ue[t];
        uint32_t a = TABLE[slot * 256 + unit];
        uint32_t z = end > 255 ? len : TABLE[slot * 256 + end];
        from = segrev ? z : a;
        to = segrev ? a : z;
    }
    return ((uint64_t)from << 32) | to;
}

/* ---- the page ------------------------------------------------------------------------------------ */

static int put_num(char *buf, int n)
{
    char tmp[4];
    int i = 0, k = 0;
    do
        tmp[i++] = '0' + n % 10;
    while ((n /= 10) && i < 4);
    while (i)
        buf[k++] = tmp[--i];
    buf[k] = 0;
    return 1;
}

static int put_str(char *buf, const char *s)
{
    int k = 0;
    while ((buf[k] = s[k]))
        k++;
    return 1;
}

static int32_t fmt_slic(char *buf, int32_t value, int32_t ctx, int32_t machine)
{
    int v = (uint16_t)value >> 8;
    (void)ctx, (void)machine;
    if (v == 0)
        return put_str(buf, "NOTE");
    return put_num(buf, v > 64 ? 64 : v);
}

static int32_t fmt_len(char *buf, int32_t value, int32_t ctx, int32_t machine)
{
    int v = (uint16_t)value >> 8;
    (void)ctx, (void)machine;
    return put_num(buf, (v > 63 ? 63 : v) + 1);
}

static int32_t fmt_grid(char *buf, int32_t value, int32_t ctx, int32_t machine)
{
    int v = (uint16_t)value >> 8;
    (void)ctx, (void)machine;
    return put_num(buf, 4 << (v > 4 ? 4 : v));
}

/* The knob graphics of SLIC, LEN and GRID, drawn here: an icon over the value, as the stock knobs show
 * theirs. The area is x + 1 to x + 17 and y to y + 16, y up. */
static void text_mid(void *bmp, int32_t x, int32_t y, const char *s)
{
    int n = 0;
    while (s[n])
        n++;
    fw_textf(bmp, fw_font5, x + 9 - (4 * n - 1) / 2, y, 6, "%s", s);
}

static int32_t draw_slic(void *bmp, int32_t x, int32_t y, int32_t value, int32_t flag)
{
    char buf[6];
    (void)flag;
    fmt_slic(buf, value, 0, WS_ID);
    fw_framerect(bmp, x + 2, y + 10, x + 16, y + 15, 1);        /* a loop cut in three, the middle one lit */
    fw_fillrect(bmp, x + 7, y + 10, x + 11, y + 15, 1);
    text_mid(bmp, x, y + GFX_TEXT_Y, buf);
    return 1;
}

static int32_t draw_len(void *bmp, int32_t x, int32_t y, int32_t value, int32_t flag)
{
    char buf[6];
    int v = (uint16_t)value >> 8, i, n;
    (void)flag;
    fmt_len(buf, value, 0, WS_ID);
    v = (v > 63 ? 63 : v) + 1;
    n = v > 4 ? 4 : v;                                          /* up to four slices in a row, then an arrow */
    for (i = 0; i < n; i++)
        fw_fillrect(bmp, x + 2 + 4 * i, y + 11, x + 4 + 4 * i, y + 14, 1);
    if (v > 4)
        fw_fillrect(bmp, x + 17, y + 12, x + 17, y + 13, 1);
    text_mid(bmp, x, y + GFX_TEXT_Y, buf);
    return 1;
}

static int32_t draw_grid(void *bmp, int32_t x, int32_t y, int32_t value, int32_t flag)
{
    char buf[6];
    int v = (uint16_t)value >> 8, n, i;
    (void)flag;
    fmt_grid(buf, value, 0, WS_ID);
    v = v > 4 ? 4 : v;
    n = v > 1 ? 8 : 4 << v;                                     /* 4 or 8 cuts drawn; the number says the rest */
    fw_framerect(bmp, x + 1, y + 10, x + 17, y + 15, 1);
    for (i = 1; i < n; i++)
        fw_fillrect(bmp, x + 1 + (16 * i) / n, y + (v > 1 ? 12 : 10), x + 1 + (16 * i) / n, y + 15, 1);
    text_mid(bmp, x, y + GFX_TEXT_Y, buf);
    return 1;
}

#define STOCK(n, ln, lk) { .name = n, .lname = ln, .look = lk }
#define RANGED(n, ln, lk, mx, df) { .name = n, .lname = ln, .look = lk, \
    .flags = CM_RANGE | CM_DEFAULT, .max = mx, .def = df }

static const struct cm_src_page pages[] = {
    { "WERPSLICE", {0, 5, 8, 3, 9, 10, 6, 7} },
};

static const struct cm_ui32 ui = {
    .base = {
        .abi = cm_ui_v33, .page_from = 3, .group = "Werpslice",
        .knob = {
            STOCK("TUNE", "Tune", 116),
            STOCK("PLAY", "Play Mode", 117),
            STOCK("BR", "Bit Reduction", 118),
            STOCK("SAMP", "Sample Slot", 119),
            RANGED("SEG", "Segment Size", 120, 0x200, 0x100),
            RANGED("MODE", "Segment Mode", 121, 0x300, 0x300),
            RANGED("BARS", "Bars", 122, 0x300, 0x200),
            STOCK("LEV", "Level", 123),
        },
    },
    .extra = {
        { .name = "SLIC", .lname = "Slice Select", .look = 134, .flags = CM_RANGE | CM_DEFAULT | CM_DRAW,
          .cc = 24, .max = 0x7f00, .def = 0x100, .fmt = fmt_slic, .draw = draw_slic },
        { .name = "LEN", .lname = "Slice Length", .look = 134, .flags = CM_RANGE | CM_DEFAULT | CM_DRAW,
          .cc = 25, .max = 0x7f00, .def = 0, .fmt = fmt_len, .draw = draw_len },
        { .name = "GRID", .lname = "Slice Grid", .look = 134, .flags = CM_RANGE | CM_DEFAULT | CM_DRAW,
          .cc = 26, .max = 0x7f00, .def = 0x200, .fmt = fmt_grid, .draw = draw_grid },
        { .name = "X4", .look = 134, .flags = CM_RANGE | CM_DEFAULT, .max = 0x7f00 },
        { .name = "X5", .look = 134, .flags = CM_RANGE | CM_DEFAULT, .max = 0x7f00 },
        { .name = "X6", .look = 134, .flags = CM_RANGE | CM_DEFAULT, .max = 0x7f00 },
        { .name = "X7", .look = 134, .flags = CM_RANGE | CM_DEFAULT, .max = 0x7f00 },
    },
    .page_count = 1, .pages = pages,
};

/* The menu's 11 x 7 icon, as the stock ones: a word a column, the top row in bit 25, pixels then mask. A
 * loop cut into slices, the middle one taller: the one SLIC plays. */
#define BAR_ 0xfe000000u                /* rows 0-6 */
#define BLK_ 0x38000000u                /* rows 2-4 */
#define TAL_ 0x7c000000u                /* rows 1-5 */
static const uint32_t icon_px[11] = { BAR_, BLK_, BLK_, BAR_, TAL_, TAL_, BAR_, BLK_, BLK_, BAR_, 0 };
static const uint32_t icon_mask[11] = { BAR_, BAR_, BAR_, BAR_, BAR_, BAR_, BAR_, BAR_, BAR_, BAR_, BAR_ };
static const struct {
    const void *vt;
    int32_t width, height, one;
    const uint32_t *px, *mask;
    int32_t zero;
} icon = { fw_bitmap_vt, 11, 7, 1, icon_px, icon_mask, 0 };

/* params 3 (SLICE's bank, for the extra values) and render 1: the stock WERP renderer plays it. */
const struct cm_machine werpslice_machine = {
    WS_ID, "WERPSLICE", "WSLC", &icon, 3, 1, CM_UI_TAG, &ui.base,
};
