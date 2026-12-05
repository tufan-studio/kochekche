/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche: custom firmware for the M-VAVE FM-1, an homage to Ulvi Cemal Erkin's "Kochekche" (1943).
 * Every instrument exists twice, as its Halk (folk) form and its Orkestra translation; K4 morphs between them.
 * This header is the app's half of the contract with fm1-base (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "KOCHEKCHE"
#define APP_VERSION_SHOWN "v0.4"
#define APP_SPLASH_RGB RGB(245, 132, 63)
#define APP_BLOCK 128u                   /* frames per audio block: 2.9 ms at 44.1 kHz (the engine's 4 x 32) */
#define APP_TOUCH                        /* velocity from the keys (lib/touch.h) */
#define APP_SPLASH                       /* our own boot screen (UI_SPEC.md 1) */
#define APP_OVERLOAD                     /* the render ran out of time: shed a voice */
#define APP_REDRAW                       /* the screen mirror lost a part: draw everything again */
void app_redraw(void);
void app_splash(void);
void app_overload(void);

/* the store: the app's settings and the platform's panel calibration, and their flash offsets */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator's checks (host/plat_host.c "expect") */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
