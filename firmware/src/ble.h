#pragma once
#include <stddef.h>
#include <stdint.h>

enum ble_state_t {
    BLE_STATE_INIT,
    BLE_STATE_ADVERTISING,
    BLE_STATE_CONNECTED,
    BLE_STATE_DISCONNECTED,
};

void ble_init(void);
void ble_tick(void);
ble_state_t ble_get_state(void);
const char* ble_get_device_name(void);
const char* ble_get_mac_address(void);
void ble_clear_bonds(void);
bool ble_open_pairing(void);   // let one more computer pair for HOST_PAIR_MS; false when full
void ble_close_pairing(void);
bool ble_pairing_open(void);
void ble_print_status(void);   // serial `ble`: state, bonds, computers, peers
void ble_disconnect_all(void); // serial `disconnect`: drop every link
void ble_hold_advertising(void); // stop advertising until the restart (a finished update)
// `host` is a computer's slot, 0 to HOST_SLOTS - 1, or HOST_NONE (hosts.h).
uint8_t ble_linked_hosts(void);   // bit n set = slot n is connected
void ble_set_host(int host);      // the computer the buttons go to
int ble_data_host(void);          // one with an unread payload, or HOST_NONE
// Its latest payload, copied for the caller; valid until the next call.
const char* ble_get_data(int host);
void ble_send_ack(int host);
void ble_send_nack(int host);
void ble_send_dismiss(int host);   // TX {"dismiss":true}: the user ended the alert on the device
// A firmware-update reply (ota_proto.h) on TX to `conn` (0xFFFF: every subscriber).
void ble_ota_reply(const uint8_t* data, size_t len, uint16_t conn);
// A binary reply on TX to `conn` (a screenshot's, shot_proto.h). False when
// the link couldn't queue it (no buffer free, or not connected): send it again.
bool ble_tx_reply(const uint8_t* data, size_t len, uint16_t conn);
// Free blocks in NimBLE's msys pools, all of them (on the S3 the 12-block
// msys_1, from which notifications, the board's answers to writes and its
// one-shot sends all come, and a 24-block msys_2 that small packets never
// use). A notification the radio can't take yet keeps its blocks, so only
// a drop in this count says something: shot.cpp counts from its high point.
int ble_tx_free_blocks(void);
void ble_send_next_account(void); // TX {"next":true}: a button asked for the next account
void ble_request_refresh(void);

void ble_set_battery_level(int pct);

// BLE HID keyboard: a whole report: [modifiers, 0, key1..key6]
void ble_keyboard_report(const uint8_t report[8]);
// BLE HID consumer control (media keys): one usage down, then 0 = released
void ble_consumer_press(uint16_t usage);
void ble_consumer_release(void);
