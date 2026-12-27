// The controller of a panel, as far as pictures go: takes commands and data and
// keeps what is on the glass. What it takes is the common ground of their
// datasheets (MIPI DCS): 0x2A columns, 0x2B rows, 0x2C pixels from the corner of
// that window on, 0x3C pixels from where the last ones stopped, 0x36 which way
// the picture lies. Everything else is let through.
#pragma once
#include <stdint.h>
#include <vector>

void problem(const char* form, ...) __attribute__((format(printf, 1, 2)));      // bench.cpp: said, and the run has failed

struct Panel {
    int  w = 640, h = 640;             // of its memory, more than any of them has
    bool turns = false;                // 0x36 turns the picture
    bool carries_on = true;            // 0x3C still knows the place after the chip select was up
    std::vector<uint16_t> glass;
    std::vector<uint8_t>  shown;       // which of it one can see (bench.cpp finds out); empty: not known yet
    bool world = false;                // whose orders these are
    long pixels = 0;                   // so many so far

    void start() { glass.assign(w * h, 0x1234); }
    void selected() { fresh = true; }  // the chip select went down
    void command(uint8_t c) {
        if (cmd == 0x2A || cmd == 0x2B) { if (got != 4) problem("0x%02X with %d bytes", cmd, got); }
        if (half) problem("half a pixel");
        half = false;
        cmd = c;
        got = 0;
        if (c == 0x2C) { at = 0; ready = true; check_window(); }
        if (c == 0x3C) {
            if (!ready) problem("0x3C, and no 0x2C since the window has changed");
            if (at && fresh && world && !carries_on) problem("0x3C, which nobody has seen this controller do after its chip select was up");
        }
        fresh = false;
    }
    void data(const uint8_t* d, size_t n) {
        if (cmd == 0x2C || cmd == 0x3C) { for (size_t i = 0; i < n; i++) pixel_byte(d[i]); return; }
        for (size_t i = 0; i < n; i++) if (got < 4) { param[got++] = d[i]; if (got == 4) limits(); }
        if (cmd == 0x36 && n) {
            if (d[0] & 0xE0 && !turns) problem("0x36 with %02X", d[0]);
            way = d[0];
        }
    }

private:
    uint8_t cmd = 0, param[4] = {}, way = 0, high = 0;
    int  got = 0, x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    long at = 0;                       // pixels since the corner of the window
    bool half = false, ready = false, fresh = true;

    void limits() {
        if (cmd != 0x2A && cmd != 0x2B) return;
        const int a = param[0] << 8 | param[1], b = param[2] << 8 | param[3];
        if (a > b) problem("0x%02X from %d to %d", cmd, a, b);
        if (cmd == 0x2A) { x0 = a; x1 = b; } else { y0 = a; y1 = b; }
        ready = false;
    }
    int cell(int x, int y) const {
        if (way & 0x20) { const int t = x; x = y; y = t; }
        if (way & 0x40) x = w - 1 - x;
        if (way & 0x80) y = h - 1 - y;
        return x < 0 || y < 0 || x >= w || y >= h ? -1 : y * w + x;
    }
    // An AMOLED takes only even windows, counted from the first pixel one can see.
    void check_window() {
        if (turns || !world || shown.empty()) return;
        int first = 0;
        while (!shown[first]) first++;
        if ((x0 - first % w) & 1 || (y0 - first / w) & 1 || (x1 - x0 + 1) & 1 || (y1 - y0 + 1) & 1) problem("an odd window: columns %d to %d, rows %d to %d", x0, x1, y0, y1);
    }
    void pixel_byte(uint8_t b) {
        if (!half) { high = b; half = true; return; }
        half = false;
        const int ww = x1 - x0 + 1, hh = y1 - y0 + 1;
        if (at >= (long)ww * hh) { problem("more pixels than the window has"); at = 0; }
        const int c = cell(x0 + at % ww, y0 + at / ww);
        at++;
        pixels++;
        if (c < 0) { problem("a pixel outside its memory: %ld of the window %d %d %d %d", at - 1, x0, y0, x1, y1); return; }
        if (world && !shown.empty() && !shown[c]) problem("a pixel nobody can see, at %d %d", c % w, c / w);
        glass[c] = high << 8 | b;
    }
};

extern Panel panel;
