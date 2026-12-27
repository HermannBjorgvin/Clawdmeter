# Clawd's animations

The official Anthropic animations, one file each, as the firmware plays them.
`tools/convert_official_clawd.js` writes these files from
`research/clawd-official/`; the frames are Anthropic's, so don't draw or
retouch them here. Names, loops and timing may be tuned, in the converter if
the change is to survive the next conversion.

```
# a comment
name waving                 the name the code asks for
category core               core or persona
origin 15 16                left and top of the frames on the 55 x 37 stage
loop 1-6                    the frames that repeat; without it, all of them
color o #d97757             a letter and its color, at most 15; . is nothing

frame 330 ms                how long this one stays
......oooooooooooo......    as many rows and cells as in every other frame
```

`firmware/pack_clawd.py` runs before every PlatformIO build. It checks the
files, stops with the file and line if something is wrong, and writes them
packed to `splash_animations.h` in the build folder, about a tenth of a byte a
cell. That header isn't checked in.
