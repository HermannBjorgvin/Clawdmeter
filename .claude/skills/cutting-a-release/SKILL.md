---
name: cutting-a-release
description: Prepares and publishes a Clawdmeter release - version tags (vX.Y.Z, -rc prereleases), what release.yml builds (shared applications, USB presets, current and legacy catalogs, ESP Web Tools manifests, desktop archives, dmg/msi/deb/AppImage, SHA256SUMS), and the local packaging and icon checks to run first. Use when asked to cut, tag or publish a release or release candidate, check a release is ready, or debug the release workflow or packaging.
---

# Cutting a release

Pushing a tag publishes a GitHub Release that users' apps see. Never push a
tag without the owner's explicit go-ahead for that exact tag.

## Tags

`vMAJOR.MINOR.PATCH`, with an optional prerelease suffix (`v3.1.0-rc.1`). Shared
firmware requires major version 3 or higher. Tags with a hyphen publish as prereleases,
which the desktop app's update check skips. See existing tags with
`git tag --sort=-creatordate | head`.

## Before tagging

```
Release checks:
- [ ] main is green: firmware.yml and desktop.yml passed on the commit
- [ ] Every board_presets.def entry has a DISPLAY_NAMES entry in tools/ci/make_manifest.py
- [ ] python3 tools/packaging/make_icons.py --check   (icons match the firmware art)
- [ ] python3 tools/packaging/make_dmg_background.py --check   (the disk image's picture and layout match its script)
- [ ] python3 -m unittest discover -s tools/ci/tests
- [ ] Verify three application hashes and a distinct USB preset per board in manifest-v3.json
- [ ] Check the pinned v2.9.1 manifest.json and its 35 dedicated images stay separate
- [ ] Confirm hardware coverage for USB setup and eligible Bluetooth upgrades, including rollback
- [ ] Packaging changed? Run the local checks below
- [ ] .github/ changed? actionlint (+ shellcheck) passes
```

Local packaging checks (Linux), after `cargo build -p clawdmeter-app --release`
in `desktop/`:

```bash
(cd desktop && cargo deb -p clawdmeter-app --no-build)        # needs cargo-deb
tools/packaging/appimage.sh desktop/target/release/clawdmeter /tmp/clawdmeter.AppImage /tmp/appimage-work
```

For local firmware packaging, use the Python environment from
`.github/actions/setup-pio` and a fresh output directory. The generated
catalog can be used with the desktop's local flasher. A bare PlatformIO
upload does not provision the USB preset.

```bash
set -e
tag=v3.0.0
dist=$(mktemp -d)
export PLATFORMIO_BUILD_FLAGS="-DCLAWD_VERSION=\\\"${tag}\\\""
for family in shared_esp32 shared_esp32s3 shared_esp32c6; do
    pio run -d firmware -e "$family"
    python tools/ci/merge_firmware.py --env "$family" --version "$tag" --out-dir "$dist"
done
python tools/ci/make_manifest.py --dist "$dist" --version "$tag"
python tools/ci/make_webtools_manifest.py --dist "$dist"
echo "$dist"
```

## What release.yml builds

The release workflow publishes the following assets.

- `shared_<chip>-<tag>.bin` holds one raw application per chip, built with
  `CLAWD_VERSION` set to the tag. All presets in a family share that file.
- `manifest-v3.json` (schema 2) identifies each preset, its application at
  `0x10000`, a USB boot prefix for its chip and flash layout, and a 4 KiB
  preset sector. Each asset has an offset, size and SHA-256 digest.
- `webtools-<env>.json` installs a stock board with the same application
  and preset. Two boot prefix segments leave NVS untouched on updates.
  Custom wiring needs the desktop USB configuration step.
- `manifest.json` (schema 1) and its dedicated images come from the pinned
  `LEGACY_FIRMWARE_TAG`. `tools/ci/package_firmware.py` checks their
  original hashes before copying them alongside the current catalog.
- Desktop archives built with `CLAWDMETER_VERSION=${tag#v}`: Linux binary,
  macOS universal `Clawdmeter.app` (ad-hoc signed, `NSBluetoothAlwaysUsageDescription`
  + `LSUIElement`), Windows exe.
- Installers: `.dmg` (`tools/packaging/dmg.sh`: hdiutil, with the window
  layout and picture from `tools/packaging/macos/`), per-user `.msi` from
  `tools/packaging/wix/clawdmeter.wxs` (WiX 5), `.deb` from
  `[package.metadata.deb]` in `desktop/crates/clawdmeter-app/Cargo.toml`,
  `.AppImage` from `tools/packaging/appimage.sh` on ubuntu-22.04 (host
  Vulkan/Wayland/D-Bus, nothing GPU-side bundled).
- `SHA256SUMS`.

Nothing is signed beyond the ad-hoc macOS signature. MSI versions are
numeric, so `v1.2.0-rc.1` installs as `1.2.0`.

Packaging assets live in `tools/packaging/`: icons (PNG/ICO/ICNS rendered
from the official idle Clawd by `make_icons.py`, committed; the release fails
if they drift from the firmware art) and `linux/clawdmeter.desktop`
(app_id `clawdmeter`).

The disk image's window (`tools/packaging/macos/`): `dmg-background.png` and
`@2x`, drawn by `make_dmg_background.py`, and `dmg-DS_Store`, Finder's layout
(window size, icon positions, the picture's path), which `dmg.sh` copies in as
`.DS_Store`. The layout names the volume (`Clawdmeter`), `Clawdmeter.app` and
`.background/background.tiff`, so those can't change without it. After
changing a size or position in the script, rerun it and then
`tools/packaging/make_dmg_layout.sh` on a Mac (it has Finder lay out a scratch
volume), commit all three files, then build an image and open it:

```bash
tools/packaging/dmg.sh <signed Clawdmeter.app> /tmp/clawdmeter.dmg && open /tmp/clawdmeter.dmg
```

`release.yml` runs only on tags, so that local build is the only test of the
image before a release.

## Nix

`flake.nix` (Linux only) builds the app with `nix build .#clawdmeter`
(Vulkan/Wayland added to the rpath rather than wrapped, because the app
writes its own path into hooks and autostart). Bump inputs with
`nix flake update`.
