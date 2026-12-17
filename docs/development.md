# Development

Run commands from the repository root unless shown otherwise.

## Build from source

Each chip family has one PlatformIO environment. Choose `shared_esp32`,
`shared_esp32s3` or `shared_esp32c6` and the exact board ID from
[board_presets.def](../firmware/src/board_presets.def). For example, for
the Waveshare AMOLED 2.16 with an S3, use the same Python environment as
[firmware CI](../.github/actions/setup-pio/action.yml).

```bash
export PLATFORMIO_BUILD_FLAGS='-DCLAWD_VERSION=\"v3.0.0-dev\"'
pio run -d firmware -e shared_esp32s3
python tools/ci/merge_firmware.py --env shared_esp32s3 --version v3.0.0-dev \
  --usb-preset waveshare_amoled_216
pio test -d firmware -e native
python3 firmware/test/registry/run.py
```

The packaging command prints an esptool command. Check the preset and
replace `PORT` with the device port before running it. This writes the
bootloader, partition table, OTA selection data, application and preset,
leaving NVS settings and Bluetooth bonds intact. Direct PlatformIO upload
cannot select the board or install its layout. For normal installations,
use Flash in the desktop app.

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
form `vMAJOR.MINOR.PATCH`, with an optional prerelease suffix. It packages
one application per chip, USB assets, desktop archives, checksums and
ESP Web Tools manifests. The v3 desktop uses `manifest-v3.json`. Each row
names a shared application, a USB boot prefix for the chip and flash size,
and a 4 KiB board preset. Bluetooth sends only the application.

The desktop accepts firmware in its own SemVer major. The board can still
cross from an official 2.9.x installation to v3 through desktop v3. See
[Bluetooth updates](protocol.md#firmware-updates) for the startup checks.
Regenerate `firmware/src/legacy_boards.def` with
`python3 tools/packaging/legacy_boards.py <v2.9.0-dir> <v2.9.1-dir>` using
the downloaded release assets, including the manifests and checksum files.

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
