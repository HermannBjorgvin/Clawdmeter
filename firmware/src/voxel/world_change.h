#pragma once
#include "world_parts.h"

// The change between the meters and the world, on the inside. What is the same
// for every home screen is in world_change.c. There are two of them:
//   the corner   Clawd sits in a corner beside bars or cards. The bars drop to
//                the foot of the glass, he runs out of his corner and comes into
//                the world from the edge (world_change_corner.c, and for the
//                things on the screen world_change_cards.c)
//   the rings    a round glass. The rings, the clock and Clawd are where the
//                world has them: he stays where he is, and the land comes up
//                out of the floor under his feet (world_change_rings.c)
// What a home screen has to say is at the end of this header.

typedef struct { float a, b; } Span;   // seconds of the clock u: 0 are the meters, end is the world
struct Times {                         // of the corner
    float end;                         // everything is where it belongs
    Span sky;                          // the glow comes up as one sheet
    float land;                        // and then the land
    float shut;                        // on the way back the land has to be gone by then, at least
    Span orb;                          // the sun or the moon
    float own_words;                   // the world writes its words itself from here on
    float bars_home;                   // and has the bars, and the word of the spinner
    float enter;                       // he comes into the world, not before
    float corner;                      // he comes back into his corner, not later
    float hop, side, half, up;         // his hops: in the corner so many cells up and pixels aside; half of the land he can cross; and there so many cells up
};

// ---- What there is to remember

typedef struct { int state; float t, x, x0, v, walked; int stay, next, large, low; } Corner;       // x: pixels of the panel, his middle. large: he still has cells of that size, and his feet are at low; 0: as in the corner
enum { SITS, HOPS, RUNS, GONE_OFF, TURNS, COMES, SETTLES, LOOKS_IN };     // the last: large, over the right edge
typedef struct {
    int state;
    float t, x, v, walked;             // x: cells from the middle of the picture
    int stay, ride, anim, mirrored;
    float turn, air;                   // air: how high he is when he is called
    float from, back;                  // he was at the glass, at that distance, and has been on his way back to the lane for so many seconds; from 0: he wasn't
    uint8_t put[6];                    // the drawings in which he puts away what he holds
    int puts;
    int stows;                         // or he puts away his abacus, from that key on (abacus_stows). -1: he hasn't got it
    float inside;                      // he is in his house or on a quay, and has to come so much nearer before he can turn aside
    float hops;                        // out of his boat: so far to the right it is onto the quay
} Land;
enum { OUT, ENTERS, LIVES, JUMPS, RUNS_OUT, LEAVES_LAND, BACKS_OUT, TURNS_BACK };

// Whatever has a place at both ends goes from one to the other on a spring of
// its own: where it is, how large and what shape all go by its p, so it takes
// the straight way, from wherever it is and as fast as it is when somebody
// turns the change round. p: 0 at the meters, 1 in the world, and a little
// beyond while it lands.
typedef struct { float p, v; } Spring;
// One step of it towards to. response: seconds, the time of one swing without
// damping; damping 1: it arrives without going too far. Less than a pixel from
// its place and nearly still it is there.
static inline void spring_step(Spring* s, float to, float response, float damping, float d) {
    const float w = 6.2831853f / response;
    s->v += (w * w * (to - s->p) - 2 * damping * w * s->v) * d;
    s->p += s->v * d;
    if (fabsf(to - s->p) < .0015f && fabsf(s->v) < .03f) {
        s->p = to;
        s->v = 0;
    }
}
// The corner's: the clock, the two numbers, what is only on the meters, the two
// bars and their cards, the word of the spinner, the sky.
enum { GO_CLOCK, GO_NUMBER, GO_NUMBER_WEEK, GO_GOES, GO_BAR, GO_BAR_WEEK, GO_CARD, GO_CARD_WEEK, GO_WORD, GO_SKY, GO_COUNT };
// The rings': the battery and the lines over and under the numbers, and the two
// numbers. The rings and the clock are the same on both sides.
enum { RING_GOES, RING_NUMBERS, RING_COUNT };

