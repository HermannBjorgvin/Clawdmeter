#include "../../hal/sound_hal.h"
#include "board.h"
#include "io_expander.h"

#include "../../chime.h"
#include "../../ding.h"

namespace CLAWD_BOARD {

// ES8311 codec + NS4150B amp. Codec/I2S/playback live in the shared chime
// engine (../../chime.cpp); this file supplies the pins and the amp hook.
// board_init() already started Wire and powered the codec (EXIO1).

// Codec volume 75, as on the other ES8311 boards; checked by ear on this
// speaker (`chime 0.7 <v>` to retune).
#define CHIME_VOLUME 75

static void amp_enable(bool on) {
    io_expander_set(IOX_PIN_PA_CTRL, on);
}

void sound_hal_init(void) {
    const ChimeConfig cfg = {
        SND_I2S_MCLK, SND_I2S_BCLK, SND_I2S_WS, SND_I2S_DOUT, SND_I2S_DIN,
        SND_SAMPLE_RATE, SND_ES8311_ADDR, CHIME_VOLUME, amp_enable,
        DING_STRIKE, false /* codec_first */, true /* idle_off */
    };
    chime_init(cfg);
}

void sound_hal_chime(void) { chime_play(); }
void sound_hal_tune(float gain, int volume) { chime_tune(gain, volume); }
void sound_hal_tick(void)       { chime_tick(); }

}  // namespace CLAWD_BOARD
