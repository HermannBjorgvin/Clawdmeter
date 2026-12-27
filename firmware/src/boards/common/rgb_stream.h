// display_hal_stream() of a board with an RGB panel on Arduino_ESP32RGBPanel:
// two bounce buffers of ten lines (bounce_buffer_size_px), low byte first
// (useBigEndian false). Include it inside the board's namespace, after
// Arduino_GFX_Library.h and hal/panel_stream.h.

// ESP-IDF's handle of the panel is private to the GFX library, and the picture
// has to know how far the panel has read.
static esp_lcd_panel_handle_t handle_of(Arduino_ESP32RGBPanel& panel);
template <esp_lcd_panel_handle_t Arduino_ESP32RGBPanel::* HANDLE> struct RgbHandle {
    friend esp_lcd_panel_handle_t handle_of(Arduino_ESP32RGBPanel& panel) { return panel.*HANDLE; }
};
template struct RgbHandle<&Arduino_ESP32RGBPanel::_panel_handle>;

// PANEL and GFX: the board's own two pointers. MOUNTED: the quarter turns
// clockwise it gives every picture. nullptr as long as the panel hasn't begun.
template <Arduino_ESP32RGBPanel** PANEL, Arduino_RGB_Display** GFX, uint8_t MOUNTED = 0> static const PanelStream* rgb_stream(void) {
    static const PanelStream s = {.wire = PanelStream::RGB, .cs = -1, .dc = -1, .mounted = MOUNTED, .frame = [] {
        return PanelStream::Frame{handle_of(**PANEL), (*GFX)->getFramebuffer(), LCD_WIDTH, LCD_HEIGHT};
    }};
    return *PANEL && *GFX && (*GFX)->getFramebuffer() && handle_of(**PANEL) ? &s : nullptr;
}
