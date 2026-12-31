"""Unit tests for the release tooling in tools/ci/. Stdlib only:

    python3 -m unittest discover -s tools/ci/tests -v
"""

import hashlib
import json
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

CI = Path(__file__).resolve().parents[1]
REPO = CI.parents[1]
sys.path.insert(0, str(CI))

import make_manifest  # noqa: E402
import hardware_envs  # noqa: E402
import make_webtools_manifest  # noqa: E402
import merge_firmware  # noqa: E402
import restore_pio_build_scripts  # noqa: E402


def run(script: str, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(CI / script), *args],
                          capture_output=True, text=True)


class RestorePioBuildScriptsTest(unittest.TestCase):
    def test_backup_replaces_the_edited_build_script(self):
        with tempfile.TemporaryDirectory() as d:
            mcu = Path(d) / "framework-arduinoespressif32-libs" / "esp32"
            mcu.mkdir(parents=True)
            (mcu / "pioarduino-build.py").write_text("edited")
            (mcu / "pioarduino-build.py.esp32").write_text("original")
            self.assertEqual(restore_pio_build_scripts.restore(Path(d)),
                             [mcu / "pioarduino-build.py"])
            self.assertEqual((mcu / "pioarduino-build.py").read_text(), "original")
            self.assertFalse((mcu / "pioarduino-build.py.esp32").exists())

    def test_a_second_installed_version_is_restored_too(self):
        with tempfile.TemporaryDirectory() as d:
            mcu = Path(d) / "framework-arduinoespressif32-libs@5.5.4" / "esp32"
            mcu.mkdir(parents=True)
            (mcu / "pioarduino-build.py").write_text("edited")
            (mcu / "pioarduino-build.py.esp32").write_text("original")
            self.assertEqual(restore_pio_build_scripts.restore(Path(d)),
                             [mcu / "pioarduino-build.py"])
            self.assertEqual((mcu / "pioarduino-build.py").read_text(), "original")

    def test_only_the_platforms_backup_name_counts(self):
        with tempfile.TemporaryDirectory() as d:
            mcu = Path(d) / "framework-arduinoespressif32-libs" / "esp32s3"
            mcu.mkdir(parents=True)
            (mcu / "pioarduino-build.py").write_text("original")
            (mcu / "pioarduino-build.py.bak").write_text("someone's copy")
            self.assertEqual(restore_pio_build_scripts.restore(Path(d)), [])
            self.assertEqual((mcu / "pioarduino-build.py").read_text(), "original")
            self.assertTrue((mcu / "pioarduino-build.py.bak").exists())

    def test_untouched_packages_are_left_alone(self):
        with tempfile.TemporaryDirectory() as d:
            mcu = Path(d) / "framework-arduinoespressif32-libs" / "esp32s3"
            mcu.mkdir(parents=True)
            (mcu / "pioarduino-build.py").write_text("original")
            self.assertEqual(restore_pio_build_scripts.restore(Path(d)), [])
            self.assertEqual((mcu / "pioarduino-build.py").read_text(), "original")
            self.assertEqual(restore_pio_build_scripts.restore(Path(d) / "missing"), [])


class HardwareEnvsTest(unittest.TestCase):
    def test_four_builds_cover_every_preset(self):
        cp = hardware_envs.read_ini(hardware_envs.DEFAULT_INI)
        matrix = json.loads(run("hardware_envs.py", "--matrix").stdout)
        self.assertEqual({row["env"]: row["board"] for row in matrix}, {
            "shared_esp32": "esp32dev",
            "shared_esp32s3": "esp32-s3-devkitc-1",
            "shared_esp32s3_quad": "esp32-s3-devkitc-1",
            "shared_esp32c6": "esp32-c6-devkitc-1",
        })
        self.assertEqual(len(matrix), 4)
        boards = hardware_envs.presets()
        self.assertEqual(set(boards), set(make_manifest.DISPLAY_NAMES))
        self.assertEqual(len(boards), 37)
        self.assertEqual({family for family, _ in boards.values()}, set(merge_firmware.CHIP_IDS))
        for env in boards:
            folder = "diy_esp32" if env.startswith("diy_") else env
            self.assertTrue((REPO / "firmware/src/boards" / folder).is_dir(), env)
        for chip in ("esp32", "esp32s3", "esp32c6"):
            self.assertEqual(boards[f"diy_{chip}"], (chip, 4))
        self.assertEqual(boards["m5stack_cores3"], ("esp32s3_quad", 16))

    def test_native_envs_are_excluded_from_the_hardware_matrix(self):
        ini = ("[env:board_a]\nplatform = https://x/p.zip ; comment\nboard = esp32-s3-devkitc-1\n\n"
               "[env:sim]\nplatform = native\n\n"
               "[env:test_native]\nplatform = native\n")
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "platformio.ini"
            p.write_text(ini)
            self.assertEqual(json.loads(run("hardware_envs.py", "--ini", str(p)).stdout),
                             ["board_a"])
            self.assertEqual(json.loads(run("hardware_envs.py", "--ini", str(p), "--native").stdout),
                             ["sim", "test_native"])
            self.assertEqual(json.loads(run("hardware_envs.py", "--ini", str(p), "--matrix").stdout),
                             [{"env": "board_a", "board": "esp32-s3-devkitc-1"}])


