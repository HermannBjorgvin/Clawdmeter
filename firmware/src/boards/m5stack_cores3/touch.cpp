#include "../../hal/touch_hal.h"
#include "board.h"
#include "i2c_regs.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// FT6336U, polled. Its coordinates already match the panel's pixels.

#define POLL_MS          15
#define PROBE_RETRY_MS   1000
// Failed reads a held touch survives (~75 ms) before it reads as released.
#define MAX_FAILED_READS 5

static bool     ok = false, down = false;
static uint16_t tx = 0, ty = 0;
static uint32_t last_ms = 0, last_probe_ms = 0;
static uint8_t  failed_reads = 0;

static bool probe(void) {
    return reg_write(TOUCH_ADDR, 0x00, 0x00)    // working mode
        && reg_write(TOUCH_ADDR, 0xA4, 0x00);   // polling, no interrupt pulses
}

void touch_hal_init(void) {
    ok = probe();
    last_probe_ms = millis();
    Serial.printf("CoreS3 SE: FT6336U touch %s\n", ok ? "OK" : "not found yet, retrying");
}

static void poll(void) {
    const uint32_t now = millis();
    if (!ok) {
        if (now - last_probe_ms < PROBE_RETRY_MS) return;
        last_probe_ms = now;
        ok = probe();
        if (!ok) return;
        Serial.println("CoreS3 SE: FT6336U touch OK (late)");
    }
    if (now - last_ms < POLL_MS) return;
    last_ms = now;

    Wire.beginTransmission(TOUCH_ADDR);
    Wire.write(0x02);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom((uint8_t)TOUCH_ADDR, (uint8_t)5) != 5) {
        if (failed_reads < MAX_FAILED_READS && ++failed_reads == MAX_FAILED_READS) down = false;
        return;
    }
    failed_reads = 0;
    const uint8_t n = Wire.read() & 0x0F;
    const uint8_t xh = Wire.read(), xl = Wire.read(), yh = Wire.read(), yl = Wire.read();
    down = n == 1 || n == 2;
    if (!down) return;
    const uint16_t x = (uint16_t)((xh & 0x0F) << 8) | xl;
    const uint16_t y = (uint16_t)((yh & 0x0F) << 8) | yl;
    tx = x < LCD_WIDTH ? x : LCD_WIDTH - 1;
    ty = y < LCD_HEIGHT ? y : LCD_HEIGHT - 1;
}

void touch_hal_read(uint16_t* x, uint16_t* y, bool* pressed) {
    poll();
    *x = tx;
    *y = ty;
    *pressed = down;
}

}  // namespace CLAWD_BOARD
