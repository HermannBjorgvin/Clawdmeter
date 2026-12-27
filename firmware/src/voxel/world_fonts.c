// The world's small lettering comes from the fonts the firmware already carries.
#include "world.h"
#include <lvgl.h>
LV_FONT_DECLARE(font_styrene_12)
LV_FONT_DECLARE(font_styrene_14)
LV_FONT_DECLARE(font_styrene_16)
LV_FONT_DECLARE(font_styrene_18)
LV_FONT_DECLARE(font_styrene_20)
LV_FONT_DECLARE(font_styrene_24)
LV_FONT_DECLARE(font_styrene_28)
LV_FONT_DECLARE(font_tiempos_34)
LV_FONT_DECLARE(font_tiempos_44)        // the meters' clock: the same drawings, but few of them
LV_FONT_DECLARE(font_tiempos_44_text)
LV_FONT_DECLARE(font_tiempos_56)
LV_FONT_DECLARE(font_mono_18)
LV_FONT_DECLARE(font_mono_20)
LV_FONT_DECLARE(font_mono_24)
LV_FONT_DECLARE(font_mono_32)
// Read straight from the font's tables: both cores draw, and LVGL is not to be asked from two sides at once.
static const lv_font_t* const faces[] = {&font_styrene_12, &font_styrene_14, &font_styrene_16, &font_styrene_18, &font_styrene_20, &font_styrene_24,
                                         &font_styrene_28, &font_tiempos_34, &font_tiempos_44_text, &font_tiempos_56, &font_mono_18, &font_mono_20, &font_mono_24, &font_mono_32};
static const lv_font_t* others[VG_OTHERS];     // that somebody else brought (vg_face)
static const lv_font_fmt_txt_dsc_t* table(int face) {
    const lv_font_t* f = face < VG_S12 ? 0 : face < VG_FACES ? faces[face - VG_S12] : face < VG_FACES + VG_OTHERS ? others[face - VG_FACES] : 0;
    return f ? (const lv_font_fmt_txt_dsc_t*)f->dsc : 0;
}
int vg_face(const void* font) {
    if (font == &font_tiempos_44) font = &font_tiempos_44_text;
    for (int i = 0; i < VG_FACES - VG_S12; i++) if (faces[i] == font) return VG_S12 + i;
    for (int i = 0; i < VG_OTHERS; i++) {
        if (!others[i]) others[i] = (const lv_font_t*)font;
        if (others[i] == font) return VG_FACES + i;
    }
    return VG_FACES + VG_OTHERS - 1;
}
static uint32_t index_of(const lv_font_fmt_txt_dsc_t* d, uint32_t ch) {
    for (int i = 0; i < d->cmap_num; i++) {
        const lv_font_fmt_txt_cmap_t* m = &d->cmaps[i];
        const uint32_t r = ch - m->range_start;
        if (ch < m->range_start || r >= m->range_length) continue;
        if (m->type == LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY) return m->glyph_id_start + r;
        if (m->type == LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL) return m->glyph_id_start + ((const uint8_t*)m->glyph_id_ofs_list)[r];
        for (int k = 0; k < m->list_length; k++)
            if (m->unicode_list[k] == r) return m->glyph_id_start + (m->type == LV_FONT_FMT_TXT_CMAP_SPARSE_FULL ? ((const uint16_t*)m->glyph_id_ofs_list)[k] : k);
    }
    return 0;
}
int vg_glyph(int face, uint32_t ch, VgGlyph* g) {
    const lv_font_fmt_txt_dsc_t* d = table(face);
    const uint32_t id = d ? index_of(d, ch) : 0;
    if (!id) return 0;
    const lv_font_fmt_txt_glyph_dsc_t* q = &d->glyph_dsc[id];
    g->bits = d->glyph_bitmap + q->bitmap_index;
    g->w = q->box_w; g->h = q->box_h; g->dx = q->ofs_x; g->dy = -(q->ofs_y + q->box_h); g->adv = q->adv_w / 16.0f;
    return 1;
}
// In 1/16 px, and the scale has four bits of its own.
static int kern_of(const lv_font_fmt_txt_dsc_t* d, uint32_t a, uint32_t b) {
    if (!d || !d->kern_dsc || d->kern_classes || !a || !b) return 0;
    const lv_font_fmt_txt_kern_pair_t* k = (const lv_font_fmt_txt_kern_pair_t*)d->kern_dsc;
    if (k->glyph_ids_size) return 0;                                    // more than 255 letters: none of ours
    const uint32_t want = a << 8 | b;
    const uint8_t* ids = (const uint8_t*)k->glyph_ids;                  // pairs, in order
    int lo = 0, hi = (int)k->pair_cnt - 1;
    while (lo <= hi) {
        const int m = (lo + hi) / 2;
        const uint32_t v = (uint32_t)ids[m * 2] << 8 | ids[m * 2 + 1];
        if (v == want) return k->values[m] * d->kern_scale;
        if (v < want) lo = m + 1; else hi = m - 1;
    }
    return 0;
}
float vg_kern(int face, uint32_t a, uint32_t b) {
    const lv_font_fmt_txt_dsc_t* d = table(face);
    return d ? kern_of(d, index_of(d, a), index_of(d, b)) / 256.0f : 0;
}
// lv_font_fmt_txt.c
int vg_advance(int face, uint32_t ch, uint32_t next) {
    const lv_font_fmt_txt_dsc_t* d = table(face);
    const uint32_t id = d ? index_of(d, ch) : 0;
    if (!id) return 0;
    const int w = (int)d->glyph_dsc[id].adv_w + (kern_of(d, id, next ? index_of(d, next) : 0) >> 4);
    return ((w < 0 ? 0 : w) + 8) >> 4;
}