def fake_app(family, length=4096):
    data = bytearray(length - 32)
    data[0] = 0xE9
    struct.pack_into("<H", data, 12, merge_firmware.CHIP_IDS[family])
    data[23] = 1
    ids = b"".join(env.encode() + b"\0" for env, (owner, _) in hardware_envs.presets().items()
                   if owner == family)
    ids += f"CM-SHARED-1:{family}\0".encode()
    data[24:24 + len(ids)] = ids
    return bytes(data) + hashlib.sha256(data).digest()


def fake_prefix(factory, family, mb, generator):
    # Only the partition generator and esptool are external to these tests.
    data = bytearray(b"\xff" * 0x10000)
    data[0] = list(merge_firmware.CHIP_IDS).index(family)
    data[1] = mb
    struct.pack_into("<HBBII16sI", data, 0x8000, 0x50AA, 1, 2, 0x9000, 0x5000, b"nvs", 0)
    return bytes(data)


class SharedCatalogTest(unittest.TestCase):
    version = "v3.0.0"

    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        build = Path(tmp.name)
        self.dist = build / "dist"
        with patch("merge_firmware.boot_prefix", side_effect=fake_prefix), patch("builtins.print"):
            for family in merge_firmware.CHIP_IDS:
                app = fake_app(family)
                (build / "firmware.bin").write_bytes(app)
                (build / "firmware.factory.bin").write_bytes(bytes(65536) + app)
                merge_firmware.package_family(family, self.version, build, self.dist, Path("unused"))

    def catalog(self):
        result = run("make_manifest.py", "--version", self.version, "--dist", str(self.dist))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertFalse((self.dist / "manifest.json").exists())
        manifest = json.loads((self.dist / "manifest-v3.json").read_text())
        self.assertEqual((manifest["version"], manifest["schema"]), (self.version, 2))
        return manifest["boards"]

    def test_four_raw_apps_and_one_profile_per_board(self):
        boards = self.catalog()
        self.assertCountEqual([b["env"] for b in boards], hardware_envs.presets().keys())
        self.assertEqual(len({b["sha256"] for b in boards}), 4)
        self.assertEqual(len(list(self.dist.glob("shared_*.bin"))), 4)
        self.assertEqual(len(list(self.dist.glob("boot_*.bin"))), 10)
        self.assertEqual(len(list(self.dist.glob("preset_*.bin"))), 37)
        offsets = {"4MB": 0x310000, "8MB": 0x670000, "16MB": 0xC90000, "32MB": 0x1910000}
        for b in boards:
            env = b["env"]
            family, _ = hardware_envs.presets()[env]
            self.assertEqual(b["chip"], family.removesuffix("_quad"))
            prefix, profile = b["usb"]
            self.assertEqual(b["file"], f"shared_{family}-{self.version}.bin")
            self.assertEqual(b["offset"], 65536)
            self.assertEqual((self.dist / b["file"]).read_bytes(), fake_app(family))
            self.assertEqual((prefix["offset"], prefix["size"]), (0, 65536))
            self.assertEqual((profile["offset"], profile["size"]), (offsets[b["flash_size"]], 4096))
            body = f"CM-PROFILE-1\n{env}\n".encode().ljust(64, b"\0")
            self.assertEqual((self.dist / profile["file"]).read_bytes(),
                             body + hashlib.sha256(body).digest() + b"\xff" * 4000)
            for asset in (b, prefix, profile):
                data = (self.dist / asset["file"]).read_bytes()
                self.assertEqual(len(data), asset["size"])
                self.assertEqual(hashlib.sha256(data).hexdigest(), asset["sha256"])

    def test_browser_installs_stock_only_and_skips_nvs(self):
        boards = self.catalog()
        result = run("make_webtools_manifest.py", "--dist", str(self.dist))
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(len(list(self.dist.glob("webtools-*.json"))), 34)
        # The 4 MiB S3 layout is DIY only, so just nine prefixes need splitting.
        self.assertEqual(len(list(self.dist.glob("*.part*.bin"))), 18)
        for b in boards:
            path = self.dist / f"webtools-{b['env']}.json"
            if b["env"].startswith("diy_"):
                self.assertFalse(path.exists())
                continue
            [build] = json.loads(path.read_text())["builds"]
            prefix, profile = b["usb"]
            data = (self.dist / prefix["file"]).read_bytes()
            parts = build["parts"]
            self.assertEqual([p["offset"] for p in parts], [0, 0xE000, 65536, profile["offset"]])
            self.assertEqual((self.dist / parts[0]["path"]).read_bytes(), data[:0x9000])
            self.assertEqual((self.dist / parts[1]["path"]).read_bytes(), data[0xE000:])
            self.assertEqual([p["path"] for p in parts[2:]], [b["file"], profile["file"]])

    def test_browser_refuses_a_prefix_with_missing_nvs(self):
        name = "boot_esp32_4MB-v3.0.0.bin"
        (self.dist / name).write_bytes(bytes(65536))
        with self.assertRaisesRegex(ValueError, "NVS"):
            make_webtools_manifest.split_image(self.dist, name, 0)

    def test_fail_closed_on_extra_corrupt_or_missing_assets(self):
        extra = self.dist / "dedicated.bin"
        extra.write_bytes(b"stale")
        with self.assertRaisesRegex(ValueError, "unexpected binaries"):
            make_manifest.write_manifest(self.dist, self.version)
        extra.unlink()
        app = self.dist / f"shared_esp32-{self.version}.bin"
        app.write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "sha256"):
            make_manifest.write_manifest(self.dist, self.version)
        app.unlink()
        with self.assertRaises(FileNotFoundError):
            make_manifest.write_manifest(self.dist, self.version)

    def test_reject_swapped_profiles_even_with_updated_sidecar(self):
        path = self.dist / f"shared_esp32-{self.version}.json"
        hashes = json.loads(path.read_text())
        name = f"preset_m5stack_fire-{self.version}.bin"
        swapped = merge_firmware.profile_data("m5stack_core2")
        (self.dist / name).write_bytes(swapped)
        hashes[name] = hashlib.sha256(swapped).hexdigest()
        path.write_text(json.dumps(hashes))
        with self.assertRaisesRegex(ValueError, "USB assets"):
            make_manifest.write_manifest(self.dist, self.version)


