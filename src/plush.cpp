// The plushie of Metal Gear Online, for the guards. The game has what it needs: a guard who sees a cardboard box with a pin-up on it walks there, stares at it
// for a while and shoots at it in the end, and for that the player needn't be in the box. A box that was left somewhere is a thing of its own with a number, and
// all that a guard does with it goes by the number. So the plushie gets a number too, one that is free among the boxes. Whoever asks for the box with that
// number is told where the plushie is, and that it lies there with a pin-up on it, the kind that is noticed from afar.
// Who can see it is for the game to say as well. Its eyes start from a list for each guard with all that is in sight and go on from there, with the distance,
// the angle and the time of day. The plushie is put into that list, if nothing is in between, and only for as long as they look.
#include "common.h"
#include "plush.h"
#include <math.h>
#include <atomic>
template <class T> static T get(const void *p, size_t at) { T v; memcpy(&v, (const uint8_t *)p + at, sizeof v); return v; }
static const uint32_t FIRST = 0x85f0, MANY = 8; // 0x84.. is a box. The numbers are far above those of real ones
enum { LIES = 2, PIN_UP = 5 }; // how the box is, and the pin-up that is for lying down
struct Plush { std::atomic<bool> there; uint64_t key; const void *group; bool named; float at[4], turn[4]; std::atomic<int> did; };
static Plush s_plush[MANY]; static std::mutex s_mtx; static std::atomic<int> s_count; static uint8_t *s_base; static std::atomic<uint32_t> s_whose; static volatile LONG s_boxes;
static Plush *of(uint32_t id) { id &= 0xffff; return id >= FIRST && id < FIRST + MANY ? &s_plush[id - FIRST] : nullptr; }

