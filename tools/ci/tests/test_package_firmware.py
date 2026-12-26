"""Firmware assets visible to each generation of desktop installer."""

import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import package_firmware  # noqa: E402


class PackageTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.dist = Path(tmp.name)
        self.current("v3.0.0")
        self.image = "board-v2.9.2.bin"
        board = dict(env="board", file=self.image, sha256=hashlib.sha256(b"old").hexdigest())
        self.catalog = json.dumps(dict(schema=1, version="v2.9.2", boards=[board])).encode()
        pin = hashlib.sha256(self.catalog).hexdigest()
        self.enterContext(patch.object(package_firmware, "LEGACY_MANIFEST_SHA256", pin))

    def current(self, version):
        data = dict(schema=2, version=version, boards=[{"env": "stock"}])
        (self.dist / "manifest-v3.json").write_text(json.dumps(data))

    def test_never_publish_shared_assets_as_v2(self):
        with self.assertRaisesRegex(ValueError, "v3"):
            package_firmware.package(self.dist, "v2.9.1", "v2.9.2")
        self.assertFalse((self.dist / "manifest.json").exists())

    def test_no_download_after_retirement_or_for_prereleases(self):
        for version, legacy in [("v3.0.0", ""), ("v3.0.0-rc.1", "v2.9.2")]:
            self.current(version)
            with patch("package_firmware.subprocess.run") as download:
                package_firmware.package(self.dist, version, legacy)
                download.assert_not_called()
            self.assertEqual([p.name for p in self.dist.iterdir()], ["manifest-v3.json"])

    def download(self, cmd, *, check):
        self.assertTrue(check)
        src = Path(cmd[cmd.index("--dir") + 1])
        (src / self.image).write_bytes(b"old")
        (src / "manifest.json").write_bytes(self.catalog)
        (src / "other.bin").write_bytes(b"unrelated")
        (src / "SHA256SUMS").write_text("".join(
            f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in src.iterdir()
        ))
        return src

    def package(self, version):
        self.current(version)
        shared = (self.dist / "manifest-v3.json").read_bytes()
        with patch("package_firmware.subprocess.run", side_effect=self.download) as download:
            package_firmware.package(self.dist, version, "v2.9.2")
        self.assertEqual({p.name for p in self.dist.iterdir()}, {"manifest-v3.json", "manifest.json", self.image})
        self.assertEqual((self.dist / "manifest-v3.json").read_bytes(), shared)
        self.assertEqual((self.dist / "manifest.json").read_bytes(), self.catalog)
        self.assertEqual((self.dist / self.image).read_bytes(), b"old")
        return download.call_args.args[0]

    def test_first_release_uses_frozen_artifact(self):
        cmd = self.package("v3.0.0")
        self.assertEqual(cmd[:6], ["gh", "run", "download", package_firmware.LEGACY_RUN, "--name", "legacy-v2.9.2"])

    def test_later_release_uses_permanent_assets(self):
        cmd = self.package("v3.0.1")
        self.assertEqual(cmd[:4], ["gh", "release", "download", "v3.0.0"])
        self.assertIn("*-v2.9.2.bin", cmd)

    def test_rebuilt_manifest_with_matching_checksums_is_rejected(self):
        self.catalog += b"\n"
        with patch("package_firmware.subprocess.run", side_effect=self.download):
            with self.assertRaisesRegex(ValueError, "manifest checksum"):
                package_firmware.package(self.dist, "v3.0.0", "v2.9.2")
        self.assertFalse((self.dist / "manifest.json").exists())

    def test_corrupt_image_stops_publication(self):
        def corrupt(cmd, *, check):
            src = self.download(cmd, check=check)
            (src / self.image).write_bytes(b"wrong")
        with patch("package_firmware.subprocess.run", side_effect=corrupt):
            with self.assertRaisesRegex(ValueError, "checksum"):
                package_firmware.package(self.dist, "v3.0.0", "v2.9.2")
        self.assertFalse((self.dist / "manifest.json").exists())
