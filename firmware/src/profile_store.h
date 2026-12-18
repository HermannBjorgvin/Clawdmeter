#pragma once

// Select a supported board before any HAL touches a pin. USB provisioning
// has its own data partition. OTA from 2.9.x keeps the old partition table.
void profile_store_init();
const char* profile_store_marker();

// Keep a receipt for this slot before ESP-IDF confirms an OTA update.
bool profile_store_commit();

// Abandon a pending update on a failed boot or profile write.
[[noreturn]] void profile_store_rollback();
