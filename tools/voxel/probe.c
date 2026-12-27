// What the checks (check.py) want to know about a picture that can't be seen
// from outside. Only ever compiled on a laptop.
#include "world_internal.h"

// How near he is, 5 at home and 12 at the glass.
float probe_near(void) { return pic.nearness; }
// His ship: how far the lowest part of the hull is above the water in front of
// it at worst, in cells. Above 0 one sees its underside; -99: no ship.
float probe_hull(void) {
    float worst = -99;
    int k = 0;
    if (pic.anim != ANIM_SAILING_SCENE || pic.afloat <= 0) return worst;
    while (k + 1 < row_count && rows[k + 1].far_z <= pic.z + .01f) k++;
    for (int x = 14; x < 48; x++) {
        int low = -1;
        for (int i = him->run0; i < him->run1; i++)
            if (CLAWD_RUNS[i].from <= x && x < CLAWD_RUNS[i].to && CLAWD_RUNS[i].row > low) low = CLAWD_RUNS[i].row;
        if (low < 30) continue;
        const float at = pic.cam_x + (him->left + (x + .5f) * pic.zoom - CENTER) / pic.zoom;
        const int i = floor_int(at / rows[k].size) - rows[k].first;
        if (i < 0 || i >= rows[k].count) continue;
        const float gap = (screen_y(row_blocks[k][i].h, glass.focal / rows[k].far_z) - (him->top + (low + 1) * pic.zoom)) / pic.zoom;
        if (gap > worst) worst = gap;
    }
    return worst;
}
