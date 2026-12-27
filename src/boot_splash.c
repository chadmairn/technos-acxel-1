/* Acxel-1 boot splash. See header. Dot-matrix text scrolls across a red
   LED grid, then 32 spectrum bars rise. Procedural, no stored bitmaps. */
#include "boot_splash.h"

/* 5x7 font, only glyphs the phrase needs. Bit 4 = leftmost pixel. */
static const uint8_t glyphs[][7] = {
    /* F */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},
    /* O */ {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* R */ {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},
    /* G */ {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},
    /* E */ {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},
    /* T */ {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},
    /* H */ {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},
    /* N */ {0x11,0x19,0x15,0x13,0x11,0x11,0x11},
    /* L */ {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},
    /* Y */ {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},
    /* I */ {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},
    /* K */ {0x11,0x12,0x14,0x18,0x14,0x12,0x11},
    /* M */ {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},
    /* U */ {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},
    /* S */ {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},
    /* C */ {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},
    /* , */ {0x00,0x00,0x00,0x00,0x00,0x04,0x08},
    /* space */ {0,0,0,0,0,0,0},
    /* A */ {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},
    /* D */ {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},
    /* X */ {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},
    /* - */ {0x00,0x00,0x00,0x1F,0x00,0x00,0x00},
    /* 1 */ {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
};
static const char glyph_chars[] = "FORGETHNLYIKMUSC, ADX-1";

static const uint8_t *glyph_for(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (int i = 0; glyph_chars[i]; i++)
        if (glyph_chars[i] == c) return glyphs[i];
    return glyphs[17]; /* space */
}

int boot_splash_active(const BootSplash *s, uint32_t now_ms) {
    if (!s->enabled || s->skipped) return 0;
    return (now_ms - s->start_ms) < SPLASH_DURATION_MS;
}

static int strip_y0, strip_h;
static void led(uint16_t *fb, int x, int y, uint16_t color) {
    /* One LED = 3x3 block with 1px gap, Grapher feel. */
    for (int dy = 0; dy < 3; dy++)
        for (int dx = 0; dx < 3; dx++) {
            int px = x + dx, py = y + dy - strip_y0;
            if (px >= 0 && px < SPLASH_W && py >= 0 && py < strip_h)
                fb[py * SPLASH_W + px] = color;
        }
}

void boot_splash_draw_rows(const BootSplash *s, uint32_t now_ms,
                           const float partial_levels[32], uint16_t *fb,
                           int y0, int h) {
    const uint16_t red = 0xF800, dim = 0x3800, black = 0x0000;
    strip_y0 = y0; strip_h = h;
    for (int i = 0; i < SPLASH_W * h; i++) fb[i] = black;
    uint32_t t = now_ms - s->start_ms;
    if (t < SPLASH_SCROLL_MS) {
        /* Phase 1: phrase scrolls right to left across the LED grid. */
        const char *phrase = "FORGET TECHNOLOGY, THINK MUSIC";
        int plen = 0; while (phrase[plen]) plen++; int text_w = plen * 6; /* in LED columns */
        int cols = SPLASH_W / 4;
        int offset = cols - (int)(((float)t / SPLASH_SCROLL_MS) * (cols + text_w));
        int rows = 7, y0 = (SPLASH_H / 4 - rows) / 2;
        for (int ci = 0; phrase[ci]; ci++) {
            const uint8_t *g = glyph_for(phrase[ci]);
            for (int row = 0; row < 7; row++)
                for (int col = 0; col < 5; col++) {
                    int gx = offset + ci * 6 + col;
                    if (gx < 0 || gx >= cols) continue;
                    int on = (g[row] >> (4 - col)) & 1;
                    led(fb, gx * 4, (y0 + row) * 4, on ? red : dim);
                }
        }
    } else {
        /* Phase 2: full title over 32 spectrum bars rising, Grapher excerpt. */
        float rise = (float)(t - SPLASH_SCROLL_MS) /
                     (SPLASH_DURATION_MS - SPLASH_SCROLL_MS);
        if (rise > 1.0f) rise = 1.0f;
        int cols = SPLASH_W / 4, rows = SPLASH_H / 4;
        const char *title[2] = {"TECHNOS", "ACXEL-1"};
        for (int line = 0; line < 2; line++) {
            int tw = 0; while (title[line][tw]) tw++;
            int x0 = (cols - tw * 6 + 1) / 2;
            for (int ci = 0; title[line][ci]; ci++) {
                const uint8_t *g = glyph_for(title[line][ci]);
                for (int row = 0; row < 7; row++)
                    for (int col = 0; col < 5; col++)
                        if ((g[row] >> (4 - col)) & 1)
                            led(fb, (x0 + ci * 6 + col) * 4,
                                (2 + line * 9 + row) * 4, red);
            }
        }
        for (int i = 0; i < 32; i++) {
            float lvl = partial_levels ? partial_levels[i] : 0.0f;
            int h = (int)(lvl * rise * (rows - 28));
            int gx = 4 + i * 2;
            if (gx >= cols) break;
            for (int r = 0; r < rows - 28; r++) {
                int gy = rows - 5 - r;
                led(fb, gx * 4, gy * 4, r < h ? red : dim);
            }
        }
    }
}

void boot_splash_draw(const BootSplash *s, uint32_t now_ms,
                      const float partial_levels[32], uint16_t *fb) {
    boot_splash_draw_rows(s, now_ms, partial_levels, fb, 0, SPLASH_H);
}
