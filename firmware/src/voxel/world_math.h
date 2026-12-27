#pragma once
#include <math.h>
#include <stdint.h>

// Small arithmetic of the voxel world. Inline, because blocks and pixels ask
// for it tens of thousands of times a picture.

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int floor_int(float v) {
    const int i = (int)v;
    return v < i ? i - 1 : i;
}
// a modulo n, never negative.
static inline int clamp_int(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int wrap_int(int a, int n) {
    a %= n;
    return a < 0 ? a + n : a;
}
static inline float toward(float v, float to, float by) { return v < to ? fminf(v + by, to) : fmaxf(v - by, to); }

// ---- Curves, for u from 0 to 1
static inline float ease(float u) {
    u = clampf(u, 0, 1);
    return u * u * (3 - 2 * u);
}
// Arrives a little too far and settles back.
static inline float overshoot(float u) {
    u = clampf(u, 0, 1) - 1;
    return 1 + 2.2f * u * u * u + 1.2f * u * u;
}
// Sine of so many full turns, good to a thousandth.
static inline float sine(float turns) {
    float u = turns - floor_int(turns);
    u = u * 2 - 1;
    const float y = 4 * u * (1 - fabsf(u));
    return -(y * (.775f + .225f * fabsf(y)));
}

// ---- Chance that is always the same for the same three numbers
static inline uint32_t hash3(int i, int j, int k) {
    uint32_t n = (uint32_t)i * 374761393u + (uint32_t)j * 668265263u + (uint32_t)k * 2246822519u;
    n = (n ^ (n >> 13)) * 1274126177u;
    return n ^ (n >> 16);
}
static inline float rand01(int i, int j, int k) { return (hash3(i, j, k) & 0xffff) * (1 / 65535.0f); }

// ---- Colours. Pixels are RGB565 with the bytes swapped, as the panels take them.
static inline uint8_t to_byte(float v) { return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v; }
static inline uint16_t rgb565(float r, float g, float b) {
    const int red = r > 255 ? 255 : r < 0 ? 0 : (int)r;
    const int green = g > 255 ? 255 : g < 0 ? 0 : (int)g;
    const int blue = b > 255 ? 255 : b < 0 ? 0 : (int)b;
    const uint16_t v = ((red & 0xf8) << 8) | ((green & 0xfc) << 3) | (blue >> 3);
    return (v << 8) | (v >> 8);
}
// k of 32 parts on the way from a to b.
static inline uint16_t mix565(uint16_t a, uint16_t b, int k) {
    uint32_t x = (uint16_t)((a << 8) | (a >> 8)), y = (uint16_t)((b << 8) | (b >> 8));
    x = (x | (x << 16)) & 0x07e0f81f;          // green in the upper half, red and blue in the lower: room to multiply
    y = (y | (y << 16)) & 0x07e0f81f;
    x = (x + (((y - x) * k) >> 5)) & 0x07e0f81f;
    x = (x | (x >> 16)) & 0xffff;
    return (uint16_t)((x << 8) | (x >> 8));
}
