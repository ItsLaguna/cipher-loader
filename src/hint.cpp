// The rows with a button and what it does, while a gesture is held. They are the game's own, from the file that the Int-Scope has them in, in a window of Cipher's own at the
// same place. That window is made with the command menu's and closed with it, as the one of the text chat is (chat.cpp).
#include "common.h"
#include <set>
#include <cmath>
enum { ROWS = 6, UI = 0x2a10298, UI_TABLE = 0x2184f90 }; typedef void *P;
static uint8_t *s_exe; static bool s_ok; static volatile DWORD s_alive, s_asked; static std::mutex s_mtx; static std::vector<HintRow> s_want;
struct Layout { const char *path; uint64_t name, first; uint32_t zero; uint8_t one; }; struct Window { uint64_t name; void *files; Layout *list; uint64_t b, c; uint16_t d, count; uint8_t e; };
static Layout s_rows; static void *s_files; void hint_layout(const void *layout, uint64_t files) { memcpy(&s_rows, layout, sizeof s_rows); s_files = (void *)files; } // as the Int-Scope's window has it
void hint_say(const std::vector<HintRow> &rows) { { std::lock_guard<std::mutex> lk(s_mtx); s_want = rows; } s_asked = GetTickCount() | 1; }
bool hint_live() { return s_ok && s_alive && (int)(GetTickCount() - s_alive) < 400; }
template <class R, class... A> static R call(void *o, uint32_t slot, A... a) { return ((R (*)(void *, A...))(*(void ***)o)[slot / 8])(o, a...); }
static const char *kept(const std::string &t) { static std::set<std::string> all; return all.insert(t).first->c_str(); } // the game shows a text from where it was given

// The picture in front of a row, as the game does it for its own: by a name, which has a place on the sheet of buttons and one on the sheet of keys. The game takes the one for
// what it noticed last. That isn't told when only Cipher takes a key, so it is said here which one it is. The places of keys are half as high, which the game sees to
enum : uint64_t { ACROSS = 0x95173e2ef6c2, DOWN = 0xb32ea1b43647 };
void *button_fonts() { return s_exe ? *(void **)(s_exe + 0x2c8fab8) : nullptr; } // where the names are
bool button_picture(void *ui, void *icon, int kind, int button, int key)
{
    static int can = -1; if (!can || !s_exe || !icon) return false; uint8_t *b = s_exe; if (can < 0) { can = !memcmp(b + 0x913740, "\x41\x0f\xb6\xc0\x4c\x8b\xd1\x83", 8) && !memcmp(b + 0x912610, "\xff\xc9\x83\xf9\x6b\x0f\x87", 7) && !memcmp(b + 0x1dd62c0, "\x48\x89\x5c\x24\x10\x48\x89\x74", 8) && !memcmp(b + 0x1dc7a30, "\x40\x55\x56\x57\x41\x54", 6) && *(uint32_t *)(b + 0x2a560c8) == 0x01798cbf; if (!can) { put("! hints: the pictures of buttons are not as expected"); return false; } }
    P fonts = button_fonts(); float x = 0, y = 0; if (!fonts || (key ? !((bool (*)(uint32_t, float *, float *))(b + 0x912610))(key, &x, &y) : !((bool (*)(float *, float *, uint8_t, uint32_t))(b + 0x913740))(&x, &y, (uint8_t)kind, (uint32_t)button))) { static int n; if (n++ < 4) put("! hints: no picture for %d, %d or key %d", kind, button, key); return false; }
    const uint32_t name = 0xc1f4e300u + (key ? 0x80 + key : kind * 16 + button); x -= .375f; y -= key ? .25f : .5f; ((void (*)(P, uint32_t, uint32_t, float, float, float, float))(b + 0x1dd62c0))(fonts, name, 0x01798cbf, x, y, x, y);
    call<void>(ui, 0x4e8, icon, 0x01798cbfu, 0x3bbf9889u, (uint8_t)1, name, (uint32_t)ACROSS, (uint32_t)DOWN); uint32_t &how = *(uint32_t *)((uint8_t *)icon + 0x80); if (!(how & 0x1000000)) { static int n; if (n++ < 4) put("! hints: the game took no picture for %d, %d or key %d", kind, button, key); return false; }
    how = (how & ~0x6000000u) | (key ? 0x4000000u : 0x2000000u) | 0x40; return true; // 0x40: a picture was set. Without it the game loads the one of the file when the row is first shown, and takes the name away
}
bool button_kept(void *icon) // whether it still has a picture from here
{
    uint8_t *i = (uint8_t *)icon, *e = i ? *(uint8_t **)(i + 0xe0) : nullptr; if (!e || !(*(uint32_t *)(i + 0x80) & 0x1000000)) return false;
    for (int k = 0, n = *(int *)(i + 0xd8); k < n && k < 16; k++, e += 0x20) if (*(uint32_t *)e == 0x3bbf9889) return *(uint32_t *)(e + 0x14) >> 8 == 0xc1f4e3; return false;
}

