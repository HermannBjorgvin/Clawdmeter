// Just enough of LVGL to compile the firmware's font files for the preview.
#pragma once
#include <stdint.h>
#include <stddef.h>
#define LV_ATTRIBUTE_LARGE_CONST
#define LVGL_VERSION_MAJOR 9
#define LV_FONT_DECLARE(f) extern const lv_font_t f;
enum {LV_FONT_FMT_TXT_CMAP_FORMAT0_FULL,LV_FONT_FMT_TXT_CMAP_SPARSE_FULL,LV_FONT_FMT_TXT_CMAP_FORMAT0_TINY,LV_FONT_FMT_TXT_CMAP_SPARSE_TINY};
enum {LV_FONT_SUBPX_NONE};
typedef struct {uint32_t bitmap_index:20;uint32_t adv_w:12;uint8_t box_w,box_h;int8_t ofs_x,ofs_y;} lv_font_fmt_txt_glyph_dsc_t;
typedef struct {uint32_t range_start;uint16_t range_length,glyph_id_start;const uint16_t*unicode_list;const void*glyph_id_ofs_list;uint16_t list_length;uint8_t type;} lv_font_fmt_txt_cmap_t;
typedef struct {const void*glyph_ids;const int8_t*values;uint32_t pair_cnt:30;uint32_t glyph_ids_size:2;} lv_font_fmt_txt_kern_pair_t;
typedef struct {const uint8_t*glyph_bitmap;const lv_font_fmt_txt_glyph_dsc_t*glyph_dsc;const lv_font_fmt_txt_cmap_t*cmaps;const void*kern_dsc;uint16_t kern_scale,cmap_num:9,bpp:4,kern_classes:1,bitmap_format:2;uint8_t stride;} lv_font_fmt_txt_dsc_t;
typedef struct lv_font_t {const void*get_glyph_dsc,*get_glyph_bitmap,*release_glyph;int32_t line_height,base_line;uint8_t subpx,kerning,static_bitmap;int8_t underline_position,underline_thickness;const void*dsc;const struct lv_font_t*fallback;void*user_data;} lv_font_t;
static const char lv_font_get_glyph_dsc_fmt_txt[1]={0},lv_font_get_bitmap_fmt_txt[1]={0};
#ifdef __cplusplus
extern "C" {
#endif
int32_t lv_font_get_line_height(const lv_font_t*f);
int32_t lv_font_get_glyph_width(const lv_font_t*f,uint32_t ch,uint32_t next);
#ifdef __cplusplus
}
#endif
