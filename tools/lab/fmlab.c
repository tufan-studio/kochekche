/* SPDX-License-Identifier: GPL-3.0-only */
/* Kochekche lab: render one FM6 patch to a WAV, outside the firmware, for sound design.
 *   fmlab PATCH.txt OUT.wav NOTE VEL HOLD_MS TAIL_MS   (PATCH.txt: 155 decimal bytes) */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "fm6_tables.h"
#define FELUCCA_CPU2 0
#include "fm6_core.c"

static void w32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void w16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

int main(int argc, char **argv)
{
    uint8_t p[155];
    int i, note, vel, hold, tail, n, blocks, b, k;
    FILE *f, *o;
    static fm6_note_t nt;
    int32_t buf[FM6_N], lvl[6] = {0}, dt[6] = {0};
    if (argc < 7) return 2;
    f = fopen(argv[1], "r");
    for (i = 0; i < 155; i++) { int v; if (fscanf(f, "%d", &v) != 1) return 3; p[i] = (uint8_t)v; }
    fclose(f);
    note = atoi(argv[3]); vel = atoi(argv[4]); hold = atoi(argv[5]); tail = atoi(argv[6]);
    blocks = (hold + tail) * FS / 1000 / FM6_N;
    n = blocks * FM6_N;
    o = fopen(argv[2], "wb");
    fwrite("RIFF", 1, 4, o); w32(o, 36 + n * 2); fwrite("WAVEfmt ", 1, 8, o); w32(o, 16); w16(o, 1); w16(o, 1);
    w32(o, FS); w32(o, FS * 2); w16(o, 2); w16(o, 16); fwrite("data", 1, 4, o); w32(o, n * 2);
    fm6_note_init(&nt, p, note, vel, 1);
    for (b = 0; b < blocks; b++) {
        if (b == hold * FS / 1000 / FM6_N) fm6_note_key(&nt, p, 0);
        if (!fm6_note_compute(&nt, p, buf, 1 << 23, 0, FM6_LOGF0 + note * (16777216 / 12), p[FP_ALG], p[FP_FB], dt, lvl))
            memset(buf, 0, sizeof buf);
        for (k = 0; k < FM6_N; k++) {
            float y = (float)buf[k] / 16777216.0f * 0.25f;
            int32_t s = (int32_t)(y * 32767.0f);
            w16(o, (uint16_t)(int16_t)(s > 32767 ? 32767 : s < -32768 ? -32768 : s));
        }
    }
    fclose(o);
    return 0;
}
