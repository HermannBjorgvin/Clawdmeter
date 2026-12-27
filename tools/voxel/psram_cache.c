// What the data cache of an ESP32-S3 does with the accesses lackey writes down
// (psram.py): 64 KB, 8 ways, lines of 64 bytes, a write fetches its line first,
// the longest unused goes. Which one the real one throws out isn't documented.
//   psram_cache <places> <refills a picture> <bytes a refill>  < trace
// For every picture: lines fetched from PSRAM, from flash and written back, first
// without an RGB panel, then with one: the same, of the refills those that weren't
// there yet and those that were, and what the preload fetched.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SETS = 128, WAYS = 8 };
enum { INSIDE, PSRAM, BUFFER, FLASH };
typedef struct { uint64_t tag[SETS][WAYS]; uint32_t used[SETS][WAYS]; uint8_t dirty[SETS][WAYS]; uint32_t clock; } Cache;
static Cache plain, shared;
static struct { uint64_t from, to; int what; } places[4000];
static int many;
static uint64_t mark, buffer;
static uint64_t* seen;                 // address << 1 | written
static long count, room, instructions;

static int where(uint64_t a) { for (int i = many; i--;) if (a >= places[i].from && a < places[i].to) return places[i].what; return INSIDE; }
static int touch(Cache* c, uint64_t a, int write, long* back) {      // 1: it was there
    const uint64_t line = a >> 6;
    const int s = line % SETS;
    int old = 0;
    for (int w = 0; w < WAYS; w++) {
        if (c->tag[s][w] == line) { c->used[s][w] = ++c->clock; c->dirty[s][w] |= write; return 1; }
        if (c->used[s][w] < c->used[s][old]) old = w;
    }
    *back += c->dirty[s][old];
    c->tag[s][old] = line; c->used[s][old] = ++c->clock; c->dirty[s][old] = write;
    return 0;
}
static void picture(int refills, int bytes, int size) {
    long a[4] = {0}, back = 0, b[4] = {0}, back2 = 0, late = 0, early = 0, fetched = 0;
    static int block;
    const long every = count / refills + 1;
    for (long i = 0; i < count; i++) {
        const uint64_t at = seen[i] >> 1;
        const int what = where(at);
        if (what != INSIDE) {
            if (what != BUFFER) a[what] += !touch(&plain, at, seen[i] & 1, &back);
            b[what] += !touch(&shared, at, seen[i] & 1, &back2);
        }
        if (i % every) continue;
        for (int n = 0; n < bytes; n += 64) if (touch(&shared, buffer + (uint64_t)block * bytes + n, 0, &back2)) early++; else late++;
        block = (block + 1) % (size / bytes);
        for (int n = 0; n < bytes; n += 64) fetched += !touch(&shared, buffer + (uint64_t)block * bytes + n, 0, &back2);
    }
    printf("%ld %ld %ld %ld  %ld %ld %ld %ld %ld %ld %ld\n", instructions, a[PSRAM], a[FLASH], back, b[PSRAM], b[BUFFER], b[FLASH], back2, late, early, fetched);
}
int main(int argc, char** argv) {
    char line[256];
    long size = 0;
    for (FILE* f = fopen(argv[1], "r"); f && fgets(line, sizeof(line), f);) {
        unsigned long from, to;
        char what;
        if (sscanf(line, "%c %lx %lx", &what, &from, &to) != 3) continue;
        if (what == 'M') { mark = from; continue; }
        if (what == 'F') { buffer = from; size = to - from; }
        places[many].from = from; places[many].to = to; places[many++].what = what == 'P' ? PSRAM : what == 'F' ? BUFFER : FLASH;
    }
    int on = 0;
    while (fgets(line, sizeof(line), stdin)) {
        if (line[0] == 'I') { instructions += on; continue; }
        if (line[0] != ' ') continue;
        const uint64_t at = strtoull(line + 3, 0, 16);
        if (at >= mark && at < mark + 8) {
            if (at == mark) { on = 1; count = instructions = 0; } else { on = 0; picture(atoi(argv[2]), atoi(argv[3]), size); fflush(stdout); }
            continue;
        }
        if (!on) continue;
        if (count == room) seen = realloc(seen, (room += 1 << 22) * sizeof(*seen));
        seen[count++] = at << 1 | (line[1] != 'L');
    }
    return 0;
}
