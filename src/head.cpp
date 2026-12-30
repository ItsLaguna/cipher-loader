// The title and the buttons of the radio in the command menu. Metal Gear Online has a small layout for that, next to the menu's own, with
// its texts in every language. It is read from there and put in the pack that the game has its menu in, opened together with the menu, and
// filled as Metal Gear Online does it. Nothing of it is in here. See menu.cpp for the lines.
#include "common.h"
#include "points.h"
#include "fpk.h"
#define HELP_LAYOUT "/Assets/mgo/ui/LayoutAsset/hud_callmenu/UI_hud_callmenu_help_mgo.uilb"
static const char *const FILES[4] = { HELP_LAYOUT, "/Assets/mgo/ui/LayoutAsset/hud_callmenu/UI_hud_keyhelp_mgo.uilb", "/Assets/mgo/ui/ModelAsset/hud_callmenu/Scenes/UI_hud_callmenu_title.uif", "/Assets/mgo/ui/ModelAsset/hud_callmenu/Scenes/UI_hud_keyhelp.uif" };
static uint64_t s_ui_pack, s_from; static volatile bool s_there; static uint8_t *s_base; // there: the game has the files
void head_files(uint64_t (*hash)(const char *)) { s_ui_pack = hash("/Assets/tpp/pack/ui/ui_default_data2.fpk"); s_from = hash("/Assets/mgo/pack/ui/mgo_ui_default_data.fpk"); }
bool head_uses(uint64_t h) { return h && h == s_ui_pack && s_base; }
uint8_t *head_add(const uint8_t *pack, size_t *size) // the game's pack with the four files, malloc'd
{
    struct Got { std::vector<uint8_t> file[4]; std::vector<std::pair<std::string, std::vector<uint8_t>>> chat; }; static std::mutex mtx; static std::vector<uint8_t> add; static bool tried; static int chat; std::lock_guard<std::mutex> lk(mtx);
    if (!tried) {
        tried = true; Got g; size_t n = 0; if (uint8_t *p = mgo_read(s_from, &n)) {
            fpk_list({ p, n }, [](void *to, const char *name, const uint8_t *d, uint32_t s) { std::string t = name; for (auto &c : t) if (c == '\\') c = '/'; if (t[0] != '/') t = "/" + t; for (int i = 0; i < 4; i++) if (!_stricmp(t.c_str(), FILES[i])) ((Got *)to)->file[i].assign(d, d + s); if (chat_wants(t.c_str())) ((Got *)to)->chat.push_back({ t, { d, d + s } }); }, &g); free(p);
        }
        bool all = true; std::vector<std::pair<std::string, Blob>> of; for (int i = 0; i < 4; i++) { all = all && !g.file[i].empty(); of.push_back({ FILES[i], { g.file[i].data(), g.file[i].size() } }); }
        if (all) chat_message(g.chat); if (all) for (auto &f : g.chat) of.push_back({ f.first, { f.second.data(), f.second.size() } }); chat = (int)g.chat.size();
        if (all) add = pack_of(of, false);  else put(n ? "! radio: the title and the buttons were not found in Metal Gear Online" : "radio: no Metal Gear Online, so no title and buttons");
    }
    if (add.empty()) return nullptr; Blob m = { add.data(), add.size() }; int rep = 0, more = 0; size_t n = 0; uint8_t *b = fpk_merge({ pack, *size }, &m, 1, 0, &n, &rep, &more);
    if (!b || rep + more != 4 + chat) { put("! radio: the title and the buttons could not be added"); free(b); return nullptr; } *size = n; s_there = true; if (chat) chat_added(chat); return b;
}

// ---- opening it: the menu's window has a list of layouts ----
struct Layout { const char *path; uint64_t name, first; uint32_t zero; uint8_t one; }; struct Window { uint64_t name, a; Layout *list; uint64_t b, c; uint16_t d, count; uint8_t e; };
typedef uint8_t (*OpenFn)(void *, void *, Window *, int, int); static OpenFn o_window; static void *s_owner;
static uint8_t h_window(void *me, void *name, Window *w, int a, int b)
{
    if (!s_there || !w || (uint32_t)w->name != 0x2fcc715f || w->count != 1 || !w->list) return o_window(me, name, w, a, b);
    static Layout list[2]; list[0] = w->list[0]; list[1] = { HELP_LAYOUT, 0x5966f7fb13e5, 0xf03a988a5087, 0, 1 }; Window with = *w; with.list = list; with.count = 2;
    const uint8_t r = o_window(me, name, &with, a, b); put("radio: the menu was opened with the title and the buttons (%d)", r); if (r) { s_owner = me; chat_window(w, a, b); hint_window(w, a, b); } return r;
}
typedef uint8_t (*CloseFn)(void *); static CloseFn o_gone; static uint8_t h_gone(void *me) { if (me && me == s_owner) { s_owner = nullptr; chat_gone(); hint_gone(); } return o_gone(me); }

