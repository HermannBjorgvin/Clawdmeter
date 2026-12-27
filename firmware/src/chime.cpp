#include "chime.h"
#include <Arduino.h>
#include "hal/console.h"
#include "ESP_I2S.h"
#include "es8311.h"
#include <string.h>
#include <esp_heap_caps.h>
#include <soc/soc_caps.h>
#include "ding.h"

// Shared chime engine. See chime.h. Every board with sound shares one copy of
// the codec setup (ES8311 boards) and the non-blocking playback task.
//
// The ding is rendered once into a mono buffer and streamed from there, so
// nothing is computed while the DMA waits: computing it live starved the DMA
// (ESP_I2S keeps I2S_DMA_FRAMES of buffers, ~33 ms at 44.1 kHz, and doesn't
// let us grow them) and crackled. The render runs in a background task started on the first
// chime_tick(), after setup() has made its own allocations, so boot never
// waits for it. A ding asked for during the render plays when it finishes;
// that is also how the boot ding plays.
//
// The buffer lives in PSRAM where there is some. Without PSRAM (the C6) it
// takes internal RAM only while CHIME_RAM_RESERVE stays free, and a ding that
// doesn't fit is cut short with a fade. Live synthesis is left as a last
// resort for chips with an FPU; without one (the C6) it can't keep up, so a
// ding with no buffer is skipped and logged.
//
// A board with no amp-enable line (amp_enable null) keeps the codec's DAC
// muted between dings instead, so its always-on amp doesn't hiss. With
// codec_first (chime.h) the DAC is muted between dings on a switched amp too,
// so the amp never powers up or down into a live signal. A board with no
// codec (es8311_addr 0, a plain I2S amp) scales the samples by its volume
// instead; with no amp_enable either, its amp stays on and the I2S driver's
// auto-clear feeds it silence between dings.

// Share of the ding's own level (it peaks just under full scale): headroom
// for the codec and the small amp. ChimeConfig.volume sets the loudness.
#define DING_GAIN 0.7f
#define CHUNK_FRAMES 512
// ESP_I2S's DMA queue (6 descriptors of 240 frames): ~130 ms at 11025 Hz.
#define I2S_DMA_FRAMES (6 * 240)
// Above the Arduino loop (LVGL); on core 1 where there is one, away from the
// NimBLE host and radio on core 0.
#define CHIME_TASK_PRIORITY 10
#define CHIME_TASK_CORE (portNUM_PROCESSORS > 1 ? 1 : 0)
// Internal RAM left free when the buffer can't go to PSRAM.
#define CHIME_RAM_RESERVE (48 * 1024)
// A buffer shorter than this isn't worth it.
#define CHIME_MIN_S 0.5f
// Fade over the end of a ding cut short.
#define CHIME_FADE_S 0.03f

static I2SClass      i2s;
static ChimeConfig   cfg;
static bool          ready   = false;
static volatile bool playing = false;
static es8311_handle_t es    = nullptr;

static float    gain       = DING_GAIN;
static float    sample_vol = 1.0f;      // volume applied to the samples (no codec only)
static int16_t* pcm        = nullptr;   // mono samples of the rendered ding
static uint32_t pcm_frames = 0;         // how many fit (may be < ding_frames)
static float    pcm_gain   = -1.0f;     // gain `pcm` was rendered at
// The level the ding renders at: its gain, times the volume when there's no codec.
static float level(void) { return gain * sample_vol; }
static volatile bool render_started = false;
static volatile bool rendering = false;  // the background render is running
static volatile bool pending   = false;  // play when the render finishes
static portMUX_TYPE  state_lock = portMUX_INITIALIZER_UNLOCKED;  // rendering, pending, playing