// Messages to a thing by its number
typedef int *(*SendFn)(void *, int *, uint32_t, uint64_t *); static SendFn o_send;
static const uint64_t PLACE = 0xd0a5d0c7e373ull, SHOT = 0xcee1306f436bull;
static int *h_send(void *me, int *to, uint32_t id, uint64_t *m)
{
    Plush *p = of(id); if (!p) return o_send(me, to, id, m); *to = -1; if (!m || !p->there) return to; // "there is none", as the game says it
    if (*m == PLACE) {
        uint8_t *b = (uint8_t *)m; { std::lock_guard<std::mutex> lk(s_mtx); memcpy(b + 0x10, p->turn, 16); memcpy(b + 0x20, p->at, 16); } b[0x30] = 1; *to = 0;
        const uint32_t from = (uint32_t)((uint8_t *)__builtin_return_address(0) - s_base); const int did = from >= 0x14d8870 && from < 0x14d8c00 ? PLUSH_NOTICED : 0; // where it begins
        if (did && !(p->did.fetch_or(did) & did)) put("gadgets: a guard has noticed the plushie");
    } else if (*m == SHOT) { *to = 0; if (!(p->did.fetch_or(PLUSH_SHOT) & PLUSH_SHOT)) put("gadgets: a guard shoots the plushie"); }
    return to;
}
// The boxes: where one is, whether the player is in it, what is on it, how it is, whose it is
typedef float *(*WhereFn)(void *, float *, uint32_t); typedef uint64_t (*AskFn)(void *, uint32_t, uint64_t, uint64_t); static WhereFn o_where; static AskFn o_in, o_poster, o_how, o_whose;
static float *h_where(void *me, float *to, uint32_t id) { Plush *p = of(id); if (!p) return o_where(me, to, id); std::lock_guard<std::mutex> lk(s_mtx); memcpy(to, p->at, 16); return to; }
static uint64_t h_in(void *me, uint32_t id, uint64_t a, uint64_t b) { return of(id) ? 0 : o_in(me, id, a, b); }
static uint64_t h_poster(void *me, uint32_t id, uint64_t a, uint64_t b) { return of(id) ? PIN_UP : o_poster(me, id, a, b); }
static uint64_t h_how(void *me, uint32_t id, uint64_t a, uint64_t b) { return of(id) ? LIES : o_how(me, id, a, b); }
static uint64_t h_whose(void *me, uint32_t i, uint64_t a, uint64_t b) { return of(0x8400 | (i & 0x1ff)) ? s_whose.load() : o_whose(me, i, a, b); } // asked without the kind
static void swap_to(void **s, void *to) { DWORD old, tmp; if (!VirtualProtect(s, 8, PAGE_READWRITE, &old)) return; InterlockedExchangePointer(s, to); VirtualProtect(s, 8, old, &tmp); }
static bool boxes() // the object is there once a mission is
{
    if (s_boxes) return s_boxes == 1; uint8_t *p = ((uint8_t *(*)())(s_base + 0xbff050))(); if (!p || IsBadReadPtr(p + 0x98, 8) || !(p = get<uint8_t *>(p, 0x98)) || IsBadReadPtr(p + 0x260, 8) || !(p = get<uint8_t *>(p, 0x260)) || IsBadReadPtr(p, 8)) return false;
    void **v = get<void **>(p, 0); const uint32_t at = (uint32_t)((uint8_t *)v - s_base); bool ok = !IsBadReadPtr(v, 0x30) && at > 0x2000000 && at < 0x2b00000; for (int i : { 0, 1, 2, 3, 5 }) ok = ok && (uint8_t *)v[i] > s_base + 0x1000 && (uint8_t *)v[i] < s_base + 0x1a10000;
    const uint32_t n = ((uint32_t (*)(void *, uint32_t))(s_base + 0xbf99c0))(((void *(*)())(s_base + 0xbf9a10))(), 0x8400 >> 9); if (!ok) { InterlockedExchange(&s_boxes, 2); put("! gadgets: the guards can't see the plushie (%x, %u)", at, n); return false; }
    o_where = (WhereFn)v[0]; o_in = (AskFn)v[1]; o_poster = (AskFn)v[2]; o_how = (AskFn)v[3]; o_whose = (AskFn)v[5]; swap_to(v, (void *)h_where); swap_to(v + 1, (void *)h_in); swap_to(v + 2, (void *)h_poster); swap_to(v + 3, (void *)h_how); swap_to(v + 5, (void *)h_whose);
    InterlockedExchange(&s_boxes, 1); put("gadgets: the guards can see the plushie (%x, %u boxes)", at, n); return true;
}
// Is there something in between? This asks as the guards do
static bool free_line(const float *from, const float *to)
{
    uint8_t *q = ((uint8_t *(*)())(s_base + 0xbff050))(); uint8_t *geo = q ? get<uint8_t *>(q, 0x80) : nullptr; if (!geo || !(geo = get<uint8_t *>(geo, 8))) return false;
    alignas(16) uint8_t d[0x200]; ((void *(*)(void *, uint32_t))(s_base + 0x45beb0))(d, 0); static const uint64_t WHAT[4] = { 0x20, 0, 0, 0x80000004 }; memcpy(d, WHAT, 32);
    return ((int (*)(void *, void *, uint32_t, const float *, const float *, float))(*(void ***)geo)[2])(geo, d, 0x4020700, from, to, 0.f) <= 0;
}
// Their eyes, for all guards at once. me: +0x48 the guards, +0x64 how many. Of those: +0x18 and +0xb0 -> +8 -> +0x18, a bit for each who looks, and there +8 where his eyes are (the second half of 32 bytes each).
// +0xb0 -> +0x18 are the lists, +0x20 how many for each guard: 16 bytes, where it is and how long. What is in it has 4 bytes, and the number comes first. The second list is for what is in front of him.
typedef uint64_t (*LookFn)(uint8_t *, uint64_t, uint64_t, uint64_t); static LookFn o_look;
static const uint32_t GUARDS = 512, LONG_LIST = 96; static uint8_t s_sees[GUARDS][MANY]; static uint32_t s_lists[GUARDS][LONG_LIST + MANY]; static std::atomic<uint32_t> s_beat;
static uint64_t h_look(uint8_t *me, uint64_t a, uint64_t b, uint64_t c)
{
    struct Was { uint8_t *list; uint64_t at; uint32_t n; }; static Was was[GUARDS]; uint32_t changed = 0; uint8_t *all, *s, *eyes; uint32_t n;
    if (s_count && s_boxes == 1 && (all = get<uint8_t *>(me, 0x48)) && (s = get<uint8_t *>(all, 0xb0)) && (eyes = get<uint8_t *>(s, 8)) && (n = get<uint32_t>(me, 0x64)) <= GUARDS && get<uint16_t>(s, 0x20) >= 2) {
        s_whose = get<uint32_t>(all, 0x28c) & 0x1ff; uint8_t *lists = get<uint8_t *>(s, 0x18), *who = get<uint8_t *>(all, 0x18), *at = get<uint8_t *>(eyes, 8), *open = get<uint8_t *>(eyes, 0x18); who = who ? get<uint8_t *>(who, 0) : nullptr; const uint32_t per = get<uint16_t>(s, 0x20); s_beat++;
        float place[MANY][3]; bool there[MANY]; { std::lock_guard<std::mutex> lk(s_mtx); for (uint32_t k = 0; k < MANY; k++) { there[k] = s_plush[k].there && !(s_plush[k].did & (PLUSH_SHOT | PLUSH_LEFT)); memcpy(place[k], s_plush[k].at, 12); } }
        if (lists && who && at && open) for (uint32_t i = 0; i < n; i++) {
            if (!(who[i / 8] >> (i & 7) & 1) || !(open[i / 8] >> (i & 7) & 1)) continue; const float *e = (const float *)(at + i * 32 + 16); uint32_t add[MANY], m = 0;
            for (uint32_t k = 0; k < MANY; k++) if (there[k]) {
                const float v[3] = { e[0] - place[k][0], e[1] - place[k][1] - .2f, e[2] - place[k][2] }, d = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (!(d < 60)) { s_sees[i][k] = 0; continue; } // further away they see nothing at all
                if ((s_beat + i) % 6 == 0 || d < 1) { const float in = d > 1 ? .35f / d : 0; alignas(16) const float from[4] = { e[0], e[1], e[2], 0 }, to[4] = { place[k][0] + v[0] * in, place[k][1] + .2f + v[1] * in, place[k][2] + v[2] * in, 0 }; s_sees[i][k] = d < 1 || free_line(from, to); } // not quite up to it, so that it isn't in its own way
                if (s_sees[i][k]) add[m++] = FIRST + k; }
            if (!m) continue; uint8_t *l = lists + ((size_t)i * per + 1) * 16; const uint64_t old = get<uint64_t>(l, 0); const uint32_t c0 = get<uint32_t>(l, 8); if (c0 > LONG_LIST || (c0 && !old)) continue;
            uint32_t *mine = s_lists[i]; if (c0) memcpy(mine, (void *)old, c0 * 4); memcpy(mine + c0, add, m * 4); was[changed++] = { l, old, c0 }; const uint32_t c1 = c0 + m; memcpy(l, &mine, 8); memcpy(l + 8, &c1, 4);
        }
    }
    const uint64_t r = o_look(me, a, b, c); while (changed) { const Was &w = was[--changed]; memcpy(w.list, &w.at, 8); memcpy(w.list + 8, &w.n, 4); } return r;
}
// What a guard does about it, in steps. The one where he stares is 27. Not all of them get to shooting at it, something else can come up, so the plushie is used up as well when nobody is left of those who stared
typedef uint64_t (*StepFn)(uint8_t *, uint32_t, uint8_t **, uint64_t); static StepFn o_step, o_end; enum { STARE = 27, TIRED = 300 };
static struct { uint32_t of, beat; } s_stares[GUARDS]; // which plushie, from 1 on, and when he was last seen doing so
static void left(uint32_t k) // with the lock
{
    for (auto &x : s_stares) if (x.of == k + 1 && s_beat - x.beat < TIRED) return; for (auto &x : s_stares) if (x.of == k + 1) x.of = 0;
    if (!(s_plush[k].did.fetch_or(PLUSH_LEFT) & (PLUSH_LEFT | PLUSH_SHOT))) put("gadgets: the guards are done with the plushie");
}
static uint64_t h_step(uint8_t *me, uint32_t who, uint8_t **with, uint64_t d)
{
    const uint8_t *k = with ? *with : nullptr; Plush *p = k && s_count && who < GUARDS ? of(get<uint16_t>(k, 0x28)) : nullptr; if (!p) return o_step(me, who, with, d); const uint64_t r = o_step(me, who, with, d);
    std::lock_guard<std::mutex> lk(s_mtx); auto &x = s_stares[who]; const uint32_t me1 = (uint32_t)(p - s_plush) + 1; if (k[0x30] == STARE && p->there) x.of = me1; if (x.of == me1) x.beat = s_beat; return r;
}
static uint64_t h_end(uint8_t *me, uint32_t who, uint8_t **with, uint64_t d)
{
    const uint8_t *k = with ? *with : nullptr; Plush *p = k && s_count && who < GUARDS ? of(get<uint16_t>(k, 0x28)) : nullptr; const uint64_t r = o_end(me, who, with, d); if (!p) return r;
    std::lock_guard<std::mutex> lk(s_mtx); auto &x = s_stares[who]; if (x.of == (uint32_t)(p - s_plush) + 1) { x.of = 0; left(p - s_plush); } return r;
}
int plush_at(uint64_t key, const void *group, const float *place, const float *turn)
{
    if (!o_look || !boxes()) return 0; std::lock_guard<std::mutex> lk(s_mtx); Plush *p = nullptr; for (auto &x : s_plush) if (x.there && x.key == key) p = &x;
    if (!p) { for (auto &x : s_plush) if (!x.there) { p = &x; break; } if (!p) return 0; p->key = key; p->group = group; p->did = 0; for (auto &g : s_sees) g[p - s_plush] = 0; for (auto &g : s_stares) if (g.of == (uint32_t)(p - s_plush) + 1) g.of = 0; }
    for (auto &g : s_stares) if (g.of == (uint32_t)(p - s_plush) + 1 && s_beat - g.beat >= TIRED) { left(p - s_plush); break; } // he was taken away
    memcpy(p->at, place, 12); p->at[3] = 0; const float l = turn ? turn[0] * turn[0] + turn[1] * turn[1] + turn[2] * turn[2] + turn[3] * turn[3] : 0; static const float NONE[4] = { 0, 0, 0, 1 }; memcpy(p->turn, l > .9f && l < 1.1f ? turn : NONE, 16);
    p->named = true; if (!p->there) { p->there = true; s_count++; } return p->did;
}
void plush_pass(const void *group) { if (!s_count) return; std::lock_guard<std::mutex> lk(s_mtx); for (auto &x : s_plush) if (x.there && x.group == group) { if (!x.named) { x.there = false; s_count--; } x.named = false; } }
void plush_clear() { if (!s_count) return; std::lock_guard<std::mutex> lk(s_mtx); for (auto &x : s_plush) if (x.there) { x.there = false; s_count--; } }
bool plush_start(uint8_t *base)
{
    s_base = base; static const uint8_t SEND[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0x8b, 0xda }, LOOK[] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x70, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57 }, LINE[] = { 0x48, 0x89, 0x4c, 0x24, 0x08, 0x48, 0x83, 0xec, 0x18 };
    void **send = (void **)(base + 0x2305ea8), **look[2] = { (void **)(base + 0x23fb418), (void **)(base + 0x23fb490) }, **step[2] = { (void **)(base + 0x2407b98), (void **)(base + 0x2407c38) }, **end[2] = { (void **)(base + 0x2407b90), (void **)(base + 0x2407c30) }; bool ok = !IsBadReadPtr(send, 8) && *send == (void *)(base + 0xbf3a80) && !IsBadReadPtr(base + 0xbf3a80, 16) && !memcmp(base + 0xbf3a80, SEND, sizeof SEND) && !IsBadReadPtr(base + 0x1465050, 16) && !memcmp(base + 0x1465050, LOOK, sizeof LOOK) && !IsBadReadPtr(base + 0x45beb0, 16) && !memcmp(base + 0x45beb0, LINE, sizeof LINE);
    for (auto x : look) ok = ok && !IsBadReadPtr(x, 8) && *x == (void *)(base + 0x1465050); for (auto x : step) ok = ok && !IsBadReadPtr(x, 8) && *x == (void *)(base + 0x14d0db0); for (auto x : end) ok = ok && !IsBadReadPtr(x, 8) && *x == (void *)(base + 0x14d0f20);
    if (!ok) { put("! gadgets: the guards can't see the plushie in this version"); return false; }
    o_send = (SendFn)*send; swap_to(send, (void *)h_send); o_look = (LookFn)*look[0]; for (auto x : look) swap_to(x, (void *)h_look); o_step = (StepFn)*step[0]; o_end = (StepFn)*end[0]; for (auto x : step) swap_to(x, (void *)h_step); for (auto x : end) swap_to(x, (void *)h_end); return true;
}
