// How sure an RGB panel's timing is, without the painting, which leaves it room by
// chance: every strip goes out the moment voxel_wire.cpp lets it, and pictures
// take so long that some only just make it. Without the second picture, so nothing can be put
// by. Whatever isn't owned up to has to be whole.
#include "voxel/voxel_wire.h"
#include "idf.h"
#include "panel.h"
#include "rgb.h"
#include "the_board.h"
#include <Arduino.h>

void at_the_limit(void) {
    delay(80);
    no_more_than(rgb_now().size() * 2 - 1);
    VoxelWire* const wire = board_wire();
    no_more_than(~(size_t)0);
    if (!wire) { problem("it doesn't open"); return; }
    rgb_seen();
    const int w = panel.w, h = panel.h;
    std::vector<Refresh> whole = {rgb_now()};
    int excused = 0, late = 0, tight = 0, slipping = 0;
    const int pictures = 300;
    for (int n = 0; n < pictures; n++) {
        Refresh p(w * h);
        for (auto& c : p) c = rand();
        // From as fast as it goes to more than a round and a half.
        const int rows = 2 * (4 + rand() % 5), strips = (h + rows - 1) / rows;
        const double each = n % 3 ? (n % 3 == 1 ? 0 : 1000.0 * (rand() % 38) / strips) : 100;
        // Now and then a page of flash is erased. What the panel itself shows wrong then is over two rounds later. In
        // all else the times to go by have to be right at once, also if it was the call for the end of a round that came late.
        if (n % 5 == 4) {
            const int us = n % 25 == 24 ? 43000 + rand() % 5000 : 300 + rand() % 20000;
            if (n % 25 != 24) delayMicroseconds(max(0, (int)rgb_to_through() - rand() % 400));
            rgb_hold(us);
            delayMicroseconds(us);
            slipping = 5;
        }
        wire->begin();
        wire->window(0, 0, w, h);
        wire->strips(true);
        for (int y = 0; y < h; y += rows) {
            delayMicroseconds(each);
            const int high = min(rows, h - y);
            wire->edge(0, 0x2B, y, h - 1);
            wire->pixels(0, &p[y * w], high * w, true);
            rgb_time(0);
        }
        wire->end();
        for (auto& c : p) c = c << 8 | c >> 8;
        if (rgb_now() != p) problem("the frame buffer has something else");
        if (wire->torn) { late++; excused = 3; } else if (excused) excused--;
        tight += !wire->torn && wire->waited_us > 0;
        wire->torn = wire->waited_us = 0;
        whole.push_back(p);
        if (whole.size() > 5) whole.erase(whole.begin());
        const std::vector<Refresh> seen = rgb_seen();
        const std::vector<bool> spoilt = rgb_spoilt();
        for (size_t k = 0; k < seen.size(); k++) {
            const Refresh& r = seen[k];
            if (slipping && slipping-- && spoilt[k]) continue;
            bool is = excused;
            for (const Refresh& q : whole) is |= r == q;
            if (is) continue;
            int y = 0;
            while (y < h && !memcmp(&r[y * w], &p[y * w], w * 2)) y++;
            problem("picture %d of %d rows and %d us a strip: half of it, wrong from row %d on", n, rows, (int)each, y);
        }
    }
    if (tight < pictures / 3) problem("only %d of %d had to wait: it tests nothing", tight, pictures);
    if (late > pictures / 3) problem("%d of %d too late", late, pictures);
    wire->close();
}
