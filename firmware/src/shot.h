#pragma once
// Screenshots over Bluetooth (docs/protocol.md, "Screenshots"). A paired computer's
// SHOT frame on the OTA characteristic (ble.cpp) asks for one; the loop takes
// the same snapshot as the serial `screenshot` (screenshot.h), encodes it
// (shot_proto.h) and sends it on TX to that connection alone, a few
// notifications per loop pass so drawing never waits on it. It refuses while
// a firmware update runs, and on boards without PSRAM.
#include <stddef.h>
#include <stdint.h>

void shot_tick(void);   // loop()

// From the NimBLE host task.
void shot_on_frame(const uint8_t* data, size_t len, uint16_t conn, uint16_t mtu);
void shot_on_disconnect(uint16_t conn);
