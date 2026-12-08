#include "board.h"
#include "../../hal/display_hal.h"
#include "sim_platform.h"
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <Arduino.h>
#include "../../clawd_director.h"
#include "../../hal/board_caps.h"
#include "../../hal/mono_panel.h"
#include "../../clawd_prefs.h"
#include "../../display_geometry.h"
#include "../../rotation_transition.h"

static SDL_Window*   win = NULL;
static SDL_Renderer* ren = NULL;
static SDL_Texture*  tex = NULL;
static uint16_t*     shadow = NULL;   // full-frame RGB565 — what the panel "shows"
static uint8_t       brightness = 200;
static bool          dirty = false;
static uint32_t      frame_version = 0;   // moves with every flush and brightness change
static int           tex_w = 0, tex_h = 0; // the window's size: the picture as turned

// The frame as the board shows it: the upright LCD_WIDTH x LCD_HEIGHT, or
// swapped after a quarter turn (SIM_TURNS). The window shows what a viewer
// sees, so it takes the turned size; the panel's own MADCTL isn't simulated.
static int fw(void) { return display_geometry().width; }
static int fh(void) { return display_geometry().height; }

// A 1-bit panel (SIM_MONO=1) is e-paper: no backlight, so no dimming.
static uint8_t shown_brightness(void) { return board_caps().mono_panel ? 255 : brightness; }

const uint16_t* sim_display_pixels(uint8_t* bright, uint32_t* version) {
    *bright = shown_brightness();
    *version = frame_version;
    return shadow;
}

// SIM_EDGE_WATCH=1: log whenever what the bottom EDGE_ROWS rows and the
// right EDGE_ROWS columns show changes (non-black pixel counts), with the
// director beat. Hunts stray slivers / scrollbars at the edges.
#define EDGE_ROWS 16
static void edge_watch(void) {
    static int on = -1;
    if (on < 0) on = getenv("SIM_EDGE_WATCH") != NULL;
    if (!on) return;
    static char last[512] = "";
    char cur[512];
    int n = 0;
    n += snprintf(cur + n, sizeof(cur) - n, "rows");
    const int W = fw(), H = fh();
    for (int r = H - EDGE_ROWS; r < H; r++) {
        int c = 0;
        for (int x = 0; x < W; x++) c += shadow[r * W + x] != 0;
        n += snprintf(cur + n, sizeof(cur) - n, " %d", c);
    }
    n += snprintf(cur + n, sizeof(cur) - n, " | cols");
    for (int x = W - EDGE_ROWS; x < W; x++) {
        int c = 0;
        for (int y = 0; y < H; y++) c += shadow[y * W + x] != 0;
        n += snprintf(cur + n, sizeof(cur) - n, " %d", c);
    }
    if (strcmp(cur, last) == 0) return;
    strcpy(last, cur);
    printf("[%lu] edge: %s [%s]\n", (unsigned long)millis(), cur, director_beat_name());
}

static void present(void) {
    if (sim_ctrl_active()) { dirty = false; return; }   // the host reads sim_display_pixels()
    edge_watch();
    if (fw() != tex_w || fh() != tex_h) {
        // Turned to a new size: the window and its texture follow.
        tex_w = fw(); tex_h = fh();
        SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, tex_w, tex_h);
        SDL_SetWindowSize(win, tex_w, tex_h);
    }
    SDL_UpdateTexture(tex, NULL, shadow, tex_w * 2);
    // AMOLED brightness → linear dim of the whole frame.
    const uint8_t b = shown_brightness();
    SDL_SetTextureColorMod(tex, b, b, b);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    dirty = false;
}

void display_hal_init(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        exit(1);
    }
    win = SDL_CreateWindow("Clawdmeter sim",
                           SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           LCD_WIDTH, LCD_HEIGHT, 0);
    ren = SDL_CreateRenderer(win, -1, 0);
    if (!win || !ren) {
        fprintf(stderr, "SDL window/renderer failed: %s\n", SDL_GetError());
        exit(1);
    }
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565,
                            SDL_TEXTUREACCESS_STREAMING, LCD_WIDTH, LCD_HEIGHT);
    tex_w = LCD_WIDTH; tex_h = LCD_HEIGHT;
    // Same pixel count in either orientation.
    shadow = (uint16_t*)calloc((size_t)LCD_WIDTH * LCD_HEIGHT, 2);
}

