/* SPDX-License-Identifier: MPL-2.0
 * Technos Acxel-1: additive resynthesizer firmware for the M-VAVE FM-1,
 * inspired by the Technos Acxel (1987), not affiliated. Built on fm1-base. */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "TECHNOS ACXEL-1"
#define APP_SPLASH_RGB RGB(255, 40, 30)
#define APP_PALETTE 3u                   /* gfx.c PALETTES: RED, the Grapher */
#define APP_BLOCK 256u
#define APP_TOUCH                        /* velocity and pressure from the keys */

enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}
#define APP_FILE_OBJS {{OBJ_SETTINGS, PLAT_FK_SETTINGS, PLAT_FF_READ | PLAT_FF_WRITE, "settings"}}
int app_file_busy(void);
void app_file_changed(uint32_t obj);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
