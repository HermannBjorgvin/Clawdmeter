// The Clawd on the line of a round panel (mascot_line.cpp), the real one, with a
// glass to be seen on. Everything else around the director is as in
// test_director.
#define ON_THE_LINE
#include "../test_director/fake_actors.cpp"
#include "../../src/mascot_line.cpp"
#include "glass.h"

lv_event_cb_t fake_draw = nullptr;
uint16_t glass[GLASS][GLASS];
int painted = 0;
static bool all_changed = true;
static lv_area_t changes[64];
static int n_changes = 0;

int round_rim(void) { return GLASS_RIM; }
int usage_rate_group(void) { return world.activity; }
const char* performer_pick(int group, bool calm, bool (*fits)(const char*)) {
    static const char* const CALM[] = { "magnifier", "walking" };
    static const char* const SHOW[] = { "laptop", "dancing", "skateboard", "soccer", "racing car", "cloud", "sailing scene", "jumping happy" };
    static unsigned n = 0;
    (void)group;
    for (;; n++) {
        const char* const s = calm ? CALM[n % 2] : SHOW[n % 8];
        if (fits(s)) { n++; return s; }
    }
}

// ui_round.cpp's part.
RoomGlass glass_texts;
static const ClawdAnim* scene = nullptr;
static RoomPlan room;
static RoomMove way;
static bool aside = false;
static int16_t out[ROOM_STEPS];
void glass_says(int number_half, int left_half, int right_half) {
    glass_texts = {};
    glass_texts.columns = 2;
    glass_texts.feet = GLASS_FEET - GLASS / 2;
    glass_texts.cell = GLASS_CELL;
    glass_texts.rim = GLASS_RIM;
    glass_texts.middle = {-11, 99 - GLASS / 2, 11, 135 - GLASS / 2};      // the battery
    for (int c = 0; c < 2; c++) {
        const int half[ROOM_ROWS] = {c ? 25 : 37, number_half, c ? right_half : left_half}, y[ROOM_ROWS] = {124, 184, 216}, cap[ROOM_ROWS] = {14, 40, 15};
        for (int r = 0; r < ROOM_ROWS; r++)
            glass_texts.text[c][r] = {(int16_t)((c ? 92 : -92) - half[r]), (int16_t)(y[r] - cap[r] - GLASS / 2), (int16_t)((c ? 92 : -92) + half[r]), (int16_t)(y[r] + 1 - GLASS / 2)};
    }
}
// One column, over him: an account without a 5-hour limit.
void glass_says_one(int number_half, int under_half) {
    glass_says(number_half, 0, 0);
    glass_texts.columns = 1;
    glass_texts.middle = {};
    const int half[ROOM_ROWS] = {25, number_half, under_half};
    for (int r = 0; r < ROOM_ROWS; r++) {
        glass_texts.text[0][r].x0 = -half[r];
        glass_texts.text[0][r].x1 = half[r];
        glass_texts.text[0][r].y0 += 12;             // and a little lower
        glass_texts.text[0][r].y1 += 12;
    }
}
int glass_out(int row) { return out[row]; }
bool glass_covers_text(void) {
    const RoomText& b = glass_texts.middle;            // as large as it still is
    const int half = (b.x1 - b.x0) * (100 - out[ROOM_MIDDLE]) / 200, up = (b.y1 - b.y0) * (100 - out[ROOM_MIDDLE]) / 200, middle = (b.y0 + b.y1) / 2;
    for (int y = middle - up; y < middle + up; y++) for (int x = -half; x < half; x++) if (glass[y + GLASS / 2][x + GLASS / 2]) return true;
    for (int c = 0; c < glass_texts.columns; c++) for (int r = 0; r < ROOM_ROWS; r++) {
        const RoomText& t = glass_texts.text[c][r];
        const int dx = GLASS / 2 + (glass_texts.columns == 1 ? 0 : c ? out[r] : -out[r]);
        for (int y = t.y0; y < t.y1; y++) for (int x = t.x0; x < t.x1; x++) if (glass[y + GLASS / 2][x + dx]) return true;
    }
    return false;
}
static void go(void) {
    static const int16_t HOME[ROOM_STEPS] = {};
    room_go(&way, aside ? room.step : HOME, millis());
}
bool round_fits(const ClawdAnim* a) { return room_plan(glass_texts, a).fits; }
const RoomPlan& round_room(const ClawdAnim* a) {
    if (scene != a) {
        scene = a;
        room = {true, {}, 1, 0};
        if (a) { room = room_plan(glass_texts, a); go(); }
    }
    return room;
}
void round_step_aside(bool on) {
    aside = on;
    go();
    room_at(&way, millis(), out);
}
bool round_clear(uint16_t frame) { return !scene || !room_moving(&way, millis()) || room_clear(glass_texts, out, scene, frame); }

