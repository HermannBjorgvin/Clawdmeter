"""Voxel World on the panels nobody here owns: does what voxel_panel.cpp sends come
out as the picture, on every board that can take it (display_hal_stream())?

Not proven by a "fine", whatever it says below:
  - How the GFX library sends over plain SPI. Its class works the registers of the
    chip, so wires/gfx_spi.cpp, written after it, plays it for the eight boards with
    Arduino_ESP32SPI (RUNS: ST7789, ST7796). There "world off: the same orders as before"
    says that the board's code asks for the same things, not what the registers do.
  - That a panel carries on (0x3C) after its chip select was up. "carries_on" in RUNS
    is as much a belief as the line in the board's display.cpp. Two CO5300 have
    shown it, those of the 1.75C and the 2.16; the other CO5300 rest on them, and no other
    controller is asked to.
  - What an RGB panel does when its memory is busy. wires/rgb.cpp reads the frame buffer
    as esp_lcd_panel_rgb.c does. Interrupts come late, are held off and get lost there, but
    when is made up, and so is how long a picture takes. What is proven is which row is
    written when (no refresh shows half of one picture and half of another that isn't
    counted) and that a picture ten rows too high is put right. How much internal memory these
    boards have left (RUNS: has) is worked out, not measured.
  - Any failure but those that are played: a transfer refused for want of memory, and
    a piece of memory, the task or the device on the bus that can't be had when the world opens.

  python3 tools/voxel/wires.py                    every such board
  python3 tools/voxel/wires.py 143 t4s3           only these
  python3 tools/voxel/wires.py --before COMMIT    and is the wire the same as with that commit, order for order, for
                                                  whoever has the world off, and on the boards that had it then with it on

For each board the firmware's own display.cpp, the GFX library's own driver and
voxel_panel.cpp run on the laptop, against a bus and a controller that are
emulated (wires/): it takes the orders apart, keeps the panel's memory, and
after every picture that must show what vg_rows() painted, pixel for pixel, where
the board's own driver shows it, in every way the board can turn. In between:
the change from the meters and back, a turn while the world is on, brightness,
LVGL drawing at the worst moments, three sizes of strips, a transfer that is
refused, each thing missing in turn that the world asks for when it opens, the
panel given back with strips on their way. Also caught: a strip
that is painted on while it is still being sent, a bus nobody gives back, a
window the controller doesn't take, a window the driver wrongly believes in
after the world has gone.

The controllers and the bus are written from datasheets and drivers. What they
do on a board, only the board can tell: docs/voxel-testing.md.

Needs the GFX library, which any firmware build has put into firmware/.pio;
CLAWDMETER_GFX says where it is else. Add --time for what goes over the wire."""
import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from panels import BOARDS, PANELS
from world import BUILD, HERE, ROOT, SRC, compile_, pack_data

OUT = BUILD / "wires"
# What of the GFX library a board needs, and whether its controller is known to carry on (0x3C) after its chip select was up.
OLED = ["Arduino_OLED.cpp", "databus/Arduino_ESP32QSPI.cpp", "display/Arduino_CO5300.cpp", "display/Arduino_SH8601.cpp", "display/Arduino_RM690B0.cpp"]
CO5300 = dict(gfx=OLED, carries_on=True)
OTHERS = dict(gfx=OLED, carries_on=False)
ST7789 = dict(gfx=["display/Arduino_ST7789.cpp"], carries_on=False, ram=(240, 320))
ST7796 = dict(gfx=["display/Arduino_ST7796.cpp"], carries_on=False, ram=(320, 480))
PARALLEL = dict(ST7789, gfx=["display/Arduino_ST7789.cpp", "databus/Arduino_ESP32LCD8.cpp"])
# has: bytes of fast memory left on the meters, at worst. Read off no such board: the 1.75C and the 2.16 had 71 to 80 KB
# before voxel_panel.cpp took its memory only when it needs it, which leaves 10 more; two bounce buffers take 19.2 KB
# of that and the panel's driver 1, and the buffers of the QSPI driver, which isn't there, are 5.
RGB = dict(gfx=["display/Arduino_RGB_Display.cpp", "databus/Arduino_ESP32RGBPanel.cpp", "databus/Arduino_SWSPI.cpp"], carries_on=False, rgb=True, has=66000)
LCD_4 = dict(RGB, more="void io_expander_set_backlight(bool) {} void io_expander_set_brightness(uint8_t) {}")
# The board, and a word of its own for each kind of panel it comes with. more: what its display.cpp asks the rest of the board; first: ahead of it; new: not a panel
# the images of today drive, so nothing to compare with
RUNS = {
    "waveshare_amoled_175c": CO5300,
    "waveshare_amoled_216": CO5300,
    "waveshare_amoled_175": CO5300,
    "waveshare_amoled_132": CO5300,
    "waveshare_amoled_143": CO5300,
    "waveshare_amoled_143 SH8601": dict(OTHERS, first="#define DISPLAY_IS_SH8601 1", new=True),
    "waveshare_amoled_18": dict(OTHERS, more="BoardRev board_rev(void) { return REV_SH8601_FT3168; }"),
    "waveshare_amoled_18 CO5300": dict(CO5300, more="BoardRev board_rev(void) { return REV_CO5300_CST816; }"),
    "waveshare_amoled_206": CO5300,
    "lilygo_t4s3": OTHERS,
    "waveshare_lcd_154": ST7789,
    "waveshare_lcd_147": ST7789,         # a JD9853, which takes the same orders
    "waveshare_lcd_183": ST7789,
    "waveshare_lcd_2": ST7789,
    "waveshare_lcd_35_c": ST7796,
    "xingzhi_cube_183": ST7789,
    "spotpear_s3_154": ST7789,
    "m5sticks3": ST7789,
    "lilygo_t_display_s3": PARALLEL,
    "waveshare_lcd_21": dict(RGB, more="bool io_expander_set(uint8_t, bool) { return true; }"),
    "waveshare_lcd_28c": dict(RGB, more="bool io_expander_set(uint8_t, bool) { return true; }"),
    "waveshare_lcd_4": LCD_4,
    # Only who builds it so has these. On its side it needs four strips, which don't fit into 66000.
    **{"waveshare_lcd_4 turned %d" % t: dict(LCD_4, first='#include "boards/waveshare_lcd_4/board.h"\n#undef LCD_ROTATION\n#define LCD_ROTATION %d' % t, new=True, has=90000 if t & 1 else 66000) for t in (1, 2, 3)},
    "esp32_s3_4848s040": RGB,
    "sensecap_indicator_d1l": dict(RGB, more="void io_expander_set(uint8_t, bool) {}"),
}
HOOKS = ("init", "begin", "tick")


