// What an outfit does, for the one that is shown. A look only exchanges files, so the game goes by the selected outfit in everything
// else. Here the places are changed that ask what is worn to decide how strong, fast, loud or hidden the character is. They get the
// outfit and camo of the look. What is selected stays as it is, for the menus and the save. Off in online missions.
// Where these places are is known from V_Framework (MIT, github.com/Yazed0071/V_Framework), each is checked before anything changes.
#include "common.h"
volatile bool g_effect_ok; static uint8_t *s_base;
template <class T> static bool get(const void *p, T *to) { if ((uintptr_t)p < 0x10000 || IsBadReadPtr(p, sizeof(T))) return false; memcpy(to, p, sizeof(T)); return true; }
static uint8_t *vars_of(uint8_t *core) { uint8_t *v = nullptr; return get(core + 0x60, &v) ? v : nullptr; }
static int at(uint8_t *vars, int list, uint32_t i) { uint8_t *l, r; return vars && i < 16 && get(vars + list, &l) && get(l + i, &r) ? r : -1; } // 0x40 type, 0x48 outfit, 0x50 camo, 0x70 grade
static int camo_of(uint8_t *vars, uint32_t i) { const int c = at(vars, 0x50, i), p = at(vars, 0x48, i); return c < 0 || p < 0 ? 0xff : look_camo_worn(i, p, c); }
// The numbers: speed, damage and healing, worked out whenever something that is worn changes. The function gets a copy of what is worn.
enum { VARS = 0x188 }; typedef void (*NumbersFn)(void *, uint32_t, uint8_t *); static NumbersFn o_numbers; static void *volatile s_numbers; static volatile int s_has[16];
static void h_numbers(void *me, uint32_t i, uint8_t *vars)
{
    s_numbers = me; const int c = at(vars, 0x50, i), p = at(vars, 0x48, i), g = at(vars, 0x70, i), now = camo_of(vars, i); if (i < 16) s_has[i] = now + 1;
    uint8_t *cl, *gl, copy[VARS], camos[16], grades[16];
    if (c < 0 || p < 0 || g < 0 || now == c || !get(vars + 0x50, &cl) || !get(vars + 0x70, &gl) || IsBadReadPtr(vars, VARS)) { o_numbers(me, i, vars); return; }
    memcpy(copy, vars, VARS); for (uint32_t k = 0; k < 16; k++) { get(cl + k, &camos[k]); get(gl + k, &grades[k]); }
    camos[i] = (uint8_t)now; if (g < 1 || g > 9) grades[i] = 1; // the grade of the selected outfit, or the first
    void *a = camos, *b = grades; memcpy(copy + 0x50, &a, 8); memcpy(copy + 0x70, &b, 8); o_numbers(me, i, copy);
    static int said; if (said < 40) { said++; float *t = nullptr; uint8_t *l = nullptr; if (get(s_base + 0x2c53bc0, &l) && l) t = (float *)(l + i * 0x68 + 4); put("effects: outfit %d camo %d counts as camo %d grade %d%s", p, c, now, grades[i], t && !IsBadReadPtr(t, 0x64) ? "" : ", no numbers"); if (t && !IsBadReadPtr(t, 0x64)) put("effects: speed %g %g, healing %g, damage %g", t[2], t[3], t[16], t[18]); }
}
void effect_frame(uint8_t *me) // each frame, on the thread that updates the player: a look can come and go while the same is worn
{
    uint8_t *vars; uint32_t n; if (!g_effect_ok || !s_numbers || !(vars = vars_of(me + 0x20)) || !get(me + 0x228, &n)) return;
    for (uint32_t i = 0; i < n && i < 4; i++) if (s_has[i] && s_has[i] != camo_of(vars, i) + 1) h_numbers(s_numbers, i, vars);
}
// How well the camo hides on this ground
typedef void (*HideFn)(uint8_t *, uint8_t *); static HideFn o_hide;
static void h_hide(uint8_t *me, uint8_t *vars)
{
    uint32_t i; uint8_t copy[0x60], camos[16], *cl; int c, now;
    if (!get(me + 0x78, &i) || (c = at(vars, 0x50, i)) < 0 || (now = camo_of(vars, i)) == c || !get(vars + 0x50, &cl) || IsBadReadPtr(vars, sizeof copy) || IsBadReadPtr(cl, 16)) { o_hide(me, vars); return; }
    memcpy(copy, vars, sizeof copy); memcpy(camos, cl, 16); camos[i] = (uint8_t)now; void *a = camos; memcpy(copy + 0x50, &a, 8); o_hide(me, copy);
}
// Raiden's way to run, and that he and the Cyborg Ninja knock enemies over
static uint32_t h_run(uint8_t *core, uint32_t i) { return (uint32_t)camo_of(vars_of(core), i); }
static uint8_t h_dash(uint8_t *me, uint32_t i, uint8_t *work) { uint8_t *g, *core; if (!(work[0x2ac] & 1) || !get(me + 8, &g) || !get(g + 0x138, &core)) return 0; const int c = camo_of(vars_of(core), i); return c == 21 || c == 22; }
// The sounds and sparks of running, by the outfit in the notes that the game keeps for things that are not part of the player
typedef uint32_t (*MineFn)(); typedef uint32_t (*TheirsFn)(uint32_t); static MineFn o_mine; static TheirsFn o_theirs;
static uint32_t h_mine() { const uint32_t p = o_mine(); return (uint32_t)look_parts_worn(look_me_index(), (int)p); }
static uint32_t h_theirs(uint32_t i) { const uint32_t p = o_theirs(i); return (uint32_t)look_parts_worn(i, (int)p); }
// How the cloth sounds, and steps
typedef void *(*SoundFn)(void *, void *, uint64_t, void *, void *, void *, uint64_t, void *, uint8_t *, void *); static SoundFn o_cloth, o_step;
static void *sound(SoundFn f, bool step, void *a, void *b, uint64_t c, void *d, void *e, void *g, uint64_t h, void *i, uint8_t *who, void *k)
{
    uint8_t copy[0x40]; uint16_t n; if (!get(who + 0x10, &n) || !get(who, &copy)) return f(a, b, c, d, e, g, h, i, who, k);
    const int p = look_parts_worn(n, copy[0x13]); if (p == copy[0x13] || (step && p == 3)) return f(a, b, c, d, e, g, h, i, who, k); // the hospital gown's steps only sound in the hospital
    copy[0x13] = (uint8_t)p; return f(a, b, c, d, e, g, h, i, copy, k);
}
static void *h_cloth(void *a, void *b, uint64_t c, void *d, void *e, void *g, uint64_t h, void *i, uint8_t *who, void *k) { return sound(o_cloth, false, a, b, c, d, e, g, h, i, who, k); }
static void *h_step(void *a, void *b, uint64_t c, void *d, void *e, void *g, uint64_t h, void *i, uint8_t *who, void *k) { return sound(o_step, true, a, b, c, d, e, g, h, i, who, k); }
// The Battle Dress takes hits differently
typedef uint8_t (*HardFn)(uint8_t *, uint32_t); static HardFn o_hard;
static uint8_t h_hard(uint8_t *me, uint32_t i)
{
    uint8_t *g, *core; int p = get(me + 0x40, &g) && get(g + 0x138, &core) ? at(vars_of(core), 0x48, i) : -1, w = p < 0 ? p : look_parts_worn(i, p); if (w == 9) return 1;
    if (p != 9 || w == p) return o_hard(me, i);
    void *o = ((void *(*)(void *))(*(void ***)g)[0x188 / 8])(g); return ((uint32_t (*)(void *, uint32_t))(*(void ***)o)[0x38 / 8])(o, i) == 3; // what else makes it so
}
void effect_start(uint8_t *b, HookBoth hook)
{
    enum { HIDE, DASH, MINE, THEIRS, CLOTH, STEP, HARD, RUN, N }; s_base = b;
    static const struct { uint32_t at, fn; int to; } SITES[] = { { 0xfdcf9c, 0xfdbda0, HIDE }, { 0x10b5775, 0x10a0660, DASH }, { 0x930278, 0x1e02d50, MINE }, { 0x98d415, 0x1e02d50, MINE }, { 0x6bdce4, 0x1e02d50, MINE },
        { 0x743504, 0x1e02b80, THEIRS }, { 0x743514, 0x1e02b80, THEIRS }, { 0x743553, 0x1e02b80, THEIRS }, { 0x743611, 0x1e02b80, THEIRS }, { 0x743621, 0x1e02b80, THEIRS }, { 0x7448c0, 0x1e02b80, THEIRS }, { 0x7448d0, 0x1e02b80, THEIRS }, { 0x744c42, 0x1e02b80, THEIRS },
        { 0x984bc7, 0x984c30, CLOTH }, { 0x984c21, 0x984010, STEP }, { 0x11d508b, 0x11d1580, HARD }, { 0x11d72e3, 0x11d1580, HARD }, { 0x11d9ea3, 0x11d1580, HARD }, { 0x11da53a, 0x11d1580, HARD } };
    static const uint8_t NUMBERS[] = { 0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x41,0x54 }, RUNS[] = { 0x48,0x8b,0x41,0x60,0x48,0x8b,0x48,0x50,0x0f,0xb6,0x44,0x0d,0x00,0x3c,0x16 }; const uint32_t RUN_AT = 0x10b5499;
    if (!g_look_ok) { put("! effects: looks can't have the effects of their outfit in this version"); return; } // that was checked to be the exe this is for
    bool ok = !memcmp(b + 0xfe2120, NUMBERS, sizeof NUMBERS) && !memcmp(b + RUN_AT, RUNS, sizeof RUNS);
    for (auto &s : SITES) if (ok) { int32_t d; memcpy(&d, b + s.at + 1, 4); ok = b[s.at] == 0xe8 && s.at + 5 + d == s.fn; }
    uint8_t *t = nullptr; for (uint64_t a = ((uint64_t)b + 0x10000000) & ~0xffffull; ok && !t && a < (uint64_t)b + 0x70000000; a += 0x100000) t = (uint8_t *)VirtualAlloc((void *)a, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { put("! effects: looks can't have the effects of their outfit in this version"); return; }
    o_hide = (HideFn)(b + 0xfdbda0); o_mine = (MineFn)(b + 0x1e02d50); o_theirs = (TheirsFn)(b + 0x1e02b80); o_cloth = (SoundFn)(b + 0x984c30); o_step = (SoundFn)(b + 0x984010); o_hard = (HardFn)(b + 0x11d1580);
    void *const TO[N] = { (void *)h_hide, (void *)h_dash, (void *)h_mine, (void *)h_theirs, (void *)h_cloth, (void *)h_step, (void *)h_hard, (void *)h_run };
    for (int i = 0; i < N; i++) { static const uint8_t j[6] = { 0xff, 0x25 }; memcpy(t + i * 16, j, 6); memcpy(t + i * 16 + 6, &TO[i], 8); }
    if (!(o_numbers = (NumbersFn)hook(b + 0xfe2120, 15, (void *)h_numbers))) { put("! effects: no hook"); return; }
    auto write = [&](uint32_t a, const uint8_t *c, size_t n) { DWORD old, tmp; if (!VirtualProtect(b + a, n, PAGE_EXECUTE_READWRITE, &old)) return; memcpy(b + a, c, n); VirtualProtect(b + a, n, old, &tmp); FlushInstructionCache(GetCurrentProcess(), b + a, n); };
    auto call = [&](uint32_t from, int to) { return (int32_t)(t + to * 16 - (b + from + 5)); };
    for (auto &s : SITES) { uint8_t c[5] = { 0xe8 }; int32_t d = call(s.at, s.to); memcpy(c + 1, &d, 4); write(s.at, c, 5); }
    { uint8_t c[13] = { 0x8b, 0xd5, 0xe8, 0,0,0,0, 0x90,0x90,0x90,0x90,0x90,0x90 }; int32_t d = call(RUN_AT + 2, RUN); memcpy(c + 3, &d, 4); write(RUN_AT, c, sizeof c); } // mov edx, ebp; call: -> al, the camo
    g_effect_ok = true; put("effects of the looks ready");
}
