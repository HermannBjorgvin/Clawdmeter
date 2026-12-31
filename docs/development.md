# Development

Run commands from the repository root unless shown otherwise.

## Build from source

Each firmware family has one PlatformIO environment. Choose `shared_esp32`,
`shared_esp32s3` or `shared_esp32c6` (`shared_esp32s3_quad` for an S3 with
quad PSRAM) and the exact board ID from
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

For a complete test package, download and extract the **shared-catalog**
artifact from a successful Firmware run. The first command below validates
the assets offline. The second opens Flash with this catalog. Run both
from `desktop/` and set `dist` to the extracted directory.

```bash
dist=/absolute/path/to/shared-catalog
cargo run --locked -p clawdmeter-flash --example flash_local -- "$dist" --verify
cargo run --locked -p clawdmeter-app --bin clawdmeter -- --window flash --manifest "$dist/manifest-v3.json"
```

For Bluetooth testing use a tray built from the same source. Quit the
installed tray first, then run `cargo run --locked -p clawdmeter-app --bin clawdmeter`
in another terminal in `desktop/`. Keep it running through reboot and
confirmation. See [update eligibility](porting/adding-a-board.md#flash-and-bluetooth-updates).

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
form `vMAJOR.MINOR.PATCH` from major 3, with an optional prerelease suffix. It packages
one application per family, USB assets, desktop archives, checksums and
ESP Web Tools manifests. The v3 desktop uses `manifest-v3.json`. Each row
names a shared application, a USB boot prefix for the family and flash size,
and a 4 KiB board preset. Bluetooth sends only the application.

The desktop accepts firmware in its own SemVer major. The board can still
cross from an official 2.9.x installation to v3 through desktop v3. See
[Bluetooth updates](protocol.md#firmware-updates) for the startup checks.

### Legacy firmware during the v3 rollout

The [dedicated firmware source](https://github.com/HermannBjorgvin/Clawdmeter/tree/c95e1093d09cf3b142b9533fa3bacd016a2e20b4)
builds v2.9.2 once. Its 15-second reminder reaches users through stable
v3 releases only. There is no v2.9.2 desktop or separate public tag.
Pre-2.9 desktops read `manifest.json` from the latest release. A v2.8.0
desktop also derives its app download from that version, so point those
users to [Releases](https://github.com/HermannBjorgvin/Clawdmeter/releases/latest)
for the v3 installer. The v2.9 desktop sees the v3 tag first and offers
the desktop upgrade.

For v3.0.0, `tools/ci/package_firmware.py` downloads the pinned Actions
bundle. Each later stable release copies its legacy files from v3.0.0.
The pinned catalog digest covers every original filename and image hash.
The release job stages them after building the shared Web Tools files and
before computing final checksums. Clear `LEGACY_FIRMWARE_TAG` to end legacy
distribution. Keep the on-device fingerprints for future upgrades.

Regenerate the first-boot lookup from the exact distributed files with
`python3 tools/packaging/legacy_boards.py <v2.9.0-dir> <v2.9.1-dir> <v2.9.2-dir>`.
Each directory needs the original `manifest.json`, images and `SHA256SUMS`.
Use the frozen bundle or the v3.0.0 release for the last directory.

See the [porting guide](porting/adding-a-board.md) for the full checklist.
A new board needs a display-name entry in `tools/ci/make_manifest.py` as
well as its registry entry and desktop board assets. Firmware CI builds
four applications, verifies the catalog, exercises the host registry,
runs native tests and captures the simulator. Desktop
CI runs formatting, linting, and workspace tests on Linux, plus core tests
on macOS and Windows.
