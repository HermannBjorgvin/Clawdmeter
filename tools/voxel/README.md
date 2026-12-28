# Voxel World on a laptop

The renderer is `firmware/src/voxel/world*.c`: plain C that needs nothing but
memory and LVGL's fonts. Everything here compiles those very files with gcc, so
what you see is what the board draws. Needs gcc and Python with Pillow, and ffmpeg
for films (`nix develop` has all three); output goes to `build/` (git-ignored).

**Linux, or WSL on Windows**, runs everything. Three things need Linux itself:
`cost.py` (counts instructions with `perf_event`), `psram.py` (valgrind and
`/proc`) and `twin.c` (finds its own memory by `nm` and `/proc`), which
`matrix.py` leaves out elsewhere and says so. **macOS**: the rest, with the
`gcc` of Xcode's command line tools, which is clang. clang builds the programs of
`matrix.py`; nobody has run them on a Mac yet. `gen.py` and the build of the
firmware need only Python, on Windows too.

## Every glass, every state

```bash
python3 tools/voxel/matrix.py                    # everything, some minutes
python3 tools/voxel/matrix.py 480x480-r72 206    # some glasses: a size, part of a board's name, round, square, tall, wide
python3 tools/voxel/matrix.py --quick            # the pictures and what they show, in a few minutes
```

Run it after every change to what is drawn. It writes to `build/matrix/`:
`<glass>/<state>.png` at full size on a glass with its true corners,
`glasses/<glass>.png` with all states of one glass and `states/<state>.png`
with one state on every glass. It checks that nothing is cut off or lies on
something else, that nothing pops or jumps, that the ground has no holes, that
the sun and the moon keep to their lanes all day and clear of the clock, and the clock to its font,
what is sent to the panel, and random input under the
sanitizers; its `--help` says more. A PROBLEM has to go, a note is for whoever
designs the layout. The picture goes on behind the clock, and so it also
measures how easy the clock is to read there, at every hour and in snow.

`panels.py` lists the panels, their corners and quarter turns, and the boards
that have them. Alone it prints them and whether the boards' `caps.cpp` agree.

## Give a glass its layout

All of it is one table: `firmware/src/voxel/world_layouts.c`, an entry for each
size, with how to make one at the top; the fields are explained at `Layout` in
`world_internal.h`. A size without an entry gets the largest that fits, centred.

## How long a board will take

```bash
python3 tools/voxel/wander.py                    # a day of the picture wandering by single pixels: no jump, nothing left behind on the panel, no bar cut off
python3 tools/voxel/night.py check               # Goodnight: to bed, called, woken and tapped at every moment (film, sheet: to look at it)
python3 tools/voxel/cost.py                     # every act and home, in ms a picture, without a board
python3 tools/voxel/cost.py square --only voyage # one part of it: acts, home, busy, doors, voyage, track, court, pitch
python3 tools/voxel/cost.py square --against HEAD       # what the change costs
python3 tools/voxel/cost.py 240x240 --wire spi80   # over another bus than the slowest among the boards with that glass
python3 tools/voxel/cost.py --worst 480x480-round     # an RGB panel, if its reading shuts out everybody else at the PSRAM
python3 tools/voxel/cost.py --change round square       # the way from the meters to the world and back: the first picture, the mean, the slowest
```

It counts instructions and knows what a thousand of them take on an ESP32-S3.
Run it after every change that puts more into the world. Its `--help` says how
far to trust it.

## Look

```bash
python3 tools/voxel/preview.py --level 0 sheet out.png 1000 20000 40000
python3 tools/voxel/preview.py --glass square --play RACE@1000 sheet out.png 3000 6000 9000
python3 tools/voxel/preview.py --call 14000 film frames/ 0 20000
python3 tools/voxel/preview.py --weather 2 --glass square sheet out.png 3000 6000 9000    # it snows
python3 tools/voxel/preview.py --snow .6,1 sheet out.png 3000        # as far as that: how much lies, how much comes down
python3 tools/voxel/preview.py --town 2500 --wear 60 sheet out.png 3000      # the 19th century, half built, and nobody has looked after it
python3 tools/voxel/preview.py --level 2 --gap 45000 --hour 14 film flat-out.mp4 0 60000    # a minute flat out, as a board has it
python3 tools/voxel/preview.py --at 575 --walk round film walk.mp4 0 26000     # a square and its diagonals: all eight directions he walks in
python3 tools/voxel/preview.py plan          # what he does when
# the scenes at home (world_scenes.c): the concert and the ducks behind him, and the bug at the end of his second lap
python3 tools/voxel/preview.py --level 0 --hour 10 --at 610 sheet out.png 13000 18500 21000 27000 30000
python3 tools/voxel/preview.py --level 0 --hour 10 --at 1690 --lap 1 sheet out.png 8700 9600 10900 11600 12050 22200
```

