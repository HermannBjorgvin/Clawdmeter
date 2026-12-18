#include "../../hal/sound_hal.h"
#include "board.h"

#include <Arduino.h>
#include "../../chime.h"

namespace CLAWD_BOARD {

// LCD-1.54: ES8311 codec + speaker, same shared chime engine as the AMOLED
// boards. The power amp is a plain GPIO. No mic path (DIN = -1).

static void amp_enable(bool on) {
    digitalWrite(SND_PA_PIN, on ? HIGH : LOW);
}

void sound_hal_init(void) {
    pinMode(SND_PA_PIN, OUTPUT);
    const ChimeConfig cfg = {
        SND_I2S_MCLK, SND_I2S_BCLK, SND_I2S_WS, SND_I2S_DOUT, SND_I2S_DIN,
        SND_SAMPLE_RATE, SND_ES8311_ADDR, 75, amp_enable
    };
    chime_init(cfg);
}

void sound_hal_chime(void) { chime_play(); }
void sound_hal_tune(float gain, int volume) { chime_tune(gain, volume); }
void sound_hal_tick(void)       { chime_tick(); }

}  // namespace CLAWD_BOARD
