#pragma once
#include "world.h"

// The town his home grows into, century by century, with the work somebody does
// with Claude. The app counts (`tn` and `wn`, docs/protocol.md), the world only
// shows it: nothing here ever grows or crumbles by itself.

#ifdef __cplusplus
extern "C" {
#endif

enum { AGE_17TH, AGE_18TH, AGE_19TH, AGE_20TH, AGE_21ST, AGE_22ND, TOWN_AGES };
#define AGE_OF_LIGHT AGE_22ND          // from this one on what people put up, and the places he goes to, are made of light (of_light)
#define TOWN_AGE 1000                  // so much from one century to the next
#define TOWN_LAST (TOWN_AGES * TOWN_AGE - 1)
#define WEAR_LAST 100

// Whoever knows sets them, like vg_weather. They can be anything else at the
// next picture, more or less, by one or by all of it: the board was away, or
// somebody tries it on the console. How it gets there is for whoever draws it.
extern int vg_town;                    // 0 to TOWN_LAST: century * TOWN_AGE + how far it is built towards the next one
extern int vg_wear;                    // 0: in good order, 1 to WEAR_LAST: dusty, overgrown, crumbling
extern int vg_town_most;               // the furthest it has ever been: left alone for long it falls back, and its great tree doesn't. Below vg_town: nobody knows
static inline int town_clamp(int v) { return v < 0 ? 0 : v > TOWN_LAST ? TOWN_LAST : v; }
static inline int wear_clamp(int v) { return v < 0 ? 0 : v > WEAR_LAST ? WEAR_LAST : v; }

static inline int town_age(void) { return town_clamp(vg_town) / TOWN_AGE; }            // AGE_17TH ...
static inline float town_built(void) { return town_clamp(vg_town) % TOWN_AGE / (float)TOWN_AGE; }     // 0 up to, not including, 1: towards the next one
static inline float town_worn(void) { return wear_clamp(vg_wear) / (float)WEAR_LAST; } // 0 to 1

// ---- The sign

// What is on it, "38%", and how long that is. 0: nobody knows, so it has no
// number. This is the only place that decides it. In the renderer:
// town_sign(text, &told). When told.stale is set the number is an old one.
#define SIGN_ROOM 12
// Its figures: how large one of their dots is at most, and the field they are in the middle of (FIELD in town_kit.py)
#define SIGN_DOT (4 / 3.0f)
#define SIGN_W 23
#define SIGN_H 6
int town_sign(char out[SIGN_ROOM], const VgNow* now);

// The same sign can say "3 resets". There is no source for that yet that is
// allowed (#303), so nothing is ever known; with one, it goes into town_sign.
#define SIGN_RESETS 0
int sign_text(char out[SIGN_ROOM], int resets_not_usage, int percent, int resets);     // below 0: not known

#ifdef __cplusplus
}
#endif
