# BLE protocol

Usage readings and hook events reach the app independently. The app selects
an account, builds a JSON payload, and writes it to the device over Bluetooth
LE. The firmware updates the meters and passes activity to Clawd's director.
Button presses use the separate HID service: a keyboard (report ID 1, the
usual 8-byte boot-compatible report, key usages up to F24) and a consumer
control (report ID 2, one 16-bit usage, for media keys). Hosts that bonded
to firmware with an older report map get a Service Changed indication when
they next connect (`GATT_REVISION` in `firmware/src/ble.cpp`); a host that
keeps its cached map needs the board forgotten and paired again.

## Service and characteristics

The device advertises a custom GATT service next to the standard HID keyboard service:

|                                | UUID                                   |
| ------------------------------ | -------------------------------------- |
| **Data service**               | `4c41555a-4465-7669-6365-000000000001` |
| RX characteristic (write)      | `4c41555a-4465-7669-6365-000000000002` |
| TX characteristic (notify)     | `4c41555a-4465-7669-6365-000000000003` |
| REQ characteristic (notify)    | `4c41555a-4465-7669-6365-000000000004` |
| INFO characteristic (read)     | `4c41555a-4465-7669-6365-000000000005` |
| OTA characteristic (write)     | `4c41555a-4465-7669-6365-000000000006` |
| **HID service**                | `00001812-0000-1000-8000-00805f9b34fb` |

The host writes one complete JSON object to RX per write. The app limits
payloads to 500 bytes; the firmware has a 512-byte receive buffer, including
the terminating null byte. The device notifies `0x01` on REQ when it has no
data yet: the app sends it all it knows at once, an alert that is up
included, and polls when it next may. After a restart the link can be back
within a second or two, before the app sees it drop, so this is what tells it.
The device asks once for each time REQ is subscribed to. When the operating
system reconnects a restarted board before the app does, that subscription is
back without the app, which then doesn't hear the device ask: it sends
everything as on any connection, but not an alert it had already sent, so that
one doesn't come back.
After each write the device answers on TX: `{"ack":true}`, or `{"err":true}`
when it couldn't parse it, as the first write after a restart can arrive cut
short. The app then sends everything again, at most three times in a row.
It sends `{"dismiss":true}` on TX when a tap or the device's 2-minute timeout
ends an alert, so the app clears its corresponding alert too. The app expires
an alert nothing cleared after the same 2 minutes (a test alert after 30
seconds) and sends `x` if the device still shows it.
It sends `{"next":true}` on TX when a button set to Next account (`k1`–`k3`
value `7`) is pressed: the app saves the next choice, in the order its
drop-down lists them (the most recent account, then each account, round
again), passing over an account that can't be read and any choice the device
would show just as it does now (the same `an` and `al`; while the numbers
are stale, the same `an`, as a change of `al` alone waits for the next
poll), and sends its numbers at once. Both are sent only while a host is
connected; nothing is queued.

```json
{"s":45,"sr":120,"w":28,"wr":7200,"st":"allowed","acct":"pro","ok":true,"a":2,"e":"p","es":14,"n":1}
```

A Codex account (a $100 Pro plan: weekly window only, reset credits):

```json
{"s":0,"sr":-1,"w":34,"wr":7020,"st":"allowed","acct":"week","pv":"codex","rc":2,"rx":["Dec 1","Dec 13"],"ok":true}
```

