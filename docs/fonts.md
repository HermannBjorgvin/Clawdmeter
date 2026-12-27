# Generate firmware fonts

`firmware/src/font_*.c` contains the LVGL bitmap fonts. Run the converter
from the repository root. The commands below use the bundled font files;
their presence does not grant redistribution rights (see the README's
asset notice).

```bash
npm install -g lv_font_conv@1.5.3

for size in 56 34; do
  lv_font_conv --font assets/TiemposText-400-Regular.otf -r 0x20-0x7E \
    --size "$size" --format lvgl --bpp 4 --no-compress \
    -o "firmware/src/font_tiempos_${size}.c" --lv-include "lvgl.h"
done

# The clock on the medium header: digits, ":", space and the letters of
# "AM", "PM" and "Usage". After the LVGL 9 steps, set line_height = 47 and
# base_line = 10 (the full ASCII range's).
lv_font_conv --font assets/TiemposText-400-Regular.otf \
  -r 0x20,0x30-0x3A,0x41,0x4D,0x50,0x55,0x61,0x65,0x67,0x73 \
  --size 44 --format lvgl --bpp 4 --no-compress \
  -o firmware/src/font_tiempos_44.c --lv-include "lvgl.h"

# The whole alphabet at that size, a font of its own for Voxel World and the
# round home screen: the linker leaves it out of the images without them.
lv_font_conv --font assets/TiemposText-400-Regular.otf -r 0x20-0x7E \
  --size 44 --format lvgl --bpp 4 --no-compress \
  -o firmware/src/font_tiempos_44_text.c --lv-include "lvgl.h"

for size in 48 28 24 20 18 16 14 12; do
  lv_font_conv --font assets/StyreneB-Regular.otf -r 0x20-0x7E \
    --size "$size" --format lvgl --bpp 4 --no-compress \
    -o "firmware/src/font_styrene_${size}.c" --lv-include "lvgl.h"
done

# The percentage on medium cards: digits, "%", "-", "s" (the firmware-update
# countdown, "24 s") and space only. After the LVGL 9 steps below, set
# line_height = 33 and base_line = 7 (the full ASCII range's at this size) so
# it lines up like the other sizes.
lv_font_conv --font assets/StyreneB-Regular.otf -r 0x20,0x25,0x2D,0x30-0x39,0x73 \
  --size 32 --format lvgl --bpp 4 --no-compress \
  -o firmware/src/font_styrene_32.c --lv-include "lvgl.h"

for size in 32 24 20 18; do
  lv_font_conv --font assets/DejaVuSansMono.ttf \
    -r 0x20-0x7E,0xB7,0x2026,0x2722,0x2733,0x2736,0x273B,0x273D \
    --size "$size" --format lvgl --bpp 4 --no-compress \
    -o "firmware/src/font_mono_${size}.c" --lv-include "lvgl.h"
done
```

For the subset fonts (Styrene 32, Tiempos 44), also add a line under the
`Opts:` header saying which glyphs they hold and that the line metrics are
the full range's, so nobody draws other text with them.

Keep `--no-compress`. This converter emits the LVGL 8 structure layout;
match the generated files to the LVGL 9 structures used in this repository:

1. Remove version guards around `font_dsc` and the exported font structure.
2. Remove the `font_dsc.cache` initializer.
3. Set `release_glyph = NULL`, `kerning = 0`, and `static_bitmap = 0` on the font.
4. Set `fallback = NULL` and `user_data = NULL`.

Compare against a checked-in font before replacing it. Build and render the
simulator afterward: a successful compile alone does not prove the glyphs
render. Check the 240×240 layout as well as 480×480. Styrene and Tiempos
contain ASCII only; new symbols need a font with the corresponding glyphs.
