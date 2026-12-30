// The game's own command menu (LB): up is Knock, down is the sonar, and there are up to four commands on the right and four on the left.
// Metal Gear Online has the same menu, with its radio lines on the left and on the right. So for the avatar, Snake and Ocelot, those two sides can have the
// lines here too, and the rest stays as it is. The game fills each side with a function: it still does, and the lines come after it.
#include "common.h"
#include <map>
enum { SENSE_CALL = 0x110e86c, SENSE = 0x110fef0, FILL_CALL = 0x110fed4, FILL = 0x1110140, REFRESH = 0x110fdf0, UI = 0x2a10298, UI_TABLE = 0x2184f90, UI_TEXT = 0x750 / 8 };
struct MenuEntry { uint64_t first; void *act; uint8_t flags; }; // act: what it does. flags: 1 can be chosen, 2 is there
typedef void (*SenseFn)(uint8_t *); typedef void (*FillFn)(uint8_t *, uint8_t *, uint8_t); typedef const char *(*TextFn)(void *, uint64_t);
static SenseFn o_sense, o_refresh; static FillFn o_fill; static TextFn o_text; static uint8_t *s_base; static bool s_ok;
static volatile bool s_want, s_open; static volatile DWORD s_seen; static volatile LONG s_asked, s_said;
static int s_show; // s_show: what the menu was filled for last. 0: the game's own
static const uint64_t OURS = 0xc1f4e2a00000ull; // names of texts that the game doesn't have: + voice, loud and line
static uint64_t text_id(int line, bool loud) { return OURS + radio_voice() * 64 + loud * 32 + line; }
enum : uint64_t { IDROID_AVATAR = 0x7edbaed7a4b9 }; // what the iDroid says about Avatar, under Customize: the 16th of its table at 966750
static uint8_t *s_exe;
static const char *h_text(void *ui, uint64_t id)
{
    if ((id & 0xffffffffffffull) == IDROID_AVATAR && g_set.customize && gear_can_edit()) return "Modify your character.";
    const uint64_t n = (id & 0xffffffffffffull) - OURS; if (n >= RADIO_VOICES * 64) return o_text(ui, id);
    static std::mutex mtx; static std::map<uint64_t, std::string> kept; std::lock_guard<std::mutex> lk(mtx); InterlockedIncrement(&s_asked); // kept, because the game goes on using them
    const uint64_t k = n | (uint64_t)(uint32_t)radio_lang() << 32; auto f = kept.find(k); if (f == kept.end()) f = kept.emplace(k, radio_text_of((int)(n / 64), (int)(n & 31), n & 32, true)).first; return f->second.c_str();
}
static volatile DWORD s_quiet; void menu_quiet() { s_quiet = GetTickCount(); } // it is about to close, and that is not a choice
template <int I> static uint8_t say(void *, void *)
{
    const int l = g_set.radio_line[I]; static DWORD at; const DWORD now = GetTickCount(), since = now - at; at = now; if (since < 200 || now - s_quiet < 1000) return 1; /* the game does it in two frames */ if (l >= 0 && l < 32) { voice_tune(g_set.customize && radio_voice() < 8 ? g_set.voice_pitch : 0), world_radio(radio_event(l, g_set.radio_loud)); chat_said(radio_text(l, g_set.radio_loud, true)); if (InterlockedIncrement(&s_said) <= 20) put("radio: %s", radio_event(l, g_set.radio_loud).c_str()); } return 1;
}
// Markers from the Int-Scope: L2 in it. The same functions take a marker away when the player aims at one, or call for support when that was chosen in the
// scope. One is for places, the other for somebody or something, and has its number.
enum { MARK = 0x94c470, MARK_AT = 0x2278f60, STICK = 0x94c560 }; typedef void (*MarkFn)(uint8_t *, const uint8_t *, uint16_t); static MarkFn o_mark, o_stick; static volatile DWORD s_scope; void menu_scope(bool on) { s_scope = on ? GetTickCount() | 1 : 0; }
static uint8_t *mark_state(uint8_t *me) { return (*(uint8_t *(***)(uint8_t *))me)[0](me); }
static bool mark_support(uint8_t *me) { const uint8_t *s = mark_state(me); const uint16_t kind = s ? *(uint16_t *)(s + 0x32a) : 0; return (kind & 0xff00) && !(kind & 0x100); }
// Somebody who has a marker walks on, and the game looks for it where he was marked. So it isn't found, and he gets one more. Here it is found by his number.
static bool unstick(uint8_t *me, uint16_t who)
{
    uint8_t *g = ((uint8_t *(*)())(s_exe + 0xbff050))(), *m = g ? *(uint8_t **)(g + 0x98) : nullptr; m = m ? *(uint8_t **)(m + 0x80) : nullptr; if (!m || who == 0xffff) return false; bool any = false;
    for (int i = 4; i >= 0; i--) {
        const uint8_t *list = *(uint8_t **)(m + 0x90), *ids = *(uint8_t **)(m + 0xa0); if (!list || !ids) break; const uint8_t *e = *(uint8_t **)(list + 0x10) + (size_t)*(uint32_t *)(list + 0x18) * 0x30 + i * 0x30;
        if (*(uint16_t *)(ids + i * 16 + 8) != who || !(e[0x1f] & 2)) continue; ((void (*)(uint8_t *, uint32_t))(*(void ***)m)[0x68 / 8])(m, i); any = true;
    }
    if (!any) return false; if (uint8_t *st = mark_state(me)) st[0x2ce] = 0;
    typedef void *(*Get)(); typedef void *(*Of)(void *); void *a = ((Get)(s_exe + 0x85fd00))(); ((void (*)(void *, uint32_t))(s_exe + 0x91b8e0))(((Of)(s_exe + 0x3139e0))(a), 10); // what the game does after it: the sound
    if (void *b = ((Of)(s_exe + 0x4b27b0))(((Get)(s_exe + 0x85fd00))())) ((void (*)(void *, uint8_t))(*(void ***)b)[3])(b, 1); return true;
}
static void mark(uint8_t *me, const uint8_t *at, uint16_t who, MarkFn game, bool on)
{
    float p[3] = {}; if (at && !IsBadReadPtr(at, 12)) memcpy(p, at, 12); const bool support = mark_support(me), off = !support && on && unstick(me, who); if (!off) { if (!support) marks_before(); game(me, at, who); }
    const uint8_t *st = mark_state(me); const bool placed = !support && !off && st && st[0x2ce] == 1, scope = s_scope && (int)(GetTickCount() - s_scope) < 700; const int l = g_set.ping_type > 2 ? -1 : g_set.ping_line[g_set.ping_type];
    if (placed) marks_after(g_set.ping ? g_set.ping_type : -1); static int n; if (n++ < 60) put("ping: %s at %.1f %.1f %.1f%s%s", support ? "support" : placed ? "a marker" : off ? "no marker on it any more" : "no marker any more", p[0], p[1], p[2], on ? (" on " + std::to_string(who)).c_str() : "", !scope ? ", not said" : l < 0 ? ", silent" : "");
    static DWORD last; const DWORD now = GetTickCount(); if (!placed || !scope || l < 0 || l > 31 || (last && now - last < 800)) return; last = now;
    voice_tune(g_set.customize && radio_voice() < 8 ? g_set.voice_pitch : 0), world_radio(radio_event(l, g_set.radio_loud)); chat_said(radio_text(l, g_set.radio_loud, true));
}
static void h_mark(uint8_t *me, const uint8_t *at, uint16_t) { mark(me, at, 0, o_mark, false); }
static void h_stick(uint8_t *me, const uint8_t *at, uint16_t who) { mark(me, at, who, o_stick, true); }
static void h_fill(uint8_t *side, uint8_t *menu, uint8_t which)
{
    o_fill(side, menu, which); if (which != 1 && which != 3) return; // 1: right, 3: left
    static void *const ACT[8] = { (void *)say<0>, (void *)say<1>, (void *)say<2>, (void *)say<3>, (void *)say<4>, (void *)say<5>, (void *)say<6>, (void *)say<7> };
    void **ui = *(void ***)(menu + 0x18), **does = *(void ***)ui; const int first = which == 1 ? 1 : 6;
    if (!s_show) return;
    bool any = false; MenuEntry *e = (MenuEntry *)side;
    for (int i = 0; i < 4; i++) {
        const int at = which == 1 ? 4 + i : i, l = g_set.radio_line[at]; const uint8_t slot = (uint8_t)(first + i); const bool there = l >= 0 && l < 32; any |= there;
        e[i].act = ACT[at]; e[i].flags = (uint8_t)((e[i].flags & ~3) | (there ? 3 : 0));
        if (there) ((void (*)(void *, uint8_t, uint64_t, uint64_t))does[0x148 / 8])(ui, slot, text_id(l, g_set.radio_loud), 0xb8a0bf169f98); // and no description
        ((void (*)(void *, uint8_t, uint8_t))does[0x158 / 8])(ui, slot, there); ((void (*)(void *, uint8_t, uint8_t))does[0x160 / 8])(ui, slot, there);
    }
    ((void (*)(void *, uint8_t, uint8_t))does[0x140 / 8])(ui, which, any);
}
static void text_start() // once the game has made its table
{
    static bool done; if (done || !s_base || !*(void **)(s_base + UI)) return; done = true; DWORD old, tmp; void **t = *(void ***)(s_base + UI); if (t != (void **)(s_base + UI_TABLE)) { put("! radio: the texts of the menu can't be set"); return; }
    o_text = (TextFn)t[UI_TEXT]; if (VirtualProtect(t + UI_TEXT, 16, PAGE_READWRITE, &old)) { for (int i = 0; i < 2; i++) if (t[UI_TEXT + i] == (void *)o_text) InterlockedExchangePointer(t + UI_TEXT + i, (void *)h_text); VirtualProtect(t + UI_TEXT, 16, old, &tmp); } // it is there twice
}
static void h_sense(uint8_t *me) // each frame, before the game looks at the buttons for the menu
{
    text_start(); o_sense(me); const bool open = me[0x55] != 0; s_seen = GetTickCount();
    int show = 0; if (s_want) { unsigned h = 17; for (int l : g_set.radio_line) h = h * 37 + (unsigned)(l + 1); show = (int)((h * 16 + (unsigned)radio_voice()) * 2 + g_set.radio_loud) | 1 << 30; }
    if (show != s_show) { s_show = show; if (open) o_refresh(me); } // while it is closed, the game fills it all the time
    static LONG before; if (open && !s_open) before = s_asked; else if (!open && s_open && show) { static int n; if (n++ < 5) put("radio: the menu was open, %ld texts asked for", s_asked - before); }
    s_open = open;
}
static void mark_start(uint8_t *base)
{
    static const uint8_t A[] = { 0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x01,0x48,0x8b,0xfa }, B[] = { 0x48,0x89,0x5c,0x24,0x08,0x66,0x44,0x89,0x44,0x24,0x18,0x57,0x48,0x83,0xec,0x20 }; void **t = (void **)(base + MARK_AT); DWORD old; uint8_t *a = base + MARK, *b = base + STICK;
    if (IsBadReadPtr(t, 16) || t[0] != (void *)a || t[1] != (void *)b || IsBadReadPtr(a, sizeof A) || memcmp(a, A, sizeof A) || memcmp(b, B, sizeof B) || !VirtualProtect(t, 16, PAGE_READWRITE, &old)) { put("! ping: placing markers is another one in this version"); return; }
    s_exe = base; o_mark = (MarkFn)t[0]; o_stick = (MarkFn)t[1]; InterlockedExchangePointer(t, (void *)h_mark); InterlockedExchangePointer(t + 1, (void *)h_stick); VirtualProtect(t, 16, old, &old);
}
bool ping_ok() { return o_mark != nullptr; }
void menu_start(uint8_t *base)
{
    mark_start(base);
    static const uint8_t HEAD[] = { 0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x38 }; s_base = base; uint8_t *t = nullptr;
    auto calls = [&](uint32_t from, uint32_t to) { const uint8_t *p = base + from; int32_t d; if (IsBadReadPtr(p, 5) || *p != 0xe8) return false; memcpy(&d, p + 1, 4); return p + 5 + d == base + to; };
    if (!calls(SENSE_CALL, SENSE) || !calls(FILL_CALL, FILL) || memcmp(base + REFRESH, HEAD, sizeof HEAD)) { put("! radio: the command menu is another one in this version"); return; }
    for (uint64_t at = ((uint64_t)base + 0x10000000) & ~0xffffull; !t && at < (uint64_t)base + 0x70000000; at += 0x100000) t = (uint8_t *)VirtualAlloc((void *)at, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t) { put("! radio: no memory near the game"); return; }
    o_sense = (SenseFn)(void *)(base + SENSE); o_fill = (FillFn)(void *)(base + FILL); o_refresh = (SenseFn)(void *)(base + REFRESH);
    const struct { uint32_t from; void *to; } A[2] = { { FILL_CALL, (void *)h_fill }, { SENSE_CALL, (void *)h_sense } }; static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 };
    for (auto &a : A) { memcpy(t, j, 6); memcpy(t + 6, &a.to, 8); uint8_t *p = base + a.from; const int32_t d = (int32_t)(t - (p + 5)); DWORD old, tmp; if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old)) { put("! radio: the command menu can't be changed"); return; } memcpy(p + 1, &d, 4); VirtualProtect(p, 5, old, &tmp); FlushInstructionCache(GetCurrentProcess(), p, 5); t += 16; }
    s_ok = true; put("command menu ready");
}
bool menu_ok() { return s_ok; }
void menu_texts() { text_start(); }
void menu_radio(bool on) { s_want = on; }
bool menu_open() { return s_open && GetTickCount() - s_seen < 250; }
