// All of him holds together: every drawing there is of a Clawd, both ways round, turned to
// either side, half way and not at all, at the sizes he has at home and at the glass. He is
// drawn by himself, in one colour, and what he holds or sits on in another. Nothing in his
// own colour may lie apart from the rest of him: a leg on the floor beside him is no leg.
// What he holds may be apart, and may join him to his hand.
//
//   limbs <w> <h> <corner, -1 round>      a line for each drawing that falls apart
#include "world_internal.h"
#include "world_shapes.h"
#include "world_data.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t *picture;
static int rows_of_him;                // from the top: under them are the bars and the word
static int *mark, *todo;
static inline int color_at(int i) {    // 0 nothing, 1 he, 2 what he has
    const int x = i % glass.w - glass.dx - CENTER, y = i / glass.w - glass.dy;
    if (x < -half_width(y) || x >= half_width(y)) return 0;           // the rings
    const uint16_t c = (uint16_t)(picture[i] << 8 | picture[i] >> 8);
    const int r = c >> 11, g = c >> 6 & 31;
    return r + g < 5 ? 0 : r > g ? 1 : 2;
}
// How much of him is in the piece that begins here.
static int piece(int from, int number) {
    int n = 0, his = 0;
    todo[n++] = from;
    mark[from] = number;
    while (n) {
        const int at = todo[--n], x = at % glass.w, y = at / glass.w;
        his += color_at(at) == 1;
        for (int dy = -1; dy < 2; dy++) for (int dx = -1; dx < 2; dx++) {
            const int u = x + dx, v = y + dy, k = v * glass.w + u;
            if (u < 0 || v < 0 || u >= glass.w || v >= rows_of_him || mark[k] || !color_at(k)) continue;
            mark[k] = number;
            todo[n++] = k;
        }
    }
    return his;
}
int main(int count, char** args) {
    if (count < 4 || !vg_glass(atoi(args[1]), atoi(args[2]), atoi(args[3]))) return 2;
    const size_t panel = (size_t)glass.w * glass.h;
    uint16_t* bars = calloc(panel, 2);
    picture = malloc(panel * 2);
    mark = malloc(panel * sizeof(int));
    todo = malloc(panel * sizeof(int));
    if (!bars || !vg_init(bars)) return 1;
    uint16_t colors[N_CLAWD_COLORS];
    for (int i = 0; i < N_CLAWD_COLORS; i++) colors[i] = i <= SHADE_COLOR ? 0x00f8 : 0xe007;
    vg_reset();
    vg_step(5);
    vg_prep();
    static const float turns[] = {1, -1, 0, .5f, -.5f};
    const float sizes[] = {layout.pixels[0], layout.pixels[0] * 1.37f};
    int wrong = 0, drawn = 0;
    for (int anim = 0; anim < N_ANIMS; anim++) {
        if (ANIM_THICK[anim] > 0) continue;                // a thing
        for (int frame = 0; frame < ANIM_FRAMES[anim + 1] - ANIM_FRAMES[anim]; frame++) {
            int bad = 0, worst = 0, mirrored_at = 0;
            float turn_at = 0, size_at = 0;
            for (int how = 0; how < 20; how++) {
                Body b = *him;
                b.frame = ANIM_FRAMES[anim] + frame;
                b.mirrored = how & 1;
                b.turn = turns[how / 4];
                b.q = sizes[how >> 1 & 1];
                b.x = CENTER;
                rows_of_him = layout.round ? glass.h * 3 / 4 : glass.bottom + glass.dy;
                b.feet = b.ground = rows_of_him - glass.dy - 2 * b.q;
                b.solid = 1;
                b.light[0] = b.light[1] = b.light[2] = 1;
                b.moon = b.thick = 0;
                b.shade = 0;
                b.colors = colors;
                body_read(&b);
                *him = b;
                this_core = 0;
                shapes_reset();
                body_draw(him, 0);
                vg_rows(0, glass.h, picture, 0, glass.w);
                memset(mark, 0, panel * sizeof(int));
                int most = 0, all = 0, n = 0;
                for (size_t i = 0; i < (size_t)rows_of_him * glass.w; i++) if (!mark[i] && color_at((int)i)) {
                    const int his = piece((int)i, ++n);
                    all += his;
                    if (his > most) most = his;
                }
                drawn++;
                if (all - most >= b.q && getenv("LIMBS_SHOW")) {       // for looking at them
                    char name[300];
                    snprintf(name, sizeof(name), "%s/%s-%d-%d%s%.1f.565", getenv("LIMBS_SHOW"), ANIM_NAMES[anim], frame, b.mirrored, b.turn < 0 ? "l" : "r", (double)b.q);
                    FILE* f = bad == 0 ? fopen(name, "wb") : 0;
                    if (f) fwrite(picture, 2, panel, f), fclose(f);
                }
                if (all - most < b.q) continue;            // a speck
                bad++;
                if (all - most > worst) worst = all - most, mirrored_at = b.mirrored, turn_at = b.turn, size_at = b.q;
            }
            if (!bad) continue;
            wrong++;
            printf("%s, drawing %d: %d pixels of him lie apart from the rest, in %d of 20 ways (mirrored %d, turned %.1f, %.1f pixels a cell)\n", ANIM_NAMES[anim], frame, worst, bad, mirrored_at, turn_at, size_at);
        }
    }
    printf("%d x %d: he was drawn %d times, %d drawings fall apart\n", glass.w, glass.h, drawn, wrong);
    return wrong > 0;
}