`preview.py --help` lists the rest. `world.py` is the same from Python:
`World("square").picture(31000)`.

## From one place to the next

There is one rule for how he leaves a place, whichever it is and wherever he
goes. It stands above `stage_over()` in `world_internal.h`: what stands there
goes down first, the furthest first, in its own light; only then does the sky
change, and only if the next one is another; the ground turns from his feet
outwards. A new place gets it for nothing. Between two places of his town
(`.town`) the sky and the horizon stay, and what stands there goes only when the
ground gets to it. A corner of such a place can stand on his lap: `.laid` and `.things`
of its address (`world_map.c`), and he goes in and comes out there. In the 22nd
century these places are of light (`of_light()`): a line of light runs out from
him, what stands there is written up from the ground, and one sees the world
through it. What anybody stands on stays solid. Things: `prop_light`; blocks:
`K_LIGHT` and the fronts in `world_fronts.c`. If it is a room, `.walls` says where
they stand: behind them is only the dark. If there is no ground at all, `.open`.

```bash
python3 tools/voxel/trips.py film out.mp4 --glass square      # every way in and out, by day, at dusk, at night, in snow and under northern lights
python3 tools/voxel/trips.py sheet out.png --act SAIL --light dusk --way in --every 1 --from 0 --until 900
python3 tools/voxel/trips.py sheet out.png --act SKATE --to CALL --way out        # straight on to another place, or an alert
```

`leaving.c` checks the rule in every picture of every way from each place to
each other one, on every glass of `matrix.py`. It knows the rule, not whether
a picture looks right, so look at the sheets too. Called in a room he stays in it: there it checks that no other
place comes, not for one picture, until he has been at the glass and is back.

`doors.c` goes through every door in every age, in and out and with a tap to the meters on the way, and draws
each picture again without the room: beside the opening nothing may be other, and no pixel of the ground may be left unpainted. Whatever is drawn of a room by a way
of its own (a guest, smoke, chalk) goes between `shapes_within()` and `shapes_anywhere()` (`world_shapes.h`).
`matrix-doors <w> <h> <corner> all` has every room in all three, and with `DOORS_TO=<folder>` it leaves the wrong pictures there.

## The change to the meters and back

A tap goes from the meters to the world and the next one back
(`world_change.c`: the clock, and what both kinds of home screen share). A square
panel's has cards and a corner with Clawd in it: `world_change_corner.c`, with
the paths of cards and bars in the tables at the top of `world_change_cards.c`.
A round panel's has the rings and the clock of the world already, and a floor of tiles the land comes out of: `world_change_rings.c`, `world_floor.c`.

```bash
python3 tools/voxel/change.py --glass square sheet out.png 0 300 600 900 1200     # ms after the tap
python3 tools/voxel/change.py --glass square --data day --tap 0 --tap 3500 film out.mp4 6000
python3 tools/voxel/change.py --glass 410x502-r114 --world 6000 --play SAIL film out.mp4 3000
python3 tools/voxel/change.py --glass round --him laptop sheet out.png 0 500 1000 2000      # tapped in the middle of an act
```

When somebody is needed he comes up to the glass and begs, and nothing is written (`world_call.c`).

The meters come from `layout.cpp` by way of `meters.cpp`; the board measures its
live widgets instead (`ui_measure`). `handover.py` does that in the simulator and
compares the first picture of the change with LVGL's; on a board: `voxel stop 0`,
`voxel tap`, `screenshot`.

`matrix.py` goes there and back on every glass (`crossing.c`: words on each other,
on a bar, on the ring or over the edge, pops, a clock that moves although it has
the same place on both, the two ends, and whether the first
pictures have the bars as the meters had them, also after a start and when the
numbers have changed since) and taps at random moments
under the sanitizers (`taps.cpp`). On trips with changes in between no place may
be there twice, he has to be where he belongs, and a picture has to be the same
as one drawn without the remembered blocks (`places.c`). And whatever he is
doing, whatever comes in between, a tap has to be over within 3 s, with him in
the middle of the picture and the same land under him all the way (`waits.c`).
It also calls him at every moment of his ways to a door and to his boat and
answers soon after: he has to walk back to his lane before he does anything else.

