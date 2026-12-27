// The town: what the app says of it, and what is on the sign (world_town.h).
#include "world_town.h"
#include <stdio.h>

int vg_town, vg_wear, vg_town_most;

int sign_text(char out[SIGN_ROOM], int resets_not_usage, int percent, int resets) {
    const int n = resets_not_usage ? resets : percent;
    out[0] = 0;
    if (n < 0) return 0;
    const int shown = n > 999 ? 999 : n;
    return resets_not_usage ? snprintf(out, SIGN_ROOM, "%d reset%s", shown, shown == 1 ? "" : "s") : snprintf(out, SIGN_ROOM, "%d%%", shown);
}

int town_sign(char out[SIGN_ROOM], const VgNow* now) {
    // An account without a session has the week in its place, as on the meters.
    return sign_text(out, SIGN_RESETS, now->used[now->none & 1], -1);
}