void fake_changed(const lv_area_t* a) {
    if (!a || n_changes == 64) all_changed = true;
    else changes[n_changes++] = *a;
}
// LVGL's part: what has changed is wiped and painted again, nothing else.
static lv_area_t box;
static uint16_t (*sheet)[GLASS] = glass;
static bool empty = true;
bool paper_open(lv_event_t*, Paper* p) {
    *p = { &sheet[0][0], GLASS, box.x1, box.y1, box.x2 + 1, box.y2 + 1 };
    return true;
}
static void paint(lv_area_t a) {
    a = { LV_MAX(a.x1, 0), LV_MAX(a.y1, 0), LV_MIN(a.x2, GLASS - 1), LV_MIN(a.y2, GLASS - 1) };
    if (a.x2 < a.x1 || a.y2 < a.y1) return;
    for (int y = a.y1; y <= a.y2; y++) memset(&sheet[y][a.x1], 0, (a.x2 - a.x1 + 1) * 2);
    box = a;
    fake_draw(nullptr);
    painted += (a.x2 - a.x1 + 1) * (a.y2 - a.y1 + 1);
}
void glass_refresh(void) {
    painted = 0;
    if (all_changed) paint({ 0, 0, GLASS - 1, GLASS - 1 });
    else for (int i = 0; i < n_changes; i++) paint(changes[i]);
    all_changed = false;
    n_changes = 0;
    if (!painted) return;
    empty = true;
    for (int y = 0; y < GLASS_FEET && empty; y++) for (int x = 0; x < GLASS && empty; x++) empty = !glass[y][x];
}
bool glass_is_right(void) {
    static uint16_t whole[GLASS][GLASS];
    sheet = whole;
    paint({ 0, 0, GLASS - 1, GLASS - 1 });
    sheet = glass;
    return memcmp(whole, glass, sizeof(glass)) == 0;
}
bool glass_empty(void) { return empty; }

// As mascot.cpp hands it over.
bool mascot_seated(void) { return line_seated(); }
bool mascot_away(void) { return line_away(); }
bool mascot_busy(void) { return line_busy(); }
bool mascot_acting(void) { return line_acting(); }
bool mascot_free(void) { return line_free(); }
bool mascot_out(void) { return line_out(); }
bool mascot_performs(void) { return line_on(); }
bool mascot_perform_group(int g, uint32_t ms, bool calm) { return line_perform(performer_pick(g, calm, line_fits), ms); }
bool mascot_in_attention(void) { return line_in_attention(); }
void mascot_autonomy(bool on) { line_autonomy(on); }
bool mascot_act(const char* a, uint8_t n, bool snappy, uint16_t pct) { return line_act(a, n, snappy, pct); }
void mascot_leave(uint16_t pct) { line_leave(pct); }
void mascot_return(int, uint16_t pct) { line_return(pct); }
bool mascot_hurry_home(void) { return line_hurry_home(); }
bool mascot_lurk(void) { return line_stroll(); }
void mascot_place_away(void) { line_place_away(); }
void mascot_reset(void) { line_reset(); }
void mascot_attention(bool on, bool to_seat) { line_attention(on, to_seat); }
void mascot_set_minimal(bool on) { line_set_minimal(on); }
MascotPlace mascot_place(void) { return line_place(); }
void mascot_tick(void) { line_tick(); }
lv_obj_t* mascot_create(lv_obj_t*, int, int, int) { return line_create(nullptr, GLASS / 2, GLASS_FEET, GLASS_CELL); }
void mascot_destroy(void) {
    line_destroy();
    scene = nullptr;                   // as round_create does
    memset(&way, 0, sizeof(way));
    memset(out, 0, sizeof(out));
    aside = false;
    all_changed = true;
}

static void corner_on_screen(OnScreen* s) {
    s->corner = shown.art && !glass_empty();
    s->big = false;
}
bool fake_corner_seated_still(void) { return line_seated(); }
bool fake_corner_autonomy(void) { return autonomy; }
int  line_dx(void) { return shown.art ? shown.dx : 999; }
