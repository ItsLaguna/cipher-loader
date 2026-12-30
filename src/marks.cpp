// The player's own markers in the world, in the look of Metal Gear Online's: the color of its kind, and its picture where the letter would be. The game draws
// each marker with a function of its own, every frame; this comes right after it. Its four corners and its texts have their color at +0x50
#include "common.h"
#include <cstring>
#include <vector>
enum { DRAW = 0x8a5c80, UI_TABLE = 0x2184f90, MARKS = 5 };
typedef void (*DrawFn)(uint8_t *, const uint8_t *, float); static DrawFn o_draw; static uint8_t *s_exe;
const float MARK_COLORS[3][3] = { { 222 / 255.f, 131 / 255.f, 43 / 255.f }, { 219 / 255.f, 71 / 255.f, 84 / 255.f }, { 65 / 255.f, 235 / 255.f, 198 / 255.f } }; // enemy, attack, defend

// ---- which marker is of which kind: the game has five, and doesn't know kinds. They are told apart by who has it, or by its place, which is at +0x10. The number at +0x28 goes up with each one that is placed, and makes the letter
struct Entry { uint8_t of[0x30], id[16]; }; struct Kind { int kind = -1; float at[3] = {}; uint16_t who = 0xffff; }; static std::vector<Kind> s_kinds; static Entry s_before[MARKS]; static bool s_snap, s_fresh;
static bool entries(Entry *to)
{
    uint8_t *g = ((uint8_t *(*)())(s_exe + 0xbff050))(), *m = g ? *(uint8_t **)(g + 0x98) : nullptr; m = m ? *(uint8_t **)(m + 0x80) : nullptr; if (!m) return false;
    const uint8_t *list = *(uint8_t **)(m + 0x90), *ids = *(uint8_t **)(m + 0xa0); if (!list || !ids) return false; const uint8_t *e = *(uint8_t **)(list + 0x10); if (!e) return false; e += (size_t)*(uint32_t *)(list + 0x18) * 0x30;
    for (int i = 0; i < MARKS; i++) memcpy(to[i].of, e + i * 0x30, 0x30), memcpy(to[i].id, ids + i * 16, 16); return true;
}
static bool is_on(const Entry &e) { return (e.of[0x1f] & 2) != 0; } static uint16_t who_of(const Entry &e) { uint16_t w; memcpy(&w, e.id + 8, 2); return w; }
static void place_of(const Entry &e, float *to) { memcpy(to, e.of + 0x10, 12); }
static bool is_of(const Kind &k, const Entry &e) { if (!is_on(e) || who_of(e) != k.who) return false; if (k.who != 0xffff) return true; float p[3]; place_of(e, p); for (int a = 0; a < 3; a++) if (!(p[a] - k.at[a] < .3f && k.at[a] - p[a] < .3f)) return false; return true; }
void marks_before()
{
    s_snap = o_draw && entries(s_before); if (!s_snap) return; for (size_t i = 0; i < s_kinds.size();) { bool there = false; for (auto &e : s_before) there |= is_of(s_kinds[i], e); if (there) i++; else s_kinds.erase(s_kinds.begin() + i); } // those that are gone
}
void marks_after(int kind) // the one that is there now and wasn't, or that is somewhere else
{
    Entry now[MARKS]; s_fresh = false; if (!s_snap || !entries(now)) return; s_snap = false; int at = -1; for (int i = 0; i < MARKS; i++) if (is_on(now[i]) && (!is_on(s_before[i]) || memcmp(now[i].of + 0x10, s_before[i].of + 0x10, 12) || who_of(now[i]) != who_of(s_before[i]))) { at = i; if (!is_on(s_before[i])) break; }
    static int n; if (at < 0) { if (n++ < 40) put("! markers: the new one wasn't found"); return; } Kind k; k.kind = kind >= 0 && kind < 3 ? kind : -1; k.who = who_of(now[at]); place_of(now[at], k.at); s_kinds.insert(s_kinds.begin(), k); if (s_kinds.size() > 16) s_kinds.pop_back(); if (n++ < 40) put("markers: place %d, number %d, is of kind %d, on %d, at %.1f %.1f %.1f", at + 1, now[at].of[0x28] & 31, k.kind, k.who == 0xffff ? -1 : k.who, k.at[0], k.at[1], k.at[2]);
}
static int kind_of(int i) // -1: placed in another way, such as on the map
{
    if (i < 0 || i >= MARKS || s_kinds.empty()) return -1; static Entry e[MARKS]; static DWORD at; static bool ok; const DWORD now = GetTickCount(); if (now != at || !s_fresh) at = now, s_fresh = true, ok = entries(e); if (!ok) return -1; for (auto &k : s_kinds) if (is_of(k, e[i])) return k.kind; return -1;
}

