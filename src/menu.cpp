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
static const char *h_text(void *ui, uint64_t id)
{
    const uint64_t n = (id & 0xffffffffffffull) - OURS; if (n >= RADIO_VOICES * 64) return o_text(ui, id);
    static std::mutex mtx; static std::map<uint64_t, std::string> kept; std::lock_guard<std::mutex> lk(mtx); InterlockedIncrement(&s_asked); // kept, because the game goes on using them
    const uint64_t k = n | (uint64_t)(uint32_t)radio_lang() << 32; auto f = kept.find(k); if (f == kept.end()) f = kept.emplace(k, radio_text_of((int)(n / 64), (int)(n & 31), n & 32, true)).first; return f->second.c_str();
}
static volatile DWORD s_quiet; void menu_quiet() { s_quiet = GetTickCount(); } // it is about to close, and that is not a choice
template <int I> static uint8_t say(void *, void *)
{
    const int l = g_set.radio_line[I]; static DWORD at; const DWORD now = GetTickCount(), since = now - at; at = now; if (since < 200 || now - s_quiet < 1000) return 1; /* the game does it in two frames */ if (l >= 0 && l < 32) { world_radio(radio_event(l, g_set.radio_loud)); chat_said(radio_text(l, g_set.radio_loud, true)); if (InterlockedIncrement(&s_said) <= 20) put("radio: %s", radio_event(l, g_set.radio_loud).c_str()); } return 1;
}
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
    static bool done; if (done) return; done = true; DWORD old, tmp; void **t = *(void ***)(s_base + UI); if (t != (void **)(s_base + UI_TABLE)) { put("! radio: the texts of the menu can't be set"); return; }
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
void menu_start(uint8_t *base)
{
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
void menu_radio(bool on) { s_want = on; }
bool menu_open() { return s_open && GetTickCount() - s_seen < 250; }
