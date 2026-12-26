#!/usr/bin/env python3
"""Optionally stage dedicated v2 firmware alongside the current release catalog."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


# The first stable v3 release hosts the frozen legacy files for all later
# releases. Rebuilding v2.9.2 would invalidate the on-device fingerprint map.
LEGACY_RUN = "50136019152"
LEGACY_MANIFEST_SHA256 = "fd50f0415e5214889a144418575c93468bd9de7770f0a2345dc219470eb88ce3"
FIRST_SHARED_RELEASE = "v3.0.0"


def copy_legacy(source: Path, dist: Path, tag: str) -> None:
    catalog = source / "manifest.json"
    lines = (source / "SHA256SUMS").read_text().splitlines()
    sums = {name: digest for digest, name in (line.split(maxsplit=1) for line in lines)}
    digest = hashlib.sha256(catalog.read_bytes()).hexdigest()
    if digest != LEGACY_MANIFEST_SHA256 or digest != sums.get(catalog.name):
        raise ValueError("legacy manifest checksum mismatch")
    manifest = json.loads(catalog.read_bytes())
    if manifest["version"] != tag or manifest["schema"] != 1 or not manifest["boards"]:
        raise ValueError(f"expected a nonempty v2 catalog for {tag}")

    files = [catalog]
    for board in manifest["boards"]:
        env = board["env"]
        name = board["file"]
        if (not re.fullmatch(r"[a-zA-Z0-9_-]+", env) or env.startswith("diy_")
                or name != f"{env}-{tag}.bin"):
            raise ValueError(f"unexpected legacy board image: {name}")
        image = source / name
        digest = hashlib.sha256(image.read_bytes()).hexdigest()
        if digest != board["sha256"] or digest != sums.get(name):
            raise ValueError(f"legacy image checksum mismatch: {name}")
        files.append(image)

    for path in files:
        # Exclusive creation also refuses duplicate entries in the manifest.
        with path.open("rb") as src, (dist / path.name).open("xb") as dest:
            shutil.copyfileobj(src, dest)


def catalog_name(version: str) -> str:
    match = re.fullmatch(r"v([1-9]\d*)\.\d+\.\d+(?:-[0-9A-Za-z.]+)?", version)
    if not match or int(match[1]) < 3:
        raise ValueError("shared firmware requires a v3 or later release tag")
    return f"manifest-v{match[1]}.json"


def package(dist: Path, version: str, legacy_tag: str) -> None:
    current = json.loads((dist / catalog_name(version)).read_bytes())
    if current["version"] != version or current["schema"] != 2 or not current["boards"]:
        raise ValueError(f"expected a nonempty shared catalog for {version}")
    if not legacy_tag or "-" in version:
        return
    if legacy_tag != "v2.9.2":
        raise ValueError("expected the final v2.9.2 firmware")

    with tempfile.TemporaryDirectory() as tmp:
        if version == FIRST_SHARED_RELEASE:
            subprocess.run([
                "gh", "run", "download", LEGACY_RUN, "--name", f"legacy-{legacy_tag}", "--dir", tmp,
            ], check=True)
        else:
            subprocess.run([
                "gh", "release", "download", FIRST_SHARED_RELEASE, "--dir", tmp,
                "--pattern", "manifest.json", "--pattern", "SHA256SUMS",
                "--pattern", f"*-{legacy_tag}.bin",
            ], check=True)
        copy_legacy(Path(tmp), dist, legacy_tag)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dist", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--legacy-tag", default="")
    args = parser.parse_args()
    package(args.dist, args.version, args.legacy_tag)
