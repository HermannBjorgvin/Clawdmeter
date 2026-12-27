"""The renderer of the voxel world on the laptop: compiles the very files the
firmware is made of (firmware/src/voxel/world*.c) into a library and draws with
it. Needs gcc and Pillow."""
import ctypes
import datetime
import calendar
import contextlib
import functools
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from PIL import Image

from clawd import pack_art
from pack_voxel import make as pack_data
from panels import GLASSES

HERE = Path(__file__).resolve().parent
SRC = HERE.parents[1] / "firmware/src"
BUILD = HERE / "build"
ROOT = HERE.parents[1]
CACHE = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "clawdmeter-voxel"
AT_ONCE = ThreadPoolExecutor(os.cpu_count() or 4)
FONTS = ["styrene_12", "styrene_14", "styrene_16", "styrene_18", "styrene_20", "styrene_24", "styrene_28",
         "tiempos_34", "tiempos_44", "tiempos_44_text", "tiempos_56", "mono_18", "mono_20", "mono_24", "mono_32"]        # of world_fonts.c
FAST = ("-O2", "-ffast-math")          # what the board gets (firmware/hardware_profile.py)


class Now(ctypes.Structure):           # VgNow
    _fields_ = [("hour", ctypes.c_float), ("epoch", ctypes.c_uint32), ("used", ctypes.c_int16 * 2), ("fable", ctypes.c_int16), ("pace", ctypes.c_float * 2),
                ("level", ctypes.c_uint8 * 2), ("none", ctypes.c_uint8), ("stale", ctypes.c_uint8), ("clock", ctypes.c_char * 10),
                ("word", ctypes.c_char * 40), ("name", ctypes.c_uint8), ("plain", ctypes.c_uint8)]


def compiled(command, source):
    """One file as gcc makes it, kept for whoever compiles the same again: another program, another branch.
    CACHE can be deleted at any time."""
    text = subprocess.run([*command, "-E", source], cwd=ROOT, check=True, stdout=subprocess.PIPE).stdout
    key = hashlib.sha256("\0".join([gcc(), *command]).encode() + b"\0" + text).hexdigest()
    kept = CACHE / key[:2] / (key + ".o")
    if not kept.exists():
        kept.parent.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=kept.parent) as folder:
            fresh = Path(folder) / "fresh.o"
            subprocess.check_call([*command, "-ffile-prefix-map=%s=." % ROOT, "-c", "-o", str(fresh), source], cwd=ROOT)
            os.replace(fresh, kept)
    return str(kept)


@functools.cache
def gcc():
    return subprocess.run(["gcc", "-v"], check=True, text=True, stderr=subprocess.PIPE).stderr


def from_here(path):
    """as gcc is told it: the same in every copy of the repository"""
    path = Path(path).resolve()
    return str(path.relative_to(ROOT)) if path.is_relative_to(ROOT) else str(path)


GENERATES = threading.Lock()           # matrix.py compiles a dozen programs at once


def generated():
    """what a build of the firmware makes before it begins"""
    with GENERATES:
        return generated_once()


@functools.cache
def generated_once():
    pack_art(ROOT / "firmware/art/clawd", BUILD / "generated/splash_animations.h")
    return pack_data(ROOT, BUILD / "generated")


def compile_(out, *more, flags=FAST, voxel=SRC / "voxel", sources=(), instead={}):
    """gcc on the renderer in the folder voxel, and on some more files. instead: of the file of that name, this one"""
    BUILD.mkdir(exist_ok=True)
    files = [instead.get(f.name, f) for f in sorted(voxel.glob("world*.c"))] + [SRC / ("font_%s.c" % f) for f in FONTS] + [HERE / s for s in sources]       # a path of its own stays as it is
    out = BUILD / out
    last = ("-lc++" if sys.platform == "darwin" else "-lstdc++", "-lm")
    command = ["gcc", "-Wall", "-Wno-format-truncation", *flags, *more, "-I%s" % from_here(SRC), "-I%s" % from_here(voxel), "-I%s" % from_here(HERE / "stub"), "-I%s" % from_here(generated())]
    objects = list(AT_ONCE.map(lambda f: compiled(command, from_here(f)), files))
    link = [*command, "-o", str(out), *objects, *last]
    note = out.with_name(out.name + ".command")
    if not (out.exists() and note.exists() and note.read_text() == " ".join(link)):
        fresh = out.with_name("%s.%d" % (out.name, os.getpid()))
        subprocess.check_call([str(fresh) if part == str(out) else part for part in link], cwd=ROOT)
        os.replace(fresh, out)              # whoever runs the old one keeps it
        note.write_text(" ".join(link))
    return out


