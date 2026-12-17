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
        self.current = json.dumps(dict(schema=2, version="v3.0.0", boards=[{"env": "stock"}]))
        (self.dist / "manifest-v3.json").write_text(self.current)

    def test_never_publish_shared_assets_as_v2(self):
        with self.assertRaisesRegex(ValueError, "v3"):
            package_firmware.package(self.dist, "v2.9.1", "v2.9.1")
        self.assertFalse((self.dist / "manifest.json").exists())

    def test_no_legacy_download_after_retirement(self):
        with patch("package_firmware.subprocess.run") as download:
            package_firmware.package(self.dist, "v3.0.0", "")
            download.assert_not_called()
        self.assertEqual([p.name for p in self.dist.iterdir()], ["manifest-v3.json"])

    def download(self, cmd, *, check):
        self.assertTrue(check)
        self.assertEqual(cmd[:4], ["gh", "release", "download", "v2.9.1"])
        src = Path(cmd[cmd.index("--dir") + 1])
        image = src / "board-v2.9.1.bin"
        image.write_bytes(b"old")
        board = dict(env="board", file=image.name, sha256=hashlib.sha256(b"old").hexdigest())
        (src / "manifest.json").write_text(json.dumps(dict(schema=1, version="v2.9.1", boards=[board])))
        (src / "other.bin").write_bytes(b"unrelated")
        (src / "SHA256SUMS").write_text("".join(
            f"{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.name}\n" for p in src.iterdir()
        ))
        return src

    def test_legacy_and_current_catalogs_do_not_mix(self):
        with patch("package_firmware.subprocess.run", side_effect=self.download):
            package_firmware.package(self.dist, "v3.0.0", "v2.9.1")
        self.assertEqual({p.name for p in self.dist.iterdir()},
                         {"manifest-v3.json", "manifest.json", "board-v2.9.1.bin"})
        self.assertEqual((self.dist / "manifest-v3.json").read_text(), self.current)
        self.assertEqual(json.loads((self.dist / "manifest.json").read_text())["version"], "v2.9.1")
        self.assertEqual((self.dist / "board-v2.9.1.bin").read_bytes(), b"old")

    def test_corrupt_image_stops_publication(self):
        def corrupt(cmd, *, check):
            src = self.download(cmd, check=check)
            (src / "board-v2.9.1.bin").write_bytes(b"wrong")
        with patch("package_firmware.subprocess.run", side_effect=corrupt):
            with self.assertRaisesRegex(ValueError, "checksum"):
                package_firmware.package(self.dist, "v3.0.0", "v2.9.1")
        self.assertFalse((self.dist / "manifest.json").exists())
