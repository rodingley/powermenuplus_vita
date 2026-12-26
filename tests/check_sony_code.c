/*
 * Runs the plugin's own search for Sony's restart (src/sony_code.h) on every
 * firmware's SceShell, on the computer: it must find it on all of them, and
 * must refuse code that has been changed. make runs it.
 * usage: check_sony_code <folder with 3.60, 3.61, ... in it>
 */
#include <glob.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/sony_code.h"

static uint32_t word(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

int main(int argc, char** argv) {
    char pattern[1024];
    glob_t g;
    snprintf(pattern, sizeof(pattern), "%s/3.*/vs0/vsh/shell/shell.elf", argc > 1 ? argv[1] : ".");
    const unsigned want = sizeof(kFw) / sizeof(kFw[0]);
    int bad = 0;
    if (glob(pattern, 0, NULL, &g) || g.gl_pathc != want) {
        printf("MISS  not %u firmwares in %s\n", want, pattern);
        return 1;
    }
    for (size_t i = 0; i < g.gl_pathc; i++) {
        FILE* f = fopen(g.gl_pathv[i], "rb");
        if (!f) return 1;
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        rewind(f);
        uint8_t* d = malloc(n);
        if (!d || fread(d, 1, n, f) != (size_t)n) return 1;
        fclose(f);
        // The first segment is the code; the entry points at the module's info.
        const uint8_t* ph = d + word(d + 28);
        uint8_t* code = d + word(ph + 4);
        const SonyText t = {code, word(ph + 8), word(ph + 16)};
        const uint32_t nid = word(code + (word(d + 24) & 0x3FFFFFFF) + 0x34);
        uint32_t open = 0;
        for (unsigned k = 0; k < want; k++)
            if (kFw[k].nid == nid) open = kFw[k].open;
        SonyCode s = {0, 0, 0, 0};
        const int step = open ? sonyFind(&t, open, &s) : -1;
        // Changed code must be refused: a byte of each instruction it relies on.
        int refused = 0, tried = 0;
        if (!step) {
            const uint32_t press = sonyAddress(&t, open + 0x4E4, open + 0x4E8) - 1 - t.base;
            const uint32_t restart = s.restart - 1 - t.base, describe = s.describe - 1 - t.base;
            const uint32_t at[] = {open + 0x4E9, open + 0x4E5, press + 1, press + 7, press + 0xD, press + 0x15,
                                   restart + 1, restart + 0x3B, restart + 0x3F,
                                   open + 0xC4D, open + 0xC5D, describe + 1, describe + 0x1B};
            for (unsigned k = 0; k < sizeof(at) / sizeof(at[0]); k++, tried++) {
                SonyCode x;
                code[at[k]] ^= 0x80;
                refused += sonyFind(&t, open, &x) != 0;
                code[at[k]] ^= 0x80;
            }
        }
        const int ok = !step && refused == tried;
        printf("%s %s  restart at 0x%X, back 0x%X, its removal 0x%X, text 0x%X (step %d; %d of %d changes refused)\n",
               ok ? "ok  " : "MISS", g.gl_pathv[i] + strlen(argv[1]) + 1, s.restart, s.back, s.backRemove, s.describe, step, refused,
               tried);
        bad += !ok;
        free(d);
    }
    printf(bad ? "check_sony_code: %d firmware(s) FAILED\n" : "check_sony_code: every firmware passes\n", bad);
    return bad != 0;
}
