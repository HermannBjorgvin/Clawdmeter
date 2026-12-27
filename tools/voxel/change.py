"""The change between the meters and the world, by the firmware's own code
(world_change.c, world_parts.c), on any glass. The meters are laid out by
layout.cpp (meters.cpp); on the board they are measured on the live widgets.

  python3 tools/voxel/change.py [options] sheet out.png 0 100 200 ...    some moments, in ms after the start
  python3 tools/voxel/change.py [options] film out.mp4 6000              so many ms of it, at --fps

--glass round|square|...     panels.py lists them
--tap 0 --tap 3500           when somebody taps
--world 6000                 it begins in the world, after so many ms there
--play SAIL                  and he is busy with that
--data night|day|full|empty|one|stale|times     what the meters say
--him looks|jumps|walks|back|large      what he does at the first tap, if he isn't in his seat; on a round
                             glass walks, or an official animation: laptop, dancing, ...
--theme light                one of the app's themes (themes.rs), by its id
--alert 300                  Claude needs you, after so many ms: the line at the foot says it
--fps 30                     pictures a second. The change is the same with any of them"""
import argparse
import ctypes as C
import re

from panels import GLASSES
from preview import film, in_case, sheet
from world import ROOT, SRC, Now, World, compile_, from_panel

u8, i16, u32, f32 = C.c_uint8, C.c_int16, C.c_uint32, C.c_float