What an hour of his looks like is counted by `hours.py` (`hours.c`): how often
he goes where at each level of how hard Claude works and how long he is home.
Look at it after every change to what he does next (`world_player.c`).

No two of his laps at home are the same (`world_rhythm.c`). `laps.py` shows how they differ: ten laps as
lines (`plan`) or as strips of pictures (`strips`), and an hour in fast motion (`film`):

```
python3 tools/voxel/laps.py strips out.png --stays
python3 tools/voxel/laps.py film out.mp4 --hour 1 --hours 1 --fast 60
```

`rhythm.c` checks them: never the same lap twice running, no drawing up for so long that he looks stuck, a long stay
and nothing loud at night, and how fast a call and the start of work reach him, also out of his sleep. Asleep he has to stir every
now and then and never the same way twice running, and on the bench he may only breathe for so long.
A check that counts on a fixed time in his lap sets `vg_seed` to 0.

## A time that is kept

The clocks of the world go back now and then (`world_younger` in `world.c`), or
a float couldn't tell one ms from the next. Every time that is kept in a variable
has to be turned back there, by `clock_back` in the `..._younger` of its file.
`twin.c` finds one that isn't and says its name: `kept+40` is the variable
`kept`, 40 bytes into it. It lives every act twice, in snow, with a call, with a
change and with the scenes at home, and only knows a time that one of them
sets: a new scene with a time of its own needs a line in its table `SCENES`.

```bash
tools/voxel/build/matrix-twin 480 480 72 names     # after matrix.py: every time it saw, and which are forgotten
```

## Check

