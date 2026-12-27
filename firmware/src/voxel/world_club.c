// The jazz club, The Blue Node: brick, a velvet curtain, a stage, and a floor
// that knows the tune. A band plays, and four come in, dance with him in step,
// and go when he has stopped.
#include "world_places.h"
#include "world_town_data.h"

static float dance_over_ms = NEVER;    // since then he has stopped. NEVER: he is still dancing

// Called away he comes back: they stand and wait for him.
void club_tick(void) { if (player.act == ACT_DANCE) dance_over_ms = player.seg == SEG_OUT && player_dropped() != ACT_DANCE ? player.seg_ms : NEVER; }
void club_arrive(void) { dance_over_ms = NEVER; }
void club_younger(float by) { clock_back(&dance_over_ms, by); }

void club_ground(const Stage* s, float x, float z, int ix, int iz, Look* k) {
    const float grain = grain_at(ix, iz), arrival = s->arrival;
    const float dx = x - arrival, a = fabsf(dx), d = sqrtf(dx * dx + z * z);
    k->h = 0;
    if (z < -50 && hall_ground(s, dx, z, iz, k)) return;
    if (z >= 76 && a < 48) {
        static const float folds[4] = {1, .72f, .5f, .76f};
        const float f = folds[ix & 3];
        k->h = k->full = walls_high(76, CURTAIN_H);
        top(k, 120, 26, 40, 1);
        front(k, 164 * f, 30 * f, 48 * f);
        k->kind = K_CURTAIN;
        return;
    }
    if (z >= 76 || a >= 60) {
        k->h = k->full = walls_high(76, CURTAIN_H);
        top(k, 70, 38, 32, 1);
        front(k, 104, 54, 44);
        k->kind = K_BRICK;
        return;
    }
    if (z >= 44 && a < 54) {           // the podium, a light on each of the band
        const float brass = clampf(1.25f - hypotf(dx - 31, z - 52) / 24, 0, 1), keys = clampf(1.25f - hypotf(dx + 31, z - 54) / 24, 0, 1);
        const float drums = clampf(1.2f - hypotf(dx, z - 62) / 24, 0, 1), light = .42f + .75f * fmaxf(brass, fmaxf(keys, drums));
        k->h = k->full = 12;
        top(k, (ix & 1) ? 186 : 170, (ix & 1) ? 122 : 110, (ix & 1) ? 66 : 58, light * (1 + grain * .10f));
        front(k, 70, 38, 28);
        k->kind = K_PODIUM;
        return;
    }
    if (a < 44 && z < 42 && town_inside(THEIR_HOUSE) < AGE_20TH) {         // a music hall: boards, laid in squares, and gas along the stage
        const int bx = floor_int((dx + 4) / 8), bz = floor_int(z / 8), pale = (bx + bz) & 1, seam = pale ? ix & 1 : iz & 1;
        const float gas = clampf((z - 8) / 34, 0, 1) * (.30f + .10f * beat.pulse), light = clampf(1.1f - d / 74, .30f, 1);
        top(k, pale ? 188 : 122, pale ? 128 : 72, pale ? 78 : 42, (.72f + gas) * light * (seam ? .92f : 1) * (1 + grain * .12f));
        front_like_top(k, .6f);
    } else if (a < 44 && z < 42) {
        static const Rgb by_age[2][4] = {{{236, 164, 72}, {178, 54, 74}, {84, 92, 190}, {150, 70, 140}}, {{84, 196, 226}, {72, 112, 214}, {130, 236, 196}, {146, 104, 214}}};
        const int last = town_inside(THEIR_HOUSE) == AGE_22ND;
        const Rgb* lights = by_age[last];
        const int bx = floor_int((dx + 4) / 8), bz = floor_int(z / 8), was_on = (bx + bz + beat.pattern) & 1;
        const uint8_t* c = lights[hash3(bx, bz, 40 + beat.pattern % 8) & 3];
        const float on = was_on + (1 - 2 * was_on) * beat.cross, light = clampf(1.18f - d / 62, .12f, 1) * (last && z < 0 ? clampf(1 + z / 18, .34f, 1) : 1);       // where the spinner's word stands they are low
        top(k, c[0], c[1], c[2], (.20f + .62f * on * (.7f + .3f * beat.pulse)) * light);
        front_like_top(k, .6f);
        k->glow = .12f * on;
    } else {
        top(k, 86, 56, 40, .5f * (1 + grain * .12f));
        front(k, 40, 26, 20);
    }
    toward_color(k, 255, 226, 170, clampf(1.1f - d / 17, 0, 1) * .34f);          // the spot he dances in
}

void club_props(const Stage* s, float cx, float t) {
    const float arrival = s->arrival, t0 = s->t0;
    (void)cx, (void)t;
    static const struct { short x, z; } dancers[4] = {{-32, 15}, {33, 17}, {-20, 32}, {22, 34}};
    const float ms = pic.ms - t0;
    // Its name over the stage, and before the one with the keys a piano, as long as people play one.
    const int age = town_inside(THEIR_HOUSE);
    if (age == AGE_19TH || age >= AGE_21ST) prop_put(town_look(TOWN_NAME, age), arrival, 75, age == AGE_21ST ? 37 : 35, 1);
    else {
        const int flicker = rand01((int)(pic.ms / 90), 3, 77) > .86f && rand01((int)(pic.ms / 1400), 4, 77) > .5f;
        prop_put_scaled(PROP_NEON0 + flicker, arrival, 75, 39.6f, 1.1f, 1.25f);
    }
    if (age == AGE_19TH || age == AGE_20TH) prop_put(town_look(TOWN_PIANO, age), arrival - 14, 52, 12, 1);
    prop_put(PROP_BASS, arrival + 46, 68, 12, 1);
    if (age > AGE_19TH) prop_put(PROP_MIC, arrival + 17, 47, 12, 1);
    prop_put(PROP_DRUMS, arrival + 1, 58, 12, 1);
    prop_put(PROP_TABLE, arrival - 49, 36, 0, 1);
    prop_put(PROP_TABLE, arrival + 50, 38, 0, 1);
    guest_put(loop_key(ACT_G_DRUM, ms * .8f, 0), 0, arrival - 1, 64, 12, .92f, .84f, .86f);
    guest_put(loop_key(ACT_G_KEYS, ms, 0), 0, arrival - 31, 54, 12, .96f, .88f, .88f);
    guest_put(loop_key(ACT_G_BRASS, ms, 0), 1, arrival + 31, 52, 12, 1, .94f, .90f);
    for (int i = 0; i < 4; i++) {
        const float there = 2300 + i * 260, now = fminf(pic.ms, dance_over_ms) - t0;
        const int side = dancers[i].x < 0 ? -1 : 1;
        float x = dancers[i].x, way, way_to_go;
        int k, mirrored = i & 1;
        if (now < there) {
            loop_key(ACT_WALK, there, &way_to_go);
            k = loop_key(ACT_WALK, now, &way);
            x += side * (way_to_go - way);
            mirrored = side > 0;
        } else k = player.act == ACT_DANCE && player.seg < SEG_OUT ? player.key : ACTS[ACT_WALK].in;
        if (pic.ms > dance_over_ms) {
            k = loop_key(ACT_WALK, pic.ms - dance_over_ms, &way);
            x += side * way;
            mirrored = side < 0;
        }
        const float light = i < 2 ? .80f : .66f;
        guest_put(k, mirrored, arrival + x, dancers[i].z, 0, light, light * .92f, light * 1.06f);
    }
}