def span(m):
    return "%dd %dh" % (m // 1440, m % 1440 // 60) if m >= 1440 else "%dh %dm" % (m // 60, m % 60) if m >= 60 else "%dm" % m


DATA = dict(
    night=dict(), day=dict(clock="10:24 AM", hour=10.4, used=(62, 48), left=(96, 5442)), full=dict(used=(100, 100), left=(3, 40), fable=100),
    empty=dict(used=(0, 0), left=(299, 10020), fable=-1), one=dict(none=1), stale=dict(stale=1),
    times=dict(clock="12:59 PM", hour=13, used=(88, 88), fable=80, left=(288, 3168), resets=("Resets 4h 48m (10:48pm)", "Resets 2d 4h (Wed 10:48pm)")),
    clock=dict(clock="12:59 PM", hour=13, used=(88, 88), fable=80, left=(288, 3168), resets=("Resets at 10:48pm", "Resets Wed 10:48pm")))


def themes():
    """the app's own, by their id: (th, fc) as it sends them"""
    text = (ROOT / "desktop/crates/clawdmeter-core/src/themes.rs").read_text()
    found = {}
    for name, colours in re.findall(r'preset\(\s*"(\w+)",[^\[]*\[([^\]]*)\]', text):
        c = re.findall(r"0x([0-9a-f]{6})", colours)
        found[name] = "".join(c[:-1]), c[-1]
    return found


class Change(World):
    def __init__(self, glass="round", data="night", flags=None, theme=None):
        sources = ["meters.cpp", SRC / "layout.cpp"] + [SRC / ("font_%s.c" % f) for f in ("styrene_32", "styrene_48")]
        kw = dict(flags=flags) if flags else {}
        self.library = compile_("change.so", "-shared", "-fPIC", sources=sources, **kw)
        super().__init__(glass, library=self.library)
        self.lib.tool_frame.argtypes = [f32, C.c_int, C.c_int, C.c_void_p]
        self.lib.vg_change_at.restype = f32
        self.meters = C.create_string_buffer(4096)
        if theme and not self.lib.tool_theme(*(s.encode() for s in themes()[theme]), int(self.glass.round)):
            raise ValueError(theme)
        self.tell(data)
        self.lib.vg_reset()

    def tell(self, data):
        d = dict(clock="3:17 AM", hour=3.28, used=(9, 48), left=(203, 5442), fable=21, none=0, stale=0)
        d.update(DATA[data] if isinstance(data, str) else data)
        n = Now(hour=d["hour"], epoch=self["vg_epoch"] + int(d["hour"] * 3600), used=d["used"], fable=d["fable"], none=d["none"], stale=d["stale"], clock=d["clock"].encode())
        for r in (0, 1):
            n.pace[r] = 100 * (1 - d["left"][r] / (300, 10080)[r])
            n.level[r] = 3 if d["used"][r] >= 100 else 2 if d["used"][r] > n.pace[r] + 1 else 1
        resets = d.get("resets") or ["Resets in " + span(m) for m in d["left"]]
        self.now = n
        self.lib.vg_now(C.byref(n))
        self.lib.tool_meters(self.w, self.h, int(self.glass.round), C.byref(n), resets[0].encode(), resets[1].encode(), "✽ Elucidating…".encode(), self.meters)
        self.lib.vg_change_meters(self.meters)

    def alert(self, text):
        self.now.word, self.now.plain = text.encode(), 1
        self.lib.vg_now(C.byref(self.now))
        self.lib.vg_change_meters(self.meters)

    def frame(self, dt):
        self.lib.tool_frame(dt, self.w, self.h, self.pixels)
        return bytes(self.pixels)

    def image(self):
        return from_panel(bytes(self.pixels), self.w, self.h)

    def tap(self):
        lib = self.lib
        if lib.vg_changing():
            lib.vg_change_turn(int(not lib.vg_change_to_world()))
        elif not lib.vg_change(self.meters, int(self.in_world)):
            raise MemoryError

    in_world = False

    def settle(self):
        """what voxel.cpp does once the change is over: 2, the meters have the panel again"""
        state = self.lib.vg_changing()
        self.in_world = state == 0


def run(a, end):
    """(ms, picture) of every one"""
    w = Change(a.glass, a.data, theme=a.theme)
    w["vg_weather"] = a.weather
    taps = sorted(a.tap or [0])
    t, step = 0.0, 1000 / a.fps
    if a.world is not None:
        w.in_world = True
        if a.play:
            w.play(a.play)
        for _ in range(int(a.world / step)):
            w.frame(step)
    else:
        if a.him:
            w.lib.tool_him(a.him.encode(), w.w, w.h, w.meters)
        w.lib.vg_change(w.meters, 0)   # at rest on the meters
        w.lib.vg_change_turn(0)
        w.tap()
        taps = taps[1:] if taps and taps[0] <= 0 else taps
    w.frame(0.01)
    while t <= end:
        yield t, w
        while taps and taps[0] <= t:
            taps.pop(0)
            w.tap()
        if a.alert is not None and t >= a.alert:
            a.alert = None
            w.alert("Permission needed!")
        w.frame(step)
        w.settle()
        t += step


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--glass", default="round")
    p.add_argument("--data", default="night", choices=DATA)
    p.add_argument("--theme", choices=themes(), help="one of the app's, by its id")
    p.add_argument("--tap", type=float, action="append")
    p.add_argument("--world", type=float)
    p.add_argument("--play")
    p.add_argument("--him")
    p.add_argument("--weather", type=int, default=0)
    p.add_argument("--alert", type=float)
    p.add_argument("--fps", type=float, default=30)
    p.add_argument("--columns", type=int, default=4)
    p.add_argument("what", choices=("sheet", "film"))
    p.add_argument("out")
    p.add_argument("moments", nargs="*", type=float)
    a = p.parse_intermixed_args()
    if a.what == "sheet":
        todo, pictures, labels = sorted(a.moments), [], []
        for t, w in run(a, todo[-1] + 1000 / a.fps):
            while todo and t >= todo[0] - 1:
                todo.pop(0)
                pictures.append(in_case(w.glass, w.image()))
                labels.append("%.0f ms  u %.2f" % (t, w.lib.vg_change_at()))
        sheet(pictures, labels, a.out, a.columns)
    elif a.what == "film":
        film((in_case(w.glass, w.image()) for _, w in run(a, a.moments[0])), a.out, a.fps)


if __name__ == "__main__":
    main()
