#include "../../hal/sound_hal.h"
#include "board.h"

#include <Arduino.h>
#include "../../chime.h"

namespace CLAWD_BOARD {

// AMOLED-2.16: ES8311 codec + speaker. The power amp is a plain GPIO. All the
// codec/I2S/playback work lives in the shared chime engine (../../chime.cpp);
// this file only supplies the board's pins and the amp-enable hook.

// Codec volume 77, tuned by ear on this board's speaker with `chime 0.7 <v>`
// (75 a little quiet, 80 too loud, 82 harsh).
#define CHIME_VOLUME 77

static void amp_enable(bool on) {
    digitalWrite(SND_PA_PIN, on ? HIGH : LOW);
}

void sound_hal_init(void) {
    pinMode(SND_PA_PIN, OUTPUT);
    const ChimeConfig cfg = {
        SND_I2S_MCLK, SND_I2S_BCLK, SND_I2S_WS, SND_I2S_DOUT, SND_I2S_DIN,
        SND_SAMPLE_RATE, SND_ES8311_ADDR, CHIME_VOLUME, amp_enable
    };
    chime_init(cfg);
}

void sound_hal_chime(void) { chime_play(); }
void sound_hal_tune(float gain, int volume) { chime_tune(gain, volume); }
void sound_hal_tick(void)       { chime_tick(); }

}  // namespace CLAWD_BOARD
