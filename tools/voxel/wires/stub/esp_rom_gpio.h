#pragma once
#include <stdint.h>
void esp_rom_gpio_connect_out_signal(uint32_t pin, uint32_t signal, bool invert, bool invert_enable);
