// As much of ESP-IDF's as Arduino_ESP32RGBPanel and voxel_wire.cpp use. What it does is in rgb.cpp.
#pragma once
#include <Arduino.h>
typedef int gpio_num_t;
#define GPIO_NUM_NC -1
#define LCD_CLK_SRC_DEFAULT 1
typedef struct esp_lcd_panel* esp_lcd_panel_handle_t;
struct esp_lcd_rgb_timing_t {
    uint32_t pclk_hz, h_res, v_res, hsync_pulse_width, hsync_back_porch, hsync_front_porch, vsync_pulse_width, vsync_back_porch, vsync_front_porch;
    struct { uint32_t hsync_idle_low, vsync_idle_low, de_idle_high, pclk_active_neg, pclk_idle_high; } flags;
};
struct esp_lcd_rgb_panel_config_t {
    int clk_src;
    esp_lcd_rgb_timing_t timings;
    size_t data_width, bits_per_pixel, num_fbs, bounce_buffer_size_px, sram_trans_align, psram_trans_align;
    gpio_num_t hsync_gpio_num, vsync_gpio_num, de_gpio_num, pclk_gpio_num, disp_gpio_num, data_gpio_nums[16];
    struct { uint32_t disp_active_low, refresh_on_demand, fb_in_psram, double_fb, no_fb, bb_invalidate_cache; } flags;
};
struct esp_lcd_rgb_panel_event_data_t {};
typedef bool (*esp_lcd_rgb_panel_frame_buf_complete_cb_t)(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_data_t* edata, void* user_ctx);
struct esp_lcd_rgb_panel_event_callbacks_t { esp_lcd_rgb_panel_frame_buf_complete_cb_t on_color_trans_done, on_vsync, on_bounce_empty, on_frame_buf_complete; };
esp_err_t esp_lcd_new_rgb_panel(const esp_lcd_rgb_panel_config_t* c, esp_lcd_panel_handle_t* out);
esp_err_t esp_lcd_rgb_panel_get_frame_buffer(esp_lcd_panel_handle_t panel, uint32_t n, void** fb);
esp_err_t esp_lcd_rgb_panel_register_event_callbacks(esp_lcd_panel_handle_t panel, const esp_lcd_rgb_panel_event_callbacks_t* c, void* user_ctx);
