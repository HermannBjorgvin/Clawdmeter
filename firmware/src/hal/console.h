#pragma once
#include <Arduino.h>

#if CONFIG_IDF_TARGET_ESP32S3
#include "../build_info.h"

// The 4848S040 routes UART0 to its CH340. GPIO19/20 are SDA and LCD data,
// so starting USB CDC there would interfere with the panel. Select the port
// once, after validating the preset and before touching either peripheral.
inline Stream* console_port = nullptr;
inline void console_begin() {
    if (strcmp(CLAWD_ENV, "esp32_s3_4848s040") == 0) {
        Serial0.begin(115200);
        console_port = &Serial0;
    } else {
        Serial.begin(115200);
        console_port = &Serial;
    }
}
inline Stream& device_console() { return *console_port; }
#else
inline void console_begin() { Serial.begin(115200); }
inline auto& device_console() { return Serial; }
#endif
