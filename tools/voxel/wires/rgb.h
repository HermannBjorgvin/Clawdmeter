// An RGB panel as ESP-IDF 5.5 runs it (esp_lcd_panel_rgb.c, written after its
// source): a frame buffer in PSRAM, read in blocks of ten lines through two
// bounce buffers, all the time, and whoever wants to know is told when it is through.
#pragma once
#include <stdint.h>
#include <vector>
typedef std::vector<uint16_t> Refresh;
bool rgb(void);                        // the board has one
void rgb_time(double us);              // so much passes; whatever was written since the last call took its time as well
void rgb_glass(void);                  // panel.glass is the frame buffer
Refresh rgb_now(void);                 // what is in it
std::vector<Refresh> rgb_seen(void);   // every refresh that has ended since the last call, as it was on the glass
std::vector<bool> rgb_spoilt(void);    // of those just seen: interrupts were lost, and the panel showed old rows whatever is in the frame buffer
double rgb_to_through(void);           // us until the reading is through the next time
bool rgb_listened(void);               // somebody still wants to be told
void rgb_stands(bool still);           // the reading stops
void rgb_hold(double us);              // no interrupt gets through for so long: a page of flash is erased. Those that come twice meanwhile are lost
void rgb_second(const void* px, size_t bytes);     // the picture where the world puts by what has to wait, nullptr: none. Writing it takes time, too
long rgb_changed(void);                // pixels that changed in the frame buffer, and
long rgb_detoured(void);               // pixels that went through it since the last call
extern uint64_t now_us;                // idf.cpp's clock
