# Trying Voxel World on a board nobody has seen it on

[Voxel World](user-guide.md) is offered in the app only for boards where somebody has
watched it run: so far the AMOLED 2.16 and 1.75C. The boards below can draw it
too, as far as that can be found out without one. If you own one, ten minutes
of yours decide whether it is offered there.

| Board | Pictures a second, expected | What only the board can tell |
|---|---|---|
| AMOLED 1.75, 1.32, 1.43 | 39 | on the 1.75 and 1.32 also: turning it while the world is on |
| AMOLED 1.8 | 41 | both revisions, SH8601 and CO5300 (`rev` in `info`) |
| AMOLED 2.06 | 39 | |
| LILYGO T4-S3 | 35 | |
| LCD 1.54 | 52 | turning it |
| LCD 3.5-C | 41 upright, 33 lying | its panel has no chip select, so the change between the meters and the world matters most; turning it |
| LCD 1.83, LCD 2 | 47 | |
| Xingzhi Cube 1.83, SpotPear 1.54 | 45 | |
| LCD 1.47 | 43 | |
| LILYGO T-Display S3 | 64 | |
| M5StickS3 | 71 | |
| LCD 2.1, LCD 2.8C | 31, at worst 23 | [RGB panels](#rgb-panels) |
| LCD 4, 4848S040, SenseCAP Indicator D1L | 27, at worst 21 | [RGB panels](#rgb-panels) |

The numbers are the mean of all he does, at two o'clock in the afternoon. They are counted, not
measured: the instructions on a laptop, turned into time with factors from the
AMOLED 2.16, and the bus by its clock. The slowest scene, the jazz club, takes
about a third longer. That the right picture is sent is checked on a laptop
against an emulated controller (`tools/voxel/wires.py`), which is written from
datasheets and drivers and knows nothing of a real cable.

Boards with a C6 or the first ESP32 and those with the
minimal screen don't have it.

## What to flash

The S3 firmware with your board's preset, over USB. Your settings and the
pairing stay.

- **Out of CI**: the `shared-catalog` of a Firmware run on GitHub, opened with
  the app's Flash page, or
- **from source**: `shared_esp32s3` with `--usb-preset <your board>`.

[Build from source](development.md#build-from-source) has the commands for both.

Then connect the board to the app and wait until it shows your usage: without
numbers the world stays away.

## What to type

Open the board's serial port at 115200 baud, with `pio device monitor` or any
terminal, and type a line at a time:

| Type | What happens |
|---|---|
| `info` | which board and firmware it is. Copy the answer |
| `voxel 1` | the world comes up. The board remembers that, over restarts too |
| `voxel` | how it runs: `fps`, the milliseconds of each step, free memory. Type it once, wait a minute, type it again and copy the second answer: it counts from the last one |
| `voxel tap` | to the meters, and again back, like a tap on the glass |
| `voxel next` | he goes on to the next thing |
| `voxel alert Hello` | he comes to the glass with a message. Tap it away, or `voxel tap` |
| `voxel 0` | off, for good. The board is as it was. If it doesn't answer: [If it hangs](#if-it-hangs) |

If something looks wrong and stays, `voxel 0` and a restart put everything
right. Nothing here can harm the panel: it gets the same kinds of orders as
from the meters.

## If it hangs

A board that stands still in the world doesn't listen to `voxel 0` either.
**Restart it**: press reset, or pull the plug (and the battery, if it has one). If it hadn't shown the world
for 10 seconds yet, it comes back with the meters and the world switched off,
and says so when it starts and each time you type `voxel`:

```
Voxel World: switched off, because the board restarted before it had been shown for 10 s: ...
```

It can't tell a hang from anything else that ends those 10 seconds. **A power
cut or an ordinary restart in them switches the world off too**, once: type
`voxel 1` again. Those 10 seconds begin anew with every start, and only boards
nobody has seen it on do this.

If it hangs later than that, or over and over: quit the app on your computer, restart
the board and type `voxel 0`. Without numbers the world doesn't come up, so
there is all the time you need. Please report it either way, with what he
was doing when it stopped.

## What to look at

1. **The whole glass**: no line at an edge that is left over or missing, no
   snow, nothing shifted or mirrored, and he is orange, not blue.
2. **The seams**: watch him walk for a minute, and on a trip while Claude works. No stripes that jump, lag
   behind or stay.
3. **The change**: ten times `voxel tap`, slowly. The meters have to be whole
   afterwards, every time, also a minute later.
4. **Brightness and sleep**: change the brightness, let the screen go dark and wake it.
5. **Turning**: where the board can turn its picture, turn it in the world and in the
   meters. The 1.32 does it with its BOOT button.
6. **Bluetooth**: leave the world on for an hour. The numbers have to go on
   changing, and the board must not restart.

## RGB panels

The LCD 2.1, 2.8C, LCD 4, 4848S040 and SenseCAP Indicator read their picture out of
the same memory the world is drawn in, some 43 times a second. How well the two get along
is the least certain thing on this page. So look for these too:

- **The whole picture jumps sideways, or flickers**, for a moment or for good. The
  meters mustn't do it either, before and after.
- **A tear**: the upper part of the picture is already new, the lower one still old,
  best seen where he passes something upright.
- **The whole picture ten rows too high**, its first ten rows at the bottom of the glass. This is
  a known fault of the panel's driver when flash is written at a bad moment, with or
  without the world. In the world it is put right at once and counted, as `slipped` in the
  answer to `voxel`. In the meters it stays until you restart the board or type `voxel tap`
  with the world switched on. Please report it if you see it stay in the world.
- **It doesn't open**, and the console says there isn't enough memory: that is likeliest on
  these boards. It tries again by itself, a minute later at first,
  or as soon as more memory is free. Report the line and the
  answer to `info`.
- In the answer to `voxel`: `torn`, the pictures it knows it was too late for.
  A few in a minute are fine. `wait_ms` is about 2 to 5 there.
- `fps` in his jazz club (`voxel next` until he is there),
  the slowest of all: about 25 expected on the round ones and 21 on the square ones, at worst
  19 and 16.

## What to report

An issue on GitHub with

- the answers to `info` and to the second `voxel`. There is nothing private in them;
- a photo of the world and one of the meters after it; a video if something moves
  that shouldn't;
- which of the six points above were fine, and which not;
- whether you would leave it on.

For whoever takes it from there: `.voxel_world = VOXEL_SEEN` in the board's
`caps.cpp`, and its row out of the table above.
