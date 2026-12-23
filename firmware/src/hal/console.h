#pragma once
#include <Arduino.h>

#if CONFIG_IDF_TARGET_ESP32S3
#include "../build_info.h"

// These boards route UART0 to a CH340. GPIO19/20 are SDA and LCD data on the
// 4848S040, where USB CDC would interfere with the panel, and the UART to the
// RP2040 on the SenseCAP, where no computer would see it. Select the port
// once, after validating the preset and before touching either peripheral.
inline Stream* console_port = nullptr;
inline void console_begin() {
    if (strcmp(CLAWD_ENV, "esp32_s3_4848s040") == 0 ||
        strcmp(CLAWD_ENV, "sensecap_indicator_d1l") == 0) {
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
