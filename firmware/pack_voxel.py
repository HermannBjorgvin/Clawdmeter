"""Makes the Voxel World's data before the firmware is built.

Its sources are readable and in tools/voxel/: what he can do (acts.py), the
props (props.py), the town (town/) and his frames (art/clawd/). tools/voxel/gen.py
packs them, and this has it write world_data.h, world_town_data.h and the two
.inc files that src/voxel/world_data.c and world_town_data.c include, into the
build folder. Nothing happens if no source has changed. Needs nothing but Python.
"""

import hashlib
import subprocess
import sys
from pathlib import Path

MADE = ("world_data.h", "world_data.inc", "world_town_data.h", "world_town_data.inc")


def sources(root):
    """everything gen.py may read. One file too many only costs a run of it"""
    tools = root / "tools/voxel"
    found = [root / "firmware/pack_clawd.py", *(root / "firmware/art/clawd").glob("*.txt")]
    for folder in (tools, *(f for f in tools.iterdir() if f.is_dir() and f.name not in ("build", "__pycache__"))):
        found += [f for f in folder.iterdir() if f.suffix in (".py", ".json", ".txt")]
    return sorted(found)


def make(root, out, python=sys.executable):
    """the data of the copy of the repository in root, into the folder out"""
    root, out = Path(root).resolve(), Path(out)
    sha = hashlib.sha256()
    for f in sources(root):
        data = f.read_bytes()
        sha.update(b"%s %d " % (f.relative_to(root).as_posix().encode(), len(data)) + data)
    stamp = out / "world_data.stamp"
    if stamp.is_file() and stamp.read_text() == sha.hexdigest() and all((out / f).is_file() for f in MADE):
        return out
    r = subprocess.run([python, "-B", str(root / "tools/voxel/gen.py"), "--out", str(out)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if r.returncode:
        raise RuntimeError("tools/voxel/gen.py can't make the Voxel World's data:\n" + r.stdout.decode("utf-8", "replace"))
    stamp.write_text(sha.hexdigest())
    return out


try:
    Import("env")                      # PlatformIO: a pre: script of every environment
except NameError:
    pass
else:
    generated = Path(env.subst("$BUILD_DIR")) / "generated"
    make(Path(env.subst("$PROJECT_DIR")).parent, generated, env.subst("$PYTHONEXE"))
    env.Append(CPPPATH=[str(generated)])
