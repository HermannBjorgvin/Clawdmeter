# Development

Run commands from the repository root unless shown otherwise.

## Build from source

Firmware uses PlatformIO. Select the environment for your board:

```bash
pio run -d firmware -e waveshare_amoled_216
pio run -d firmware -e waveshare_amoled_216 -t upload --upload-port /dev/ttyACM0
pio test -d firmware -e native
```

Environments are listed in `firmware/platformio.ini`. macOS ports use
`/dev/cu.usbmodem*`; Windows ports use `COMn`. A bare `pio run -d firmware`
builds the default hardware environments and simulator.

If a build fails on a framework header that exists, such as
`SD.cpp: fatal error: ff.h`, an env with `lib_ignore` has left the shared
framework package edited (a metadata scan, which the VS Code extension runs
whenever it loads such an env, applies the edit without undoing it). Run
`python3 tools/ci/restore_pio_build_scripts.py` before building the failing
env; the next scan of a `lib_ignore` env edits it again.

The desktop app uses Rust 1.90 or newer. Install the Linux packages listed
in [the build dependency action](../.github/actions/linux-desktop-deps/action.yml), then:

```bash
cd desktop
cargo run -p clawdmeter-app --release
cargo test --workspace
```

The workspace separates usage/configuration (`clawdmeter-core`), Bluetooth
(`clawdmeter-ble`), firmware downloads and flashing (`clawdmeter-flash`), and
the tray, GPUI window, and hook integration (`clawdmeter-app`).

## Simulator and releases

Use the [firmware simulator](simulator.md) to review layouts and Clawd's
behavior without hardware. See [font generation](fonts.md) for font builds.
Desktop reference images are in
[desktop/docs/screenshots](../desktop/docs/screenshots/).

The [release workflow](../.github/workflows/release.yml) accepts tags in the
form `vMAJOR.MINOR.PATCH`, with an optional prerelease suffix. It builds
merged board images for address `0x0`, desktop archives, checksums, a
firmware manifest for the app, and ESP Web Tools manifests. Tags with a
hyphen publish prereleases, which the normal update check ignores.

The desktop can install firmware from the same SemVer major over USB or
Bluetooth. The target version must match its release tag. An OTA-capable
v2.9.0 board can take v3 firmware over Bluetooth from desktop v3 if the
board ID, installed partition layout and update protocol remain compatible.
Do not replace its image with one that requires an unprovisioned profile.
Keep minor and patch updates installable by earlier desktops in that major.
In particular, only list images that can boot with the recorded board ID
and existing flash layout in `boards`. Images requiring extra setup or a
stored profile need a separate list that older installers ignore.

Through v2 the published catalog is `manifest.json`. From v3, release
packaging names it `manifest-v3.json`, `manifest-v4.json`, and so on.
Before the first v3 release, set `LEGACY_FIRMWARE_TAG` in the publish job
to the final dedicated 2.x tag. Also bump the development fallback in
`clawdmeter-flash/src/release.rs` (`installer_version`) on a major change.

Pre-2.9 desktops read only `manifest.json` on the latest release. The
publish job carries that file and its verified firmware images forward
from the pinned tag. It keeps their original filenames and version.
The v2.9 app checks the release tag first and offers the desktop upgrade.
Set `LEGACY_FIRMWARE_TAG` to `""` to stop including the legacy set.
The job always builds current Web Tools files before staging the legacy
images and computes the release checksums afterwards.

See the [porting guide](porting/adding-a-board.md) for the full checklist.
A new board needs a display-name entry in `tools/ci/make_manifest.py` as
well as its firmware environment and desktop board assets. Firmware CI
builds the boards, runs native tests, and captures the simulator. Desktop
CI runs formatting, linting, and workspace tests on Linux, plus core tests
on macOS and Windows.