| Command | What for |
| --- | --- |
| `matrix.py` | see above |
| `same_pixels.py [commit]` | after tidying up: does it draw exactly what the commit drew? Some 4000 pictures of each glass, through every act, calls, no data, old data and random orders |
| `same_pixels.py [commit] --town 4000` | the same in another age than the first, 0 to 5999 |
| `same_pixels.py [commit] --still` | the same without the pictures in which the ground turns into another place |
| `same_pixels.py [commit] --time` | is it still as fast? Blocks, prep, shapes and rows of both, in ms. With `--snow` this one draws it while all is white |
| `handover.py` | is the first picture of the change the meters as LVGL drew them? Not one pixel may differ |
| `round_meters.py` | do the meters of a round panel (`ui_round.cpp`, in the simulator) have the same rings, clock, word and Clawd as the world on it? Not one pixel may differ |
| `wires.py` | does what the firmware sends come out as the picture on every board's panel? Its own `display.cpp`, the GFX driver, `voxel_panel.cpp` and `voxel_wire.cpp` against an emulated bus and controller; on an RGB panel, whether any refresh is torn. `--before COMMIT`: is the wire the same as it was, with the world off, and on where it was |
| `threads.py` | do the two cores keep out of each other's way? The renderer on two threads under gcc's thread sanitizer, divided as in `voxel_panel.cpp`; for whoever moves work between the cores or calls the renderer between two pictures |
| `psram.py` | what an RGB panel leaves of the PSRAM ([RGB panels](#rgb-panels)); a quarter of an hour, needs valgrind |
| `check.py` | the ship out of the water, and how long a call takes |

A laptop's times only compare two versions; the board's are in its answer to
`voxel`. `same_pixels.py` compiles without `-ffast-math`: with it, any change
to the code may move a pixel here and there by one.

## RGB panels

The panels of the LCD 2.1, 2.8C, LCD 4, 4848S040 and SenseCAP D1L have no memory
of their own. The chip reads the whole picture out of PSRAM for them, some 43
times a second: an interrupt copies ten lines at a time into a bounce buffer in
internal memory, two buffers ahead of the glass. There is no bus to send
strips over; class `Rgb` in `voxel_wire.cpp` copies them into that picture.

**Tearing.** The reading reports when it was through, so it is known which row
it is at. The strips are written behind it, top to bottom, and are done before it comes round
again. What can't go yet waits in a second picture in PSRAM (460 KB, only
while the world is on): strips the reading hasn't passed, and what is around the
world, which comes in any order. He is painted on meanwhile. A picture that would take too long
for that waits there as a whole and goes at once when it is painted. One is left that can tear:
one that suddenly takes much longer than those before it. It is counted, as
`torn` in the `voxel` answer.

The report comes from an interrupt, and none gets through while a page of flash is
erased. A call far off the usual round is therefore not taken for a measurement: the
reading went on at its pace, and so does what we go by.

**Memory.** The world opens with two strips here instead of four: nothing is sent, so
no strip waits for a bus. In `wires.py` it needs about 51 KB of free internal memory
on a round board and 53 KB on a square one, with strips of 4 lines, the first time and every other: the task that stays
behind the meters is counted. They should have 66 to 75 KB: worked out from what
the 1.75C and 2.16 have left, less the 19 KB of the bounce buffers, not measured.
`wires.py` gives them 66,000 bytes. A board that lies on its side (`mounted` 1 or 3: an LCD 4 built with
another `LCD_ROTATION`) needs four strips and about 60 KB, as an AMOLED 2.16 does.

**What is left of the PSRAM.** `psram.py` puts every access of the renderer
through a model of the S3's data cache, with and without such a panel. Of a
picture of 40 ms the bus is busy for 17 (19 in the worst scenes), the reading's
9 included. Our two cores wait 4 to 5 ms longer than on an AMOLED, together, and the
interrupt takes 6.5 % of one. `cost.py` makes these of it, everything he does and
the slowest scene:

| Glass | Pictures a second | If the reading's preload shuts out everybody else |
| --- | --- | --- |
| round | 31, 25 | 23, 19 |
| square | 27, 21 | 21, 16 |

So in the worse case the slowest scenes miss the 20 a second that everything else is held to,
on the square ones by a good deal. The numbers are rough: `cost.py` plays the waiting
for the reading and the way through the second picture, and how a picture falls in with the
refresh moves a single scene by several ms. They rest on the factors measured on the AMOLED
2.16, a cache that throws out the line unused for longest, and a preload that works as ESP-IDF
means it to. No board has confirmed them.

**If the whole picture sits ten rows too high**, with its first ten rows at the bottom, an
interrupt was lost, in most cases to flash being written. That is a bug of ESP-IDF 5.5.4 (issue
19070, fixed since), with the world off as well: the driver picks the bounce buffer by a
count of all blocks so far, and `CONFIG_LCD_RGB_RESTART_IN_VSYNC` starts the picture
anew without setting that count back. After an odd number of lost blocks the two buffers are swapped
until as many are lost again. While the world is on, `keep_step()` in `voxel_wire.cpp` sees the odd
count and puts it right, within about two refreshes, and counts it as `slipped`. The driver keeps
its count to itself, so it is looked for around our own callback, and left alone if it isn't found
exactly as expected. Leaving may write to flash as well, on a board on trial; then it is looked
after for three refreshes more (`mend()`). With the world off nothing is touched: a restart helps, or
opening the world once.

**If the picture flickers or jumps for a moment**, a bounce buffer was filled too late. In this order:

1. A slower pixel clock while the world is on: 10 instead of 12 MHz leaves a sixth
   more time and costs refreshes, 36 instead of 43 a second.
2. A smaller world, with more of the glass's own background around it.

Bigger bounce buffers aren't among them: ten lines more in each are 19 KB of the internal
memory that the world needs to open.

**If it is too slow**, the second point, or half the resolution, as a C6
would draw it.

## Change what is drawn

What is drawn is kept here so that it can be read and changed. The small tables the
board reads, `world_data` and `world_town_data`, are made out of it by `gen.py` and are
nowhere in the repository: every build of the firmware (`firmware/pack_voxel.py`) and
every tool here makes them again after a change, into its build folder. That needs
nothing but Python.

| File | What is in it |
| --- | --- |
| `acts.py` | everything Clawd can do: which official frames, how fast, where, and the spinner word that goes with it |
| `props.py` | the props, drawn with rectangles, and by name what glows and sways. `props.py sheet.png` shows them all |
| `town/` | the town: a file for each kind of thing, its six ages in it. `town_kit.py` says how to write one and what the marks are for |
| `piece.py` | shows one of those files, by itself in half a second or with `--home` where it stands: `piece.py houses` |
| `clawd.py` | reads his official frames out of `firmware/art/clawd/` and works out how much ground each one covers, so his feet never slide |
| `gaps.json` | where one can see through him, read off the official GIFs by `gaps.py` |
| `moves/` | new movements, on the official stage, out of official drawings, with a new pose only where there is no official one (the rule is in `CLAUDE.md`). `eight_ways.py`: he walks in eight directions; `aboard.py`: he goes aboard his boat and ashore; `slip.py`: he on the ice, and how he gets up from every moment of it; `abacus.py`: he counts of an evening, with the abacus and its bead as things of their own beside him (`thick`, `HOLDS`), and how he stirs when he sleeps for minutes (`SLEEP_PARTS`); `bench.py`: he sits on the edge of the bench, a box of drawings from which `world_rhythm.c` picks; `acts.py` takes them from there. `stage.py` is their stage, `flat.py` has them as pictures, `look.py` makes sheets and films of them |
| `clock.txt`, `painter.txt` | the clock's figures and the official small painter, cell by cell. `figures.py` made them out of the font and the GIF, and only it needs Pillow |
| `switch_art.py` | takes the drawings of the desktop app's Voxel World checkbox from here into its `art.txt`. Run it when his jump, the first `HOUSE` or `YARD`, or `LIME` changes; `--check` says whether that is needed |
| `lz4.py` | packs his drawings to a sixth. `world_runs.c` unpacks them when the world opens, into 104 KB of PSRAM |
| `spinner_words.json` | Claude Code's own spinner words. Never add one |

### Add something

New acts and new props go **at the end** of their file: their numbers are dice as well, and one in
the middle changes his day and the snow on everything after it.

- **Have him walk somewhere**, away from his lane too: `walk_to(x, deep)`, once for
  every place on his way, and `walk_then(act)` for what he does there
  (`world_walk.c`). He turns, takes whole steps and gets smaller with the distance by
  himself; what stands in his way he walks through, so choose a way without.
  `preview.py --walk 40,0/40,30` tries one. Into the houses he goes that way
  (`world_door.c`).
- **A place** is a file, `world_<name>.c`, with its ground and what stands there.
  `world_servers.c` is the smallest, `world_city.c` a whole street, and
  `world_places.h` has what they share. That street is New York, finished but stored: `.put_by` in its row of
  `ADDRESSES` keeps it out of his days and its corner off his lap. Take `.put_by` out and it is back;
  until then `preview.py --play SKATE@1000` shows it.
  1. `acts.py`: its name at the end of `PLACES` and of the line under it, and an
     `act(...)` that goes there.
  2. The file, and its two functions beside the others under `Place` in
     `world_internal.h`.
  3. A row in `PLACES` (`world_places.c`). `Place` explains the fields. Without a
     row every tool crashes at once. Without `.over` it is as dark as a room up
     there, without `.moves` what moves in its ground stands still.
  4. A row at the end of `ADDRESSES` (`world_map.c`), if he is to go there by himself: where he
     sets out, in which ages, and what of it stands there. What he does next, the corners, the
     snow and what grows there all ask it. `N_ADDRESSES` is in `world_internal.h`. `.put_by = 1`
     takes a place out of all that and keeps its code and drawings; without it, it is back.
- **A house with a door** is a row at the end of `HOUSES` in the same file, with its front and its leaf
  (`town/fronts.py`), when in a century it is built, the ground it needs and the hall behind the door. A place
  is in it if its address has `.house`. Door, prints, path and clearing come with that; who puts it up
  is in `world_ages.c` (`front_put`). Several places in one house: `door_in` and `door_out` find them, but
  for now they all lie behind the same short hall, and `its_turn()` (`world_player.c`) says which of them
  he goes to: at the builders' the club, or their office while there is a case.
- **A room** behind a door is a table with a row for every age (`Room` in `world_room.h`): floor, wall, what runs
  along it, window, lamp. From that `world_room.c` makes the floor, the walls as high as the glass has room for, the window
  with the world outside in it (sky, hour, moon, weather, snow) and the light of the hour, on the blocks, on what stands
  there and on him. What is its own is an `Inside` (its blocks, what hangs on its wall) and the `Props` of its place,
  with drawings in `town/`. `world_office.c` with `town/office.py` is the smaller one, `world_his_room.c` with `town/rooms.py`
  the one with a list of things he does in there. In that, `SITS_AT` has for every age what he sits down to of an evening: an
  act there is all it takes.
- **A movement** is one `act(...)` out of official frames, and at home a row in
  `SPOTS` (`world_player.c`): where, what, and when. If he holds something that
  he has to put away before a tap takes him along, or rides on something, it goes
  into `PUT_AWAY` or `on_ride()` in `world_change_corner.c`, too.
- **A thing** is a drawing in `props.py` and a `prop_put` in the file of its
  place. At home also a line in `taken()` (`world_home.c`), or flowers grow in it,
  and in `SNOW_ON_PROP` (`world_weather.c`), if snow lies on it. What stands for
  it in winter: `prop_put_season`, or `WINTER_BARE` for a tree (`world_winter.c`).
- **A rule** for when he does something is a function that says yes or no, and its
  name in the third column of `SPOTS`.
- **Something that lives in a place**, as the bug in the office: its state in that
  file, a `..._tick` that `world.c` calls by name, and a `..._younger` if it keeps
  a time (above).
- **A new kind of front** (windows, boards) is a `K_...` in `world_internal.h` and
  a case in `world_fronts.c`. The 16 there are fill the four bits of `Block.kind`. A stage needs only two of
  the four above them and `SNOWED` one, so a fifth bit is free, for 16 more: `block_kind()` and everything
  that shifts `kind` by 4 in `world_blocks.c`, `world_fronts.c`, `world_weather.c` and `world_sea.c`.

Then `matrix.py`, `cost.py --against HEAD`, and `same_pixels.py`: only what you
meant may differ.

`gen.py` by itself only says how much there is. Never put a `world_data.h` or `world_town_data.h` into
`firmware/src/voxel/`: the compiler looks there first and would take it for the one the build makes.

## The hour and the date

What asks how light it is, or where the sun and the moon stand, asks `sun_now()`:
the clock's hour in spring and in autumn, and in winter and summer what
`world_sun.h` makes of it. `firmware/test/test_voxel_sun` goes through whole years.
What is written for the clock (`day.hour`) stays by it. The tools' own dates are
spring days where nothing else is wanted; `DAY=2026-12-25` before one gives another.

## The town

`world_town.h`: how far his home has grown into a town (`vg_town`, a century is
1000) and how much it has crumbled (`vg_wear`). The app counts, the board keeps
the last it was told, the world only shows it. `town_age()` is the century,
`town_built()` how far the next one is, and `town_sign()` alone decides what is
on the sign. On a board `voxel town 2500 60` is the `--town 2500 --wear 60` of
above, and `voxel town auto` what the app says.

On the hill in the distance (`world_tree.c`) stands the great tree, with his first hut at its trunk and four
sites beside it: homes, work, the landmark of the century and the church. Their drawings are the `SKY` of
`town/skyline.py`, five in an age, up to 40 cells wide. `TURN` says which is built when. The hill swings
once a lap, so every site comes into view, and they glide by single pixels of the glass. On a round glass the
church stands next to the tree and the landmark outside it.

## The weather

`world_weather.c`: a setting (`vg_weather`, the app's `wx`), the target that
follows from it, and two numbers on their way there, `weather.fall` and
`weather.cover`. Everything else asks those: each block of his home has its
turn to be white (`snow_order`), a prop is on the list of those that carry
snow (`SNOW_ON_PROP`; `SNOW_WHERE_LIT` whitens the light greens of a bush or a
pine), and what doesn't go with snow asks before it is put there. `world_winter.c`
has what winter makes of the rest, out of the same number. What has to change
its place in one go (the scarecrow's hat, the wreath) does so out of sight. At 0 and 0 not one pixel is different,
but for the tree, the wreath and the lamps of Advent when the setting is on. Flakes ask the text itself how far
off it is (`words_room`), so a layout has no numbers for them, and whatever
chance decides about a block asks by `lap_column`: the plain column jumps when
his x starts again. `snow.c` checks both, and the colour of the evening, and
that the puddle, or its ice, is under him in every age, on
every glass of `matrix.py`. On a board `voxel weather 60 100`
is the `--snow .6,1` of above, `voxel weather 2` the setting.

`matrix.c`, `crossing.c`, `taps.cpp`, `places.c`, `waits.c`, `twin.c`, `hours.c`, `rhythm.c`, `leaving.c`, `doors.c`, `limbs.c` (no part of him apart from the rest), `frames.c` and `probe.c` belong to the checks; `stub/lvgl.h` is as much of
LVGL as its fonts need.
