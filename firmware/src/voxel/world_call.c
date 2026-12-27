// Somebody is needed: he comes up to the glass and begs, and that is all there is to
// see of it. Nothing is written and nothing makes room for him; the picture is what it
// was, and the clock stays. Only the spinner word on the ground of a round glass is
// where he stands then: it goes as he comes and is back when he has left.
#include "world_change.h"
#include <string.h>

struct Call call;

static const float WORD = .15f;        // seconds for the word to come or go

void call_reset(void) { call.word = 1; }
void call_tick(float t, float ms) { call.word = toward(call.word, !layout.round || 440 / player_distance(t) < 5.9f, ms * .001f / WORD); }
int call_moving(void) { return call.word > 0 && call.word < 1; }
int call_at_rest(void) { return call.word >= 1; }
// The word on its way, onto the list of parts.
void call_pieces(void) {
    Written home[N_WRITTEN];
    words_written(home);
    const Written* const w = &home[WRITTEN_WORD];
    grown((Text){.s = w->s, .face = w->face, .x = w->x, .y = w->y, .sx = 1, .sy = 1, .lay = !w->lvgl, .ink = w->c, .alpha = w->alpha, .snap = 1}, call.word, .5f, .5f);
}