| Field | Meaning |
| --- | --- |
| `s`, `w` | Session and weekly % used (`s` is the spend % for `ent`). |
| `sr`, `wr` | Minutes until each resets; `-1` = window not started / unknown. |
| `wf` | Fable's weekly % of its own limit (0–100, above 100 past it). The device draws it as a violet strip from the left end of the bar that shows the week, `wf` × 50 % of the bar wide (never past the weekly fill; Fable usage is part of the weekly usage, and `wf` and `w` are rounded apart, so when `wf`/2 is within 1.5 points of `w`, or past it, the strip runs to the fill's end: `min(wf, 100) × 50 + 150 ≥ w × 100`, the same integer rule in the firmware's `fable_reaches_fill` and the app's `usage::fable_reaches_week`; the device also hides it while the fill is narrower than its two rounded ends), over the fill and under the pace line, with a straight right end (the fill's rounded corner where it reaches the fill's end): Fable's weekly limit is half the overall weekly limit, so a used-up Fable limit reaches the halfway point while the fill keeps showing `w`. The 50 % is one constant on each side, `FABLE_WEEKLY_SHARE_PCT` (`firmware/src/fable.h`, `clawdmeter_core::usage`); the endpoint's `weekly_scoped_shares` gives the same figure. The app reads Fable from the usage endpoint's `limits[]` row `{"kind":"weekly_scoped","scope":{"model":{"display_name":"Fable"}}}`, the `/usage` line `Current week (Fable): …`, or the probe's `seven_day_overage_included` window, which Claude Code calls the "Fable limit"; a probe answer without it keeps the last known value (back at 0 % once its reset passes). The name matches ignoring case; other scoped models (Opus, Sonnet) aren't sent. Absent (or negative) = unknown or no Fable limit: no strip, never a 0 % one. Not sent with `acct:"ent"` (no weekly bar) or with `pv:"codex"` (Fable is Claude's; the firmware ignores one there too). Its colour is `fc`. The device also prints the number at the right end of that card's reset line, after a dot in `fc` (`40%`, the dot saying whose number it is), from 1 % (`fable_label_shown`: a 0 % has no strip for the dot to name, and can be a reading rolled over at the weekly reset; the app shows it; the strip also waits for a wide enough fill, so the number can come first): in the reset line's font, where it fits beside the widest line the reset line can draw in its form (a day or more out, or less) and `rt` mode, so it never jumps as the digits change; else not at all, never in a smaller font (`layout_fable_fits`; the AMOLED 1.8 and 2.06, the round boards, the T-Display S3, the LCD-1.47 and the M5StickS3 have no room for it, and the Time and Both lines leave room on fewer boards). 1-bit panels (`BoardCaps.mono_panel`) draw neither: the strip would print as the same ink as the fill, and the number means nothing without its coloured dot. The rate math and reset detector never read it; older firmware ignores it. |
| `st` | `allowed`, `limited` or `overage` (stored, not shown). |
| `acct` | `pro`, `week` or `ent`. `week` is an account the usage endpoint reports with no 5-hour window (`"five_hour": null`), such as a verified Ultra account (formerly Max 20x): `s`/`sr` stay `0`/`-1`, so older firmware draws what it always did (the session not started), and newer firmware takes `w`/`wr` as its main meter, shown alone in the first card, with the reset chime and pace marker following the week. The usage-rate mood stays tuned for the 5-hour window (whole weekly points in a quarter hour barely move), so for these accounts Clawd's mood comes from hook activity (`a`). When the kind changes between `pro`, `week` and `ent`, the device starts its rate history over instead of reading the jump as a reset. `ent` is a spend-capped account: `s` is then the spend %, and `tp` (% of the billing period elapsed), `pd` (period length in days) and `rd` (reset date, e.g. `"Nov 1"`) fill the second card. |
| `pv` | Whose usage the numbers are: `codex` for an OpenAI Codex account (a trial); absent for Claude. The usage fields keep their meanings: a weekly-only Codex plan (the $100 Pro plan today) is `acct:"week"`, one with a 5-hour window the normal `pro` shape. The firmware then draws its Codex screen: the first card's pill reads `Codex` (the 5-hour window when there is one, else the week), the bars are white (`th`'s text colour) with the pace marker in the secondary text colour, and with `rc` on a weekly-only plan the second card is the Resets card. The Codex screen never draws the Fable strip: `wf` and `fc` aren't sent with `pv`, and the firmware hides the strip there even after a Claude payload drew one. Codex numbers never reach Clawd: the device treats them as a replay for the rate math, the reset chime and his reaction to a rising meter, and keeps its last Claude "window not started" state; hook fields in the same write still count. Older firmware ignores `pv` and draws the numbers as a Claude account's. |
| `an` | The shown account's name, sent with two or more accounts (absent with one): its folder as the app writes it (`~/.codex`), printable ASCII, at most 24 bytes (a longer one keeps its end after `..`). Sent on every data payload, never on `{"ok":false}`. When a payload names another account than the last one that named one, or the same one picked another way (`al`), the device shows the name on its status line for 3 seconds (not the first name after it starts); it also shows it in place of every third whimsical verb as a reminder. Neither happens over an alert, while waiting or stale, or on minimal-display boards, whose status line changes only with the state. When a real sample (`ok` and not `rp`, not Codex) comes from another account than the last real sample, the rate math starts over, as for a changed `acct` kind: a drop isn't a reset and a jump isn't a rise; a Codex account in between changes nothing. Here no name counts as a name, so adding a second account or going back to one (the name appears or goes) starts it over too; an older app never sends one, so nothing changes for it. For naming on the status line, absent is never a change. The device keeps up to 24 printable ASCII bytes and shows anything else as `?`, so two folders whose names end in the same 22 characters, or differ only in other characters, look like one account to it. Older firmware ignores it. |
| `al` | `1` = the `an` account is the most recent one (the app picks it, no account chosen, or the chosen one can't be read): the device shows `Auto: ~/.codex`. Absent = chosen. Only with `an`; older firmware ignores it. |
| `rc`, `rx` | A Codex account's reset credits: `rc` credits still held, `rx` each held credit's expiry date in the computer's local time, formatted like `rd` (`["Dec 1","Dec 13"]`), soonest first, at most 10 (at most six when a write would otherwise run over 500 bytes: the app drops the latest first, as the card never shows more). Both are absent when unknown, never `0` (or `[]`) for "unknown". The device's Resets card shows `rc` in a count pill and the `rx` dates as chips, soonest first, as many as the panel's grid holds (six at most; with more credits than cells, one fewer date and "+N more"), "No resets available" at `rc:0` and "Expiry dates unknown" when `rx` is absent. Without `rc` a weekly-only Codex plan's card sits alone, as `week` does; a plan with a 5-hour window keeps the week in the second card and shows no Resets card. |
| `t`, `tf` | Local wall-clock epoch and 12/24-hour format, when the clock is on. Sent with every data payload and right away when the clock setting changes (turning it off too). |
| `lt` | Local wall-clock epoch for the reset lines (`rt` `1` or `2`) and for the sun, moon and weather of Voxel World (to every board that gets `vw`, on or off, as it is still on the screen when `vw` `0` arrives), sent instead of `t` while the clock is off, with `tf` this computer's hour format. The title stays "Usage". Older firmware ignores it. |
| `so`, `wo` | Minutes the computer's clock moves before the session and weekly resets, a daylight-saving change (`-60` back to winter time, `60` on to summer time), sent only then and only with `rt` `1` or `2`. The device adds it to the reset's wall-clock time, so a reset past the change reads right. Older firmware ignores them. |
| `c` | `1` = the reset chime may sound. |
| `ok` | `false` alone = no usable account data; do not treat this as a zero reading. |
| `b`, `m`, `x` | Attention: alert chime, message (ASCII), end the alert. The app sends a fixed line per alert kind in `m`: `Question for you`, `Permission needed!`, `Waiting for you!` (idle), `MCP request!` or `Check Claude Code` (other notification types); the test alert sends `Clawdmeter test alert`. The firmware shows whatever `m` it gets. |
| `a`, `e`, `es`, `n` | Fast clock: activity 0–3, latest hook event (`p` prompt, `s` stop, `b` back after a gap) and its sequence number, active sessions. |
| `rp` | `1` = the usage numbers are a replay, not a fresh poll (heartbeats, and writes between polls for an event, `a`/`n` change, alert, setting or a switch to another account's numbers read earlier); the rate math and reset detection skip them. Fast-clock fields in the same write still count: a new `es` fires. |
| `sl` | `1` = the usage numbers are stale: the app missed its last polls of them. They come along with something else (an alert, a reconnection, a changed setting) and the device shows them as stale ("Stale…", dimmed), however recent the write, and treats them as a replay with or without `rp` (left out when the write is full). Firmware that can draw Voxel World (`vw` in INFO) knows it, so such a board gets a changed setting at once even then; older firmware ignores the key and gets settings with the next good poll. Absent = live. |
| `lv` | How lively Clawd is, `1` (No-nonsense) to `5` (All-nonsense); `3` is the default. Sent with every data payload and right away when the setting changes. The device stores the last value in NVS, so it applies from boot before the app connects; absent = keep the stored value. |
| `aa` | How long Clawd points and waves for an alert, in seconds: `120` (the default, the whole alert), `30`, `10`, or `0` = no animation. Only the animation: the alert's message, tap, `x`, timeout and dismiss notify are unchanged. Sent like `lv` and stored the same way (clamped to 0–120); absent = keep the stored value. |
| `pm` | Pace marker: `1` draws a line on the session and weekly bars at the elapsed share of each window (5 hours, 7 days) and colours the fill by pace (green at or behind it, amber ahead, red at 100%); `0` keeps the plain 50/80% colours. A bar with no reset time (`sr`/`wr` = -1) and spend-capped accounts keep the plain colours. Sent like `lv` and stored the same way; absent = keep the stored value. |
| `vw` | Voxel World, the block-world look: `1` = on, `0` = off, the standard look (the default). The app sends it only to a board whose INFO carries `"vw":1`, then like `lv`; such a board stores it the same way. Other boards never get it, a `"vw":2` one included. On, the device shows Clawd's world with the same numbers in place of the meters; a tap, or a double press of the main button on a board without touch, goes between the two, which is never reported or stored. It draws the meters for Codex and spend-capped accounts whatever the setting. Absent = keep the stored value: a write that would run over 500 bytes, as an alert on a full Codex payload can, leaves it to the next one. |
| `wx` | The weather over Clawd's home in Voxel World: `0` = always clear (the default), `1` = random, the device makes its own from the local date and hour (about two fronts of snow a day from December to February, at Christmas snow all day), `2` = it snows and stays white. `3` and `4` are kept for rain and mist; a value the firmware doesn't know reads as `0`. Sent and stored like `vw`, to the same boards; absent = keep the stored value. A change takes its time: snow begins within seconds, covers the land in four minutes and thaws in five. |
| `tn` | The town of Voxel World, `0`–`5999`: century × 1000 + how far it is built towards the next. `0` is the beginning of the 17th century, `1000` the 18th, `5000` the 22nd, where the app's count ends. The app counts it from the work done with Claude over every Claude account of the computer ([`town.rs`](../desktop/crates/clawdmeter-core/src/town.rs), which has the whole pace in one table); the device only shows it, and never grows or ages anything itself. To the same boards as `vw`, while that is `1`, on every data payload, Codex accounts' and replays included. **Absent = not known, never 0**: the device keeps the last one it had, also through a restart, and stands in the 17th century if it never had any. |
| `wn` | How much that town has crumbled, `0` (in good order) to `100`. Always sent with `tn`; absent = keep the last one. In a write that would run over 500 bytes the app leaves out both, before `wx` and `vw`. |
| `rt` | How the session and weekly reset lines read: `0` = the countdown, "Resets in 4h 16m" (the default); `1` = the time, "Resets at 4:40pm", or with the weekday a day or more out, "Resets Thu 9:00pm"; `2` = both, "Resets 4h 16m (4:40pm)", "Resets 5d 8h (Thu 9:00pm)". The time follows `tf` (24-hour: "Resets at 16:40", "Resets Thu 21:00"). `1` and `2` need the time, `t` or `lt`; without it the device shows the countdown. Where a form's widest line (under a day, or with the weekday) is too wide for the cards, `2` shows the time alone, and `1` or `2` the countdown where the time alone is too wide as well. A value the firmware doesn't know reads as `0`. Sent and stored like `lv`; absent = keep the stored value (`0` until one arrives). |
| `ss` | Screensaver: minutes of quiet before Clawd's face covers the meters, 0–60 (larger values clamp); `0` = never, at any liveliness level, and a screensaver already showing goes back to the meters. Otherwise it comes up as the liveliness level allows. Sent and stored like `lv`; absent = keep the stored value (10 until one arrives). |
| `pk` | Face on tap: `1` = a tap on the meters brings Clawd's face up (the peek); `0` = the tap is absorbed, at any liveliness level, and a peek already showing goes back to the meters. Sent and stored like `lv`; absent = keep the stored value (on until one arrives). |
| `ro` | Display orientation: `-1` = auto (the board's motion sensor turns the picture; on the AMOLED 1.32, which has none, its BOOT button does, and only on auto), `0`–`3` = fixed quarter turns clockwise from the board's upright. Applied live, with no restart: picture, layout (portrait or landscape on a non-square panel) and touch all follow it. A board acts only on the values it advertises (`BoardCaps.orient_turns` / `orient_auto`, see [capability flags](porting/capability-flags.md)) and ignores any other, keeping what it has; boards that never turn ignore the key. Stored in NVS, and only when it changes. Absent = keep the stored setting: the app sends it only once the user has chosen one, so an unset app never overwrites the board's choice. `info` reports the board's current value as `ro` on boards that turn. |
| `ds` | Display sleep, when the panel goes dark on its own beyond the idle timeout on battery: `0` = never, `1` = through the quiet hours (`qs`/`qe`), `2` = with the computer, once the BLE link has been down for 2 minutes and until it is back (the device goes by the link alone; it doesn't detect the computer sleeping). A value the firmware doesn't know reads as `0`. While `1` or `2` keeps the panel dark a touch or a button lights it for 30 seconds, prompts and alerts don't wake it, and in the quiet hours the chimes stay silent. Sent and stored like `lv`; absent = keep the stored value (`0` until one arrives). An e-paper board ignores it. |
| `qs`, `qe` | The quiet hours of `ds:1`: minutes until they next begin and next end, each 1–1440. A moment that is now is 1440 away, so inside them `qe` < `qs`. The device has no clock: it counts both down from the write and repeats them every 24 hours, so they hold while the link is down. Sent together with every `ds:1` and never stored; one missing or out of range drops both, and until a pair arrives nothing is quiet. |
| `k1`, `k2`, `k3` | What the primary, secondary and PWR buttons do (a PWR short press; its hold to pair is fixed). An integer: `0` nothing, `1` Space (held while the button is held: voice push to talk), `2` Shift+Tab, `3` Tab, `4` Enter, `5` Esc, `6` cycle brightness, `7` next account (the device sends `{"next":true}` on TX and the app switches; see above), `8` World / meters (from Voxel World to the meters or back, as a tap does; nothing while `vw` is off or the board can't draw it); `0x10000 \| hold << 12 \| mods << 8 \| usage` a keyboard shortcut, `usage` a HID keyboard usage `0x04`–`0x73` (A to F24), `mods` the HID modifier bits Ctrl `1`, Shift `2`, Alt `4`, GUI (Cmd/Win/Super) `8`, `hold` `1` = the keys stay down while the button is held, `0` = tapped; `0x20000 \| usage` a HID Consumer usage `1`–`0x3FF` (the app sends Play/Pause `0xCD`, Previous `0xB6`, Next `0xB5`, Volume down `0xEA`, Volume up `0xE9`, Mute `0xE2`; volume repeats while the button is held, the rest tap). Example: Ctrl+Shift+M tapped is `66320` (`0x10310`). Defaults `k1` = `1`, `k2` = `2`, `k3` = `6`; a value outside these fields, or not an integer, is ignored like an absent key (the device keeps its stored action; the app reads an unknown config value as the default). PWR always taps: its press registers on release. On touchless boards a primary press (or a PWR press, where PWR is the only button) first dismisses an alert whatever its action, and while Voxel World is on two presses within 400 ms go between it and the meters: an action that taps then waits those 400 ms and doesn't run for a double press, one that holds its keys starts at once. Sent like `lv` and stored the same way; absent = keep the stored value. Boards ignore the value for a button they don't have; the T4-S3's long BOOT hold, which stands in for a PWR press there, stays brightness. |
| `th` | Palette: 66 hex digits, eleven `rrggbb` colours run together in this order: background, cards, text, secondary text, accent, green, amber, red, bar track, Clawd, face eyes (`firmware/src/theme_palette.h`). The board repaints live and keeps it in NVS; a string of any other length or with a non-hex digit is ignored. The Clawd colour paints the screensaver face and the sprite: at draw time the official art's body orange and the shaded side of his body become that colour and the same shade of it, while his eyes, props and scenery keep their own colours (`theme_clawd_art`; the frames are never changed). The app sends a preset theme's palette (for the System theme, Dark or Light by the computer's appearance) or the user's own colours; the board doesn't know which. Boards with a 1-bit panel (`BoardCaps.mono_panel`, the e-paper board) ignore it and keep the default palette. Absent = keep the stored palette. Always eleven colours: older firmware drops any other length, so colours added later get keys of their own (`fc`). |
| `fc` | The Fable overlay's colour (`wf`): six hex digits, `rrggbb`. Each app theme has its own: for the editor presets, the colour in the slot the scheme's published palette names purple (or mauve, violet), whatever it looks like (Catppuccin Mocha mauve `cba6f7`, Dracula `bd93f9`, Gruvbox `d3869b`, Monokai `ae81ff`, Nord nord15 `b48ead`, One Dark `c678dd`, Solarized violet `6c71c4`, Tokyo Night `9d7cd8`) and, since Anthropic's brand palette has no purple, a violet at the brand accents' saturation and lightness for Dark (`9775c7`) and a deeper one for Light (`644294`); Custom has its own (`color_fable`). Sent with `th` on every data payload but a Codex one (`pv`), and right away when it changes; the board repaints live and keeps it in NVS. Anything but six hex digits is ignored; absent = keep the stored colour, `9775c7` until one arrives. 1-bit panels ignore it. |

## Firmware updates

INFO and OTA let the app install firmware over the same link (GATT revision
4 added them). The firmware's half is `firmware/src/ota.cpp` and
`ota_proto.h`, the app's `clawdmeter-ble`'s `ota.rs` and `Updater`.

INFO reads as one JSON object:

```json
{"env":"waveshare_amoled_216","ver":"v1.10.0","rev":"","ota":3342336,"otav":1,"shot":1}
```

`env` and `ver` are what the serial `info` command reports, `ota` is the
size in bytes of the app slot an update goes into (`0`: the board updates
over USB only, because it has a single app slot, as the 4 MB boards do, or
an RGB parallel panel, `BoardCaps::rgb_panel`, not yet tested with a
Bluetooth update), `otav`
the update protocol below (`OTA_PROTO_VERSION`), and `shot` the screenshot
protocol ([Screenshots](#screenshots), `SHOT_PROTO_VERSION`; 0 or absent: none
over Bluetooth). On every connect the app
records `env` and `ver` for its update nudge. When INFO can't be read then,
the app reads it again every few seconds, and until it has it takes the board
for one without. Firmware without INFO predates Bluetooth updates.

A board that can draw Voxel World adds `"vw":1`. The app records that too: it
shows the setting only for such a board, also while the link is down, and
sends the payload keys `vw`, `wx`, `tn` and `wn` only to one. `"vw":2` is a board that should be
able to but on which nobody has seen it run yet (`BoardCaps::voxel_world`): it
stays off, and the app treats the board as one that can't. The `voxel 1`
serial command turns it on there if the firmware can send it to that board's
panel (`display_hal_stream()`), and says so if it can't. Absent means it can't,
as on every other board and on older firmware.

Only the owner, over an encrypted link, may write OTA: the characteristic
requires encryption, and the firmware drops writes from anyone else. They
never claim ownership the way a first RX write does. The owner is the
bonded identity address and pairing is Just Works, and images aren't
signed, so the board doesn't rely on either: every update also needs a tap
or button press on the board itself (step 1).
Frames are binary, integers little-endian, the first byte the op:

| Frame | Layout | Written |
| --- | --- | --- |
| BEGIN | `0x01`, u32 image size, 32-byte SHA-256 of the image, env (ASCII, 1 to 40 bytes) | with response |
| DATA | `0x02`, u32 offset, payload (up to ATT MTU − 3 − 5 bytes) | without response |
| END | `0x03` | with response |
| ABORT | `0x04` | with response |
| ACCEPT | `0x05`, expected env (ASCII, 1 to 40 bytes) | with response after reboot into v3 |

The board replies on TX with notifications whose first byte is `0x80` or
above, so they never read as the JSON acks TX also carries:

| Reply | Layout | Meaning |
| --- | --- | --- |
| CONFIRM | `0x86`, u8 seconds | BEGIN is valid; the board asks on its screen and waits this long for a tap or button press |
| READY | `0x81`, u16 ATT MTU, u32 window | allowed on the board; at most `window` bytes may be unacknowledged |
| AT | `0x82`, u32 offset | bytes written to flash so far (every 2 KB and at the end; again, at most every 0.5 s, when chunks arrive that are already written, in case the last AT was lost) |
| RESEND | `0x83`, u32 offset | a chunk went missing or the buffer was full: send again from here (once per offset) |
| ACCEPTED | `0x87` | stored preset and confirmed boot slot |
| DONE | `0x84` | image checked, boot slot switched; restarting about a second later |
| ERROR | `0x85`, u8 code | stopped: 1 no update slot, 2 too large, 3 another board's image, 4 bad frame, 5 flash error, 6 checksum mismatch, 7 image rejected, 8 no update running, 9 incomplete, 10 out of memory, 11 no data for 30 s, 12 not allowed on the board in time, 13 busy (another connection's update or question, or within 30 s of an unanswered one) |

The exchange:

1. The app writes BEGIN with the shared application size, its SHA-256
   and the device's exact preset ID. USB boot sectors and preset data
   stay on the desktop. The board checks the ID and available space, then
   answers CONFIRM and shows "Update firmware?" with a 30-second countdown,
   with the ding once per question (silent in the quiet hours; the app's
   Alert and Reset chime switches don't apply).
   Nothing is written until someone taps the screen or presses a button
   twice in quick succession; then the board starts a sequential write into
   the spare slot and answers READY. The question belongs to the connection
   that asked: another one gets ERROR 13, and a repeat BEGIN from the same
   one keeps the countdown. Taps and presses in its first second don't
   count; after that every button press goes to it and does nothing else
   (no keystroke reaches the computer). With no answer in time it answers
   ERROR 12, and for 30 s after an unanswered or cancelled question every
   BEGIN gets ERROR 13, so a question can't be kept up waiting for a press
   out of habit. The serial `ota_allow` command allows it too (USB access can
   flash the board anyway). This logic is `OtaGate` in `ota_proto.h`, covered
   by `test_ota`.
2. The app streams DATA frames while fewer than `window` bytes are
   unacknowledged (written without response; after a write that stalls with
   the link up, as macOS's queue sometimes does, the rest go with response,
   which the board takes the same way). The BLE callback only appends in-order chunks to a
   receive buffer (16 KB in PSRAM, else 8 KB); the loop task writes it to
   flash, erasing each sector as the data reaches it, and hashes it. A chunk
   past the expected offset means one was lost: the board drops it and asks
   for a RESEND, and the app goes back there. Chunks before the expected
   offset are duplicates and are dropped. With no reply for 1.5 s the app
   goes back to the last AT (the lost chunk may be the last one sent).
3. Once AT reaches the image size, the app writes END. The board compares
   the SHA-256 with BEGIN's, has ESP-IDF check the image as the bootloader
   will, switches the boot slot, answers DONE, stops advertising (so nothing
   reconnects to the old firmware in its last second), drops its links and
   restarts.
4. The app reconnects to the same peripheral, checks the expected preset
   and version in INFO and sends ACCEPT. The board accepts that frame
   only from its encrypted owner and checks the preset again. The app
   waits for ACCEPTED. It can repeat ACCEPT on the same boot if a
   notification was lost. A rollback to an identical version cannot
   acknowledge a new install.

The app writes no usage payloads while an update streams. A new BEGIN
starts over; ABORT (the app sends one on cancel and on any failure with the
link up), a dropped link or 30 s without data drops the update, and the
board keeps running the firmware it has.

### Selecting the board on boot

A USB install writes the preset to a dedicated 4 KiB `cm_profile`
partition after the last app slot. It starts with `CM-PROFILE-1\n<env>\n`
padded to 64 bytes with zeros, followed by the 32-byte SHA-256 of those
64 bytes. The remaining bytes are erased. USB preserves NVS and starts
with no pending update.

Bluetooth preserves the installed partition table. A board coming from
2.9.x has no preset partition. On the first pending boot,
`profile_store.cpp` verifies the other slot's application through ESP-IDF
and looks up its digest in `legacy_boards.def`. This identifies the
installed build and assumes it matched the physical board. The firmware
checks the expected slot layout, chip family and memory before starting
the HAL. Unknown builds require a USB installation.

The new app stays pending until the desktop accepts it. On a legacy
layout it writes and reads back a preset linked to this slot's ELF digest
in NVS before marking the boot valid. Later upgrades read the prior
slot's saved preset. The previous slot and its record stay available
for rollback. A reset before acceptance, a failed preset check, or
three minutes without acceptance causes rollback. A Bluetooth connection
or usage payload alone cannot confirm an update.

### Custom display setup over USB

The `diy_esp32`, `diy_esp32s3` and `diy_esp32c6` presets accept `profile <value>\n` at 115200 baud. A board without
valid wiring answers `info` with an empty `rev` and `link: "setup"`. It waits
without configuring the display pins. A valid write replies `{"profile":true}`
and restarts. A rejected write replies `{"profile":false}`. The app checks
both `env` and `rev` after restart. Reinstalling identical wiring skips the
write, so a later Device orientation choice survives.

The value has a bus prefix followed by lowercase hexadecimal bytes. The first
byte is the stable panel ID from [the shared catalog](../firmware/src/boards/diy_esp32/catalog.def).
The second byte holds the initial clockwise quarter turns in bits 0–1 and
inversion in bit 2. All other bits must be zero. GPIOs follow in the order
below. The last byte is CRC-8/SMBUS over all preceding bytes, excluding the prefix.

| Prefix | Bytes including CRC | GPIO order | Constraints |
| --- | --- | --- | --- |
| `spi1-` | 9 | SCK, MOSI, CS, DC, RST, BL | Only RST and BL may be `ff` (unwired). |
| `qspi1-` | 10 | SCK, D0, CS, D1, RST, D2, D3 | All pins required, flags zero. |

For example, `spi1-000612170f020420ab` encodes a 170×320 ST7789 with 180° rotation,
inversion enabled and GPIOs 18, 23, 15, 2, 4 and 32.

## Screenshots

The owner's app can fetch what the board shows, for checking UI on hardware
without a USB cable: the same RGB565 snapshot the serial `screenshot`
command dumps (`firmware/src/screenshot.cpp`). `clawdmeter screenshot
[out.png]` asks the running app, which saves the PNG in its state dir
(`screenshot-<id>.png`) for the command to move to `out.png`; `cargo run -p
clawdmeter-ble --example shot` does it with the app quit.
The firmware's half is `firmware/src/shot.cpp` and `shot_proto.h`, the app's
`clawdmeter-ble`'s `shot.rs` and `Shooter`.

The request is one frame on the OTA characteristic, so only the owner, over
an encrypted link, can ask, and the GATT table is unchanged:

| Frame | Layout | Written |
| --- | --- | --- |
| SHOT | `0x10` | with response |

The board answers on TX, to that connection alone, with replies from
`0x90`, apart from the update's (an app that predates them ignores them):

| Reply | Layout | Meaning |
| --- | --- | --- |
| INFO | `0x90`, u16 width, u16 height, u32 encoded bytes, u32 CRC-32 of them | the screenshot is taken; its bytes follow |
| DATA | `0x91`, u32 offset, encoded bytes (up to ATT MTU − 3 − 5) | the next bytes, in order |
| ERROR | `0x92`, u8 code | refused: 1 no PSRAM for a snapshot (the C6 boards and the Sunton CYDs), 2 out of memory, 3 a firmware update is running, 4 the snapshot failed |

The loop task takes the snapshot, encodes it and sends it a few
notifications per pass; one the link can't queue goes again on the next, and
a link that takes none for 10 s ends it. It stops adding frames once 6 of
NimBLE's buffer blocks are queued (`QUEUED_BLOCKS_MAX`, counted from the
most seen free): the board's answers to writes and its one-shot sends (a
dismiss, an ack) come from the same small pool, and NimBLE refuses a write
it has no block to answer. The app holds its payload writes for the
screenshot's first 10 s (one takes about two). A firmware update stops a
screenshot on both sides, and the board refuses one while an update runs. The encoding is runs of RGB565
pixels (little-endian, rows top to bottom): a control byte `n` below `0x80`
is followed by `n + 1` pixels as they are, one from `0x80` by one pixel
repeated `n − 0x80 + 2` times. A 480×480 screen is typically 20 to 40 KB
(450 KB raw), about two seconds over the link. The CRC-32 is zlib's. A
DATA frame past the bytes received so far means one was lost, as does a
DATA frame at 0 before INFO (INFO was) or quiet for 5 s before the last
byte (the last frames were); the app asks again (a new SHOT starts over),
twice at most and within 60 s in all. A new INFO in the middle means the
board took SHOT again and started over, and the app follows it. `test_shot` and `shot.rs`
share a golden vector, so both sides read the format the same way.