enum : uint64_t { MINE = 0xc1f4e2b00100, FIRST = 0x2dca060e0d41, SECOND = 0x7745d7f71e34, OTHER = 0x56571ea89ffb, PRICE = 0x7edde232b84c, TEXT = 0xfaf3990fdb7c, SHADOW = 0x717abc47a9ed, ICON = 0xbd4ea6cef77d };
struct Line { P inst = nullptr, row = nullptr, text[2] = {}, icon = nullptr, on = nullptr, off = nullptr, flash = nullptr; HintRow is; P fonts = nullptr; bool shown = false, filled = false; }; static Line s_line[ROWS];
static P ui() { return s_exe + UI; } static void show(P x, bool on) { if (x) call<void>(ui(), 0x2b0, x, (uint8_t)on); }
static bool make(P window)
{
    for (auto &l : s_line) l = Line(); if (*(uint8_t **)ui() != s_exe + UI_TABLE || !window) return false; P all = call<P>(window, 0xb0); if (!all) return false;
    for (int i = 0; i < ROWS; i++) {
        Line &l = s_line[i]; l.inst = call<P>(ui(), 0x220, all, (uint64_t)MINE + i); if (!l.inst) { put("! hints: row %d was not loaded", i); return false; } P part[3]; const uint64_t N[3] = { FIRST, SECOND, OTHER }; for (int k = 0; k < 3; k++) part[k] = call<P>(ui(), 0x248, l.inst, N[k]);
        l.row = part[1]; if (!part[0] || !l.row) return false; l.text[0] = call<P>(ui(), 0x280, l.row, (uint64_t)TEXT); l.text[1] = call<P>(ui(), 0x280, l.row, (uint64_t)SHADOW); l.icon = call<P>(ui(), 0x290, l.row, (uint64_t)ICON); P above = call<P>(ui(), 0x280, part[0], (uint64_t)TEXT); if (!l.text[0] || !l.icon || !above) return false;
        alignas(16) float a[4], b[4], ta[4], tb[4]; call<P>(ui(), 0x338, (void *)a, part[0]); call<P>(ui(), 0x338, (void *)b, l.row); call<P>(ui(), 0x330, (void *)ta, above); call<P>(ui(), 0x330, (void *)tb, l.text[0]); static float down, at; static bool known; if (!known) { down = b[1] + tb[1] - a[1] - ta[1]; at = b[1]; known = fabsf(down) > .01f && fabsf(down) < 400; if (!known) return false; put("hints: the rows begin at %.2f, %.2f apart", at - down, down); } // once, as they may still be where they were put the last time
        b[1] = at + (i - 1) * down; call<void>(ui(), 0x348, l.row, (const void *)b); // from where the first one is
        for (uint64_t x : { (uint64_t)FIRST, (uint64_t)OTHER, (uint64_t)PRICE }) show(call<P>(ui(), 0x248, l.inst, x), false); show(l.row, false);
        l.on = call<P>(ui(), 0x258, l.inst, 0x654cb7cc0416ull); l.off = call<P>(ui(), 0x258, l.inst, 0xa1482f65bcdaull); l.flash = call<P>(ui(), 0x258, l.inst, 0xc93a0606bf53ull);
    }
    return true;
}
static void frame()
{
    std::vector<HintRow> want; if (s_asked && (int)(GetTickCount() - s_asked) < 200) { std::lock_guard<std::mutex> lk(s_mtx); want = s_want; } static P room[ROWS][2];
    for (int i = 0; i < ROWS; i++) {
        Line &l = s_line[i]; const bool on = i < (int)want.size(); if (on) {
            const HintRow &r = want[i]; if (!l.filled || l.fonts != button_fonts() || !button_kept(l.icon) || r.key != l.is.key || r.kind != l.is.kind || r.button != l.is.button) { if (!button_picture(ui(), l.icon, r.kind, r.button, r.key)) { for (auto &x : s_line) show(x.row, false); s_ok = false; return; } l.fonts = button_fonts(); }
            if (!l.filled || r.text != l.is.text) { for (int k = 0; k < 2; k++) if (l.text[k]) { if (!room[i][k]) call<void>(ui(), 0x6f8, &room[i][k], 16); if (room[i][k]) call<void>(ui(), 0x738, l.text[k], room[i][k], 16, kept(r.text), (uint8_t)0, (uint8_t)1); } if (l.filled && l.shown && r.flash && l.flash) call<void>(ui(), 0x678, l.flash); }
            if (!l.filled && l.on && l.off) call<void>(ui(), 0x6a8, l.off), call<void>(ui(), 0x678, l.on); l.is = r; l.filled = true; }
        if (on != l.shown) l.shown = on, show(l.row, on);
    }
}

