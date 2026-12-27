// Clawd's drawings, unpacked. A row of him looks much like the one above it and
// a frame like the one before, so packed they are a sixth of the size. But then
// they can only be read from one end to the other, and he is drawn from anywhere:
// they are unpacked when the world opens, some 100 KB outside fast memory.
#include "world_internal.h"

const Run* CLAWD_RUNS;

// The rest of a length that is in half a byte. Lengths of 15 and more go on in
// the next bytes, up to one that isn't 255.
static unsigned length(unsigned n, const uint8_t** p) {
    if (n == 15) do n += **p; while (*(*p)++ == 255);
    return n;
}
// A block of LZ4 (tools/voxel/lz4.py): some bytes as they are, then some that
// were there before, and so on. It ends with the last byte there is room for.
static void unpack(uint8_t* to, const uint8_t* end, const uint8_t* p) {
    for (;;) {
        const unsigned both = *p++;
        for (unsigned n = length(both >> 4, &p); n; n--) *to++ = *p++;
        if (to >= end) return;
        const unsigned back = p[0] | p[1] << 8;
        p += 2;
        for (unsigned n = length(both & 15, &p) + 4; n; n--, to++) *to = to[-(int)back];
    }
}
int runs_memory(int have) {
    if (have && !CLAWD_RUNS) {
        Run* const r = vg_alloc(N_CLAWD_RUNS * sizeof(Run), 0);
        if (!r) return 0;
        unpack((uint8_t*)r, (uint8_t*)(r + N_CLAWD_RUNS), CLAWD_RUNS_LZ4);
        // Each says how far it is from the end of the one before, and how wide.
        uint8_t row = 0, to = 0;
        for (int i = 0; i < N_CLAWD_RUNS; i++) {
            if (r[i].row) to = 0;
            r[i].row = row += r[i].row;
            r[i].from += to;
            r[i].to = to = r[i].from + r[i].to;
        }
        CLAWD_RUNS = r;
    } else if (!have && CLAWD_RUNS) {
        vg_release((void*)CLAWD_RUNS);
        CLAWD_RUNS = 0;
    }
    return 1;
}
