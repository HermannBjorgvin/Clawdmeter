"""How much does an RGB panel leave of the memory? Its picture is read out of the
PSRAM all the time, in which the world is too (voxel/voxel_wire.cpp, Rgb).

  python3 tools/voxel/psram.py                 the round and the square glass of 480
  python3 tools/voxel/psram.py --picture 45    if a picture takes so many ms

Runs the renderer under valgrind, which writes down every access to memory
(psram.c), and puts those through the data cache of an ESP32-S3 (psram_cache.c),
once as on an AMOLED and once with the panel reading and the strips copied into
its frame buffer. Out come the lines of 64 bytes that go to and from the PSRAM.

What that rests on: the laptop's compiler and the order of one core instead of
two, a cache that throws out the longest unused line, and the times below. No
board has confirmed any of it. cost.py makes pictures a second of it.
Needs gcc and valgrind, and a quarter of an hour."""
import argparse
import subprocess

from panels import GLASSES
from world import BUILD, HERE, compile_

LINE = 0.0007                          # ms for a line of 64 bytes from or to the PSRAM: 8 lines at 80 MHz, both edges, 32 clocks and some 20 for the address
FLASH = 0.0019                         # and from the flash: 4 lines at 80 MHz
BLOCK = 480 * 10 * 2                   # bytes of a bounce buffer
EVERY = 0.4567                         # ms from one to the next, 10 lines of 548 clocks at 12 MHz
COPY = 0.03                            # ms for the interrupt with everything in the cache


def measured(glass, picture):
    program = compile_("psram", "-w", "-no-pie", sources=["psram.c"])
    cache = BUILD / "psram_cache"
    subprocess.check_call(["gcc", "-O2", "-o", str(cache), str(HERE / "psram_cache.c")])
    call = ["valgrind", "-q", "", str(program), str(glass.w), str(glass.h), str(glass.corner), "10"]
    call[2] = "--tool=none"
    said = subprocess.run(call, check=True, text=True, stdout=subprocess.PIPE).stdout      # everything is in the same place each time
    places = BUILD / ("psram-%s.txt" % glass.name)
    places.write_text(said)
    call[2:3] = ["--tool=lackey", "--trace-mem=yes"]
    lackey = subprocess.Popen(call, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    out = subprocess.run([str(cache), str(places), str(round(picture / EVERY)), str(BLOCK)], stdin=lackey.stderr, check=True, text=True, stdout=subprocess.PIPE).stdout
    acts = [line[2:] for line in said.splitlines() if line.startswith("A ")]
    rows = [[int(n) for n in line.split()] for line in out.splitlines()]
    return [(act, [sum(r[k] for r in rows[3 * i:3 * i + 3]) / 3 for k in range(11)]) for i, act in enumerate(acts)]


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--picture", type=float, default=40)
    a = p.parse_args()
    for glass in (GLASSES["480x480-round"], GLASSES["480x480"]):
        print("\n%s, pictures of %g ms, lines of 64 bytes in a picture\n%-14s %8s %8s %8s | %8s %8s %8s %8s %8s %8s | %7s %7s %7s" % (
            glass.name, a.picture, "", "PSRAM", "flash", "back", "PSRAM", "strips", "flash", "back", "late", "ready", "busy ms", "more ms", "irq ms"))
        all_ = measured(glass, a.picture)
        mean = [sum(r[k] for _, r in all_) / len(all_) for k in range(11)]
        for act, (_, p0, f0, w0, p1, strips, f1, w1, late, ready, fetched) in all_ + [("mean", mean)]:
            busy = (p1 + strips + w1 + late + fetched) * LINE + f1 * FLASH
            more = (p1 - p0 + strips + w1 - w0) * LINE + (f1 - f0) * FLASH
            irq = a.picture / EVERY * COPY + late * LINE
            print("%-14s %8.0f %8.0f %8.0f | %8.0f %8.0f %8.0f %8.0f %8.0f %8.0f | %7.1f %7.1f %7.1f" % (act, p0, f0, w0, p1, strips, f1, w1, late, ready, busy, more, irq))
    print("\nleft: without the panel, right: with it. strips: the copy into the frame buffer. late, ready: lines of the panel's reading\n"
          "the preload hadn't, or had, got into the cache in time. busy: the bus. more: what our two cores wait longer than on an\n"
          "AMOLED, together. irq: what the interrupt takes from one of them.")


if __name__ == "__main__":
    main()
