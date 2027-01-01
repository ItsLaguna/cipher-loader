// The stealth camo on what the avatar wears. The game has one effect for each model, and seven of them for a character: two for the body and one for the
// first model of each other part. Vests and eyewear are more models in the part with the hair, so they stayed visible. Each of them gets an effect of the
// same kind here, made by the game, and is told the same as those of the character: which colour, on, off, and how fast.
#include "common.h"
#include <map>
static uint8_t *s_base; static std::mutex s_mtx; static bool s_ok;
enum { MODEL, ONE, TWO, ON1, GONE1, STOP1, RUN1, OFF1, COLOR1, HOW1, SHOW1, ON2, GONE2, OUT2, IN2, COLOR2, N };
static const struct { uint32_t at; uint64_t is; } FN[N] = { // the game's functions and how each one starts
    { 0x4e6ba0, 0x20513bc18b4cc28bull }, { 0x7cc170, 0x83485308244c8948ull }, { 0x7c7840, 0x83485308244c8948ull }, { 0x7cc210, 0xc74830ec83485740ull }, { 0x7cc2b0, 0x8b4820ec83485340ull }, { 0x7cc300, 0x1874c08548018b48ull },
    { 0x7cc330, 0x48018b4828ec8348ull }, { 0x7cc380, 0x1d74c08548018b48ull }, { 0x7cc3b0, 0x83485708245c8948ull }, { 0x7cc440, 0x1874c08548018b48ull }, { 0x7cc470, 0x1d74c08548018b48ull }, { 0x7ccce0, 0x4856415756c48b48ull },
    { 0x7ccf40, 0xc74830ec83485740ull }, { 0x7ccfd0, 0xc74840ec83485740ull }, { 0x7cd0d0, 0xc74840ec83485740ull }, { 0x7cd810, 0xc74840ec83485740ull } };
