// When he does what at home, and for how long (world_rhythm.c).
#pragma once
#include "world_weather.h"

#include <stdio.h>

int spot_here(void);                   // what he stops for here, -1: nothing
float rhythm_hold(int act, float hold);
int rhythm_late(void);                 // it is the middle of the night, and nobody works
float rhythm_quiet(float t);           // so long nobody has worked
int rhythm_goes_home(void);            // though nobody works
// ACT_PAUSE and ACT_SIT: he stands and looks about.
int rhythm_looks(int act);
void rhythm_stands(float ms);          // in his room: the next time about so long
int rhythm_look(float t);              // the key that comes next, below 0: he is done
int rhythm_stays(float t);             // for minutes, and still
void rhythm_stays_in(float t);
int rhythm_next(float t);
void rhythm_act(int act, float t);
void rhythm_opened(void);              // somebody looks at his world again
void rhythm_tick(float t);
void rhythm_reset(void);
void rhythm_younger(float by);         // see clock_back
void rhythm_say(char* out, int size);
float rhythm_room_lot(int act);        // world_his_room.c: another one for each visit
