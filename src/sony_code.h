/*
 * Finds Sony's own restart in SceShell, starting from the function that opens
 * the power-off screen: its Power Off button's code leads to the power-off
 * job, and the restart job is the next function along. Every step is checked;
 * anything not as expected gives an error, and the plugin then does nothing.
 *
 * Plain C over a copy of SceShell's code, so tests/check_sony_code.c runs this
 * same file on every firmware's SceShell on the computer, on every make.
 */
#ifndef SONY_CODE_H
#define SONY_CODE_H

#include <stdint.h>

// Where SceShell opens the power-off screen, on each firmware.
typedef struct {
    uint32_t nid, open;
} ShellFw;
static const ShellFw kFw[] = {
    {0x0552F692, 0x236C04},  // 3.60
    {0x532155E5, 0x236C04},  // 3.61
    {0xBB4B0A3E, 0x236CA0},  // 3.63
    {0x5549BF1F, 0x236CA0},  // 3.65
    {0x34B4D82E, 0x236CA0},  // 3.67
    {0x12DAC0F3, 0x236CA0},  // 3.68
    {0x0703C828, 0x236CA0},  // 3.69
    {0x2053B5A5, 0x236CA0},  // 3.70
    {0xF476E785, 0x236CA0},  // 3.71
    {0x939FFBE9, 0x236CA0},  // 3.72
    {0x734D476A, 0x236CA0},  // 3.73
    {0x51CB6207, 0x236CA0},  // 3.74
};

typedef struct {
    uint32_t back;         // what the PS button does on the screen: closes it
    uint32_t backRemove;   // takes it off again
    uint32_t restart;      // the restart job, power off's sister
    uint32_t describe;     // PlayStation TV's: fades in the text for a button
} SonyCode;

typedef struct {
    const uint8_t* text;  // SceShell's code segment
    uint32_t base, size;  // its address on the Vita, its length
} SonyText;

static uint32_t sonyHalf(const SonyText* t, uint32_t off) {
    return off + 2 <= t->size ? (uint32_t)(t->text[off] | t->text[off + 1] << 8) : 0;
}

// The 16-bit value of a MOVW or MOVT (op 0xF240 or 0xF2C0), -1 if it isn't one.
static int32_t sonyMov(const SonyText* t, uint32_t off, uint32_t op) {
    const uint32_t a = sonyHalf(t, off), b = sonyHalf(t, off + 2);
    if ((a & 0xFBF0) != op || (b & 0x8000)) return -1;
    return (int32_t)((a & 0xF) << 12 | (a >> 10 & 1) << 11 | (b >> 12 & 7) << 8 | (b & 0xFF));
}

// The address a MOVW at lo and a MOVT at hi load, 0 if it isn't inside the code.
static uint32_t sonyAddress(const SonyText* t, uint32_t lo, uint32_t hi) {
    const int32_t l = sonyMov(t, lo, 0xF240), h = sonyMov(t, hi, 0xF2C0);
    const uint32_t v = (uint32_t)h << 16 | (uint32_t)l;
    return l >= 0 && h >= 0 && v >= t->base && v - t->base < t->size ? v : 0;
}

// Where a BL goes (an offset into the code), 0 if it isn't one.
static uint32_t sonyCall(const SonyText* t, uint32_t off) {
    const uint32_t a = sonyHalf(t, off), b = sonyHalf(t, off + 2), s = a >> 10 & 1;
    if ((a & 0xF800) != 0xF000 || (b & 0xD000) != 0xD000) return 0;
    const uint32_t i1 = !((b >> 13 & 1) ^ s), i2 = !((b >> 11 & 1) ^ s);
    const uint32_t d = (s ? 0xFF000000u : 0) | i1 << 23 | i2 << 22 | (a & 0x3FF) << 12 | (b & 0x7FF) << 1;
    const uint32_t to = off + 4 + d;
    return to < t->size ? to : 0;
}

// The kind of job a job function makes, from the "return N" in its class.
static int sonyJobKind(const SonyText* t, uint32_t fn) {
    if (sonyHalf(t, fn) != 0xE92D || sonyHalf(t, fn + 2) != 0x43F0) return -1;
    const uint32_t cls = sonyAddress(t, fn + 0x3A, fn + 0x3E);
    if (!cls) return -1;
    const uint32_t at = cls - t->base + 16;
    const uint32_t kind = sonyHalf(t, at) | sonyHalf(t, at + 2) << 16;
    if (!(kind & 1) || kind < t->base || kind - t->base >= t->size) return -1;
    const uint32_t code = kind - 1 - t->base;
    if ((sonyHalf(t, code) & 0xFF00) != 0x2000 || sonyHalf(t, code + 2) != 0x4770) return -1;
    return (int)(sonyHalf(t, code) & 0xFF);
}

enum { SONY_JOB_POWER_OFF = 12, SONY_JOB_RESTART = 13 };

// open: the offset of the function that opens the power-off screen.
// Returns 0, or the number of the step that wasn't as expected.
static int sonyFind(const SonyText* t, uint32_t open, SonyCode* out) {
    const uint32_t press = sonyAddress(t, open + 0x4E4, open + 0x4E8);  // the Power Off button's
    if (!(press & 1)) return 1;
    const uint32_t p = press - 1 - t->base;
    if (sonyHalf(t, p) != 0xB510) return 2;
    out->back = sonyAddress(t, p + 0x2, p + 0x6);
    if (!(out->back & 1)) return 3;
    const uint32_t remove = sonyCall(t, p + 0xC), off = sonyCall(t, p + 0x14);
    if (!remove || sonyHalf(t, remove) != 0xB510) return 4;
    if (!off || sonyJobKind(t, off) != SONY_JOB_POWER_OFF) return 5;
    const uint32_t restart = off + 0xF6;
    if (sonyJobKind(t, restart) != SONY_JOB_RESTART) return 6;
    // The function PlayStation TV's screen calls when a button is highlighted.
    const uint32_t table = sonyAddress(t, open + 0xC4C, open + 0xC5C);
    if (!table) return 7;
    const uint32_t at = table - t->base;
    out->describe = sonyHalf(t, at) | sonyHalf(t, at + 2) << 16;
    if (!(out->describe & 1) || out->describe < t->base || out->describe - t->base >= t->size) return 8;
    const uint32_t d = out->describe - 1 - t->base;
    if (sonyHalf(t, d) != 0xE92D || sonyHalf(t, d + 2) != 0x43F0) return 9;
    if (sonyHalf(t, d + 0x1A) != 0x6968) return 10;  // it reads the screen's text
    out->backRemove = t->base + remove + 1;
    out->restart = t->base + restart + 1;
    return 0;
}

#endif
