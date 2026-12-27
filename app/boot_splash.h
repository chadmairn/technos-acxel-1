/* Acxel-1 boot splash: red LED-grid scroll, "Forget Technology, think music"
   then spectrum bars. Skippable, toggleable, 4.0 seconds (3.2 s scroll, 0.8 s bars). Sound first:
   this module only draws into a caller-owned framebuffer, it never blocks
   audio. Inspired by the Technos Acxel Grapher LED grid (1987). */
#ifndef BOOT_SPLASH_H
#define BOOT_SPLASH_H

#include <stdint.h>

#define SPLASH_W 240
#define SPLASH_H 240
#define SPLASH_DURATION_MS 4000
#define SPLASH_SCROLL_MS 3200

typedef struct {
    int enabled;     /* settings toggle */
    int skipped;     /* any key/knob press sets this */
    uint32_t start_ms;
} BootSplash;

/* Returns 1 while splash should be shown, 0 when done/skipped/disabled. */
int boot_splash_active(const BootSplash *s, uint32_t now_ms);
/* Draw current frame as RGB565 into fb[SPLASH_W * SPLASH_H].
   partial_levels[32] drives the spectrum phase after the text scroll. */
void boot_splash_draw(const BootSplash *s, uint32_t now_ms,
                      const float partial_levels[32], uint16_t *fb);
/* Strip version for small canvases: fb is SPLASH_W x h, rows y0..y0+h-1. */
void boot_splash_draw_rows(const BootSplash *s, uint32_t now_ms,
                           const float partial_levels[32], uint16_t *fb,
                           int y0, int h);

#endif