class LayoutTest(unittest.TestCase):
    def test_v2_slot_and_data_offsets_survive_usb_provisioning(self):
        for mb, slot, profile, remaining in [
            (4, 0x300000, 0x310000, 0xDF000),
            (8, 0x330000, 0x670000, 0x17F000),
            (16, 0x640000, 0xC90000, 0x35F000),
            (32, 0xC80000, 0x1910000, 0x6BF000),
        ]:
            lines = merge_firmware.partition_csv(mb).splitlines()
            self.assertEqual(lines[:3], [
                "nvs, data, nvs, 0x9000, 0x5000",
                "otadata, data, ota, 0xe000, 0x2000",
                f"app0, app, ota_0, 0x10000, {slot:#x}",
            ])
            if mb != 4:
                self.assertEqual(lines[3], f"app1, app, ota_1, {0x10000 + slot:#x}, {slot:#x}")
            self.assertEqual(len(lines), 6 if mb == 4 else 7)
            self.assertEqual(lines[-3:], [
                f"cm_profile, 0x40, 0x00, {profile:#x}, 0x1000",
                f"spiffs, data, spiffs, {profile + 0x1000:#x}, {remaining:#x}",
                f"coredump, data, coredump, {(mb << 20) - 0x10000:#x}, 0x10000",
            ])


class ApplicationTest(unittest.TestCase):
    def test_smallest_layout_limits_every_shared_app(self):
        for family in merge_firmware.CHIP_IDS:
            merge_firmware.check_app(fake_app(family, 0x300000), family, 4)
            with self.assertRaisesRegex(ValueError, "exceeds"):
                merge_firmware.check_app(fake_app(family, 0x300001), family, 4)

    def test_wrong_marker_and_missing_id_fail_even_with_valid_digest(self):
        for field, reason in [(b"CM-SHARED-1:esp32", "marker"), (b"m5stack_core2", "preset ID")]:
            data = fake_app("esp32")[:-32].replace(field, b"-" * len(field))
            with self.assertRaisesRegex(ValueError, reason):
                merge_firmware.check_app(data + hashlib.sha256(data).digest(), "esp32", 4)

    def test_wrong_chip_and_corrupt_digest_fail(self):
        with self.assertRaisesRegex(ValueError, "marker"):
            merge_firmware.check_app(fake_app("esp32s3"), "esp32s3_quad", 4)
        app = fake_app("esp32")
        with self.assertRaisesRegex(ValueError, "esp32c6"):
            merge_firmware.check_app(app, "esp32c6", 4)
        with self.assertRaisesRegex(ValueError, "digest"):
            merge_firmware.check_app(app[:-1], "esp32", 4)


if __name__ == "__main__":
    unittest.main()