void display_hal_begin(void) { present(); }

void display_hal_set_brightness(uint8_t level) {
    if (level == brightness) return;
    brightness = level;
    frame_version++;
    // Present immediately so idle fades stay visible even while main.cpp
    // skips display_hal_tick() (asleep).
    present();
}

// A round panel (SIM_CIRCLE=1) shows only the inscribed circle: what LVGL
// draws past it is replaced by a grey bezel, so the window and screenshots
// show what the glass would.
#define BEZEL 0x2945
static bool off_glass(int32_t px, int32_t py) {
    static int round = -1;
    if (round < 0) round = board_caps().round_panel;
    if (!round) return false;
    const int32_t W = fw(), H = fh();
    const int32_t d = W < H ? W : H;
    const int32_t dx = 2 * px + 1 - W, dy = 2 * py + 1 - H;
    return dx * dx + dy * dy > d * d;
}

// A 1-bit panel (SIM_MONO=1) shows what the e-paper prints: each pixel
// thresholded by the mono_panel rule (hal/mono_panel.h), ink black and
// paper white.
static uint16_t printed(uint16_t p) { return mono_ink565(p) ? 0x0000 : 0xFFFF; }

void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h,
                             const uint16_t* pixels) {
    const bool mono = board_caps().mono_panel;
    const int32_t W = fw(), H = fh();
    for (int32_t row = 0; row < h; row++) {
        int32_t dy = y + row;
        if (dy < 0 || dy >= H) continue;
        int32_t sx = x < 0 ? -x : 0;
        int32_t cw = w - sx;
        if (x + sx + cw > W) cw = W - (x + sx);
        if (cw <= 0) continue;
        memcpy(&shadow[dy * W + x + sx], &pixels[(size_t)row * w + sx],
               (size_t)cw * 2);
        for (int32_t px = x + sx; px < x + sx + cw; px++) {
            uint16_t* out = &shadow[dy * W + px];
            if (mono) *out = printed(*out);
            if (off_glass(px, dy)) *out = BEZEL;
        }
    }
    dirty = true;
    frame_version++;
}

// SIM_TURNS: the same blank, switch, relayout and ramp as a real board;
// "switching" the sim's panel is only the window following the new size.
static void apply_turn(uint8_t) {}

void display_hal_tick(void) {
    if (board_caps().orient_turns) rotation_transition_tick(display_rotation_quadrant(), apply_turn);
    if (dirty) present();
}

// No controller alignment quirks of its own. SIM_ROUND_EVEN=1 applies the
// CO5300's even alignment (the 2.16 / 1.8 / 2.06 rounder) to reproduce what
// those panels flush.
void display_hal_round_area(int32_t* x1, int32_t* y1, int32_t* x2, int32_t* y2) {
    static int even = -1;
    if (even < 0) even = getenv("SIM_ROUND_EVEN") != NULL;
    if (!even) return;
    *x1 = *x1 & ~1;
    *y1 = *y1 & ~1;
    *x2 = *x2 | 1;
    *y2 = *y2 | 1;
}

void sim_display_set_title(const char* title) {
    if (win) SDL_SetWindowTitle(win, title);
}

void sim_display_screenshot(const char* path) {
    char buf[64];
    if (!path) {
        static int n = 0;
        snprintf(buf, sizeof(buf), "sim-shot-%d.bmp", n++);
        path = buf;
    }
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormatFrom(
        shadow, fw(), fh(), 16, fw() * 2, SDL_PIXELFORMAT_RGB565);
    if (s && SDL_SaveBMP(s, path) == 0) printf("screenshot: %s\n", path);
    else printf("screenshot failed: %s\n", SDL_GetError());
    if (s) SDL_FreeSurface(s);
}