static int number_of(int drawn) // where the one with that letter is in the list, whatever was taken away before it
{
    Entry e[MARKS]; if (!entries(e)) return -1; for (int i = 0; i < MARKS; i++) { uint16_t n; memcpy(&n, e[i].of + 0x28, 2); if (is_on(e[i]) && (n & 31) == drawn) return i; } static int n; if (n++ < 6) { uint16_t q[MARKS]; for (int i = 0; i < MARKS; i++) memcpy(&q[i], e[i].of + 0x28, 2); put("! markers: number %d is drawn, the list has %d %d %d %d %d", drawn, q[0], q[1], q[2], q[3], q[4]); } return -1;
}

// ---- drawing
struct Drawn { uint8_t *me = nullptr; uint64_t letter = 0; int kind = -1, far_ = 0, number = 0; bool sign = false, on = false; float was[7][4] = {}; uint64_t room = 0; DWORD seen = 0; }; static Drawn s_drawn[16];
static const int PARTS[7] = { 0xb8, 0xc0, 0xc8, 0xd0, 0xd8, 0xe0, 0xe8 };
template <class... A> static void ui_call(int slot, A... a) { uint8_t *ui = ((uint8_t *(*)())(s_exe + 0x50b580))(); if (ui && *(uint8_t **)ui == s_exe + UI_TABLE) ((uint64_t (*)(void *, A...))(*(void ***)ui)[slot / 8])(ui, a...); }
static uint8_t *part(uint8_t *me, int i) { return *(uint8_t **)(me + PARTS[i]); }
static void plain(Drawn &d, uint8_t *me) // as the game has it
{
    if (!d.on) return; d.on = false; if (*(uint64_t *)(me + 0xe8) != d.letter) return; for (int i = 0; i < 7; i++) if (uint8_t *p = part(me, i)) memcpy(p + 0x50, d.was[i], 12); *(int *)(me + 0x14) = -1; // it writes its texts again
}
static void draw(uint8_t *me, const uint8_t *what)
{
    Drawn *d = nullptr; for (auto &x : s_drawn) if (x.me == me) { d = &x; break; } const bool mine = (*(uint32_t *)(what + 8) & 0x400000) && *(uint64_t *)(me + 0x28); const int number = *(int *)(me + 0x18) & 31, kind = mine && g_set.ping_look ? kind_of(number_of(number)) : -1;
    if (kind < 0) { if (d) plain(*d, me); return; } const DWORD now = GetTickCount(); if (!d) { d = &s_drawn[0]; for (auto &x : s_drawn) if (!x.me || (int)(x.seen - d->seen) < 0) { d = &x; if (!x.me) break; } const uint64_t room = d->room; *d = Drawn(); d->room = room; d->me = me; } d->seen = now;
    const uint64_t letter = *(uint64_t *)(me + 0xe8); if (!letter) return; if (d->letter != letter) d->on = false; if (!d->on) for (int i = 0; i < 7; i++) if (uint8_t *p = part(me, i)) memcpy(d->was[i], p + 0x50, 16);
    const bool sign = chat_signs(); const int far_ = *(int *)(me + 0x14); if (sign && (!d->on || !d->sign || d->kind != kind || d->far_ != far_ || d->number != number)) { // the game has written the letter again
        static const char *const SIGN[3] = { "<I=G=CIPHER_M0>", "<I=G=CIPHER_M1>", "<I=G=CIPHER_M2>" }; if (!d->room) ui_call(0x6f8, &d->room, 8); if (d->room) ui_call(0x738, letter, d->room, 8, SIGN[kind], (uint8_t)0, (uint8_t)1); }
    d->on = true; d->letter = letter; d->kind = kind; d->far_ = far_; d->number = number; d->sign = sign; for (int i = 0; i < 7; i++) if (uint8_t *p = part(me, i)) memcpy(p + 0x50, MARK_COLORS[kind], 12); // how see-through it is stays
    static int n; if (n++ < 1) put("markers: the first one has its color%s", sign ? " and its picture" : "");
}
static void h_draw(uint8_t *me, const uint8_t *what, float size) { o_draw(me, what, size); draw(me, what); }
void marks_start(uint8_t *base, HookBoth hook)
{
    static const uint8_t IS[18] = { 0x48,0x8b,0xc4,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x68,0xa1 }, LETTER[] = { 0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10 }, COLOR[] = { 0x0f,0x28,0x02,0x0f,0x29,0x41,0x50,0xc3 }, UI[] = { 0x40,0x55,0x56,0x57 }; s_exe = base; const struct { uint32_t at; const uint8_t *is; size_t n; } ALL[4] = { { DRAW, IS, 18 }, { 0x8a6a80, LETTER, sizeof LETTER }, { 0x1ad4470, COLOR, sizeof COLOR }, { 0x50a360, UI, sizeof UI } };
    for (auto &a : ALL) if (IsBadReadPtr(base + a.at, a.n) || memcmp(base + a.at, a.is, a.n)) { put("! markers: they keep the game's look, %x is not as expected", a.at); return; }
    if ((o_draw = (DrawFn)hook(base + DRAW, 18, (void *)h_draw))) put("markers: they can have their color"); else put("! markers: they keep the game's look");
}