static bool es8311_setup(void) {
    es = es8311_create(0, cfg.es8311_addr);   // I2C port 0 (shared Wire bus)
    if (!es) return false;
    // mclk_inverted, sclk_inverted, mclk_from_mclk_pin, mclk_frequency, sample_frequency
    const es8311_clock_config_t clk = {
        false, false, true, cfg.sample_rate * 256, cfg.sample_rate
    };
    if (es8311_init(es, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return false;
    es8311_sample_frequency_config(es, clk.mclk_frequency, clk.sample_frequency);
    es8311_microphone_config(es, false);
    es8311_voice_volume_set(es, cfg.volume, NULL);
    if (!cfg.amp_enable || cfg.codec_first) es8311_voice_mute(es, true);   // until a ding plays
    return true;
}

static bool start_i2s(void) {
    i2s.setPins(cfg.bclk, cfg.ws, cfg.dout, cfg.din, cfg.mclk);
    if (i2s.begin(I2S_MODE_STD, cfg.sample_rate, I2S_DATA_BIT_WIDTH_16BIT,
                  I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) return true;
    device_console().println("chime: I2S init failed");
    return false;
}

// idle_off boards: the I2S driver's power-management lock blocks light sleep
// while it runs, and the codec inputs must not float once the pins let go.
static void i2s_park(void) {
    i2s.end();
    const int pins[] = { cfg.mclk, cfg.bclk, cfg.ws, cfg.dout };
    for (int p : pins) {
        if (p < 0) continue;
        pinMode(p, OUTPUT);
        digitalWrite(p, LOW);
    }
}

static int16_t chunk[CHUNK_FRAMES * 2];      // stereo frames, off the task stack

// Find room for the buffer: PSRAM, else internal RAM above the reserve
// (possibly fewer frames than the whole ding). Sets pcm / pcm_frames.
static bool allocate(void) {
    const uint32_t rate = (uint32_t)cfg.sample_rate, want = ding_frames(rate);
    pcm = (int16_t*)heap_caps_malloc((size_t)want * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (pcm) {
        pcm_frames = want;
        return true;
    }
    const size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t room = block > CHIME_RAM_RESERVE ? (block - CHIME_RAM_RESERVE) / sizeof(int16_t) : 0;
    const uint32_t frames = room < want ? (uint32_t)room : want;
    device_console().printf("chime: largest internal block %u bytes, room for %u of %u frames\n",
                  (unsigned)block, (unsigned)frames, (unsigned)want);
    if (frames < (uint32_t)(CHIME_MIN_S * rate)) return false;
    pcm = (int16_t*)heap_caps_malloc((size_t)frames * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!pcm) return false;
    pcm_frames = frames;
    return true;
}

// Render the ding at the current gain into `pcm` (allocated on first use).
// False when there's no room.
static bool render(void) {
    if (!pcm && !allocate()) return false;
    const uint32_t rate = (uint32_t)cfg.sample_rate, full = ding_frames(rate), frames = pcm_frames;
    const uint32_t fade = frames < full ? (uint32_t)(CHIME_FADE_S * rate) : 0;
    const float g = level();                    // chime_tune may change it meanwhile
    const uint32_t t0 = millis();
    for (uint32_t n = 0; n < frames; n++) {
        float s = (float)ding_sample_style(n, rate, g, (DingStyle)cfg.style);
        if (n + fade >= frames) s *= (float)(frames - n) / (float)(fade + 1);
        pcm[n] = (int16_t)s;
        if ((n & 2047) == 2047) vTaskDelay(1);  // let the idle task (and its watchdog) run
    }
    pcm_gain = g;
    device_console().printf("chime: rendered %u frames at %d Hz, gain %.2f x volume %.2f, in %lu ms (at %lu ms since boot)\n",
                  (unsigned)frames, cfg.sample_rate, gain, sample_vol, (unsigned long)(millis() - t0),
                  (unsigned long)millis());
    return true;
}

static void start_playback(void);

static void render_task(void* arg) {
    for (;;) {
        const bool ok = render();
        if (!ok) device_console().println("chime: no room to pre-render the ding");
        portENTER_CRITICAL(&state_lock);
        // Again if chime_tune changed the gain meanwhile (checked under the
        // lock, so a tune can't land between this and `rendering = false`).
        if (ok && pcm_gain != level()) {
            portEXIT_CRITICAL(&state_lock);
            continue;
        }
        rendering = false;
        const bool play = pending;
        pending = false;
        portEXIT_CRITICAL(&state_lock);
        if (play) start_playback();
        break;
    }
    vTaskDelete(nullptr);
}

// Stream `pcm` (mono) as stereo frames.
static void stream_buffer(void) {
    for (uint32_t n = 0; n < pcm_frames;) {
        uint32_t k = 0;
        for (; k < CHUNK_FRAMES && n < pcm_frames; k++, n++) {
            chunk[2 * k] = pcm[n];
            chunk[2 * k + 1] = pcm[n];
        }
        i2s.write((uint8_t*)chunk, k * 2 * sizeof(int16_t));
    }
}

// Compute and stream the ding as it plays (no buffer; FPU chips only).
static void stream_live(void) {
    const uint32_t rate = (uint32_t)cfg.sample_rate, frames = ding_frames(rate);
    for (uint32_t n = 0; n < frames;) {
        uint32_t k = 0;
        for (; k < CHUNK_FRAMES && n < frames; k++, n++) {
            const int16_t s = ding_sample_style(n, rate, level(), (DingStyle)cfg.style);
            chunk[2 * k] = s;
            chunk[2 * k + 1] = s;
        }
        i2s.write((uint8_t*)chunk, k * 2 * sizeof(int16_t));
    }
}

// Amp on (or, without an amp line, the DAC unmuted) only while a ding plays.
// With codec_first both are switched: amp up before the DAC unmutes, DAC
// muted before the amp goes down.
static void output_on(bool on) {
    if (!cfg.codec_first) {
        if (cfg.amp_enable) cfg.amp_enable(on);
        else if (es) es8311_voice_mute(es, !on);
        return;
    }
    if (on) {
        if (cfg.amp_enable) {
            cfg.amp_enable(true);
            delay(2);  // let the amp leave shutdown before unmuting
        }
        if (es) es8311_voice_mute(es, false);
    } else {
        if (es) es8311_voice_mute(es, true);
        if (cfg.amp_enable) {
            if (es) delay(2);  // let the muted output settle before the amp goes off
            cfg.amp_enable(false);
        }
    }
}

static void chime_task(void* arg) {
    // Never renders here: this runs above the loop, and on a chip without an
    // FPU a render would hold the CPU for seconds. render_task does it.
    const bool buffered = pcm != nullptr;
#if !SOC_CPU_HAS_FPU
    if (!buffered) {
        device_console().println("chime: no ding buffer (not enough internal RAM), skipped");
        playing = false;
        vTaskDelete(nullptr);
    }
#endif
    if (cfg.idle_off && !start_i2s()) {
        device_console().println("chime: I2S restart failed, ding skipped");
        playing = false;
        vTaskDelete(nullptr);
    }
    output_on(true);
    delay(8);                                  // let the amp settle (avoids turn-on pop)
    if (buffered) stream_buffer();
#if SOC_CPU_HAS_FPU
    else stream_live();
#endif
    memset(chunk, 0, sizeof(chunk));           // a little silence, then let the
    i2s.write((uint8_t*)chunk, sizeof(chunk)); // whole DMA queue play out
    delay(I2S_DMA_FRAMES * 1000 / cfg.sample_rate + 5);
    output_on(false);
    if (cfg.idle_off) i2s_park();
    playing = false;
    vTaskDelete(nullptr);
}

static void start_playback(void) {
    portENTER_CRITICAL(&state_lock);
    const bool busy = playing;
    playing = true;
    portEXIT_CRITICAL(&state_lock);
    if (busy) return;
    if (xTaskCreatePinnedToCore(chime_task, "chime", 4096, nullptr, CHIME_TASK_PRIORITY, nullptr,
                                CHIME_TASK_CORE) != pdPASS)
        playing = false;   // couldn't spawn — stay silent rather than wedge the flag
}

static bool setup_codec(void) {
    if (cfg.es8311_addr == 0) {
        sample_vol = (cfg.volume > 100 ? 100 : cfg.volume) / 100.0f;
        return true;
    }
    if (es8311_setup()) return true;
    device_console().println("chime: ES8311 init failed");
    return false;
}

bool chime_init(const ChimeConfig& c) {
    cfg = c;
    if (cfg.amp_enable) cfg.amp_enable(false);   // amp off until we play
#ifdef CLAWD_MUTE
    // Development only (PLATFORMIO_BUILD_FLAGS=-DCLAWD_MUTE): never a sound,
    // the one at boot included.
    device_console().println("chime: muted build");
    return false;
#endif

    // codec_first: the codec is set up before I2S starts its MCLK. Rewriting
    // its clock tree while MCLK runs made it NACK about one boot in three on
    // the LCD-3.5-C (ESP_ERR_INVALID_STATE in es8311_clock_config), leaving
    // the board silent. Writing its registers without MCLK worked there.
    const bool ok = cfg.codec_first ? setup_codec() && start_i2s()
                                    : start_i2s() && setup_codec();
    // Also after a failed init: a running I2S would block light sleep for good.
    if (cfg.idle_off) i2s_park();
    if (!ok) return false;
    ready = true;
    pending = true;   // the boot ding, once the render is done
    device_console().println(es ? "chime: ES8311 ready" : "chime: I2S amp ready (no codec)");
    return true;
}

void chime_play(void) {
    if (!ready) return;
    portENTER_CRITICAL(&state_lock);
    const bool wait = !render_started || rendering;
    if (wait) pending = true;
    portEXIT_CRITICAL(&state_lock);
    if (!wait) start_playback();
}

// Run render_task in the background at the lowest priority (the loop and the
// BLE host keep the CPU). The caller has set `rendering`.
static void start_render(void) {
    if (xTaskCreatePinnedToCore(render_task, "chime-render", 4096, nullptr, tskIDLE_PRIORITY, nullptr, 0) != pdPASS) {
        portENTER_CRITICAL(&state_lock);
        rendering = false;   // play what there is (or nothing) instead
        const bool play = pending;
        pending = false;
        portEXIT_CRITICAL(&state_lock);
        if (play) start_playback();
    }
}

void chime_tick(void) {
    // First tick: setup() is done, so render now.
    if (!ready || render_started) return;
    portENTER_CRITICAL(&state_lock);
    render_started = true;
    rendering = true;
    portEXIT_CRITICAL(&state_lock);
    start_render();
}

void chime_tune(float g, int volume) {
    if (!ready || playing) return;
    gain = !(g >= 0.0f) ? 0.0f : (g > 1.0f ? 1.0f : g);   // NaN too
    if (volume >= 0) {
        const int v = volume > 100 ? 100 : volume;
        if (es) es8311_voice_volume_set(es, v, NULL);
        else    sample_vol = v / 100.0f;
    }
    // A new gain renders again in the background and plays when it's done
    // (a render already running picks the new gain up itself).
    portENTER_CRITICAL(&state_lock);
    const bool rerender = render_started && !rendering && !playing && pcm_gain != level();
    if (rerender) {
        rendering = true;
        pending = true;
    }
    portEXIT_CRITICAL(&state_lock);
    if (rerender) start_render();
    else chime_play();
}