// ---- filling it ----
typedef void *P; static inline void **table(void *o) { return *(void ***)o; }
enum { UI_TABLE = 0x2184f90, INSTANCE = 0x220 / 8, NODE = 0x248 / 8, TEXT_NODE = 0x280 / 8, SHOW = 0x2b0 / 8, BUFFER = 0x6f8 / 8, TEXT = 0x708 / 8, TEXT_ICONS = 0x738 / 8, TEXT_OF = 0x750 / 8, ATTACH = 0x98 / 8 };
static struct Head { uint8_t *view; void *menu, *key[2], *title, *text[2], *line[4], *select, *theirs; } s; static void *s_buf[7]; // select: the row that is there while something is chosen. theirs: the game's own
enum { SELECT = 0x70 }; static volatile int s_mode; static int s_last;
static void *find(void *ui, int how, void *in, uint64_t name) { return in ? ((P (*)(P, P, uint64_t))table(ui)[how])(ui, in, name) : nullptr; }
static void show(void *ui, void *node, bool on) { if (node) ((void (*)(P, P, uint8_t))table(ui)[SHOW])(ui, node, on); }
static void icons(void *ui, void *node, void *buf, int most, const char *t, bool a) { if (node && buf && t) ((void (*)(P, P, P, int, const char *, uint8_t, uint8_t))table(ui)[TEXT_ICONS])(ui, node, buf, most, t, a, 1); }
static void plain(void *ui, void *node, void *buf, const char *t) { if (node && buf && t) ((void (*)(P, P, P, const char *, uint8_t))table(ui)[TEXT])(ui, node, buf, t, 1); }
static void *s_word; static bool make(uint8_t *view)
{
    void *ui = *(void **)(view + 0x48), *util = *(void **)(view + 0x40), *owner = *(void **)(view + 8), *menu = *(void **)(view + 0x10); s = {}; if (!menu || !ui || !util || !owner) return false;
    if (table(ui) != (void **)(s_base + UI_TABLE) || table(util)[ATTACH] != s_base + 0x93b0e0) { put("! radio: the title can't be used in this version"); return false; }
    void *help = find(ui, INSTANCE, ((P (*)(P))table(owner)[0xb0 / 8])(owner), 0x5966f7fb13e5); if (!help) { put("! radio: the title's layout isn't there"); return false; }
    ((void (*)(P, P, P, uint64_t, uint64_t))table(util)[ATTACH])(util, menu, help, 0x43ec68e337da, 0x9ab89333d6cc); // it moves and fades with the menu
    s.theirs = *(void **)(view + SELECT); s.select = find(ui, INSTANCE, help, 0xaa3ee57408d2); show(ui, find(ui, NODE, s.select, 0xa5a49764f8fa), false); show(ui, s.select, false); void *word = find(ui, TEXT_NODE, find(ui, NODE, s.select, 0xaa3ee57408d2), 0x3a48bf22116a); if (!word) s.select = nullptr; s_word = word;
    static const uint64_t KEY[2] = { 0xb640e67d7435, 0x6e71d20812bd }; // the first row and the second
    for (int i = 0; i < 2; i++) { void *k = s.key[i] = find(ui, INSTANCE, help, KEY[i]); s.text[i] = find(ui, TEXT_NODE, find(ui, NODE, k, 0xaa3ee57408d2), 0x3a48bf22116a); show(ui, find(ui, NODE, k, 0xa5a49764f8fa), false); show(ui, k, false); }
    static const uint64_t LINE[4] = { 0x433b45dd85d3, 0x2bb1991604f7, 0xa61df4e5ed98, 0x2217edaa89c0 }; s.title = find(ui, NODE, help, 0x49d263c94cf2); for (int i = 0; i < 4; i++) s.line[i] = find(ui, TEXT_NODE, s.title, LINE[i]); show(ui, s.title, false);
    static const int ROOM[7] = { 16, 16, 6, 1, 6, 1, 16 }; for (int i = 0; i < 7; i++) if (!s_buf[i]) ((void (*)(P, P *, int))table(ui)[BUFFER])(ui, &s_buf[i], ROOM[i]);
    s.view = view; s.menu = menu; s_last = -1; const bool all = s.key[0] && s.key[1] && s.text[0] && s.text[1] && s.title && s.line[0]; put(all ? "radio: the title and the buttons are ready" : "! radio: a part of the title is missing (%d%d%d%d%d%d)", !!s.key[0], !!s.key[1], !!s.text[0], !!s.text[1], !!s.title, !!s.line[0]); return true;
}
// The game's option for how a command is confirmed: with the button of the menu, the right stick's cancels. The view keeps which one it wrote last
static bool cancels(const uint8_t *view) { return view[0xeb] == 2; }
static void fill(void *ui, int mode)
{
    static std::string t[4]; t[3] = radio_label(cancels(s.view) ? 0x03f44502 : 0x86b73a37); t[0] = radio_label(0x277abe3a); t[1] = radio_label(0x38869e01); t[2] = radio_label(0xb8bc2f76); // Select or Cancel, Change mode, Switch intensity, Preset radio. Kept, the game may go on using them
    if (const size_t x = t[0].find("PAD_X"); x != std::string::npos) t[0].replace(x, 5, mode == 2 && g_set.chat && chat_there() ? "PAD_R1><I=G=PAD_X" : "PAD_R1"); // X is for the text presets in Metal Gear Online
    const char *none = ((const char *(*)(P, uint64_t))table(ui)[TEXT_OF])(ui, 0xb8a0bf169f98); // the game's empty text
    if (mode) { icons(ui, s.text[0], s_buf[0], 16, t[0].c_str(), false); icons(ui, s.text[1], s_buf[1], 16, t[1].c_str(), false); icons(ui, s.line[0], s_buf[2], 6, t[2].c_str(), true); plain(ui, s.line[1], s_buf[3], t[2].c_str()); icons(ui, s.line[2], s_buf[4], 6, none, true); plain(ui, s.line[3], s_buf[5], none); if (s.select) icons(ui, s_word, s_buf[6], 16, t[3].c_str(), true); }
    void *&row = *(void **)(s.view + SELECT), *to = mode && s.select && !t[3].empty() ? s.select : s.theirs; // the menu shows and hides the one that is here
    if (row != to && row && to) { const bool on = ((uint8_t (*)(P))table(row)[0xd0 / 8])(row); show(ui, row, false); row = to; show(ui, to, on); }
    show(ui, s.key[0], mode >= 1); show(ui, s.key[1], mode == 2); show(ui, s.title, mode == 2);
}
typedef void (*ViewFn)(uint8_t *); static ViewFn o_view[3]; // the menu's own: made, opened, and each frame
static void h_made(uint8_t *view) { s = {}; o_view[0](view); if (s_there) { make(view); chat_sound(*(void **)(view + 0x40), *(void **)(view + 0x20)); } }
static void h_opened(uint8_t *view) { s_last = -1; o_view[1](view); }
// The menu hides the picture beside a side that is empty when it opens, and doesn't show it again if that side gets something while it is
// open, which never happens in the game. Forgetting which picture it was makes the game set it up again.
static void sides(uint8_t *view)
{
    void *data = *(void **)(view + 0x50); if (!s_mode || !data || !*(void **)(view + 0x10)) return; const uint8_t *d = ((const uint8_t *(*)(P))table(data)[0x1d8 / 8])(data);
    for (int i = 0; d && i < 4; i++) { uint8_t *side = view + 0x110 + 0x50 * i; if (side[0] & 1 && d[2 * i + 1] && d[2 * i + 2]) side[1] = 0; } // 1: hidden. The kind of picture, and if there is something
}
static void h_frame(uint8_t *view)
{
    sides(view);
    if (s.view == view && *(void **)(view + 0x10) == s.menu && s.menu) { const int now = s_mode | (g_set.chat && chat_there()) << 2 | (radio_lang() + 4) << 4 | cancels(view) << 12; if (now != s_last) { s_last = now; fill(*(void **)(view + 0x48), now & 3); } }
    o_view[2](view);
}
void head_mode(int mode) { s_mode = mode; } // 0 nothing, 1 the game's commands are there, 2 the radio lines
bool head_there() { return s_there; }
void head_start(uint8_t *base, HookBoth hook)
{
    static const uint8_t HEAD[] = { 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x83,0x79,0x18,0x00,0x41,0x8b,0xc1,0x4d,0x8b,0xd0 }; static const uint32_t VIEW[3] = { 0x179a4b0, 0x179b560, 0x179b810 }, TABLES[2] = { 0x2456d90, 0x2456e18 }; static void *const NEW[3] = { (void *)h_made, (void *)h_opened, (void *)h_frame };
    uint8_t *f = base + 0x933fe0; bool ok = !IsBadReadPtr(f, sizeof HEAD) && !memcmp(f, HEAD, sizeof HEAD); for (uint32_t t : TABLES) for (int i = 0; i < 3; i++) ok = ok && !IsBadReadPtr(base + t, 24) && ((void **)(base + t))[i] == base + VIEW[i];
    if (!ok) { put("! radio: the title and the buttons can't be shown in this version"); return; } if (!(o_window = (OpenFn)hook(f, 14, (void *)h_window))) return;
    static const uint8_t GONE[] = { 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x49,0x18,0x48,0x85,0xc9 }; uint8_t *g = base + 0x934330; if (!IsBadReadPtr(g, sizeof GONE) && !memcmp(g, GONE, sizeof GONE) && (o_gone = (CloseFn)hook(g, 16, (void *)h_gone))) chat_ready(base, hook);
    for (int i = 0; i < 3; i++) o_view[i] = (ViewFn)(void *)(base + VIEW[i]);
    for (uint32_t t : TABLES) { void **v = (void **)(base + t); DWORD old, tmp; if (VirtualProtect(v, 24, PAGE_READWRITE, &old)) { for (int i = 0; i < 3; i++) InterlockedExchangePointer(v + i, NEW[i]); VirtualProtect(v, 24, old, &tmp); } }
    s_base = base; hint_start(base);
}
