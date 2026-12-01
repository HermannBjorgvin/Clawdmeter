# Battery life on the Waveshare ESP32-C6-ePaper-1.54

Env: `waveshare_epaper_154_c6`. Scope: options A (quick wins) and B (automatic light sleep) from the battery investigation.

## Problem

The board drains its battery fast. The e-paper panel is not the cause. The ESP32-C6 never sleeps:

- The prebuilt Arduino libs (`framework-arduinoespressif32-libs/esp32c6/sdkconfig`) set `CONFIG_PM_ENABLE`, `CONFIG_FREERTOS_USE_TICKLESS_IDLE` and `CONFIG_BT_LE_SLEEP_ENABLE` off. The CPU, the 40 MHz crystal and the radio stay on all the time. The estimated floor is 20–30 mA. Nobody has measured it.
- When one central connects, `onConnect` starts advertising again to fill the second connection slot. It uses the NimBLE default interval of 30–60 ms. On macOS and Windows, the app and the HID keyboard share one link, so the device usually advertises for as long as it runs.
- `chime_init()` starts I2S at boot and never stops it. MCLK (2.8 MHz) runs to the ES8311 all the time. The I2S driver also holds a power-management lock while it is enabled, and that lock blocks light sleep.
- The connection uses a 15–30 ms interval with peripheral latency 0. TX power is +9 dBm (the sdkconfig default) on a device that sits on a desk.
- `loop()` ends with `delay(5)`. That is 200 wake-ups each second. Light sleep cannot save much with that cadence.

The panel (the SSD1681 turns off its clock and analog after each refresh), the battery divider (about 10 µA) and the LEDs are negligible.

## Approach

### 1. Automatic light sleep (this env only)

The env adds a `custom_sdkconfig` block. pioarduino then rebuilds the Arduino IDF libs for this env ("hybrid compile"):

```ini
custom_sdkconfig =
    CONFIG_PM_ENABLE=y
    CONFIG_FREERTOS_USE_TICKLESS_IDLE=y
    CONFIG_BT_LE_SLEEP_ENABLE=y
    CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION=y
    CONFIG_PM_PROFILING=y
    # CONFIG_BT_LE_DFT_TX_POWER_LEVEL_P9 is not set
    CONFIG_BT_LE_DFT_TX_POWER_LEVEL_N0=y
```

- `board_init()` calls `esp_pm_configure()` with `max_freq_mhz = 160`, `min_freq_mhz = 40` and `light_sleep_enable = true`. It runs before `ble_init()`, so the BLE controller starts with sleep available. It prints one serial line with the result.
- Frequency scaling is safe for the Arduino SPI and I2C drivers on the C6. `APB_CLK_FREQ` is a fixed 40 MHz on this chip (`soc/esp32c6/include/soc/soc.h`), so the bus clocks do not change when the CPU clock changes.
- The BLE low-power clock stays on the main crystal (`CONFIG_BT_LE_LP_CLK_SRC_MAIN_XTAL`, already set). The board has no 32 kHz crystal: GPIO 0, one of the C6's 32 kHz crystal pins, senses the battery. The crystal then stays powered in light sleep. This gives a higher sleep floor than a 32 kHz crystal, but BLE timing stays correct.
- `CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION` blocks light sleep while a USB host sends start-of-frame packets. On USB, serial and flashing work as before. On battery, the chip sleeps. The prebuilt config already enables the USB-Serial-JTAG secondary console that this option needs.
- `CONFIG_PM_PROFILING` records the time spent in each power mode. The `perf` serial command prints these stats when the option is on (`#if CONFIG_PM_PROFILING` in `perf.cpp`, a Kconfig guard, not a board guard). The stats accumulate across a battery period, so a replug followed by `perf` shows how long the chip slept while it ran on battery. This is the check when no current meter is available.
- TX power drops to 0 dBm through the sdkconfig. No firmware code changes for this.

### 2. Remove what defeats or blocks sleep

- **Loop cadence.** `BoardCaps` gets `uint16_t loop_ms`. 0 keeps the 5 ms default, so the other boards do not change. This board sets 50 ms. Buttons, the pairing gesture and LVGL keep working at 50 ms: PWR is already polled at 50 ms, and nothing animates in `minimal_ui`.
- **I2S between dings.** `ChimeConfig` gets a trailing `bool idle_off`. When it is true, the engine stops I2S after the boot setup and after each ding. It drives the clock and data pins LOW so the codec inputs do not float, and it starts I2S again before the amp turns on for the next ding. The codec stays powered (EXIO1) and keeps its register setup. Boards that leave the field out get `false`, so their behavior does not change. This board sets `true`.

### 3. Radio duty cycle

