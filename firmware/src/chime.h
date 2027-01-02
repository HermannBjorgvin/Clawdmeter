#pragma once
#include <stdint.h>

// Board-agnostic I2S chime engine, with an ES8311 codec or (es8311_addr 0)
// a plain I2S amp. A board's sound.cpp fills in a
// ChimeConfig (its I2S pins, codec address, volume, and a power-amp enable
// hook) and calls chime_init() once; the ding (ding.h) is rendered in the
// background after setup and streamed over I2S by a one-shot FreeRTOS
// task, so the LVGL loop never blocks. It plays once at boot. Any sample rate
// the ES8311 table has works; 16-bit stereo out.
//
// amp_enable is the only part that differs structurally between boards: the
// 2.16 toggles a GPIO, the 1.8 and the LCD-3.5-C drive an XCA9554/TCA9554
// expander line. May be null (an amp with no enable line): the codec's DAC is
// then muted between dings (with codec_first, it is muted either way).
//
// es8311_addr 0 is an I2S amplifier with no codec (the M5Stack Core2's NS4168,
// or the CoreS3 SE's AW88298, which its amp_enable hook sets up): `volume` scales
// the rendered samples.

typedef void (*amp_enable_fn)(bool on);

struct ChimeConfig {
    int          mclk, bclk, ws, dout, din;  // I2S GPIOs
    int          sample_rate;                // I2S rate the ding is synthesized at
    uint8_t      es8311_addr;                // codec I2C address (0x18); 0 = no codec
    uint8_t      volume;                     // 0..100 (codec volume, or a digital
                                             // scale on the samples without one)
    amp_enable_fn amp_enable;                // power-amp on/off hook (nullable)
    uint8_t      style;                      // DingStyle (ding.h); 0 = DING_STRIKE
    bool         codec_first;                // see below; false keeps the original order
    bool         idle_off;                   // stop I2S (and MCLK) between dings, so the I2S
                                             // power-management lock does not block light sleep
};

// codec_first (LCD-3.5-C only so far; off on every other board until it is
// tested there): the ES8311 is set up before I2S starts MCLK, since rewriting
// its clock tree with MCLK running made that board's codec NACK about one
// boot in three; and its DAC stays muted between dings even with an amp line,
// sequenced so the amp never switches into a live signal (amp on, 2 ms,
// unmute; mute, 2 ms, amp off).

// Bring up I2S, and the ES8311 codec unless es8311_addr is 0. Returns true on success; false leaves the
// engine inert (chime_play becomes a no-op). Wire/I2C must already be up.
bool chime_init(const ChimeConfig& cfg);

// Queue one ding (non-blocking). No-op if not ready or already playing;
// before the render is done, it plays when the render finishes.
void chime_play(void);

// Call every loop: the first call starts the background render.
void chime_tick(void);

// Speaker tuning: set the ding's gain (0..1 of its own level) and, when volume >= 0, the
// codec volume (0..100) until reboot, then play it (after a background
// re-render when the gain changed).
void chime_tune(float gain, int volume);