def from_panel(raw, w, h):
    """a picture out of what the panel is sent: RGB565 with the bytes swapped"""
    straight = bytearray(raw)
    straight[0::2], straight[1::2] = raw[1::2], raw[0::2]
    return Image.frombytes("RGB", (w, h), bytes(straight), "raw", "BGR;16")


class World:
    """One glass (panels.py). w["vg_level"] = 2 sets a switch of world.h, w.lib is all of it"""

    LOADED = {}                        # library: the glass it was loaded for

    def __init__(self, glass="round", probe=False, library=None):
        self.glass = g = GLASSES[glass]
        self.w, self.h = g.w, g.h
        library = str(library or compile_("world%s.so" % ("-probe" if probe else ""), "-shared", "-fPIC", sources=["probe.c"] if probe else []))
        if self.LOADED.setdefault(library, g.name) != g.name:          # a board has one glass, and what the renderer knows of it stays: another one gets a copy of its own
            opened, copy = tempfile.mkstemp(suffix=".so")
            os.close(opened)
            shutil.copyfile(library, copy)
            lib = ctypes.CDLL(copy)
            with contextlib.suppress(PermissionError):                 # Windows keeps a file that is loaded
                os.unlink(copy)
        else:
            lib = ctypes.CDLL(library)
        self.lib = lib
        for f in ("vg_time", "vg_begin", "vg_step", "vg_call"):
            getattr(lib, f).argtypes = [ctypes.c_float]
        lib.vg_snow.argtypes = [ctypes.c_float, ctypes.c_float]
        lib.vg_name.restype = ctypes.c_char_p
        if probe:
            lib.probe_hull.restype = ctypes.c_float
        if not lib.vg_glass(self.w, self.h, g.corner):
            raise ValueError("no layout for " + g.name)
        self.background = (ctypes.c_uint16 * (self.w * self.h))()
        self.pixels = (ctypes.c_uint16 * (self.w * self.h))()
        if not lib.vg_init(self.background):
            raise MemoryError
        self["vg_epoch"] = calendar.timegm(datetime.date.fromisoformat(os.environ.get("DAY") or datetime.date.today().isoformat()).timetuple())

    def _switch(self, name):
        kind = ctypes.c_float if name in ("vg_pace", "vg_start", "vg_gap", "vg_idle") else ctypes.c_uint32 if name == "vg_epoch" else ctypes.c_int
        return kind.in_dll(self.lib, name)

    def __getitem__(self, name):
        return self._switch(name).value

    def __setitem__(self, name, value):
        self._switch(name).value = value

    def act(self):
        return self.lib.vg_name(self.lib.vg_act()).decode()

    def play(self, name):
        names = [self.lib.vg_name(i).decode() for i in range(self.lib.vg_acts())]
        self.lib.vg_play(names.index(name))

    def walk(self, places):
        """[(x, deep)]: he walks there, one after the other. x: from where he ends the stride he is in, about"""
        self.lib.walk_to.argtypes = [ctypes.c_float] * 2
        self.lib.world_now.restype = self.lib.player_x.restype = ctypes.c_float
        self.lib.player_x.argtypes = [ctypes.c_float]
        here = self.lib.player_x(self.lib.world_now()) + 12
        for x, deep in places:
            self.lib.walk_to(here + x, deep)

    def draw(self, t):
        """moment t (ms) into self.pixels, RGB565 with the bytes swapped"""
        self.lib.vg_time(t)
        self.lib.vg_rows(0, self.h, self.pixels, 0, self.w)

    def picture(self, t):
        self.draw(t)
        return from_panel(bytes(self.pixels), self.w, self.h)

    def plan(self, end=120000):
        """[name, begins, loops, leaves] of every act of his day so far"""
        self.lib.vg_reset()
        acts, last = [], None
        for t in range(0, int(end), 10):
            self.lib.vg_begin(t)
            now = self.lib.vg_act(), self.lib.vg_seg()
            if last is None or now[0] != last[0] or now[1] < last[1]:
                acts.append([self.act(), None, None, None])
            if now != last:
                acts[-1][1 + now[1]] = t
                last = now
        return acts
