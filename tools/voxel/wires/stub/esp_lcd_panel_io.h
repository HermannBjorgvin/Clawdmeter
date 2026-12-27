#pragma once
#include <stddef.h>
#include <stdint.h>
typedef int gpio_num_t;
#define LCD_CLK_SRC_PLL160M 1
typedef struct esp_lcd_i80_bus* esp_lcd_i80_bus_handle_t;
typedef struct esp_lcd_panel_io* esp_lcd_panel_io_handle_t;
struct esp_lcd_i80_bus_config_t { gpio_num_t dc_gpio_num, wr_gpio_num; int clk_src; gpio_num_t data_gpio_nums[16]; size_t bus_width, max_transfer_bytes, dma_burst_size; };
struct esp_lcd_panel_io_i80_config_t {
    gpio_num_t cs_gpio_num;
    uint32_t pclk_hz;
    size_t trans_queue_depth;
    int lcd_cmd_bits, lcd_param_bits;
    struct { unsigned dc_idle_level, dc_cmd_level, dc_dummy_level, dc_data_level; } dc_levels;
    struct { unsigned swap_color_bytes, pclk_idle_low; } flags;
};
int   esp_lcd_new_i80_bus(const esp_lcd_i80_bus_config_t* c, esp_lcd_i80_bus_handle_t* out);
int   esp_lcd_new_panel_io_i80(esp_lcd_i80_bus_handle_t bus, const esp_lcd_panel_io_i80_config_t* c, esp_lcd_panel_io_handle_t* out);
void* esp_lcd_i80_alloc_draw_buffer(esp_lcd_panel_io_handle_t io, size_t n, uint32_t caps);
int   esp_lcd_panel_io_tx_param(esp_lcd_panel_io_handle_t io, int command, const void* d, size_t n);
int   esp_lcd_panel_io_tx_color(esp_lcd_panel_io_handle_t io, int command, const void* d, size_t n);