template <class R = void, class... A> static R call(int f, A... a) { return ((R (*)(A...))(s_base + FN[f].at))(a...); }
// An effect: the game has two kinds and uses both. The first is small and only does what it is told, the second one fades by itself each frame
struct Effect { void *one, *two; uint8_t *of; }; // of: whose, null if it is free. They are never given back, the next one who needs one gets it
static std::vector<Effect> s_all;
template <class F> static void each(uint8_t *of, F f) { std::lock_guard<std::mutex> lk(s_mtx); for (auto &e : s_all) if (e.of == of) f(e); }
static void release(uint8_t *who) { each(who, [](Effect &e) { call(STOP1, e.one); call(GONE1, e.one); call(OUT2, e.two, 0.f); call(GONE2, e.two); e.of = nullptr; }); }
static void add(uint8_t *who, void *model)
{
    std::lock_guard<std::mutex> lk(s_mtx); Effect *e = nullptr; for (auto &x : s_all) if (!x.of) { e = &x; break; }
    if (!e) { if (s_all.size() >= 32) return; Effect n = {}; n.one = _aligned_malloc(0x20, 16); if (!n.one) return; memset(n.one, 0, 0x20); call(ONE, n.one); call(TWO, &n.two); if (!n.two) { _aligned_free(n.one); return; } s_all.push_back(n); e = &s_all.back(); }
    e->of = who; call(ON1, e->one, model); call(ON2, e->two, model);
}
// Who: what the game keeps for a character, with the parts from 0x58 on. A part has the number of its models at 0x20
typedef void (*WhoFn)(uint8_t *); static WhoFn o_on, o_gone;
static void h_gone(uint8_t *who) { release(who); o_gone(who); }
static void h_on(uint8_t *who)
{
    o_on(who); release(who); static const int HAS[4][2] = { { 0, 2 }, { 1, 1 }, { 3, 1 }, { 5, 1 } }; int n = 0; // the part, and how many of its models have one
    for (auto &p : HAS) if (uint8_t *part = *(uint8_t **)(who + 0x58 + p[0] * 8)) { const uint32_t all = std::min(*(uint32_t *)(part + 0x20), 16u); for (uint32_t i = p[1]; i < all; i++) if (void *m = call<void *>(MODEL, part, i)) { add(who, m); n++; } }
    static int said; if (n && said++ < 10) put("stealth camo: also for %d more models", n);
}
// What a character is told goes to its own effects first. me: the list of them, i: which one
static uint8_t *who_is(uint8_t *me, uint32_t i) { return *(uint8_t **)(me + 0x30) + (size_t)(i - me[0x68]) * 0x160; }
typedef void (*ShowFn)(uint8_t *, uint32_t, const float *, float, float); static ShowFn o_show; typedef void (*OffFn)(uint8_t *, uint32_t); static OffFn o_off; typedef void (*ColorFn)(uint8_t *, uint32_t, const float *); static ColorFn o_in, o_color; typedef void (*OutFn)(uint8_t *, uint32_t, bool); static OutFn o_out;
static void h_show(uint8_t *me, uint32_t i, const float *color, float a, float b) { o_show(me, i, color, a, b); each(who_is(me, i), [&](Effect &e) { call(RUN1, e.one); call(COLOR1, e.one, color); ((void (*)(void *, float, float))(s_base + FN[HOW1].at))(e.one, a, b); call(SHOW1, e.one); }); }
static void h_off(uint8_t *me, uint32_t i) { o_off(me, i); each(who_is(me, i), [](Effect &e) { call(OFF1, e.one); call(STOP1, e.one); }); }
static void h_in(uint8_t *me, uint32_t i, const float *color) { o_in(me, i, color); static int said; int n = 0; each(who_is(me, i), [&](Effect &e) { call(IN2, e.two, 1.f); call(COLOR2, e.two, color); n++; }); if (n && said++ < 5) put("stealth camo: on, with %d more models", n); }
static void h_out(uint8_t *me, uint32_t i, bool now) { o_out(me, i, now); each(who_is(me, i), [&](Effect &e) { call(OUT2, e.two, now ? 0.f : 1.f); }); }
static void h_color(uint8_t *me, uint32_t i, const float *color) { o_color(me, i, color); each(who_is(me, i), [&](Effect &e) { call(COLOR2, e.two, color); }); }
void stealth_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    s_base = base; static const struct { uint32_t slot, is; void *to, **was; } TOLD[] = { { 0x22e5728, 0xaedf20, (void *)h_show, (void **)&o_show }, { 0x22e5730, 0xaedde0, (void *)h_off, (void **)&o_off }, { 0x22e5740, 0xaee000, (void *)h_in, (void **)&o_in }, { 0x22e5748, 0xaede70, (void *)h_out, (void **)&o_out }, { 0x22e5750, 0xaeecc0, (void *)h_color, (void **)&o_color } };
    static const uint8_t ON[15] = { 0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58, 0x10, 0x48, 0x89, 0x70, 0x18, 0x48, 0x89, 0x78, 0x20 }, GONE[16] = { 0x40, 0x57, 0x48, 0x83, 0xec, 0x30, 0xf6, 0x81, 0x52, 0x01, 0, 0, 0x01, 0x48, 0x8b, 0xf9 };
    uint8_t *on = base + 0xaed200, *gone = base + 0xaee750; bool ok = !IsBadReadPtr(on, 16) && !IsBadReadPtr(gone, 16) && !memcmp(on, ON, 15) && !memcmp(gone, GONE, 16);
    for (auto &f : FN) ok = ok && !IsBadReadPtr(base + f.at, 8) && !memcmp(base + f.at, &f.is, 8); for (auto &t : TOLD) ok = ok && !IsBadReadPtr(base + t.slot, 8) && *(void **)(base + t.slot) == (void *)(base + t.is);
    if (!ok) { put("! stealth camo: not in this version"); return; }
    for (auto &t : TOLD) { void **s = (void **)(base + t.slot); *t.was = *s; DWORD old, tmp; if (!VirtualProtect(s, 8, PAGE_READWRITE, &old)) return; InterlockedExchangePointer(s, t.to); VirtualProtect(s, 8, old, &tmp); }
    if (!(o_gone = (WhoFn)hook(gone, 16, (void *)h_gone)) || !(o_on = (WhoFn)hook(on, 15, (void *)h_on))) return; s_ok = true;
}
