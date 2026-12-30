// The second row at the top left of the Int-Scope: X and the kind of marker, below "Change Function". It is a row of the game's own, and "Place/Remove Marker" and "Intel radio" go one further down.
// The game loads the file with these rows twice for this window, once for them and once for "Change zoom", and here it loads it once more (h_window in gear.cpp).
// The texts are Metal Gear Online's.
#include "common.h"
#include <set>
#include <cmath>
typedef void (*RowsFn)(uint8_t *); static RowsFn o_rows; static uint8_t *s_exe; static volatile LONG s_type, s_button; static volatile DWORD s_on, s_shown, s_live;
template <class R, class... A> static R call(uint64_t o, uint32_t slot, A... a) { return ((R (*)(uint64_t, A...))(*(uint64_t **)o)[slot / 8])(o, a...); }
static uint64_t n64(const uint8_t *p, uint32_t at) { uint64_t v; memcpy(&v, p + at, 8); return v; }
void scope_say(bool on, int type, int key) { s_type = type; s_button = key; if (on) s_on = GetTickCount() | 1; } // on: there may be such a row. key: 0 for the controller
bool scope_live() { return !o_rows || (s_live && (int)(GetTickCount() - s_live) < 200); } // its screen is there
bool scope_shown() { return s_shown && (int)(GetTickCount() - s_shown) < 300; }
static const char *kept(const std::string &t) { static std::set<std::string> all; return all.insert(t).first->c_str(); } // the game shows a text from where it was given
struct Mine { uint8_t *me = nullptr; uint64_t root = 0, inst = 0, row = 0, text[2] = {}, icon = 0, on = 0, off = 0, flash = 0; bool ok = false, seen = false, lit = false, signs = false; int type = -1, key = -1, lang = -1; float y[2] = {}, down = 0; }; // y: where the second and the third row belong
enum : uint64_t { FIRST = 0x2dca060e0d41, SECOND = 0x7745d7f71e34, OTHER = 0x56571ea89ffb, PRICE = 0x7edde232b84c, TEXT = 0xfaf3990fdb7c, SHADOW = 0x717abc47a9ed, ICON = 0xbd4ea6cef77d, ACROSS = 0x95173e2ef6c2, DOWN = 0xb32ea1b43647 };
static bool find(Mine &m, uint8_t *me, uint64_t ui, uint64_t root)
{
    m = Mine(); m.me = me; m.root = root; m.inst = call<uint64_t>(ui, 0x220, root, SCOPE_ROWS_MINE); static int said; if (!m.inst) { if (said++ < 3) put("! scope: the row for markers was not loaded"); return false; }
    const uint64_t mine[3] = { call<uint64_t>(ui, 0x248, m.inst, (uint64_t)FIRST), call<uint64_t>(ui, 0x248, m.inst, (uint64_t)SECOND), call<uint64_t>(ui, 0x248, m.inst, (uint64_t)OTHER) };
    for (uint64_t x : { FIRST, OTHER, PRICE }) if (const uint64_t o = call<uint64_t>(ui, 0x248, m.inst, x)) call<uint64_t>(ui, 0x2b0, o, (uint8_t)0);
    m.row = mine[1]; if (!mine[0] || !m.row || !mine[2]) return false; call<uint64_t>(ui, 0x2b0, m.row, (uint8_t)0); m.text[0] = call<uint64_t>(ui, 0x280, m.row, (uint64_t)TEXT); m.text[1] = call<uint64_t>(ui, 0x280, m.row, (uint64_t)SHADOW); m.icon = call<uint64_t>(ui, 0x290, m.row, (uint64_t)ICON);
    m.on = call<uint64_t>(ui, 0x258, m.inst, 0x654cb7cc0416ull); m.off = call<uint64_t>(ui, 0x258, m.inst, 0xa1482f65bcdaull); m.flash = call<uint64_t>(ui, 0x258, m.inst, 0xc93a0606bf53ull);
    if (!m.text[0] || !m.icon || !n64(me, 0x1f0)) return false;
    alignas(16) float at[3][4], text[2][4]; for (int i = 0; i < 3; i++) call<void *>(ui, 0x338, (void *)at[i], mine[i]); for (int i = 0; i < 2; i++) { const uint64_t x = call<uint64_t>(ui, 0x280, mine[i], (uint64_t)TEXT); if (!x) return false; call<void *>(ui, 0x330, (void *)text[i], x); }
    // Nothing in the file that is only loaded for this row is ever moved, so it tells where the game's rows belong. Theirs stay where they were put when the scope is closed and opened again
    m.y[0] = at[1][1]; m.y[1] = at[2][1]; m.down = at[1][1] + text[1][1] - at[0][1] - text[0][1]; m.ok = fabsf(m.down) > .01f && fabsf(m.down) < 400; if (said++ < 6) put("%sscope: the rows are at %.2f, %.2f and %.2f, %.2f apart", m.ok ? "" : "! ", at[0][1], at[1][1], at[2][1], m.down); return m.ok;
}
static void lower(const Mine &m, uint8_t *me, uint64_t ui, bool on) // the game's second and third row make room, or go back
{
    const uint64_t row[2] = { n64(me, 0x1f0), n64(me, 0x228) }; for (int i = 0; i < 2; i++) { if (!row[i]) continue; alignas(16) float now[4]; call<void *>(ui, 0x338, (void *)now, row[i]); const float to = m.y[i] + (on ? m.down : 0); if (fabsf(now[1] - to) < .001f) continue; now[1] = to; call<void>(ui, 0x348, row[i], (const void *)now); }
}
static bool picture(uint8_t *me, uint64_t ui, uint64_t icon, int key) // of X, or of a key. The game's own one for the first row tells how its places are counted
{
    const uint64_t in = n64(me, 0x58); if (!in) return false; auto pad = (bool (*)(float *, float *, uint8_t, uint32_t))(s_exe + 0x913740); auto keys = (bool (*)(uint32_t, float *, float *))(s_exe + 0x912610);
    float x = 0, y = 0; if (key) { if (key < 'A' || key > 'Z' || !keys(key + 3, &x, &y)) return false; } else if (!pad(&x, &y, 0, 0)) return false; const uint32_t code = call<uint32_t>(in, 0x18, 0x8b2b61f179ccull, (uint8_t)1); float gx = 0, gy = 0, px = 0, py = 0;
    static int said; if (!key && call<uint8_t>(in, 0x4d0, &gx, &gy, 0u, code) && pad(&px, &py, 0, code) && (fabsf(gx - px) > .001f || fabsf(gy - py) > .001f)) { if (said++ < 4) put("! scope: a button at %.3f %.3f is at %.3f %.3f for the game", px, py, gx, gy); }
    alignas(16) float u[4] = { x - .375f }, v[4] = { y - .5f }; call<void>(ui, 0x590, icon, (uint64_t)ACROSS, (const void *)u); call<void>(ui, 0x590, icon, (uint64_t)DOWN, (const void *)v); return true;
}
typedef uint8_t (*InitFn)(uint8_t *); static InitFn o_init; static volatile bool s_new; static uint8_t h_init(uint8_t *me) { s_new = true; return o_init(me); } // the screen is made anew, so nothing that was found in the last one is there any more
static void h_rows(uint8_t *me) // each frame, while the scope's screen is there
{
    o_rows(me); static Mine m; const DWORD on = s_on; const uint64_t ui = n64(me, 0x70), in = n64(me, 0x28); if (!(me[0x956] & 8) || me[0x957] & 1 || !ui || !in || *(uint8_t **)ui != s_exe + 0x2184f90) return; s_live = GetTickCount() | 1;
    const uint64_t root = call<uint64_t>(in, 0xb0); if (!root) return; if (s_new || m.me != me || m.root != root) { s_new = false; find(m, me, ui, root); } if (!m.ok) return;
    const uint64_t second = n64(me, 0x1f0); const bool marker = (uint32_t)n64(me, 0xa40) == 0x95503a7bu, want = on && (int)(GetTickCount() - on) < 400 && marker && call<uint8_t>(ui, 0x2c0, second) != 0; // not while it is about support
    if (want) {
        const int type = s_type, key = s_button, lang = radio_lang(); static const struct { uint32_t id; const char *english; } T[4] = { { 0x44b23dd1, "Place enemy marker" }, { 0x590e03be, "Place attack marker" }, { 0x23133087, "Place defend marker" }, { 0, "Place marker (no line)" } };
        if (key != m.key) { m.key = key; if (!picture(me, ui, m.icon, key)) { m.ok = false; lower(m, me, ui, false); call<uint64_t>(ui, 0x2b0, m.row, (uint8_t)0); put("! scope: no picture for key %d", key); return; } call<void>(n64(me, 0x58), 0x10, m.icon); picture(me, ui, m.icon, key); }
        const bool can = chat_signs(); if (type != m.type || lang != m.lang || can != m.signs) { const bool flash = m.type >= 0 && m.seen; m.type = type; m.lang = lang; m.signs = can; std::string t = T[type & 3].id ? radio_label(T[type & 3].id) : ""; if (t.empty()) t = T[type & 3].english; static uint64_t room[2]; const int w = type & 3; const bool signs = w < 3 && can;
            for (int i = 0; i < 2; i++) if (const uint64_t n = m.text[i]) { // the second one is the shadow, which has no color
                if (signs && !room[i]) call<uint64_t>(ui, 0x6f8, &room[i], 8); if (!signs || !room[i]) { call<uint64_t>(ui, 0x708, n, n64(me, 0x38), kept(t), (uint8_t)1); continue; } const std::string g = "<I=G=CIPHER_M" + std::to_string(w);
                call<uint64_t>(ui, 0x738, n, room[i], 8, kept(g + "> " + t), (uint8_t)0, (uint8_t)1);
            } if (flash && m.flash) call<uint64_t>(ui, 0x678, m.flash); }
        if (uint8_t *n = (uint8_t *)m.text[0]) { // its color. Not with a tag: the game takes none for a picture, and its parser never ends on one with two in it
            static uint8_t *of; static float was[3]; if (of != n) of = n, memcpy(was, n + 0x50, 12); memcpy(n + 0x50, type >= 0 && type < 3 && g_set.ping_look ? MARK_COLORS[type] : was, 12); }
        if (!m.lit) { m.lit = true; if (m.on && m.off) call<uint64_t>(ui, 0x6a8, m.off), call<uint64_t>(ui, 0x678, m.on); }
    }
    lower(m, me, ui, want); if (want != m.seen) { static int said; if (said++ < 40) put("scope: the row for markers is %s (%d %d %d)", want ? "there" : "away", on ? (int)(GetTickCount() - on) : -1, marker, (int)(s_live != 0)); m.seen = want; call<uint64_t>(ui, 0x2b0, m.row, (uint8_t)want); } if (want) s_shown = GetTickCount() | 1;
}
void scope_start(uint8_t *base, HookBoth hook)
{
    static const uint8_t ROWS[] = { 0x40,0x53,0x48,0x83,0xec,0x20,0xf6,0x81,0x56,0x09,0x00,0x00,0x08,0x48,0x8b,0xd9 }, INIT[] = { 0x40,0x55,0x41,0x55,0x48,0x8d,0x6c,0x24,0xb1,0x48,0x81,0xec,0x98,0x00,0x00,0x00 }, PAD[] = { 0x41,0x0f,0xb6,0xc0,0x4c,0x8b,0xd1,0x83 }, KEY[] = { 0xff,0xc9,0x83,0xf9,0x6b,0x0f,0x87 }; s_exe = base; uint8_t *r = base + 0x15e5120;
    if (IsBadReadPtr(r, sizeof ROWS) || memcmp(r, ROWS, sizeof ROWS) || memcmp(base + 0x913740, PAD, sizeof PAD) || memcmp(base + 0x912610, KEY, sizeof KEY) || memcmp(base + 0x15e8130, INIT, sizeof INIT) || !(o_init = (InitFn)hook(base + 0x15e8130, sizeof INIT, (void *)h_init)) || !(o_rows = (RowsFn)hook(r, sizeof ROWS, (void *)h_rows))) put("! scope: its rows are not as expected");
}
