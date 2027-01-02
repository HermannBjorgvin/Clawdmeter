#include "../../hal/sound_hal.h"
#include "board.h"
#include "i2c_regs.h"
#include "../../chime.h"
#include "../../ding.h"
#include <Arduino.h>
#include <Wire.h>

namespace CLAWD_BOARD {

// AW88298 I2S amplifier on the shared chime engine, with no codec
// (es8311_addr 0): the engine scales the samples by SND_VOLUME. Its reset
// line (AW9523B P0_2) holds it silent between dings, and a reset clears its
// registers, so every ding sets it up again (values from M5Unified).

// The amplifier is switched from the chime task while the loop reads touch and
// the power chip on the same bus. Wire's receive buffer is shared, so this
// side only ever writes, from a copy of the expander's port 0 outputs.
static uint8_t port0_out = 0;

static bool amp_write(uint8_t reg, uint16_t val) {
    Wire.beginTransmission(AW88298_ADDR);
    Wire.write(reg);
    Wire.write((uint8_t)(val >> 8));
    Wire.write((uint8_t)val);
    return Wire.endTransmission() == 0;
}

static void amp_enable(bool on) {
    port0_out = (uint8_t)(on ? port0_out | 0x04 : port0_out & ~0x04);
    reg_write(AW9523_ADDR, 0x02, port0_out);
    if (!on) return;
    delay(2);
    const bool ok = amp_write(0x61, 0x0673)    // boost off
                 && amp_write(0x04, 0x4040)    // I2S on, amplifier on
                 && amp_write(0x05, 0x0008)
                 && amp_write(0x06, 0x14C3)    // 16 kHz, 16-bit stereo
                 && amp_write(0x0C, 0x0064);   // volume
    if (!ok) Serial.println("CoreS3 SE: AW88298 setup failed");
}

void sound_hal_init(void) {
    if (!reg_read(AW9523_ADDR, 0x02, &port0_out)) return;   // no expander, no sound
    const ChimeConfig cfg = {
        -1 /* no MCLK */, SND_I2S_BCLK, SND_I2S_WS, SND_I2S_DOUT, -1 /* no mic */,
        SND_SAMPLE_RATE, 0 /* no codec */, SND_VOLUME, amp_enable, DING_SOFT
    };
    chime_init(cfg);
}

void sound_hal_tick(void)                   { chime_tick(); }
void sound_hal_chime(void)                  { chime_play(); }
void sound_hal_tune(float gain, int volume) { chime_tune(gain, volume); }

}  // namespace CLAWD_BOARD
