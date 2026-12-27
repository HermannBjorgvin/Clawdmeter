# User guide

You need a supported board, a USB data cable, Bluetooth, and Claude Code
installed and signed in to an account that reports usage limits.
See the [supported boards](../README.md#supported-boards).

## Installation

Download the installer for your OS from the [latest release](https://github.com/HermannBjorgvin/Clawdmeter/releases/latest).
The macOS and Windows packages are not signed with a publisher certificate.

| OS | File | Install |
| --- | --- | --- |
| macOS | `clawdmeter-<version>-macos-universal.dmg` | Open it and drag **Clawdmeter** to **Applications**. The first launch is blocked: open **System Settings → Privacy & Security**, click **Open Anyway**, then allow Bluetooth access. |
| Windows | `clawdmeter-<version>-windows-x86_64.msi` | Run it. If SmartScreen stops it, click **More info → Run anyway**. Installs for your user only (no admin) with a Start Menu entry; newer versions upgrade in place. |
| Debian, Ubuntu | `clawdmeter_<version>_amd64.deb` | `sudo apt install ./clawdmeter_<version>_amd64.deb` |
| Other Linux | `clawdmeter-<version>-x86_64.AppImage` | `chmod +x clawdmeter-*.AppImage` and run it. Keep it in one place: Start at login opens the file. The Claude Code hooks run a copy of its binary in `~/.config/clawdmeter/appimage/`, renewed when the AppImage changes. |
| NixOS, Nix | — | `nix run github:HermannBjorgvin/Clawdmeter`, or see [Nix](#nix). |

Portable archives (`.tar.gz` for Linux and macOS, `.zip` for Windows) are on
the same release if you'd rather not install anything.

On Linux, Bluetooth needs BlueZ and a D-Bus session, and GPUI needs working
Vulkan drivers. The tray needs a StatusNotifierItem host; GNOME needs the
AppIndicator extension.

### Nix

The flake builds the app for `x86_64-linux` and `aarch64-linux`. To keep it
installed on NixOS or with home-manager, add the flake as an input and the
package to your packages:

```nix
# flake.nix
inputs.clawdmeter.url = "github:HermannBjorgvin/Clawdmeter";

# NixOS module
environment.systemPackages = [ inputs.clawdmeter.packages.${pkgs.stdenv.hostPlatform.system}.default ];
# or home-manager
home.packages = [ inputs.clawdmeter.packages.${pkgs.stdenv.hostPlatform.system}.default ];
```

Vulkan comes from the system (`hardware.graphics.enable = true`) and
Bluetooth from `hardware.bluetooth.enable = true`. The app writes its own
`/nix/store` path into the Claude Code hooks and the autostart entry, so
reinstall the hooks from the **Hooks** page and toggle **Start at login** after
an upgrade. `nix develop` gives a shell with Rust, PlatformIO and the Linux
libraries.

Launch Clawdmeter to open setup. It stays in the tray or macOS menu bar.
Its menu shows what the device shows: the link, the account, and each usage
meter with its reset countdown (one **Spend** meter on a spend-capped
account). On macOS the top of the menu draws them as on
the device, with Clawd and the bars (and the pace marker when it's on), and
**Show usage in the menu bar** in Settings puts the higher of the session
and weekly percentages beside the icon, then Fable's own number when your
plan has a Fable limit: `91% · 100%` (Fable keeps its name everywhere else).
The reload button in the corner of the macOS menu checks usage now and keeps
the menu open while it does; it's
dimmed while a check can't run yet (its tooltip says when it can). The
bottom row has **Open Clawdmeter** and, on the right, an update icon with an
orange dot while a newer release is out (it opens **Update** to install the
new app first, then **Flash** for the board's firmware; skip the app's
release and it stays hidden until the next one), a speaker
that turns the chime on this computer on or off (the bell switch at the
foot of the Overview), Settings, and a power icon that quits.
The board's own alert chime isn't in the tray menu: switch it with **Alert
chime** on the Device page. On Linux and Windows the menu lists **Refresh
usage** (greyed out, saying when it can check again, until a check can run),
**Chime on this computer** (checked while the Overview's switch is on;
clicking it flips that switch), **Open Clawdmeter**, **Settings…**,
**Update Clawdmeter to v…** or **Update firmware to v…** and **Quit
Clawdmeter** instead, with the same conditions. Every platform's menu also
has the **Keep awake with the lid closed** submenu
([below](#keep-awake-with-the-lid-closed)). With the pace marker on,
their usage rows end with the marker's verdict: *on pace*, *ahead of pace*
or *at the limit*.
Without a tray, it uses a window; closing that window quits the app.
You can skip setup and return through **Run setup again** in Settings.

## Install firmware

Connect the board over USB and follow setup, or open **Flash**. The app
identifies the chip, asks you to choose a board when needed, downloads the
matching firmware, and verifies its checksum before writing. Check the
board selection before starting. Keep the cable connected during the write.

A firmware update preserves Bluetooth pairing. If the board already runs
the latest release, you can continue without writing it again. On Linux,
the flasher reports serial-port permission problems and how to resolve them.

Boards with a USB serial chip, such as the M5Stack FIRE and Core2, the
ESP32-2432S028R and S024C, the 4848S040 and the SenseCAP Indicator, aren't
picked up on their own. Open **Flash → Choose its USB port**, select the port
and then your model.

![Choose a board](../desktop/docs/screenshots/flash-identify.png)

For a browser install, use an ESP Web Tools installer with the
`webtools-<board>.json` manifest for your exact model. It selects the
matching boot files, application and board preset. The S3 and C6
ePaper-1.54 boards look alike but use different chips. If you only have
the release files, use **Flash** in the desktop app, or add each file listed
in `webtools-<board>.json` at its offset in
[Espressif's web flasher](https://espressif.github.io/esptool-js/). Writing a
`shared_*.bin` file at address zero would overwrite the boot area.

### Wire your own display

Use an ESP32, ESP32-S3 or ESP32-C6 with at least 4 MB of flash and a
separately powered display module. For a board with a built-in display,
choose its model in **Flash** to keep its buttons, power management and touch support.

1. Connect a classic ESP32 through its USB serial adapter, or use the native USB
   port on an S3 or C6. Open **Flash → Set up a custom board**.
   Choose the controller, then select the USB port if prompted. Flash checks
   your choice against the chip.
2. Choose the screen by driver, resolution and bus. For a round CO5300
   with 466×466 pixels, also match the module size so the image is centered.
3. Match the GPIOs to your wiring. On SPI screens, SCK and MOSI may be
   labelled SCL and SDA. Choose **None** for a hardwired reset or backlight.
   BL expects an active-high PWM input. QSPI uses D0–D3 and requires reset.
4. Select **Review firmware**, check the pins and install. Keep USB connected
   until Flash verifies the saved settings.

| Bus | Driver | Screen profiles |
| --- | --- | --- |
| SPI | ST7789 | 135×240, 170×320, 172×320, 240×240, 240×284, 240×320 |
| SPI | ILI9341, ILI9342C or ILI9342E | 240×320 for ILI9341, 320×240 for ILI9342C/E |
| SPI | ST7796 or JD9853 | 320×480 for ST7796, 172×320 for JD9853 |
| QSPI | CO5300 | 368×448, 410×502, 466×466 round (two variants), 480×480 |
| QSPI | SH8601 or RM690B0 | 368×448 or 466×466 round for SH8601, 450×600 for RM690B0 |

If your hardware is missing, expand **Controller not listed?**, **Board not detected?**
or **Screen not listed?** and choose **Copy prompt**. Paste it into your coding
agent with a product link or datasheet. The prompt includes the controller family
when known. It omits USB paths, device addresses and wiring.

QSPI modules stay upright. The 135×240 screen supports 0° and 180°.
Other SPI screens support all four rotations. If you’re changing the wiring
on an existing build, disconnect the old screen before setup. Power down
before attaching the replacement. The board can drive its saved pins until it
receives the new settings.

For example, [alexscemo’s 1.9″ ST7789 build](https://github.com/HermannBjorgvin/Clawdmeter/pull/242)
uses 170×320, CS on GPIO 15, DC on GPIO 2 and an initial rotation of 180°.
The other settings match the classic ESP32 defaults.

![Choose a controller](../desktop/docs/screenshots/flash-controller.png)

![Custom ESP32 wiring editor](../desktop/docs/screenshots/flash-wiring.png)

A rotation chosen in **Device** takes precedence when Bluetooth reconnects.
For updates, reconnect over USB. On a classic ESP32, choose **Set up a custom
board → Update a configured board** and select the port.
The app reads the display and wiring from the board, even on another computer.
Select **Continue** to keep them or **Change display or wiring** to edit them.
If setup was interrupted or the saved settings were erased, enter the wiring again.
If the board won’t enter the bootloader, hold **BOOT**, tap **EN**, then
release **BOOT** when the write starts.

To clear Bluetooth pairings, hold **BOOT** for 3 seconds and release. Tap it for
brightness on AMOLEDs and screens with a wired backlight. Custom boards have
no touch input and use USB for firmware updates.

### Update over Bluetooth

Bluetooth can carry usage data even when updates require USB.
An update needs a second space in flash to hold the new firmware while
the board keeps a working copy for recovery.

With the board connected over Bluetooth, open **Flash** (or follow the
update notice in the tray or on the Overview): the page leads with **Update
over Bluetooth**, naming the board, the version it runs and the latest
release, with connecting a USB cable as the other way. Choose **Update to
…**, then **Install**. The board asks first ("Update firmware?", with a
ding on a board with an implemented audio output, outside the quiet hours): tap its
screen, or press one of its buttons twice, within 30 seconds. If it goes
unanswered, wait half a minute before trying again. The app then sends
the firmware over the existing Bluetooth link, the board shows a progress
screen, checks the firmware, and restarts into it; the app then confirms the
new version once the board reconnects. Expect a minute or a few, depending
on the computer's Bluetooth. Pairing and settings are kept.

- The **Device** page shows **Updates over Bluetooth** next to the
  connection for a board that takes them; its **Update firmware** button
  opens Flash.
- The first firmware with Bluetooth updates has to be installed over USB.
  Until then the Flash page says so under the USB prompt.
- The two Sunton boards (ESP32-2432S024C and ESP32-2432S028R) and the
  non-touch Waveshare ESP32-C6-LCD-1.47 use a 4 MB layout with space
  for one firmware copy. Update them over USB. Custom setups use that
  same layout even on controllers with more flash.
- The RGB-panel boards (Waveshare ESP32-S3-Touch-LCD-4, LCD-2.1 and LCD-2.8C,
  the 4848S040 and the SenseCap Indicator D1L) update over USB only for now:
  writing flash pauses their screen refresh, and a Bluetooth update hasn't
  been tested on one yet.
- Keep the board on and near the computer. If the transfer stops partway
  (the link drops, you choose **Cancel**, or the board loses power), the
  board keeps the firmware it had.
- Moving from 2.9.0, 2.9.1 or 2.9.2 firmware to v3? Install the
  [latest desktop app](https://github.com/HermannBjorgvin/Clawdmeter/releases/latest)
  first. Older apps may offer a desktop download for 2.9.2, which only
  exists as firmware. You can go straight to v3 over Bluetooth on a
  compatible board with official firmware. Use USB for a custom build.
- Firmware 2.9.2 shows a reminder at startup for 15 seconds. Tap the
  screen or press a supported input button to dismiss it early. It goes away
  permanently when you install v3 firmware.
- Leave the app running until it confirms the board and version after
  restart. If the board resets first or gets no confirmation within
  three minutes, it returns to the previous firmware. If Bluetooth
  doesn't reconnect, try pairing again or use USB.
- Only the computer the board is paired with can start an update, only with
  firmware built for that board, and only after someone allows it on the
  board itself. Nothing is installed without that tap or press.

## Pair over Bluetooth

Pair **Clawdmeter** in your computer's Bluetooth settings. It appears as a
keyboard because its buttons send key presses.

- Linux: use the desktop Bluetooth settings, or run `bluetoothctl`, then
  `scan on`, `pair <MAC>`, and `trust <MAC>`.
- macOS: System Settings → Bluetooth → **Connect** next to Clawdmeter.
- Windows: Settings → Bluetooth & devices → Add device → Bluetooth → Clawdmeter.

For normal operation, the app looks for an OS-known Clawdmeter rather than
connecting to arbitrary nearby devices. On boards with a software-controlled
PWR button, hold it for about 3 seconds, then release to clear the device's
Bluetooth bonds. The LCD-4's PWR key resets the board; it does not clear pairing.

## Hooks and privacy

Open **Hooks**, select the accounts to update, and review the changes to
`settings.json` before saving. Changes Claude Code makes to the file while
the review is open are kept. The first time a file is changed, the original
is saved as `settings.json.bak`; later changes keep that backup. Other hooks
remain in place. On macOS, move Clawdmeter to Applications before setting up
hooks or Start at login; on Windows, extract it from the zip first.

Hooks let Clawd react to activity and show alerts. The local event log
contains timestamps, event types, and session IDs. Alerts also store the
notification message or the first question from `AskUserQuestion`, which
is sent to the device. Prompt text and full tool-call payloads are not
written to the event log.

While **Voxel World** is on, and only then, the app also reads the times of
your prompts, not their text, from Claude Code's `history.jsonl`; see
[what it keeps](#the-town-of-voxel-world).

Usage meters work without hooks. Use **Send a test alert** to check the
app-to-device alert path; it does not test whether Claude Code invoked a hook.

## Start at login

Enable **Settings → Start at login** to launch the tray app when you sign in.
The app uses XDG autostart on Linux, a LaunchAgent on macOS, and a user Run
entry on Windows.

## Keep awake with the lid closed

Pick how long under **Keep awake with the lid closed** in the tray menu
and the laptop stays awake when you close its lid, so Claude Code keeps
working and the device keeps getting its numbers. It also holds off the
sleep that follows a stretch with no input. The submenu's title shows the
choice, and what is left of it: *Keep awake with the lid closed: For 3
hours (2 h 41 min left)*.

| Choice | Stays awake |
| --- | --- |
| **Off** | Not at all. The default. |
| **For 1 hour**, **For 3 hours**, **For 7 hours** | Until that long after you picked it. |
| **Until Claude stops working** | Until Claude has shown no sign of working for 30 minutes. |
| **Forever** | Until you pick **Off**. |

When a timed choice or **Until Claude stops working** runs out, the choice
goes back to **Off**, so nothing keeps the laptop awake again until you
pick something. If the lid is shut at that moment, a Linux laptop or a Mac
goes to sleep at once; a Windows laptop sleeps at its own **Sleep after**
time.

The choice is kept across restarts (`keep_awake` in the config file, and a
timed choice's end in `keep_awake_until`): a restart before the end
carries on with what is left, and one after it finds the choice off. It
works in the tray app only, not with `--daemon`.

**Until Claude stops working** goes by what the app already knows; it asks
Anthropic for nothing extra. Signs of work, on any of your Claude accounts
(Codex accounts don't count):

- With the Claude Code hooks installed: a prompt you send or a tool Claude
  runs. A turn that is still running (a prompt Claude hasn't finished
  answering) counts as work for up to 10 minutes after its last event, so
  a long tool call isn't taken for idle. One tool call that runs for more
  than 40 minutes with nothing else happening does end the hold, and with
  several sessions at once, one of them finishing can hide another's
  running turn; pick a timer for those.
- With or without the hooks: your usage going up between two readings.
  This is the only sign without the hooks, and it is slow (the app reads
  usage every few minutes) and counts work on the account from anywhere,
  not just this computer. The app's own usage check sends a tiny message
  while your 5-hour window runs, so one point of a rise is put down to
  each such check: only usage that goes up by more than a point between
  two checks counts. Steady, light work, and most work on a large plan,
  doesn't show. Install the hooks, or pick a timer, if that is you.

The 30 minutes start when you pick the choice (picking it again starts
them over), or when the app starts with it already picked, so it always
gives Claude half an hour to begin. After the first idle minute the title
shows the count: *(Claude idle 12 min)*. A failed reading of your usage is
no sign either way.

A closed laptop that stays awake keeps drawing power and making heat, so
don't put it in a bag while a choice is on. To keep it from running flat,
whatever the choice:

- Plugged in, it stays awake for as long as the choice lasts.
- On battery, it stays awake down to a 20% charge. At 20% the app lets go
  and the laptop sleeps as usual; it holds again at 25%, or when you plug
  it in. The title then reads *(paused, battery at 18%)*. A timer keeps
  running while it is paused. On Windows a laptop whose lid is already
  shut sleeps at its own **Sleep after** time rather than at once.
- A charger too weak to keep up counts as on battery while the battery
  reports that it is draining (Linux and macOS; Windows doesn't say).
- On battery with a charge that can't be read, it doesn't hold: *(paused on
  battery)*.

Picking **Off**, a choice running out, quitting the app, logging out and
shutting down all put the computer back as it was. What that means differs by system:

| System | What the app does | If the app is killed or crashes |
| --- | --- | --- |
| Linux | Takes a systemd-logind lock on the lid switch, and asks GNOME, KDE or Xfce not to suspend when idle. No setting is changed. | The system drops both when the app's process ends. |
| Windows | Sets your power plan's **When I close the lid** to *Do nothing* (plugged in and on battery) and its on-battery **Sleep after** to *Never*, after saving the old values in `keep-awake-restore.json` in the state folder. No admin rights are needed. | A small guard process the app starts while it holds puts the saved values back within moments. A value you changed yourself in the meantime is left alone. |
| macOS | Sets a flag in the kernel that stops the lid from sleeping the Mac. No admin rights are needed and no setting is written to disk. | The same guard clears the flag. |

If the guard dies with the app (a power cut, or both ended at once), the
change stays until Clawdmeter next starts: on Windows the laptop then
doesn't sleep on battery, lid open or shut, and on macOS the lid doesn't
sleep the Mac until it restarts. Start Clawdmeter once to put it right.

Things to know:

- **KDE Plasma** decides about the lid itself and ignores every such lock.
  The title reads *(on Plasma, also set the lid to Do nothing)*: set
  **System Settings → Power Management → When laptop lid closed** to *Do
  nothing* yourself. The app still holds off idle sleep.
- **macOS** support is experimental, and the title says so. The flag is
  not a documented part of macOS: on some Macs it is reported to have no
  effect, and macOS may clear it when the power source changes, so a Mac
  can still go to sleep when you plug or unplug it with the lid shut.
  Another keep-awake app that uses the same flag and Clawdmeter will clear
  each other's.
- **Windows:** if your organisation's policy sets the lid action, the title
  reads *(unavailable)* and nothing is changed. If you switch power plans
  while a choice is on, the old plan is put back and the new one edited.
  If something else sets the lid action back while a choice is on (a
  vendor's power tool, a reset of the power plans, you in Control Panel),
  the app leaves that value alone, then and when the choice ends, and the
  title reads *(not holding: the lid setting was changed elsewhere)*, with
  *while plugged in* or *on battery* when only one of the two was changed.
  Some laptops with Modern Standby are reported to enter standby on a lid
  close whatever the lid action says; on those this may not be enough,
  above all on battery.
- *(can't confirm it is holding)* means the app couldn't check its hold
  for about a minute. It keeps the hold rather than risk putting a closed
  laptop to sleep, and the note goes when a check works again.
- *(unavailable)* means the system refused; `daemon.log` says why, and the
  app tries again by itself.
- With no tray (GNOME without the AppIndicator extension), set
  `keep_awake` in the config file: `1h`, `3h`, `7h`, `claude` or `on`
  (Forever). A timed value starts when the app reads it.

## On the device

| Meters | Show | Screensaver | Attention |
| --- | --- | --- | --- |
| ![Meters](../screenshots/director/01-home-meters.png) | ![Show](../screenshots/director/06-show-scene.png) | ![Screensaver](../screenshots/director/15-screensaver-face.png) | ![Attention](../screenshots/director/20-attention-waves.png) |
| Session and weekly usage | After sustained activity | After a quiet stretch | A session needs an answer |

**Animation silliness** on the Device page sets how lively Clawd is. **No-nonsense**
keeps him still in his corner: no shows, no screensaver, no idle acts or
reactions, and the status line changes its word once a minute with a still
spinner. Taps (unless **Face on tap** is off) and alerts still get their reaction. **Some-nonsense** (the
default) is the behaviour described here. **All-nonsense** earns shows
sooner, on lighter work, and has him act up far more often. A line under
the slider says what the chosen level does. **Attention animation** sets how
long he points and waves when Claude needs you (off, 10 or 30 seconds, or 2
minutes, the default); the alert itself stays up until you tap it either
way. The device remembers these settings across restarts.

**Pace marker** puts a thin line on the session and weekly bars at how far
into each window you are: 3 hours before the session resets, 40% of it has
gone, so the line sits at 40%. The bar is green while usage is at or behind
the line, amber when it's ahead, and red at the limit. Off (the default),
the bars go amber at 50% and red at 80%. A bar with no reset time yet keeps
those colours, and spend-capped accounts are unchanged.

**Voxel World** moves Clawd into a small 3D block world on the board's
screen, with your usage around it: the clock in his sky, and the session and
weekly bars under his land, or as rings around it on a round screen. The
percentages and the resets are on the meters, one tap away. The switch, under **Animation
silliness**, shows only for a board whose firmware can draw it, so far the
S3 AMOLED 2.16 and 1.75C, and it is off until you turn it on. Off, the board
looks as described in the rest of this page.

- **Tap** the screen to go to the meters, and tap again to go back. The
  board stays on the one you chose until you tap again or it restarts, which
  brings the world back. On a board without a touchscreen, press BOOT (or
  PWR, if it's the only button) twice quickly instead. Any button can do it
  too: set it to **World / meters** (see [Buttons](#buttons)).
- Clawd lives at home and walks around it. While Claude works he goes out
  as well: to play ball, out to sea, to a jazz club or a race, whatever the
  century his town has reached offers. The harder it works the more often, and
  **Animation silliness** makes it more or less; at **No-nonsense** he stays at
  home.
- The sun, the moon and the lamps follow your computer's time when the
  **Clock** is on or **Reset time** shows the time. Otherwise it stays
  morning. They follow the date too: in December it gets dark in the
  afternoon, in June late in the evening.
- When Claude needs you he comes up to the glass and waves until you tap it.
  What it is about is written on the meters. Shows, the screensaver and **Face
  on tap** belong to the meters: in the world there are none, and while
  Voxel World is on a tap on the meters goes to the world.
- The bars follow the theme's colours, the **Pace marker** and Fable's
  strip. The world and Clawd keep their own colours in it.
- Codex and spend-capped accounts always show the meters. So does the board
  while it has no numbers yet, asks about an update, or has been without your
  computer for 5 minutes.

**Weather** appears below the switch while Voxel World is on, and sets what the
sky does around Clawd's home:

| Choice | What happens |
|---|---|
| **Off** | Always clear. Snow that is lying melts. |
| **Random** (the default) | The board makes its own weather from the date and the hour, so two boards on a desk have the same. From December to February it snows about twice a day; from 24 to 26 December snow lies all day and keeps falling. The rest of the year is clear. |
| **Snow** | It snows and stays white, all year. |

The weather doesn't come from a weather service, and the date and hour are this
computer's, whether or not the **Clock** is on. A change takes its time: snow
covers the land in about four minutes and melts in about five.

While snow lies, the trees are bare, the pond freezes and a snowman stands in
the meadow. From 1 December to 6 January, unless **Weather** is **Off**, Clawd's
house has a Christmas tree and coloured lamps.

**Reset time** sets how the meters say when usage resets: the countdown
("Resets in 4h 16m", the default), the time ("Resets at 4:40pm", or
"Resets Thu 9:00pm" a day or more out), or both ("Resets 4h 16m (4:40pm)").
It follows the **Clock**'s 12 or 24 hours, or this computer's while the
clock is off. On a board whose cards are too narrow for a line with both, it
shows the time alone, and the countdown where even the time doesn't fit.

**Display orientation** shows on boards whose firmware can turn the
picture, and offers only what that board can do. The change applies within
a moment, with no restart, and the board remembers it.

| Board | Choices |
|---|---|
| AMOLED 1.75 / 1.75-B, AMOLED 1.75C, AMOLED 2.16, AMOLED 2.16 C6, LCD 1.54, LCD 3.5-C | **Auto** (the motion sensor turns it) or **Fixed**, with an arrow that turns it a quarter turn |
| AMOLED 1.32 | **BOOT button** (each press turns it a quarter turn; there's no motion sensor) or **Fixed** |
| CYD 2.8 (ESP32-2432S028R) | **Portrait** or **Landscape** |
| CYD 2.4 (ESP32-2432S024C) | **Portrait** or **Landscape** |

Touch follows the picture. On a non-square screen, portrait and landscape
lay the meters out for that shape. On the LCD 3.5-C, Auto only flips
between upright and upside down; the fixed sideways turns are new and
untested on hardware. Until you pick one, the app sends nothing and the
board keeps the orientation it has, and the Device page highlights no
choice. The setting belongs to the app, not the board: after you swap
boards, the new one takes it if it can, and otherwise ignores it and keeps
its own orientation, and the Device page says so.

The CYDs used to have separate landscape images (`esp32_2432s028r_landscape`,
`esp32_2432s024c_landscape`). These no longer exist. After updating a
landscape CYD, it starts in portrait: pick **Landscape** once on the Device
page. Without the app, the serial command `rotation 1` does the same. An older app never sends an
orientation, so the board keeps whatever was last set. A web-flasher
install with **Erase** clears the saved choice.

**Colors** sets the board's palette. **System theme**, the default, follows
this computer's light or dark mode: the board shows **Dark** (its own
palette) or **Light** and switches within a couple of seconds when the mode
changes, while usage is current (with stale numbers it waits for the next
reading). **Solarized** does the same between **Solarized Dark** and
**Solarized Light**.
Pick Dark, Light or another theme to keep one palette, or **Custom +** to
choose each colour. The e-paper board stays black on white whatever is
chosen. A setup that makes things dark only through `GTK_THEME` (common on
tiling window managers) and leaves the desktop's colour scheme at its
default gets the Light board with System theme or Solarized: pick Dark or
Solarized Dark there.

Accounts with no 5-hour limit, such as Ultra (formerly Max 20x) once
Anthropic has verified the account, show only the **Weekly** meter on the
device, the Overview page and the tray. Clawdmeter goes by what the usage
server reports, not by the plan's name: an Ultra account that isn't verified
yet still has a temporary 5-hour limit and keeps the Session meter until the
limit goes. For these accounts the reset chime and Clawd's fresh-window jump
mark the weekly reset. Firmware older than this change keeps showing the
session as not started; update it from the Flash page.

Accounts with a Fable weekly limit get a purple strip at the left end of
the **Weekly** bar, on the device, the Overview page and the macOS tray
menu. The device draws it in the chosen theme's own purple (**Fable** under
**Custom +**); the Overview and the tray, like their other meters, use the
Dark or Light theme's, whichever matches your computer's light or dark
appearance. Fable's limit is half the weekly limit, so the strip grows to the middle of the
bar as Fable is used: when it reaches the middle, Fable is used up for the
week, while the rest of the bar still shows the overall weekly usage. The
device also gives Fable's own number at the right end of that bar's reset
line, behind a dot in the strip's colour: **● 100%** means Fable is used up
for the week. It shows from 1 %, so it can come a little before the strip
on a nearly empty weekly bar. It's the size of the reset line's text. The
AMOLED 1.8 and 2.06, the round boards and the narrow LCD-1.47, T-Display S3
and M5StickS3 have no room for it, so the strip shows alone there, and the
longer **Time** and **Both** reset lines leave room on fewer boards. The strip's
right end is straight; it never runs past the weekly fill, and it fills
all of it when Fable is all you used (within a point and a half, since the
two numbers are rounded separately). On the device it waits until the fill
is wider than its rounded ends. While you work through a 5-hour window the
quick usage check rarely reports Fable, so the strip can trail the weekly
fill until the next full usage reading, near the end of that window at the
latest. With no Fable reading yet there's no strip. The e-paper board
doesn't draw it.

The Overview and the macOS tray menu also give Fable's own number at the
right of the Weekly meter's reset line, behind a dot in the strip's colour:
**Fable 100%** means Fable is used up for the week. On the Overview, hover
the (i) after it for what the strip means. It shows at 0 % too, where
there's no strip yet. It comes from the same reading as the strip, so it
can trail the same way while a 5-hour window runs: after a weekly reset in
the middle of one, it reads 0 % until that next full reading. On Linux and
Windows it ends the Weekly row of the tray menu (`Weekly  91% · resets in
… · Fable 100%`), and on every system it's in the tray icon's tooltip.

**Several accounts.** With more than one account on the Accounts page, the
device shows one at a time. By default it's the most recent account: the
one whose usage increased most recently (weekly usage, on an account with no
5-hour limit). To keep one account on the device, pick it in the drop-down
at the top right of the Overview, or under **Show on device** in the tray
menu (its title names the current choice); the device switches within a couple of seconds and stays on it. Pick
**Most recent** to go back. With a single account neither shows. A
board button set to **Next account** (see Buttons) steps through the same
choices as the drop-down: **Most recent**, then each account, round again
(an account that can't be read is passed over). When the account on the
device changes, the board names it on its status line for a few seconds, as
`Auto: ~/.claude` for the most recent account, and every now and then it
shows the name there instead of one of its words, so a glance tells you
whose numbers they are. Boards with the minimal display don't, and with a
single account nothing changes. While the
chosen account can't be read (not checked yet, its last three checks
failed, or a Codex account's sign-in has ended), the device shows the automatic choice
instead, and goes back to the chosen account once it reads. A switch
between Claude accounts doesn't read as a reset or as heavy use on the
board. Firmware older than this change can still take the drop for a reset
and play the reset chime, and so can a board told about two folders whose
names end in the same 22 characters.

**Codex accounts (a trial).** With the Codex CLI signed in to ChatGPT, its
folder (`~/.codex`, or `$CODEX_HOME`) is picked up as an account on its own;
the Accounts page's **Add account folder…** takes other Codex folders too (a
folder with an `auth.json` is Codex, anything else Claude Code). A Codex
account is shown once its own usage rises and stays until another account's
does; until then a Claude account comes first, whatever the percentages
(the Overview's drop-down picks one yourself). The
device then draws white bars with a **Codex** pill and, on a weekly-only plan
such as the $100 Pro plan, a **Resets expire** card: the count of reset
credits still held beside a ticket, and each one's expiry date, soonest
first and highlighted (up to six on the largest panels; past that, "+N
more"). The Overview shows the same card, the macOS menu-bar panel a row of
up to four dates under the meter, and the Linux and Windows tray menus one
line, such as "3 resets · next expires Nov 30". Clawd stays as he is: his
reactions follow Claude Code's hooks, and Codex numbers don't touch his mood
or the reset chime. With no Codex folder, nothing about Codex is polled or
shown beyond the trial note on the Accounts page.

The device boots to the meters. Clawd performs his shows right on them,
in front of the panels. Tap a show or the screensaver to send him back to
his seat.
Tap the meters to bring Clawd's face up to the glass; tap again to send him
back. **Face on tap** on the Device page turns that off, and **Screensaver**
sets how long the device sits quiet before his face comes up on its own
(Off, 2, 5, 10 or 30 minutes). A tap that wakes a sleeping panel only wakes it.

On battery the panel goes dark after 30 minutes with no sign of you; plugged
in it stays lit. **Display sleep** on the Device page can darken it plugged in
too:

- **Quiet hours**: dark between two times of day (23:00 to 07:00 unless you
  pick others), whatever the computer and its sessions are doing. Prompts and
  alerts don't light it, and the chimes stay silent. The device counts the
  hours down itself, so they hold while the computer is off; after a restart
  of the device they start once the app has connected, and after a clock
  change (daylight saving) they are an hour off until it does.
- **With computer**: dark once the Bluetooth link to the computer has been
  down for 2 minutes, lit again when it reconnects. The device doesn't detect
  the computer sleeping: it goes by the link, which drops when the computer
  sleeps, is switched off, turns Bluetooth off or goes out of range. A
  computer that stays awake and connected keeps the panel lit.

Either way a touch or a button lights the panel for 30 seconds. E-paper
boards keep their picture and ignore the setting.

The device names what the session is waiting for in one short line:
**Question for you**, **Permission needed!**, **Waiting for you!** (an idle
prompt), **MCP request!** or **Check Claude Code** (another kind of
notification). Notifications that need nothing from you, such as a background
session that finished or failed, don't alert. The test alert says **Clawdmeter test alert**.

A tap or the device's two-minute timeout dismisses the alert on the device
and tells the app to clear it from the tray too. Answering also clears the
alert through hooks. Uncleared app alerts expire after 2 minutes too; test
alerts expire after 30 seconds. C6 boards show the message without the
full-size Clawd. Optional alert and reset chimes work on boards with an implemented audio output; those boards also ding once when they start, and when a Bluetooth update asks to be allowed (outside the quiet hours), whatever the chime switches say. Boards with a plain on/off buzzer (LCD-4 V4.0, LCD-2.1, LCD-2.8C) can't play the ding: they beep three times instead, and once when they start.
Boards with the **minimal display** capability keep the meters and a still
Clawd, with no animated scenes. This is a board capability, not a user setting.
C6 boards have no room for the full-size Clawd: their shows are acts in his
corner seat.

The status line rotates through Claude Code's whimsical thinking verbs when
all is well. It shows **Waiting** without a connection, **No data** before a
reading, and **Stale** when the retained reading is old. The verbs are a
healthy-status indicator, not a report of an active model request. While
connected but waiting for fresh data, the status alternates with **Listening**. Minimal display uses fixed status text.

If updates stop, the meters dim (on the e-paper board they stay black and
the status line says **Stale**). The last reading is retained rather than
replaced with zero. See [Clawd's director](clawd-director.md) for timing
and character rules.

### Buttons

| Button | Action |
| --- | --- |
| BOOT | By default, hold to send Space to the focused window, for Claude Code voice input. GPIO 0 on S3; GPIO 9 on C6. |
| Secondary, where fitted | By default, send Shift+Tab to the focused window. S3 2.16: GPIO 18; C6 2.16: GPIO 10; LCD-1.54: GPIO 5. |
| PWR, where software-controlled | Short press: by default, brightness. Hold about 3 seconds and release: clear pairing. |

Each button can do something else. **Controls** on the app's Device page
shows your board's buttons as keys, in the order they sit on it and under
their names there (on the 2.16: Left, PWR, Right), each with what it does.
Click one to change it:

- **Keys**: send Space, Shift+Tab, Tab, Enter or Esc. Space is held while you
  hold the button; the others are tapped once per press.
- **Media**: Play/Pause, Previous, Next, Volume down, Volume up or Mute.
  Volume repeats while you hold the button.
- **Other**: **Brightness** cycles the screen brightness, so a board without
  a PWR button can have one; **Next account** picks the next choice in the
  Overview's drop-down (offered once you have two or more accounts; the
  board names it for a moment); **World / meters** goes from Voxel World to
  the meters and back, like a tap (offered while **Voxel World** is on);
  **Nothing** leaves the button to wake the screen. Next account and World /
  meters need firmware with them: older firmware ignores them and the button
  keeps what it did before.
- **Shortcut**: a keyboard shortcut of your own. Click the shortcut field
  (or Record) and press the keys, such as Ctrl+Shift+M or Cmd+Shift+M for
  Teams mute, Alt+A for Zoom, or Win+Alt+K for the Windows 11 microphone.
  Escape is recorded like any other key; Cancel stops listening. Turn the
  Ctrl, Shift, Alt and Cmd/Win/Super switches on or off afterwards for
  shortcuts your system keeps to itself while recording. **Hold while
  pressed** keeps the keys down while you hold the button, for push to talk
  such as Teams' Ctrl+Space; otherwise they are tapped.

PWR can only tap: a short press registers when you let go, so it has no
Hold switch, and volume doesn't repeat on it. Holding PWR to clear the
pairing works whatever its action. On boards without a touchscreen, the
first press of BOOT (or of PWR, if it's the only button) during an alert
dismisses the alert instead. While Voxel World is on there, two quick
presses of that button go between the world and the meters. Whatever it
taps, such as Enter or the brightness, then waits a moment to see if a
second press follows; Space and shortcuts that are held start at once, so a
double press sends them once.

The board sends key positions as on a US keyboard, and your computer reads
them with its own layout. The app records the character a key types and
sends the US key that types it, so recording is reliable on US-like layouts
(QWERTY with US punctuation). On others, such as AZERTY or QWERTZ, some
letters, digits and punctuation land on a different key: check the shortcut
after recording it. The app says so when a key can't be sent, such as a
letter that isn't on a US keyboard. Keypad digits are recorded as the digits
above the letters.

Media keys and F13–F24 came with a change to the board's Bluetooth keyboard
description. After updating from older firmware, the board tells your
computer when they next connect, so it reads the description again. If
media keys or F13–F24 still do nothing, your computer kept the old
description: forget Clawdmeter in your Bluetooth settings, clear the
board's pairing (hold PWR about 3 seconds and release, or **Clear the
board's pairing** on the Device page over USB) and pair it again. You only
need to do this once. After going back to older firmware and updating again,
re-pair the same way if the keys misbehave.

The LCD-4 has one user button, BOOT. Its PWR key is a hardware reset.

## Settings and files

On Linux and macOS, config and state live in `~/.config/clawdmeter/`.
On Windows, they live in `%LOCALAPPDATA%\Clawdmeter\`.
The config file is `~/.config/clawdmeter/config` on Linux and macOS, or
`%LOCALAPPDATA%\Clawdmeter\config` on Windows. It uses `key = value` lines. The app reloads it every few
seconds and preserves comments and unknown keys when saving.

| Key | Default | Effect |
| --- | --- | --- |
| `config_dirs` | `~/.claude` | Comma-separated Claude Code config folders. Unless `device_account` names one, the app selects the account whose usage increased most recently (session usage, or weekly usage on an account with no 5-hour limit); before any rise, the one with the highest percentage. `CLAUDE_CONFIG_DIR` supplies the default when this key is absent. |
| `reset_chime` | `off` | Play a chime or buzzer on devices with supported hardware, when the session usage resets. The older `chime` key still works. |
| `alert_chime` | `off` | Play a chime or buzzer on devices with supported hardware, when Claude needs you. The older `beep` key still works. |
| `desktop_chime` | `off` | Play the same chime on this computer when Claude needs you. Follows `alert_on`. |
| `keep_awake` | `off` | Keep this computer awake with the lid closed, down to a 20% charge on battery, and for how long: `off`, `1h`, `3h`, `7h`, `claude` (until Claude stops working) or `on` (Forever). The tray menu's **Keep awake with the lid closed** submenu; see [above](#keep-awake-with-the-lid-closed). The tray app only. |
| `keep_awake_until` | unset | When a `1h`, `3h` or `7h` choice ends, as unix seconds. The app writes it with the choice; a time already past switches `keep_awake` off, and one further off than the choice lasts starts the choice over from now. Under any other choice the app removes the key. |
| `clock` | `off` | `auto`, `12`, or `24` replaces the device's Usage title with a clock. |
| `liveliness` | `3` | How lively Clawd is, `1` (No-nonsense) to `5` (All-nonsense). Set with **Animation silliness** on the Device page. |
| `attention_anim` | `2m` | How long Clawd points and waves for an alert: `off`, `10s`, `30s` or `2m`. The alert itself is unchanged. Set with **Attention animation** on the Device page. |
| `pace_marker` | `off` | `on` marks the elapsed share of each usage window on the device's bars and colours them by pace. Set with **Pace marker** on the Device page. |
| `voxel_world` | `false` | `true` moves Clawd into a 3D block world on boards whose firmware can draw it; other boards are never sent it. Set with **Voxel World** on the Device page. |
| `voxel_weather` | `random` | The weather in Voxel World: `off` (always clear), `random` (from the date and the hour, with snow in winter) or `snow`. Set with **Weather** on the Device page while Voxel World is on. |
| `reset_time` | `countdown` | How the device's reset lines read: `countdown`, `time` (the time of the reset) or `both`. Set with **Reset time** on the Device page. |
| `screensaver` | `10m` | How long the device sits quiet before Clawd's face covers the meters: `2m`, `5m`, `10m`, `30m`, or `off` for never. Set with **Screensaver** on the Device page. |
| `tap_face` | `on` | `off` stops a tap on the meters from bringing Clawd's face up. Set with **Face on tap** on the Device page. |
| `display_sleep` | `off` | When the device's panel goes dark on its own while plugged in: `quiet` through the quiet hours, `computer` while the Bluetooth link to the computer is down (it is asleep, off or out of range). Set with **Display sleep** on the Device page. |
| `quiet_from`, `quiet_to` | `23:00`, `07:00` | The quiet hours of `display_sleep = quiet`, 24-hour `HH:MM` in this computer's time; they run past midnight when `quiet_to` is the earlier, and the same time for both means never. Set with the hour and minute fields under **Display sleep** on the Device page. |
| `rotation` | unset | `auto` turns the picture with the board (its motion sensor; on the AMOLED 1.32, its BOOT button); `0`–`3` fixes it at that many quarter turns clockwise from upright. Unset: nothing is sent and the board keeps its own. A board that can't show the value ignores it. Set with **Display orientation** on the Device page. |
| `menu_bar_usage` | `off` | macOS: `on` shows the higher of the session and weekly percentages beside the menu bar icon (spend, on a spend-capped account), so the limit closest to stopping you, then Fable's weekly % when the account has a Fable limit (`91% · 100%`, without the name, to keep the title short). Fable is kept apart rather than counted in the higher of the two, since a used-up Fable limit stops only Fable. Set with **Show usage in the menu bar** on the Settings page. |
| `theme` | `system` | The device's colours, Clawd's included: `system` (Dark or Light, following this computer's light or dark mode, and switching when it does; `clawd`, the old default, means the same), `dark` (the board's own palette), `light`, `catppuccin_mocha`, `dracula`, `gruvbox`, `monokai`, `nord`, `one_dark`, `solarized` (Solarized Dark or Light, following the mode like `system`), `solarized_dark`, `solarized_light`, `tokyo_night`, or `custom` for the `color_*` keys below. Set with **Colors** on the Device page. |
| `color_<name>` | the default palette | The custom theme's colours as `rrggbb` (no `#`, which starts a comment): `color_bg`, `color_panel`, `color_text`, `color_dim`, `color_accent`, `color_green`, `color_amber`, `color_red`, `color_bar_bg`, `color_clawd`, `color_eye`, `color_fable` (the Fable strip in the weekly bar). Used only with `theme = custom` and kept while a preset is chosen. Set with **Custom +** under **Colors** on the Device page (a swatch or a typed hex code). The first time, Custom starts from the theme you're on and writes all twelve keys; from then on it keeps its own colours. A custom theme saved before `color_fable` existed starts it at the Dark theme's violet. |
| `codex_dirs` | `~/.codex` when signed in | Comma-separated Codex folders (a trial). Absent: the Codex CLI's folder (`$CODEX_HOME`, else `~/.codex`) when it has an `auth.json`; empty: none. |
| `device_account` | `auto` | The account the device shows: one of the `config_dirs` or `codex_dirs` folders, or `auto` (the same as no key) for the account whose usage increased most recently. A folder that isn't listed is ignored, and while the chosen account can't be read (not checked yet, its last three checks failed, or a Codex account's sign-in has ended) the device shows the automatic choice. Set with the drop-down at the top of the Overview or the tray's **Show on device** menu; removing the account from the Accounts page clears it. |
| `poll_interval` | automatic | Override working and no-hooks polling intervals, in seconds. The scheduler enforces at least 120 seconds per account. Quiet and other-account schedules still apply. |
| `heartbeat_interval` | `60` | Resend cached readings between usage checks. This does not fetch usage. Keep the default unless diagnosing the connection. |
| `claude_path` | found on `PATH` | Full path to the Claude Code executable, if detection fails. |
| `update_check` | `on` | Check for firmware and app releases every 6 hours (an hour after a check that couldn't reach GitHub). |
| `skipped_update` | unset | The app release you chose to skip, such as `v2.5.0`. The sidebar stops mentioning it; a later release is announced again. |
| `skipped_firmware` | unset | The firmware release you skipped on the Overview, such as `v2.5.0`. The Overview and the Flash item stop mentioning it; the Device page and the tray menu still offer it, and a later release is announced again. |
| `alert_on` | `permission, question, elicitation` | Which waits alert on the device and tray: `permission`, `question`, `idle`, `elicitation` (MCP input), or `none`. Set on the Hooks page. Other notification types that may need you follow `permission`. |
| `release_repo` | `HermannBjorgvin/Clawdmeter` | GitHub repository used for firmware releases. |
| `onboarding_done` | unset | `true` after setup is finished or skipped. |


The tray app writes `daemon.log` in the state folder and keeps the previous
run as `daemon.log.1`. **Settings** links to the log and config file.

### The town of Voxel World

While **Voxel World** is on, the app also counts how far the town there has
grown with your use of Claude. While it is off, as it is until you turn it on,
nothing of this is read, counted or written; a `town.json` from before stays
as it was.

- **What it reads**: your usage, as for the meters, when Claude Code was
  prompted, from the [hooks](#hooks-and-privacy), and the times of the prompts
  in the `history.jsonl` of each Claude Code folder in `config_dirs`. That
  file has the text of your prompts too; the app takes only the times. It reads
  it when you turn Voxel World on, when the app starts, and when you add an
  account, to count the days it didn't see itself.
- **What it keeps**: `town.json` in the state folder. In it are how far the
  town has grown and crumbled, which of the last days Claude was used on and
  how much, and for each account its folder's path, its last weekly (or spend)
  percentage and when that resets. Nothing of what the prompts say.
- **What leaves the computer**: two numbers, how far the town has grown and how
  much it has crumbled, over Bluetooth to your device, which shows them.
- **How to get rid of it**: turn Voxel World off, or quit the app, and delete
  `town.json`. If you turn it on again, the town begins anew from the times in
  `history.jsonl`. The device keeps the last two numbers it got.

The town isn't counted while the app can't tell that your computer's date is
right. It learns that from Claude's usage endpoint, so an account whose sign-in
the app can't read, and asks `claude -p /usage` about instead, doesn't count by
itself; `daemon.log` says so once. Each computer counts its own town: a device
that you use with two of them shows the town of the one it is connected to.

### Refresh timing

Two sources are used per account:

- **While the account's 5-hour session is running**, Clawdmeter has Claude
  Code send one short Haiku message (no tools, hooks, MCP servers or saved
  session) and reads the usage from its rate-limit headers.
- **Otherwise**, it asks Claude's usage endpoint
  (`api.anthropic.com/api/oauth/usage`) with the sign-in Claude Code already
  stored (the macOS Keychain, or `.credentials.json` in the account folder).
  Clawdmeter only reads that token; it never refreshes it. When it has
  expired or is refused, Clawdmeter runs `claude -p /usage` instead, which
  renews it and sends no message. A rate-limited answer pauses that
  account's checks until exactly when the server says, across restarts and
  whatever asks (Refresh now included), because asking during the pause
  makes it longer; the app shows "Usage paused by Anthropic until HH:MM".
  Other misses retry after 10, 20, then 30 minutes. Without any readable
  sign-in it falls back to `claude -p /usage`.

Sending a message starts a session when none is running, so the message is
only sent while a session is known to be running: its last known reset is
more than 5 minutes away, or your own prompt or tool use in that account
started one (the hooks tell which account a session belongs to). When a
session ends with no activity since, the device shows it as not started
without asking at all.

With a session running, the shown account is checked after a prompt, every 3
minutes while working, and about 10 seconds after a turn stops. Checks fall
to every 5 minutes during the first 10 quiet minutes, then every 15 minutes.
Without hooks, checks run every 5 minutes. Other accounts are checked every
10 minutes. With no session known to be running, `/usage` checks each account
every 12 minutes.

Claude Code is found through `claude_path`, then `PATH` and the usual install
folders, then the copy the Claude desktop app downloads for itself (the newest
version under its `claude-code` folder: `~/.config/Claude/claude-code` on
Linux, verified; `~/Library/Application Support/Claude/claude-code` on macOS
and `%APPDATA%\Claude\claude-code` on Windows, from the desktop app's code).
Settings → Advanced and the Accounts page say which one is in use. Without
Claude Code, usage still updates every 12 minutes from the usage endpoint.

A Codex account is read from the endpoint the Codex CLI uses
(`chatgpt.com/backend-api/wham/usage`) with the sign-in in its `auth.json`,
which Clawdmeter only reads and never refreshes: an expired or refused one is
no data until Codex renews it (the account drops off the device meanwhile). The reset credits' expiry dates come
from one more read-only call the CLI makes, at most hourly. When the
endpoint doesn't answer (it is slow, so the wait is 30 seconds), the newest
usage record in the CLI's session logs stands in, but only one under an hour
old, newer than the endpoint's last answer, and whose window hasn't reset
since. The shown Codex account is checked every
5 minutes, others every 10; a rate-limited answer pauses it ("Usage paused by
OpenAI until HH:MM").

Every trigger, including manual refresh, respects a two-minute minimum gap
and any retry delay. Transient failures delay retries by 10, 20, then 30
minutes. A failed check never becomes a zero reading. Heartbeats stop once
the selected reading is stale, allowing the device to show the loss of fresh data.

### Command line

```text
clawdmeter                      Run the tray app
clawdmeter --daemon             Run without a tray or window
clawdmeter --once               Read usage once and print the payload; no Bluetooth
clawdmeter --window [PAGE]       Open overview, device, flash, accounts, hooks, settings, update, or setup
clawdmeter --ports              List attached Espressif USB ports
clawdmeter --info PORT          Read the board and firmware version over USB
clawdmeter hook MODE [event]    Handle a Claude Code hook: alert, clear, or event
```

`CLAWDMETER_LOG=debug` enables debug logs. `CLAWDMETER_NO_TRAY=1` uses a
window instead of a tray icon. `CLAWDMETER_BLE_ADDRESS` selects the paired
device address to try first.

## Connection help

- **No tray icon on Linux:** check that your desktop has a StatusNotifierItem
  host. GNOME needs the AppIndicator extension. Set `CLAWDMETER_NO_TRAY=1`
  to use a window instead.
- **Cannot write firmware:** check the USB data cable and follow the Flash
  page's serial-port permission instructions.
- **A Bluetooth update stops or doesn't start:** keep the board close to the
  computer and check that Clawdmeter is running in the menu bar or tray (the
  update goes over its link), then retry. A USB flash always works.
- **Cannot reconnect:** check pairing in your OS's Bluetooth settings.
  On the LCD-4, hold the pairing hint on the touchscreen for five seconds
  to clear pairing; its PWR key is a hardware reset.
- **Usage stops updating:** check Accounts for a login problem or retry
  delay. Manual refresh respects the same delay; see [refresh timing](#refresh-timing).
  Settings links to the log file.

If you used a bash or Python daemon, follow the
[replacement steps](daemon-parity.md#replacing-a-legacy-daemon).
