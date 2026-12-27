// What bench.cpp and gfx_spi.cpp may ask of idf.cpp
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
void   panel_on(int cs_pin, int dc_pin);
void   leave_memory(size_t bytes);     // so much fast memory is there
void   run_out(int n, bool from_there_on);     // what is asked for from now on: the nth, 0 the next, can't be had, or nothing from it on. A piece of memory, a task, a device on the bus. -1: all is there again
int    asked_for(void);                // so much has been since then
size_t fast_taken(void);               // bytes of it, in pieces somebody has now
int    tasks(void);                    // beside the first
void   log_to(const char* path);       // write down everything that goes over the wire
void   note(const char* form, ...) __attribute__((format(printf, 1, 2)));
double wire_time(void);                // how long the wire has been busy since the last call, in us
int    whose_bus(void);                // who keeps the QSPI bus for himself, and where the pins of SPI go
int    still_queued(void);              // of the strips
void   refuse(int n);                  // the nth transfer queued from now on, 0 the next: no memory for it
void   stuck(const char* why);         // bench.cpp: the end, a board would stand still here
void   arrive(void);                   // what the GFX driver has left on its way gets there
void   look_at_pins(void);
void   by_hand_as(int sck, int mosi, int mode, uint32_t hz);       // how the GFX driver works SPI2
void   by_hand(const uint8_t* d, size_t n);                        // and what it sends
extern const bool board_rgb;           // the board has an RGB panel (the_board.h)
size_t slow_memory(void);              // taken of the PSRAM
void   no_more_than(size_t bytes);     // of that at once
void   work_takes(double times);       // the painting, before an RGB panel, whose clock goes on meanwhile
