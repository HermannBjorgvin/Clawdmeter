#include "paper.h"
#include <lvgl_private.h>

bool paper_open(lv_event_t* e, Paper* p) {
    lv_layer_t* layer = lv_event_get_layer(e);
    if (!layer->draw_buf && !lv_draw_layer_alloc_buf(layer)) return false;
    // What was asked for before has to be there first: it lies under this.
    while (layer->draw_task_head) lv_draw_dispatch_layer(lv_refr_get_disp_refreshing(), layer);
    const lv_draw_buf_t* b = layer->draw_buf;
    if (b->header.cf != LV_COLOR_FORMAT_RGB565) return false;
    lv_area_t a;
    if (!lv_area_intersect(&a, &layer->_clip_area, &layer->buf_area)) return false;
    p->stride = b->header.stride / 2;
    p->px = (uint16_t*)b->data - (intptr_t)layer->buf_area.y1 * p->stride - layer->buf_area.x1;
    p->x0 = a.x1;
    p->y0 = a.y1;
    p->x1 = a.x2 + 1;
    p->y1 = a.y2 + 1;
    return true;
}
