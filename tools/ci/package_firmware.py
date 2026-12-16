#!/usr/bin/env python3
"""Name the current release catalog and optionally carry a dedicated v2 set."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile


def copy_legacy(source: Path, dist: Path, tag: str) -> None:
    catalog = source / "manifest.json"
    lines = (source / "SHA256SUMS").read_text().splitlines()
    sums = {name: digest for digest, name in (line.split(maxsplit=1) for line in lines)}
    if hashlib.sha256(catalog.read_bytes()).hexdigest() != sums.get(catalog.name):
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


def package(dist: Path, version: str, legacy_tag: str) -> None:
    major = int(version.removeprefix("v").split(".", 1)[0])
    if major < 3:
        return
    (dist / "manifest.json").rename(dist / f"manifest-v{major}.json")
    if not legacy_tag:
        return
    if not re.fullmatch(r"v2\.\d+\.\d+", legacy_tag):
        raise ValueError("legacy tag must name a stable v2 release")

    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([
            "gh", "release", "download", legacy_tag, "--dir", tmp,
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