// Round: every part of the world goes its own way there and back.
typedef struct { float p, v; } Track;  // p: 0 at the meters, 1 in the world
typedef struct {
    float t;                           // seconds since the last tap
    Track letters, glow, stars, orb, dim, dark, solid, soft, tall;
    Spring go[RING_COUNT];             // the lettering
    float reach, speed;                // of the land, in cells from his feet
    int state;                         // of his
    float s, s_from, turn, turn_from;  // for how long, and counted from what; how far he has turned, and from where
    float x, at, from;                 // where he is, from the middle of the picture and in the world, and where he came to rest
    float at_from, aside;              // on the floor of the meters: from there so far to the side
    VgDial dial;
    int anim, frame, mirrored, stride;
    float lines;                       // there is room over him for the lines under the two numbers
    float frame_ms, rushes;            // rushes: so many times faster he plays what he was playing on the meters
    uint16_t colors[N_CLAWD_COLORS];   // of his, between flat and solid
    int drawn, all_was;                // a picture of it, and one of all of the glass
    int at_sea;                        // tapped again when his boat was on its way out: first he is done and the last of the water gone
} Rings;

typedef struct {
    Parts parts;
    VgMeters m;
    Written w[N_WRITTEN];
    int seen[4];                       // where something was in the last picture that was painted whole
    uint16_t seen_bg;
    float u, v;
    int dir;                           // 1 into the world
    int live;                          // the world runs
    Corner corner;
    Land land;
    float gone;                        // seconds since he left a stage
    int left_land;                     // it was that one
    float stand, cam, cam_speed, brake;        // the camera waits there until he has caught up with it; how fast it went; for how long it has slowed down
    int hold;
    float thud;                        // since he landed in the world, below 0: he hasn't
    float ms, star_ms;                 // since it began
    char word[44];                     // of the spinner, the same all the way
    uint8_t battery[48 * 48 / 2];      // 4 bits a pixel
    Spring go[GO_COUNT];               // of the corner (world_change_cards.c)
    int again, stopped;                // the world has to be told what to write anew
    Rings rings;
} Show;
extern Show* show;

static inline float px(void) { return glass.h / 480.0f; }      // of the tables for the corner, in pixels of this panel
static inline float ramp(float u, Span s) { return clampf((u - s.a) / (s.b - s.a), 0, 1); }
static inline float to(float u, float a, float b) { return ease(clampf((u - a) / (b - a), 0, 1)); }
static inline float over_span(float u, Span s) { return ease(ramp(u, s)); }
// How much there is to see of what is at k of its size. A spring comes to its
// end ever more slowly, and at a tenth of its size a word is only a speck.
static inline float seen(float k) { return clampf((k - .12f) / .88f, 0, 1); }
static inline float ease_out(float u, float p) { return 1 - powf(1 - clampf(u, 0, 1), p); }
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float rim(int side) { return side < 0 ? 0 : glass.w; }
uint32_t mix_rgb(uint32_t a, uint32_t b, float t);

// ---- Lettering on its way (world_change_words.c)

Text text_of(const VgLine* l);         // as it stands on the meters
Text text_at_home(int which);          // and as the world writes it, WRITTEN_...
Text held(Text t, float at);
Text text_mix(Text a, Text b, float t);
float size_of(const Text* t);
void say(Text t);
void grown(Text t, float k, float at, float up);         // a piece at k of its size, held there
void sinks(Text t, float x, float y, float p);           // a number the world doesn't write: p of its way there, smaller and smaller, and at the end it is gone
void spinner_read(const char* line);   // the word on the meters: show->word, show->star_ms
const char* star_now(void);
void battery_read(void);               // show->m is new
void battery_left(float k, uint32_t c);           // k of it, drawn in to its middle (world_change.c)

// ---- What a home screen has to say

struct HomeScreen {
    void (*begin)(int from_world);
    void (*turn)(void);                // somebody has tapped: show->dir is new
    void (*step)(float d);             // so many seconds go by
    void (*read)(void);                // show->m is new, or what the world writes: into show->w
    void (*draw)(float u, float dt);   // the picture: struct Change, the parts, and world_picture
    int (*in_world)(void), (*at_meters)(void);             // it has arrived
    float end;
    void (*leave)(void);               // it is over, at either end or in between; 0: nothing to clear away
};
extern const struct HomeScreen CORNER_HOME, RINGS_HOME;
#define CORNER_END 2.05f

// And the corner about the things beside him (world_change_cards.c)

const struct Times* moments(void);
float home_camera(void);               // where on his lap the camera waits for him
void home_begin(int from_world);       // the springs, at that end
void home_step(float d);               // and so many seconds of them
int home_rests(int world);             // all of them are at that end, 0 the meters'
int home_words_rest(void), home_bars_rest(void);       // the lettering is in the world, and the bars and the word under them
void home_read(void);                  // show->m or what the world writes (show->w) is new
void home_pose(float u);               // puts all of it on the list of parts, where it is at u
void home_window(void);                // and there the world is to be seen: after home_pose