def library():
    places = [os.environ.get("CLAWDMETER_GFX", "")] + sorted(map(str, (ROOT / "firmware/.pio/libdeps").glob("*/GFX Library for Arduino")))
    for p in places:
        if p and os.path.isdir(p + "/src"):
            return p + "/src"
    sys.exit("no GFX library in firmware/.pio/libdeps: build any board once, or say where it is in CLAWDMETER_GFX")


def display_of(folder):
    """a board's display.cpp, or that of the board it is a variant of"""
    text = (folder / "display.cpp").read_text()
    other = re.search(r'#include "(\.\./\w+)/display.cpp"', text)
    return text + (folder / other[1] / "display.cpp").read_text() if other else text


def wrapper(folder, src, board, run):
    """a file with the board's display.cpp in the namespace the firmware gives it, its hooks as everybody calls them, and what the_board.h asks"""
    folder.mkdir(parents=True, exist_ok=True)
    old = not (src / "hal/panel_stream.h").exists()
    hook = "display_hal_qspi" if old else "display_hal_stream"
    text = display_of(src / "boards" / board)
    streams = hook + "(void)" in text
    lines = [run.get("first", ""), "#define CLAWD_BOARD the_board", '#include "boards/%s/display.cpp"' % board, "namespace the_board {", run.get("more", ""), "}",
             '#include "the_board.h"', '#include "voxel/voxel_panel.h"', "#ifndef LCD_DC", "#define LCD_DC -1", "#endif", "#ifndef LCD_CS", "#define LCD_CS -1", "#endif", "const int board_cs = LCD_CS, board_dc = LCD_DC, board_ram[2] = {%d, %d};" % run.get("ram", (0, 0)), "const bool board_carries_on = %d, board_lends = %d, board_rgb = %d; const int board_has = %d;" % (run["carries_on"], ".lend = [" in text, run.get("rgb", False), run.get("has", 0))]
    lines += ["void display_hal_%s(void) { the_board::display_hal_%s(); }" % (h, h) for h in HOOKS]
    lines += ["void display_hal_set_brightness(uint8_t v) { the_board::display_hal_set_brightness(v); }",
              "void display_hal_draw_bitmap(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* p) { the_board::display_hal_draw_bitmap(x, y, w, h, p); }",
              "bool board_open(int w, int h, int corner) { return voxel_panel_open(%s, w, h, corner); }" % ("the_board::%s()" % hook if streams else "nullptr")]
    if run.get("rgb") and streams:
        lines += ['#include "voxel/voxel_wire.h"', "VoxelWire* board_wire(void) { return voxel_wire_open(*the_board::%s()); }" % hook]
    (folder / "the_board.cpp").write_text("\n".join(lines) + "\n")
    return streams