// ---- the window: the game asks for what is behind it, and calls that ----
namespace { struct View { void **t; P window; }; }
static View s_views[8], *s_view; static P s_window; // a new one for each window: the game may be done with the last one later
static void v_none(View *) {} static void v_end(View *v, int) { if (v == s_view) s_view = nullptr, s_window = nullptr, s_ok = false; } static void v_window(View *v, P w) { v->window = w; }
static void v_made(View *v) { if (v != s_view) return; s_ok = make(v->window); static int n; if (n++ < 3 || !s_ok) put(s_ok ? "hints: the rows are ready" : "! hints: a part of the rows is missing"); }
static void v_frame(View *v) { if (v != s_view) return; s_alive = GetTickCount() | 1; if (s_ok) frame(); }
static void *s_table[7] = { (void *)v_end, (void *)v_window, (void *)v_made, (void *)v_none, (void *)v_frame, (void *)v_none, (void *)v_none };
static View *f_view(void *) { return s_view; } static void f_none(void *) {} static void *s_maker[2] = { (void *)f_none, (void *)f_view };
void hint_window(const void *like, int a, int b)
{
    static const uint8_t PAD[] = { 0x41,0x0f,0xb6,0xc0,0x4c,0x8b,0xd1,0x83 }, KEY[] = { 0xff,0xc9,0x83,0xf9,0x6b,0x0f,0x87 }, OPEN[] = { 0x48,0x83,0xec,0x38,0x44,0x89,0x4c,0x24,0x28 }; if (!s_exe || !s_rows.path) return; if (memcmp(s_exe + 0x913740, PAD, sizeof PAD) || memcmp(s_exe + 0x912610, KEY, sizeof KEY)) return; (void)OPEN;
    if (s_window) hint_gone(); s_ok = false; static Layout list[ROWS]; for (int i = 0; i < ROWS; i++) list[i] = s_rows, list[i].name = MINE + i; static Window w; memcpy(&w, like, sizeof w); w.name = MINE + 0x20; w.files = s_files; w.list = list; w.count = ROWS; w.b = w.c = 0;
    static int next; View *v = &s_views[next++ & 7]; v->t = s_table; v->window = nullptr; s_view = v; void **maker = s_maker; s_window = ((P (*)(void *, Window *, int, int))(s_exe + 0x1dabd50))(&maker, &w, a, b); if (s_window) ((void (*)(P))(s_exe + 0x1dac220))(s_window); static int n; if (!s_window || n++ < 3) put(s_window ? "hints: the window is open" : "! hints: the game did not open the window");
}
void hint_gone() { s_ok = false; if (P w = s_window) { s_window = nullptr; s_view = nullptr; ((void (*)(P))(s_exe + 0x1dabe90))(w); } }
void hint_start(uint8_t *base) { s_exe = base; }