- **Slow advertising while connected.** When the env defines `BLE_CONNECTED_ADV_INTERVAL` (×0.625 ms), `start_advertising()` uses it while at least one central is connected. This env sets 1636 (1022.5 ms, a value from Apple's accessory guidelines). With no connection, the NimBLE fast default stays, so pairing and reconnection speed do not change. Envs without the flag keep fast advertising, so only this board changes. A second central can still find the device in about 1 s.
- **Peripheral latency.** This env sets `MYNEWT_VAL_BLE_SVC_GAP_PPCP_SLAVE_LATENCY=4`. The one-shot supervision-timeout request in `ble_tick()` (`updateConnParams(h, 12, 24, 0, …)`) reads the env's PPCP latency instead of a literal 0. When that latency is above 0, the request keeps a higher latency that the central chose, capped at 90 so the 6 s timeout stays valid. macOS offers 22, and a request for 4 would lower it. Other envs set latency 0, so their requests do not change. With latency 4, a write from the app can wait up to (4 + 1) × 30 ms = 150 ms. A HID key press from the device is not delayed, because a peripheral with data to send uses the next connection event. The 6 s supervision timeout, and Windows' 2 s clamp, are both well above the 300 ms minimum that latency 4 needs.

## Trade-offs and risks

- **Build time.** The hybrid compile rewrites the shared `framework-arduinoespressif32-libs` package in place. The lib sets never mix, but each switch costs time. A build of any other env after this one downloads the stock package again (~300 MB), and the next build of this env compiles ESP-IDF again (~4 min locally). A plain `pio run -d firmware` does both on every run. In CI, this board's job compiles ESP-IDF on every run (estimate 10–20 min) and shares a cache key with the other C6 jobs. The mitigation (leave this env out of `default_envs`, give it its own cache key) is open until the battery result is known.
- **Sleep and Arduino drivers.** HWCDC is covered by the USB guard. The e-paper busy wait uses `delay(1)`, so the CPU can sleep during a refresh. Light sleep floats every pin by default (`ESP_SLEEP_GPIO_RESET_WORKAROUND`), so `board_init()` calls `gpio_sleep_sel_dis()` on the panel bus, the SD CS, the I2S outputs and the I2C lines.
- **Audio.** Each ding now starts I2S again, which adds a few milliseconds. The amp turns on only after the clocks run, so the codec start produces no audible pop. The chime must be checked by ear.
- **Codec idle current.** The ES8311 stays powered without clocks. If a measurement shows that it still draws a lot, a follow-up can switch EXIO1 off between dings and set up the codec again before each ding.
- **Central compliance.** macOS and Windows may ignore the latency request. The firmware logs the parameters that each central accepts.

## Not in scope

- A fixed 80 MHz CPU clock: frequency scaling covers it.
- Switching off the codec's power (EXIO1) between dings: a follow-up if measurement shows a need.
- Panel deep sleep: the panel is already idle between refreshes, and the saving is in µA.
- Slow advertising while disconnected (for example, overnight while the laptop sleeps).
- Option C, the deep-sleep battery saver.

## Verification

This change adds no logic that runs on the host, so no `native` test covers it. The checks are build and device observations:

- `pio run -d firmware -e waveshare_epaper_154_c6`, plus one other env that uses `ChimeConfig`, `BoardCaps` and `ble.cpp` (`waveshare_amoled_216`), and `pio test -d firmware -e native`.
- On the board, over USB: the boot log shows that PM configured without an error. `ble` and the connection log show the advertising and latency values. `chime` plays cleanly. Buttons and pairing still work. A second flash over USB works without the BOOT button.
- On battery: run the board on battery for several minutes, plug it in again, and run `perf`. The light-sleep share of time must be high. A current meter in series with the battery is the better check, if one is available.

## Implementation

- [x] `platformio.ini`: add `custom_sdkconfig` and set PPCP latency 4 in `waveshare_epaper_154_c6` (Opus)
- [x] `board_init.cpp`: call `esp_pm_configure()` and log the result (Opus)
- [x] `perf.cpp`: print PM profiling stats under `#if CONFIG_PM_PROFILING` (Opus)
- [x] First build of the C6 env (hybrid compile). Check that the generated sdkconfig keeps every option. Check how pioarduino keeps the stock libs for the other C6 envs, and what this means for CI (Opus)
- [x] `BoardCaps.loop_ms`: struct field, `main.cpp` loop delay, this board's `caps.cpp` sets 50 (Sonnet)
- [x] `ChimeConfig.idle_off`: struct field, engine stops and starts I2S, this board's `sound.cpp` sets it (Sonnet)
- [x] `ble.cpp`: about 1 s advertising while connected, and the PPCP latency macro in the supervision-timeout request (Sonnet)
- [x] Final builds: `waveshare_epaper_154_c6`, `waveshare_amoled_216`, `native` tests
- [x] Board `CLAUDE.md`: power-management notes
- [x] Agent review (Opus) of the full diff, then fix what holds up
- [x] Flash the board. Check the boot log, `ble`, `chime`, buttons, and a second flash over USB
- [ ] Battery run: several minutes on battery, then replug and run `perf` (owner)

### Review findings left unfixed

- A failed `i2s.begin()` inside a ding leaves the I2S channels allocated, so the chime stays off until a reboot. The scenario needs a DMA allocation failure at run time, with about 48 KB kept free. The failure is logged.
- The 50 ms loop can let a second BLE write overwrite the first before it is parsed. The app writes at most once per 0.5 s tick, and a panel refresh already blocks `loop()` for 300 ms on this board, so the added window is small.
- Windows' 2 s supervision clamp with latency and 0 dBm TX power was not tested. Only macOS was tested.
