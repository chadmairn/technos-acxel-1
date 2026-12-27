/* Render boot splash frames as PPM for visual check. Usage: splash_test <dir> */
#include "boot_splash.h"
#include "acxel_engine.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
    const char *dir = argc > 1 ? argv[1] : "demos";
    static uint16_t fb[SPLASH_W * SPLASH_H];
    BootSplash s = {1, 0, 0};
    float levels[32];
    for (int i = 0; i < 32; i++) levels[i] = acxel_preset_bell.level[i];
    uint32_t times[3] = {350, 700, 1400};
    for (int f = 0; f < 3; f++) {
        boot_splash_draw(&s, times[f], levels, fb);
        char path[512];
        snprintf(path, sizeof(path), "%s/boot-splash-%ums.ppm", dir, times[f]);
        FILE *out = fopen(path, "wb");
        if (!out) { perror(path); return 1; }
        fprintf(out, "P6\n%d %d\n255\n", SPLASH_W, SPLASH_H);
        for (int i = 0; i < SPLASH_W * SPLASH_H; i++) {
            uint16_t c = fb[i];
            unsigned char rgb[3] = {
                (unsigned char)(((c >> 11) & 0x1F) << 3),
                (unsigned char)(((c >> 5) & 0x3F) << 2),
                (unsigned char)((c & 0x1F) << 3)};
            fwrite(rgb, 1, 3, out);
        }
        fclose(out);
        printf("wrote %s active=%d\n", path, boot_splash_active(&s, times[f]));
    }
    BootSplash skipped = {1, 1, 0};
    printf("skipped active=%d (want 0), disabled active=%d (want 0)\n",
           boot_splash_active(&skipped, 100),
           boot_splash_active(&(BootSplash){0, 0, 0}, 100));
    return 0;
}
