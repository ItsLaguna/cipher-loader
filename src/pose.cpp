// How a gesture is held. In Metal Gear Online it keeps you in place until a button ends it, and the left stick turns it into others.
// This game has no such action, but it can play a row of animations and wait at one of them: the start, the pose, the end. Which one
// comes next, and what each of them is, is in the game's memory while it plays, and is changed here, on the game's own thread.
#include "common.h"
#include "gestures.h"
#include "scan.h"
bool g_pose_ok;
typedef uint64_t (*StepFn)(uint8_t *, uint32_t, uint32_t, void *); static StepFn o_step;
enum { START, POSE, END, END_IT = -2 }; // END_IT: as the gesture that is wanted
// What the game keeps for a character while it plays them: their paths, how each is played, which one it is, and what is to be done
enum { PATHS = 0x38, HOW = 0xb8, AT = 0x1a0, DO = 0x248, WAIT = 1, REPEAT = 4, DO_PLAY = 4, DO_JUMP = 8 };
static const uint64_t PATH = (1ull << 50) - 1; // without its type
static volatile int s_asked = -1, s_start = -1, s_first = -1, s_shown = -1, s_want = -1; static volatile DWORD s_seen; static volatile bool s_on, s_over, s_mixed; // s_mixed: the pose is the one of blend.cpp

static bool s_ending; // the end is next
static void step(uint8_t *me, uint32_t who)
{
    uint8_t *list = *(uint8_t **)(me + 0x38), *all = *(uint8_t **)(me + 0x68); if (!list || !all || who != *(uint32_t *)(list + 0x24)) return; // only the first one, which is you
    uint8_t *c = all, *at = c + AT, *todo = c + DO; uint64_t *path = (uint64_t *)(c + PATHS);
    auto is = [&](int i, uint64_t h) { return (path[i] & PATH) == h; }; auto put_path = [&](int i, uint64_t h) { path[i] = (path[i] & ~PATH) | h; };
    if (const int g = s_asked; g >= 0 && *at == START && is(START, GESTURES[g].hash[0]) && is(POSE, GESTURES[g].hash[1]) && c[HOW + POSE] == (WAIT | REPEAT)) { s_asked = -1; s_start = s_first = s_shown = s_want = g; s_over = false; s_seen = GetTickCount(); s_mixed = blend_ready(g); if (s_mixed) { put_path(POSE, blend_name()); blend_begin(g); blend_step(false); } put("gestures: held%s", s_mixed ? ", with poses that are mixed" : ""); s_on = true; } // the one that was just asked for
    if (!s_on || s_over) return;
    if (*at > POSE || !is(START, GESTURES[s_start].hash[0]) || !is(POSE, s_mixed ? blend_name() : GESTURES[s_shown].hash[1])) { s_over = true; return; }
    if (s_mixed) { if (blend_ready(s_start)) blend_step(*at == POSE); else { put("! gestures: the pose to mix is gone"); s_want = END_IT; } }
    s_seen = GetTickCount(); if (*todo & (DO_PLAY | DO_JUMP)) return; // it is just about to
    if (const int w = s_want; w == END_IT) { if (*at == START) return; // it is finished first
         put_path(END, s_mixed && blend_swapped(s_first) ? GESTURES[NGESTURES - 1].hash[2] : GESTURES[s_mixed ? s_first : s_shown].hash[2]); s_ending = true; }
    else if (!s_mixed && *at == POSE && w >= 0 && w != s_shown) { put_path(POSE, GESTURES[w].hash[1]); *todo |= DO_PLAY; s_shown = w; } // it goes over softly by itself
}
// The pose goes on underneath while the end fades in, and tells that it is over each time it starts again, which is every second. The game would
// take that for the end of the end, and leave it out. So the end counts as one that waits for a while. All of them are longer than that.
enum { FADE = 550 };
static uint64_t h_step(uint8_t *me, uint32_t who, uint32_t what, void *with)
{
    static DWORD since; if (what != 10 || (s_asked < 0 && !s_on)) return o_step(me, who, what, with);
    s_ending = false; step(me, who); uint8_t *list = *(uint8_t **)(me + 0x38), *c = *(uint8_t **)(me + 0x68); if (!list || !c || who != *(uint32_t *)(list + 0x24)) return o_step(me, who, what, with);
    if (since && (c[AT] != END || !s_over || GetTickCount() - since > FADE)) since = 0;
    const bool wait = since && !(c[HOW + END] & WAIT); if (wait) c[HOW + END] |= WAIT;
    const uint64_t r = o_step(me, who, what, with); if (wait) c[HOW + END] &= ~WAIT;
    if (since && c[AT] != END) { put("! gestures: the end was cut short after %lu ms", GetTickCount() - since); since = 0; }
    if (s_ending) { c[AT] = END; c[DO] |= DO_PLAY; s_over = true; since = mark(GetTickCount()); } // after it, or it would be asked at once if it is over
    return r;
}

void pose_ask(int g) { s_on = false; s_asked = g; }
bool pose_asked() { return s_asked >= 0; }
bool pose_on() { return s_on && !s_over && GetTickCount() - s_seen < 500; }
bool pose_mixed() { return s_mixed; }
bool pose_ending() { return s_on && s_over && GetTickCount() - s_seen < FADE; } // its end has just begun
int pose_first() { return s_first; }
void pose_want(int g, bool first) { if (g < 0 || g >= NGESTURES || !pose_on() || s_want == END_IT) return; if (first) s_first = g; s_want = g; } // first: also what it goes back to
void pose_end() { s_want = END_IT; }
void pose_start(uint8_t *base, HookBoth hook)
{
    static const uint8_t SIG[] = { 0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x38,0x8b,0xda,0x8b,0xf2,0x2b,0x58,0x24,0x48,0x8b,0xf9,0x48,0x69,0xdb,0x50,0x02,0,0,0x48,0x03,0x59,0x68,0x45,0x85,0xc0 };
    uint8_t *f = nullptr; int n = scan_one(base, SIG, sizeof SIG, &f); if (n == 1) o_step = (StepFn)hook(f, 15, (void *)h_step); // 15 bytes are 4 whole instructions
    g_pose_ok = o_step != nullptr; put(g_pose_ok ? "gestures: they can be held" : "! gestures: they can't be held in this version (%d)", n);
}
