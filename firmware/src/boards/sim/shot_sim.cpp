// The simulator has no Bluetooth link to send a screenshot over; shot.h is
// stubbed here (shot.cpp is left out of the sim build).
#include "shot.h"

void shot_tick(void) {}
void shot_on_frame(const uint8_t*, size_t, uint16_t, uint16_t) {}
void shot_on_disconnect(uint16_t) {}