def build(name, src, tag=""):
    run = RUNS[name]
    board = name.split()[0]
    label = name.replace(" ", "-") + tag
    folder = OUT / label
    streams = wrapper(folder, src, board, run)
    gfx = library()
    sources = [str(folder / "the_board.cpp"), "wires/bench.cpp", "wires/idf.cpp", "wires/rgb.cpp", "wires/gfx_spi.cpp", "meters.cpp", *map(str, src.glob("voxel/voxel_[pw]*.cpp")), str(src / "layout.cpp")] + [str(src / ("font_%s.c" % f)) for f in ("styrene_32", "styrene_48")]
    sources += ["wires/limit.cpp"] if run.get("rgb") and streams else []
    sources += ["%s/%s" % (gfx, f) for f in ["Arduino_DataBus.cpp", "Arduino_G.cpp", "Arduino_GFX.cpp", "Arduino_TFT.cpp", *run["gfx"]]]
    more = ["-w", "-fpermissive", "-g", "-pthread", "-DESP32", "-DARDUINO=10812", "-DCONFIG_IDF_TARGET_ESP32S3=1", "-I%s" % (HERE / "wires"), "-I%s" % (HERE / "wires/stub"), "-I%s" % src, "-I%s" % gfx]
    if (src.parent / "pack_voxel.py").exists():            # before it the tables were checked in
        more.append("-I%s" % pack_data(src.parents[1], folder / "data"))
    return compile_("wires-" + label, *more, flags=("-O2", "-fsanitize=address"), voxel=src / "voxel", sources=sources), streams


def panel_of(board):
    return next(p for p in PANELS if board in p.boards)


def run(program, board, seed=1, log="", plain=False):
    p = panel_of(board)
    r = subprocess.run([program, str(p.w), str(p.h), str(p.corner), "".join(map(str, p.turns)), str(seed), str(log), *["plain"] * plain],
                       text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode, r.stdout.strip()


def before(commit):
    """firmware/src as it was, in a folder of its own; or it is such a copy already"""
    if os.path.isdir(commit):
        return Path(commit).resolve() / "firmware/src"
    folder = OUT / "before"
    subprocess.run(["rm", "-rf", str(folder)], check=True)
    folder.mkdir(parents=True)
    tar = subprocess.run(["git", "-C", str(ROOT), "archive", commit, "firmware", "tools/voxel"], check=True, stdout=subprocess.PIPE).stdout
    subprocess.run(["tar", "-x", "-C", str(folder)], input=tar, check=True)
    return folder / "firmware/src"


def one(name, a, old):
    board = name.split()[0]
    said, bad = [], 0
    program, streams = build(name, SRC)
    if not streams:
        return 1, ["%-28s has no display_hal_stream()" % name]
    code, text = run(program, board, a.seed)
    fine = re.search(r"^fine (\d+) (\d+) ([\d.]+) (\d+) ([\d.]+)$", text, re.M)
    if code or not fine:
        bad = 1
        said.append("%-28s PROBLEM\n    %s" % (name, text.replace("\n", "\n    ")[-3000:]))
    else:
        n, mean, ms, most, longest = fine.groups()
        said.append("%-28s fine, %s pictures" % (name, n) + (", " + (("%s pixels each, and %s ms of waiting for the panel's reading" % (mean, ms)) if RUNS[name].get("rgb") else "%s pixels and %s ms of wire each, %s ms for %s" % (mean, ms, longest, most)) if a.time else ""))
    if old and not RUNS[name].get("new"):
        program_old, had = build(name, old, "-before")
        for plain in (True,) if not had else (True, False):
            logs = [OUT / ("%s-%s-%s.log" % (name.replace(" ", "-"), "off" if plain else "on", which)) for which in ("now", "before")]
            for p, log in zip((program, program_old), logs):
                run(p, board, a.seed, log, plain)
            now, then = (log.read_text() for log in logs)
            same = now == then and now.count("\n") > 60
            bad |= not same
            said.append("%-28s   world %s: %s" % ("", "off" if plain else "on", "the same %d orders as before" % then.count("\n") if same else "NOT THE SAME: diff %s %s" % tuple(logs)))
    return bad, said


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("boards", nargs="*")
    p.add_argument("--before", metavar="COMMIT")
    p.add_argument("--time", action="store_true")
    p.add_argument("--seed", type=int, default=1)
    a = p.parse_args()
    # Whoever has the hook is run: a board can't be forgotten here.
    streaming = {d.parent.name for d in BOARDS.glob("*/display.cpp") if "display_hal_stream(void) {" in display_of(d.parent)}
    missing = streaming - {n.split()[0] for n in RUNS}
    if missing:
        sys.exit("not in RUNS: " + " ".join(sorted(missing)))
    names = [n for n in RUNS if not a.boards or any(b in n for b in a.boards)]
    old = before(a.before) if a.before else None
    bad = 0
    with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
        for b, said in pool.map(lambda n: one(n, a, old), names):
            bad |= b
            print("\n".join(said), flush=True)
    print("problems" if bad else "all of them show the picture")
    sys.exit(bad)


if __name__ == "__main__":
    main()
