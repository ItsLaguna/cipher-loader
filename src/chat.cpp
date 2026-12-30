// The preset texts of Metal Gear Online: categories on the left, texts on the right, and the messages below. It is its own screen, with its own
// layout, animations and texts, which are read from there and put in the pack that the game has its menus in. The game opens it as a window next to
// the command menu, and here is what fills and moves it, as Metal Gear Online does. Nothing of it is in here. It is off unless you turn it on.
#include "common.h"
#include "chat.h"
#include "fpk.h"
#include <map>
#define DIR_LAYOUT "/Assets/mgo/ui/LayoutAsset/ui_PresetText/"
#define DIR_MODEL "/Assets/mgo/ui/ModelAsset/PresetText/Scenes/"
typedef void *P; static inline void **table(void *o) { return *(void ***)o; }
namespace {
struct Main { P in, text[2], buf, focus_on, focus_off, loop, fix_def, fix_on, fix_off, all, team; }; // one row on the left
struct Sub { P in, text[2], buf, focus_on, focus_off, loop, all, team; };                          // and one on the right
struct List { int total, rows, top, row; bool focus; int was_total, was_top, was_row, was_focus; int at() const { return top + row; } }; // was_focus: -1 before the first time
struct Screen { P in, main, ui; P group_all, group_team, list_main, list_sub, log_all, log_def, setin, setout, setin_msg, setout_msg, audience[2], select[2], place, bar, bar_at[2], log_bar, log_at[2], log_text[2]; Main left[10]; Sub right[10]; P msg, line[4][2]; };
}
static Screen s; static List s_left, s_right; static uint8_t *s_base; static bool s_ok; static volatile bool s_there, s_made, s_message; static volatile int s_state; // there: the files are in. made: the screen is
static volatile DWORD s_alive; static volatile LONG s_in; static volatile bool s_ask, s_leave; static bool s_all; static int s_back, s_was_all, s_was_cat, s_was_lang, s_log_top; static DWORD s_sent; static bool s_log_new;
static std::vector<std::string> s_log; static std::string s_log_shown; namespace { struct Message { std::string text; DWORD at; }; } static std::vector<Message> s_new; static int s_shown; static P s_util, s_sound; // the messages, the last one at the end
enum { CLOSED = 1, OPENING, GROUPS, TEXTS, LOG = 6, CLOSING = 8 };

// ---- the files ----
bool chat_wants(const char *name) { return !_strnicmp(name, DIR_LAYOUT, sizeof DIR_LAYOUT - 1) || !_strnicmp(name, DIR_MODEL, sizeof DIR_MODEL - 1); }
void chat_added(int files) { s_there = files >= 33; s_message = files >= 35; if (!s_there) put("! preset texts: only %d of 33 files were found in Metal Gear Online", files); } // they are in the game's pack now
static uint64_t (*s_hash)(const char *);
// Two of its pictures are not in the game: they are looked for in Metal Gear Online, on a thread. If they are not there either, they get an empty one, because the game shows white boxes otherwise.
static uint64_t PICTURES[3] = { 0x15694c690b2f3a5full, 0x1569a86e67bbf20eull }; /* the third one has the pictures of its markers */ static volatile bool s_signs; static const uint64_t PATH = 0x7ffffffffffffull;
static std::mutex s_mtx; static std::map<uint64_t, std::vector<uint8_t>> s_pics; static volatile LONG s_hunt; // 0 not looked for, 1 looking, 2 done
static DWORD WINAPI hunt_thread(void *)
{
    const DWORD t0 = GetTickCount(); std::vector<uint64_t> want(PICTURES, PICTURES + 3); std::map<uint64_t, std::vector<uint8_t>> got; const bool all = mgo_pictures(want, got, s_hash("/Assets/mgo/pack/ui/mgo_ui_default_data.pftxs"));
    s_signs = got.count(PICTURES[2]) != 0; for (uint64_t h : PICTURES) if (!got.count(h)) { // 4 x 4, see-through
        static const uint32_t HEAD[20] = { 0x58455446, 0x4001eb85, 0x00040004, 0x00010004, 0x01110201, 1, 0, 0x01000001, 1, 0, 0, 0, 0, 0, 0, 0, 0, 16, 32, 0x00010100 }, PART[8] = { 0x00100010, 0x80000008, 0, 0, 0, 0, 0, 0 };
        got[h].assign((const uint8_t *)HEAD, (const uint8_t *)(HEAD + 20)); got[(h & PATH) | g_tex_type[1] << 51].assign((const uint8_t *)PART, (const uint8_t *)(PART + 8)); put("preset texts: picture %016llx was not found, left out", h);
    }
    { std::lock_guard<std::mutex> lk(s_mtx); s_pics.swap(got); } s_hunt = 2; put("preset texts: looked for pictures, %s, %lu ms", all ? "found" : "not all there", GetTickCount() - t0); return 0;
}
static void chat_hunt() { if (s_hash && !InterlockedCompareExchange(&s_hunt, 1, 0)) if (HANDLE t = CreateThread(0, 0, hunt_thread, 0, 0, 0)) CloseHandle(t); }
void chat_start(uint64_t (*hash)(const char *)) { s_hash = hash; PICTURES[2] = hash("/Assets/mgo/ui/texture/icons/mgo_ui_TextIcons2_alp.ftex"); chat_hunt(); }
const std::vector<uint8_t> *chat_picture(uint64_t h)
{
    if ((h & PATH) != (PICTURES[0] & PATH) && (h & PATH) != (PICTURES[1] & PATH) && (h & PATH) != (PICTURES[2] & PATH)) return nullptr;
    static volatile LONG waited; while (s_hunt == 1 && waited < 4000) { Sleep(20); InterlockedExchangeAdd(&waited, 20); } if (s_hunt != 2) return nullptr;
    std::lock_guard<std::mutex> lk(s_mtx); const auto f = s_pics.find(h); return f == s_pics.end() ? nullptr : &f->second;
}

// ---- the messages at the top right ----
// Metal Gear Online shows them there with its own log, which is not at that place in this game. The screen's layout has texts that end at a place on the
// right, so a second one is made from it, when it is read, with nothing but four of those, one below the other.
#define MESSAGE_LAYOUT DIR_LAYOUT "cipher_message.uilb"
#define MESSAGE_MODEL DIR_MODEL "cipher_message.uif"
static const uint32_t LINES[4][2] = { { 0x10e3d5f7, 0x6575f327 }, { 0x5b31ed12, 0xecca7d29 }, { 0x1c5f4b40, 0xd485ac3a }, { 0x3da30eb3, 0xccfe4170 } }; // the text and its shadow
void chat_message(std::vector<std::pair<std::string, std::vector<uint8_t>>> &files)
{
    if (!s_hash) return; std::vector<uint8_t> m, l; for (auto &f : files) { if (!_stricmp(f.first.c_str(), DIR_MODEL "UI_presettext_layout.uif")) m = f.second; if (!_stricmp(f.first.c_str(), DIR_LAYOUT "ui_presettext_layout.uilb")) l = f.second; }
    auto r = [&](size_t at) { uint32_t v = 0; if (at + 4 <= m.size()) memcpy(&v, &m[at], 4); return v; }; auto w = [&](size_t at, float v) { memcpy(&m[at], &v, 4); }; size_t names = 0; for (size_t i = 0; i + 4 <= m.size() && !names; i += 4) if (r(i) == 0x8fe9f302) names = i;
    std::map<uint32_t, std::pair<int, size_t>> node; if (names) for (size_t at = 0x38; at + 8 <= m.size(); at += 8) { const uint32_t v = r(at), off = r(at + 4); if ((v & 0xffff) == 0xffff) break; if (off + 0x88 > m.size()) { node.clear(); break; } node[r(names + 4 * (v & 0xffff))] = { (int)(v >> 16), off }; }
    enum { SCALE = 8, PLACE = 0x28, ALPHA_AT = 0x44, WIDTH = 0x6c, BLOB = 0x88 }; bool ok = l.size() > 0x8c0 && node.count(0xbda1c53d) && node.count(0xcf6b7fef) && node.count(0x57749de6); for (auto &p : LINES) for (uint32_t n : p) ok = ok && node.count(n) && node[n].first == 3; uint64_t was = 0x5041850056195b22ull; size_t at = 0; for (size_t i = 0; ok && i + 8 <= l.size() && !at; i += 4) if (!memcmp(&l[i], &was, 8)) at = i;
    if (!ok || !at) { put("! preset texts: the messages can't be shown, the layout is another one"); return; }
    for (auto &n : node) if (n.second.first >= 2) w(n.second.second + ALPHA_AT, 0); // nothing else is seen
    for (uint32_t n : { 0xbda1c53du, 0xcf6b7fefu, 0x57749de6u }) { const size_t o = node[n].second; for (int i = 0; i < 3; i++) w(o + PLACE + 4 * i, 0); w(o + ALPHA_AT, 1); }
    std::vector<uint8_t> like[2]; for (int k = 0; k < 2; k++) { const size_t o = node[LINES[0][k]].second; like[k].assign(&m[o] + 4, &m[o] + BLOB); }
    for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) { const size_t o = node[LINES[i][k]].second; memcpy(&m[o] + 4, like[k].data(), BLOB - 4); w(o + SCALE, 500); w(o + WIDTH, 500); w(o + PLACE, 51.45f + .1f * k); w(o + PLACE + 4, 25.05f - 2.18f * i - .1f * k); w(o + PLACE + 8, k ? .01f : .02f); w(o + ALPHA_AT, k ? .9f : 1); }
    const uint64_t now = s_hash(MESSAGE_MODEL); memcpy(&l[at], &now, 8); files.push_back({ MESSAGE_LAYOUT, l }); files.push_back({ MESSAGE_MODEL, m });
}

// ---- the game's functions for its screens ----
enum { UI = 0x2a10298, UI_TABLE = 0x2184f90, INSTANCE = 0x220 / 8, NODE = 0x248 / 8, ANIMATION = 0x250 / 8, MESH = 0x270 / 8, TEXT_NODE = 0x280 / 8, LINE = 0x290 / 8, SHOW_NODE = 0x2a8 / 8, SHOW = 0x2b0 / 8, ALPHA = 0x2c8 / 8, SOUND = 0x308 / 8, WHERE = 0x330 / 8, PUT_Y = 0x360 / 8,
    LINE_END = 0x5d0 / 8, PLAY = 0x678 / 8, PLAY_END = 0x680 / 8, LOOP = 0x688 / 8, STOP = 0x6a8 / 8, STOP_LOOP = 0x6b8 / 8, PLAYING = 0x6c0 / 8, BUFFER = 0x6f8 / 8, TEXT = 0x710 / 8, TEXT_ICONS = 0x738 / 8, TEXT_OF = 0x750 / 8 };
static const uint64_t MESSAGE = 0x5c1583d4c1fe; // the name of that second layout
static P find(int how, P in, uint64_t name) { return in ? ((P (*)(P, P, uint64_t))table(s.ui)[how])(s.ui, in, name) : nullptr; }
static void show(P x, bool on) { if (x) ((void (*)(P, P, uint8_t))table(s.ui)[SHOW])(s.ui, x, on); }
static void show_node(P x, bool on) { if (x) ((void (*)(P, P, uint8_t))table(s.ui)[SHOW_NODE])(s.ui, x, on); }
static void anim(int how, P x) { if (x) ((void (*)(P, P))table(s.ui)[how])(s.ui, x); }
static void at_end(P x) { if (x) ((void (*)(P, P, uint8_t))table(s.ui)[PLAY_END])(s.ui, x, 1); }
static bool playing(P x) { return x && ((uint8_t (*)(P, P))table(s.ui)[PLAYING])(s.ui, x); }
static P buffer(int n) { P b = nullptr; ((void (*)(P, P *, int))table(s.ui)[BUFFER])(s.ui, &b, n); return b; }
static void plain(P x, P b, const char *t) { if (x && b && t) ((void (*)(P, P, P, const char *, uint8_t))table(s.ui)[TEXT])(s.ui, x, b, t, 1); }
static void icons(P x, P b, int n, const char *t) { if (x && b && t) ((void (*)(P, P, P, int, const char *, uint8_t, uint8_t))table(s.ui)[TEXT_ICONS])(s.ui, x, b, n, t, 0, 1); }
static void sound(int what) { if (s_util && s_sound) ((void (*)(P, P, uint32_t))table(s_util)[SOUND])(s_util, s_sound, what); }
struct alignas(16) Vec { float x, y, z, w; };
static Vec where(P node) { Vec v = {}; if (node) ((Vec *(*)(P, Vec *, P))table(s.ui)[WHERE])(s.ui, &v, node); return v; }
static void line_end(P line, uint64_t which, Vec v) { static Vec none; Vec at = v; none = {}; if (line) ((void (*)(P, P, uint64_t, Vec *, Vec *))table(s.ui)[LINE_END])(s.ui, line, which, &at, &none); }
static void alpha(P x, float a) { if (x) ((void (*)(P, P, float))table(s.ui)[ALPHA])(s.ui, x, a); }
static void put_y(P x, float y) { if (x) ((void (*)(P, P, float))table(s.ui)[PUT_Y])(s.ui, x, y); }
// Texts are kept: the game may go on using them
static const char *label(uint32_t id) { static std::map<uint64_t, std::string> kept; const uint64_t k = (uint64_t)(uint32_t)radio_lang() << 32 | id; auto f = kept.find(k); if (f == kept.end() || f->second.empty()) f = kept.insert_or_assign(k, radio_label(id)).first; return f->second.c_str(); }

// ---- the screen ----
static bool make(P window)
{
    s = {}; s.ui = s_base + UI; if (table(s.ui) != (void **)(s_base + UI_TABLE)) { put("! preset texts: this version of the game is another one"); return false; }
    static const uint64_t ROW[10] = { 0xe5839312c7fc, 0xac4f2f89f257, 0xaf48555ae7b1, 0x71eaa37f78f2, 0x76c3687ab375, 0xb8c5b0ca64c7, 0xd19d819f8e06, 0xdd93eaf37884, 0x5f2b41b8278c, 0x8d1da5706eda },
        ROW2[10] = { 0x3fec1915f2f8, 0x91fa4657b645, 0xfeb9cacacba9, 0xfae432750ced, 0x1cfa21717606, 0x1b16ec637c00, 0xd2b56d325875, 0xd6f2e0d152c8, 0xf723d4fa5626, 0xb58de1769078 };
    P all = window ? ((P (*)(P))table(window)[0xb0 / 8])(window) : nullptr; s.in = find(INSTANCE, all, 0x5c1583d46014); P m = s.main = find(NODE, s.in, 0xd0a8fe9f302); if (!m) { put("! preset texts: the layout isn't there"); return false; }
    auto a = [&](uint64_t h) { return find(ANIMATION, m, h); }; s.group_all = a(0xbfa669fcab6c); s.group_team = a(0xf27a692a6290); s.list_main = a(0x29058aa7e977); s.list_sub = a(0x6acab94ef22b); s.log_all = a(0x857aeb3725c9); s.log_def = a(0x2352e21d8e40); s.setin = a(0xc6346ced3d55); s.setout = a(0x49c0af0a712e); s.setin_msg = a(0x71f09dd48ac4); s.setout_msg = a(0xb7312658cd95);
    auto t = [&](uint64_t h) { return find(TEXT_NODE, m, h); }; s.audience[0] = t(0xfc11c5f4b40); s.audience[1] = t(0x8e3fd485ac3a); s.select[0] = t(0x9753da30eb3); s.select[1] = t(0x9458ccfe4170); s.log_text[0] = t(0xa7988ecd2417); s.log_text[1] = t(0x98357dc44133);
    s.place = find(MESH, m, 0x4d3b509f606f); s.bar = find(MESH, m, 0xf860ca453492); s.bar_at[0] = find(MESH, m, 0x82923606f2a); s.bar_at[1] = find(MESH, m, 0x8cc5616f01b0); s.log_bar = find(LINE, m, 0xc2b978f267d2); s.log_at[0] = find(MESH, m, 0xebbc46d2c858); s.log_at[1] = find(MESH, m, 0x8528f8cc9960);
    if (P o = s.msg = find(INSTANCE, all, MESSAGE)) { P n = find(NODE, o, 0xd0a8fe9f302); int have = 0; for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) have += !!(s.line[i][k] = find(TEXT_NODE, n, LINES[i][k])); for (int i = 0; i < 10; i++) { show(find(INSTANCE, o, ROW[i]), false); show(find(INSTANCE, o, ROW2[i]), false); } show(o, false); if (have != 8) put("! preset texts: %d of 8 texts for the messages", have); } else put("! preset texts: no place for the messages");
    int there = 0; static P kept[20];
    for (int i = 0; i < 10; i++) {
        Main &r = s.left[i]; r.in = find(INSTANCE, s.in, ROW[i]); P n = find(NODE, r.in, 0xbe5a6604c3e0); auto x = [&](uint64_t h) { return find(ANIMATION, n, h); }; r.text[0] = find(TEXT_NODE, n, 0xcc005bae623e); r.text[1] = find(TEXT_NODE, n, 0x9a9d83ccaa02); if (!kept[i]) kept[i] = buffer(1); r.buf = kept[i];
        r.focus_on = x(0x5826b900e756); r.focus_off = x(0xc687cd773f3); r.loop = x(0x586161fc226e); r.fix_def = x(0xeac16d6a1875); r.fix_on = x(0xecca9b6b5cf2); r.fix_off = x(0x8f5a21362e5f); r.all = x(0x31c80712849c); r.team = x(0xef40415f958a); there += r.text[0] && r.focus_on && r.team;
        Sub &q = s.right[i]; q.in = find(INSTANCE, s.in, ROW2[i]); n = find(NODE, q.in, 0xd71ff9f53236); q.text[0] = find(TEXT_NODE, n, 0xd0267b7f42d7); q.text[1] = find(TEXT_NODE, n, 0xf427efd2eb3); if (!kept[10 + i]) kept[10 + i] = buffer(1); q.buf = kept[10 + i];
        q.focus_on = x(0xd0ab431e846d); q.focus_off = x(0x83890fff48a9); q.loop = x(0xb63452b9ae0c); q.all = x(0xd676280112b9); q.team = x(0x26df22be7e42); there += q.text[0] && q.focus_on && q.team;
    }
    put(there == 20 && s.setin && s.log_text[0] && s.log_bar && s.bar && s.place ? "preset texts: the screen is ready" : "! preset texts: a part of the screen is missing (%d %d%d%d%d%d)", there, !!s.setin, !!s.log_text[0], !!s.log_bar, !!s.bar, !!s.place); return true;
}
static void header() // the texts that stay, each in two places: the text and its shadow
{
    static P b[14]; static const int ROOM[7] = { 1, 1, 1, 16, 16, 16, 8 }; for (int i = 0; i < 14; i++) if (!b[i]) b[i] = buffer(ROOM[i / 2]);
    auto t = [](uint64_t h) { return find(TEXT_NODE, s.main, h); }; const char *title = label(0x7fe5aa1f); plain(t(0xe9ca5b31ed12), b[0], title); plain(t(0x3fcecca7d29), b[1], title); plain(t(0x616b354ac818), b[2], label(0xc9be4a43)); plain(t(0x2ed55aadb095), b[4], label(0x68171378));
    for (int i = 0; i < 2; i++) { icons(s.select[i], b[6 + i], 16, label(0x6ae638eb)); show_node(s.select[i], false); }
    icons(t(0x21be10e3d5f7), b[8], 16, label(0x277abe3a)); icons(t(0x16d6575f327), b[9], 16, label(0x277abe3a)); icons(t(0x7e004ffe098a), b[10], 16, label(0x8caea96f)); icons(t(0x874ae224a9f9), b[11], 16, label(0x8caea96f)); icons(t(0xc74c2d37c718), b[12], 8, label(0x71b1dae3));
    const char *none = ((const char *(*)(P, uint64_t))table(s.ui)[TEXT_OF])(s.ui, 0xb8a0bf169f98); static P e; if (!e) e = buffer(1); for (uint64_t h : { 0x3fca6a39315dull, 0x623af94a7e70ull }) { plain(t(h), e, none); show_node(t(h), false); }
}
static void audience() // team or everybody: the colours too
{
    static P b; if (!b) b = buffer(1); for (P x : s.audience) plain(x, b, label(s_all ? 0x896ed23b : 0xe020dbfc)); anim(PLAY, s_all ? s.group_all : s.group_team); anim(STOP, s_all ? s.group_team : s.group_all);
    for (Main &r : s.left) anim(PLAY, s_all ? r.all : r.team); for (Sub &r : s.right) anim(PLAY, s_all ? r.all : r.team);
}
static void clean(List &l, int total, int rows) { l = { total, rows, 0, 0, false, -1, -1, -1, -1 }; }
template <class R> static void rows(List &l, R *r, bool texts, void (*set)(R &, int), void (*focused)(R &, bool on, bool chosen))
{
    const bool first = l.was_focus < 0, focus = first || l.was_focus != l.focus, moved = focus || l.was_row != l.row;
    for (int i = 0; i < 10; i++) {
        if (first || texts || l.top != l.was_top) set(r[i], l.top + i);
        if (moved) { const bool on = l.focus && i == l.row; if (on) { anim(STOP, r[i].focus_off); anim(PLAY, r[i].focus_on); anim(LOOP, r[i].loop); } else if (first || i == l.was_row || focus) { anim(STOP, r[i].focus_on); anim(STOP_LOOP, r[i].loop); anim(PLAY, r[i].focus_off); } }
        if (focus && focused) focused(r[i], l.focus, i == l.row);
    }
}
static void frame_lists()
{
    const int cat = std::max(0, std::min(7, s_left.at())), lang = radio_lang(); if (cat != s_was_cat) { s_right.total = (int)CHAT[cat].text.size(); s_right.top = s_right.row = 0; } const bool texts = lang != s_was_lang; if (texts) header();
    rows<Main>(s_left, s.left, texts, [](Main &r, int i) { show(r.in, i < 8); if (i < 8) for (P x : r.text) plain(x, r.buf, label(CHAT[i].title)); }, [](Main &r, bool on, bool chosen) { anim(PLAY, on ? r.fix_def : chosen ? r.fix_on : r.fix_off); });
    rows<Sub>(s_right, s.right, texts || cat != s_was_cat, [](Sub &r, int i) { const auto &t = CHAT[std::max(0, std::min(7, s_left.at()))].text; for (P x : r.text) plain(x, r.buf, i < (int)t.size() ? label(t[i]) : ""); }, nullptr);
    if (s_right.was_top != s_right.top || s_right.was_total != s_right.total) {
        const bool all = s_right.total <= s_right.rows; show_node(s.bar, !all); if (!all) { // from where to where the bar goes
            const Vec a = where(s.bar_at[0]), b = where(s.bar_at[1]); const float from = (float)s_right.top / s_right.total, to = from + (float)s_right.rows / s_right.total; auto part = [&](float f) { return Vec { (b.x - a.x) * f, (b.y - a.y) * f, (b.z - a.z) * f, (b.w - a.w) * f }; };
            P line = find(LINE, s.main, 0x144787e74251); line_end(line, 0xc5153b5d3499, part(from)); line_end(line, 0x33f34832a3b, part(to));
        }
    }
    for (List *l : { &s_left, &s_right }) { l->was_total = l->total; l->was_top = l->top; l->was_row = l->row; l->was_focus = l->focus; } s_was_cat = cat; s_was_lang = lang; if (s_was_all != s_all) { s_was_all = s_all; audience(); }
}
static int log_rows() { return s_state == LOG ? 28 : 7; }
static void frame_log()
{
    static P b[2]; for (P &x : b) if (!x) x = buffer(128); static int top = -1, had = -1, rows = -1; const int n = (int)s_log.size(), r = log_rows(), total = std::max(1, n - r + 1); s_log_top = std::max(0, std::min(total - 1, s_log_top));
    if (s_log_new || top != s_log_top || had != n || rows != r) {
        s_log_new = false; top = s_log_top; had = n; rows = r; s_log_shown.clear(); for (int i = std::max(0, n - top - r); i < n - top; i++) { if (!s_log_shown.empty()) s_log_shown += "\n"; s_log_shown += s_log[i]; } for (int i = 0; i < 2; i++) icons(s.log_text[i], b[i], 128, s_log_shown.c_str());
        const Vec a = where(s.log_at[0]), z = where(s.log_at[1]); const float f = 1.f / total, up = 1 - ((float)top / total + f); const Vec from = { a.x, a.y + 40.9921875f, a.z, a.w }, way = { z.x - from.x, z.y - from.y, z.z - from.z, z.w - from.w }; auto part = [&](float k) { return Vec { from.x + way.x * k, from.y + way.y * k, from.z + way.z * k, from.w + way.w * k }; };
        line_end(s.log_bar, 0xe6f09dd8c7d7, part(up)); line_end(s.log_bar, 0x9177125b85dd, part(up + f)); show_node(s.log_bar, s_state == LOG && total > 1);
    }
    const float y = (where(s.place).y - 27.296875f) * 0.024394892156124115f * 39.892189025878906f; put_y(s.log_text[0], y - 28.f); put_y(s.log_text[1], y - 28.1f); // they move with the animation
}
static std::string name() // as others see you in Metal Gear Online: the one of the avatar, or the one from Steam
{
    static std::string n; if (n.empty()) { typedef P (*Friends)(); Friends f = nullptr; if (HMODULE m = GetModuleHandleA("steam_api64.dll")) f = (Friends)(void *)GetProcAddress(m, "SteamFriends"); P x = f ? f() : nullptr; const char *t = x ? ((const char *(*)(P))table(x)[0])(x) : nullptr; n = t && *t ? t : "Player"; for (char &c : n) if (c == '<' || c == '>' || c == '|' || (uint8_t)c < 32) c = ' '; } return n;
}
static void sent_sound() // the one that Metal Gear Online has for your own message, from the radio's package. Until that one is loaded, the usual one
{
    static uint32_t id; if (!id) { id = 0x811c9dc5; for (const char *c = RADIO_SENT; *c; c++) id = (id * 0x1000193) ^ (uint8_t)*c; }
    uint32_t playing = 0; const bool ok = s_sound && ((uint8_t (*)(P, uint32_t, uint32_t *, uint8_t))(s_base + 0x1dca160))(s_sound, id, &playing, 0) && playing; static int n; if (n++ < 5) put("preset texts: the sound %s", ok ? "plays" : "is not loaded"); if (!ok) sound(9);
}
static void add_line(const std::string &color, const std::string &text) // to the older ones, and at the top right
{
    s_log.push_back("<I=C=cmn-col-friend|" + name() + ": ><I=C=" + color + "|" + text + ">"); if (s_log.size() > 100) s_log.erase(s_log.begin()); if (s_log_top) s_log_top++; s_log_new = true; s_new.push_back({ s_log.back(), 0 }); if (s_new.size() > 4) s_new.erase(s_new.begin()); s_shown = -1;
}
// Metal Gear Online writes the radio lines there as well, in the color of what is for everybody. They also come while the preset texts are off.
static std::mutex s_said_mtx; static std::vector<std::string> s_said;
void chat_said(const std::string &line) { if (line.empty() || !s_made) return; std::lock_guard<std::mutex> lk(s_said_mtx); s_said.push_back(line); }
static void write_said() { std::vector<std::string> v; { std::lock_guard<std::mutex> lk(s_said_mtx); v.swap(s_said); } for (auto &t : v) { add_line("cmn-col-neutral", t); static int n; if (n++ < 5) put("radio: written: %s", t.c_str()); } }
static void send()
{
    const DWORD now = GetTickCount(); if (now - s_sent < 1000) return; s_sent = now; const auto &t = CHAT[std::max(0, std::min(7, s_left.at()))].text; if (s_right.at() >= (int)t.size()) return;
    const std::string text = label(t[s_right.at()]), who = name(); sent_sound(); add_line(s_all ? "cmn-col-neutral" : "cmn-col-marker-friend", text); put("preset texts: %s: %s", who.c_str(), text.c_str());
}
static void messages() // at the top right, for a few seconds
{
    static P b[4][2]; const DWORD now = GetTickCount(); for (Message &m : s_new) if (!m.at) m.at = mark(now); while (!s_new.empty() && now - s_new[0].at > 4000) { s_new.erase(s_new.begin()); s_shown = -1; }
    if (!s.msg) { s_new.clear(); return; } const int n = (int)s_new.size(); if (n != s_shown) { s_shown = n; show(s.msg, n > 0); for (int i = 0; i < 4; i++) for (int k = 0; k < 2; k++) { P x = s.line[i][k]; if (!b[i][k]) b[i][k] = buffer(16); show_node(x, i < n); if (i < n) { static std::string t[4]; if (!k) t[i] = s_new[i].text; icons(x, b[i][k], 16, t[i].c_str()); } } }
    for (int i = 0; i < n; i++) { const DWORD age = now - s_new[i].at; const float a = age > 3500 ? std::max(0.f, 1 - (age - 3500) / 500.f) : std::min(1.f, age / 150.f); alpha(s.line[i][0], a); alpha(s.line[i][1], .9f * a); }
}
static bool move(List &l, int by, bool round)
{
    const int was = l.at(); int to = was + by; if (to < 0 || to >= l.total) { if (!round) return false; to = to < 0 ? l.total - 1 : 0; } l.top = std::max(std::min(l.top, to), std::max(0, to - l.rows + 1)); l.row = to - l.top; return to != was;
}
static void enter(int from, int to)
{
    if (from == TEXTS) for (P x : s.select) show_node(x, false); if (from == LOG) { anim(STOP, s.log_all); anim(PLAY, s.log_def); }
    switch (to) {
    case CLOSED: show(s.in, false); break;
    case OPENING: header(); show(s.in, true); anim(STOP, s.setout); anim(STOP, s.setout_msg); anim(PLAY, s.setin); anim(PLAY, s.setin_msg); at_end(s.log_def); s_was_all = -1; sound(3); break;
    case GROUPS: if (from == LOG) break; anim(STOP, s.list_sub); if (from == OPENING) at_end(s.list_main); else anim(PLAY, s.list_main); break;
    case TEXTS: if (from != LOG) { anim(STOP, s.list_main); anim(PLAY, s.list_sub); } for (P x : s.select) show_node(x, true); break;
    case LOG: anim(STOP, s.log_def); anim(PLAY, s.log_all); break;
    case CLOSING: anim(STOP, s.setin); anim(STOP, s.setin_msg); anim(PLAY, s.setout); anim(PLAY, s.setout_msg); sound(4); break;
    }
    s_left.focus = to == GROUPS || to == OPENING; s_right.focus = to == TEXTS; s_log_new = true; // the bar beside the messages
}
static void frame()
{
    if (!s.main) return; const LONG in = InterlockedExchange(&s_in, 0); const int was = s_state; int to = was; const bool ask = s_ask, leave = s_leave; if (ask || was != CLOSED) s_ask = false; s_leave = false;
    switch (was) {
    case CLOSED: if (ask) { to = OPENING; if (s_left.was_focus < 0) clean(s_left, 8, 10); } break;
    case OPENING: to = GROUPS; break;
    case GROUPS:
        if (in & CHAT_UP && move(s_left, -1, true)) sound(8); else if (in & CHAT_DOWN && move(s_left, 1, true)) sound(8);
        if (in & (CHAT_YES | CHAT_RIGHT)) { sound(9); to = TEXTS; } else if (in & (CHAT_MODE | CHAT_NO)) to = CLOSING; else if (in & CHAT_LOG) { sound(0x1e); s_back = was; to = LOG; } else if (in & CHAT_WHO) { sound(5); s_all = !s_all; } break;
    case TEXTS:
        if (in & CHAT_UP && move(s_right, -1, true)) sound(8); else if (in & CHAT_DOWN && move(s_right, 1, true)) sound(8);
        if (in & CHAT_YES) send(); else if (in & (CHAT_NO | CHAT_LEFT)) { sound(10); to = GROUPS; } else if (in & CHAT_MODE) to = CLOSING; else if (in & CHAT_LOG) { sound(0x1e); s_back = was; to = LOG; } else if (in & CHAT_WHO) { sound(5); s_all = !s_all; } break;
    case LOG: if (in & CHAT_UP) s_log_top++, sound(8); else if (in & CHAT_DOWN && s_log_top) s_log_top--, sound(8); if (in & (CHAT_NO | CHAT_LOG)) { sound(0x1e); s_log_top = 0; to = s_back; } else if (in & CHAT_MODE) to = CLOSING; break;
    case CLOSING: if (!playing(s.setout) && !playing(s.setout_msg)) to = CLOSED; break;
    }
    if (leave && was > CLOSED && was != CLOSING) to = CLOSING; if (to != was) { s_state = to; enter(was, to); static int n; if (n++ < 60) put("preset texts: %d -> %d", was, to); }
    if (to != CLOSED) { frame_lists(); frame_log(); }
}

// ---- the window that the game has it in: it asks for what is behind it, and calls that ----
namespace { struct View { void **t; P window; }; }
static View s_views[8]; static View *s_view; static P s_window; // a new one for each window: the game may be done with the last one later
static void v_none(View *) {}
static void v_end(View *v, int) { if (v == s_view) { s_view = nullptr; s_window = nullptr; s_made = false; s_state = CLOSED; } }
static void v_window(View *v, P w) { v->window = w; }
static void v_made(View *v) { if (v != s_view) return; s_made = false; s_state = CLOSED; clean(s_left, 8, 10); clean(s_right, 1, 10); s_was_cat = s_was_all = -1; s_was_lang = -2; s_shown = -1; if (make(v->window)) { show(s.in, false); s_made = true; } }
static void v_start(View *) { static int n; if (n++ < 5) put("preset texts: the window has started"); }
static void v_frame(View *v) { if (v != s_view) return; s_alive = GetTickCount(); static bool said; if (!said) { said = true; put("preset texts: the window is alive"); } if (s_made) { write_said(); frame(); messages(); } }
static void *s_table[7] = { (void *)v_end, (void *)v_window, (void *)v_made, (void *)v_start, (void *)v_frame, (void *)v_none, (void *)v_none };
static View *f_view(void *) { return s_view; } static void f_none(void *) {} static void *s_maker[2] = { (void *)f_none, (void *)f_view };
struct Layout { const char *path; uint64_t name, first; uint32_t zero; uint8_t one; }; struct Window { uint64_t name; void *files; Layout *list; uint64_t b, c; uint16_t d, count; uint8_t e; };
void chat_window(const void *like, int a, int b) // after the command menu's, which it is made like
{
    if (!s_there || !s_ok) return; if (s_window) chat_gone(); s_made = false; static Layout list[2]; list[0] = { DIR_LAYOUT "ui_presettext_layout.uilb", 0x5c1583d46014, 0xdc058c09541e, 0, 1 }; list[1] = { MESSAGE_LAYOUT, MESSAGE, 0xdc058c09541e, 0, 1 }; static Window w; memcpy(&w, like, sizeof w); w.name = 0xb34c5b18420f; w.list = list; w.count = s_message ? 2 : 1; w.b = w.c = 0;
    static int next; View *v = &s_views[next++ & 7]; v->t = s_table; v->window = nullptr; s_view = v; void **maker = s_maker; s_window = ((P (*)(void *, Window *, int, int))(s_base + 0x1dabd50))(&maker, &w, a, b); if (s_window) ((void (*)(P))(s_base + 0x1dac220))(s_window); put(s_window ? "preset texts: the window is open" : "! preset texts: the game did not open the window");
}
void chat_gone() { s_made = false; s_state = CLOSED; if (P w = s_window) { s_window = nullptr; s_view = nullptr; ((void (*)(P))(s_base + 0x1dabe90))(w); put("preset texts: the window is closed"); } } // together with the command menu's
void chat_sound(P util, P with) { s_util = util; s_sound = with; }
// The name has a color that only Metal Gear Online knows by its name
typedef uint8_t (*ColorFn)(P, uint32_t, float *); static ColorFn o_color; static uint8_t h_color(P me, uint32_t name, float *to) { const uint8_t r = o_color(me, name, to); if (!r && name == 0x2849fe0e && to) { to[0] = .39f; to[1] = .82f; to[2] = .98f; to[3] = 1; return 1; } return r; }
void chat_ready(uint8_t *base, HookBoth hook) { s_base = base; static const uint8_t COLOR[] = { 0x40,0x57,0x48,0x83,0xec,0x30,0x48,0xc7,0x44,0x24,0x20,0xfe,0xff,0xff,0xff }; if (!IsBadReadPtr(base + 0x1dab770, sizeof COLOR) && !memcmp(base + 0x1dab770, COLOR, sizeof COLOR)) o_color = (ColorFn)hook(base + 0x1dab770, sizeof COLOR, (void *)h_color); auto is = [&](uint32_t at, std::vector<uint8_t> b) { return !IsBadReadPtr(base + at, b.size()) && !memcmp(base + at, b.data(), b.size()); }; s_ok = is(0x1dabd50, { 0x48,0x83,0xec,0x38,0x44,0x89,0x4c,0x24 }) && is(0x1dac220, { 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8 }) && is(0x1dabe90, { 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8 }); s_state = CLOSED; if (!s_ok) put("! preset texts: not available in this version"); }

// The pictures of Metal Gear Online's markers for texts, <I=G=CIPHER_M0> to M2. A sheet of pictures is a texture that the game's fonts know by a name, and this is how it adds its own ones
bool chat_signs()
{
    static int can = -1; if (!can || !s_base || !o_color || s_hunt != 2 || !s_signs) return false; uint8_t *b = s_base;
    if (can < 0) { // another mod may have put a jump at the start of one, such as for its own pictures. It can be called all the same
        static const struct { uint32_t at; const char *is; int n; } F[5] = { { 0x1da70b0, "\x40\x53\x48\x83\xec\x30\x48\xc7", 8 }, { 0x1dd62c0, "\x48\x89\x5c\x24\x10\x48\x89\x74", 8 }, { 0x917960, "\x4c\x8b\xdc\x4d\x89\x43\x18\x48\x89\x54\x24\x10", 12 }, { 0x1dbb760, "\x48\x89\x54\x24\x10\x55\x53\x56", 8 }, { 0x1dbbdc0, "\x4c\x89\x44\x24\x18\x48\x89\x54", 8 } };
        can = 1; for (auto &f : F) { const uint8_t *c = b + f.at; if (!memcmp(c, f.is, f.n)) continue; const bool jump = c[0] == 0xe9 || (c[0] == 0xff && c[1] == 0x25) || (c[0] == 0x48 && c[1] == 0xb8 && c[10] == 0xff && c[11] == 0xe0); put("%sscope: %x starts with %02x %02x %02x %02x %02x %02x %02x %02x%s", jump ? "" : "! ", f.at, c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], jump ? ", another mod uses it too" : ", not as expected"); if (!jump) can = 0; }
        if (!can) { put("! scope: the pictures of markers can't be added in this version"); return false; } }
    P fonts = *(P *)(b + 0x2c8fab8); static P had; if (!fonts) return false; if (fonts == had) return true; static DWORD at; static int tries; if (at && GetTickCount() - at < 500) return false; P loader = ((P (*)())(b + 0x1da70b0))(); if (!loader) return false;
    const uint64_t file = PICTURES[2]; P tex = nullptr; const bool asked = ((uint8_t (*)(P, uint64_t, int))(b + 0x1dbb760))(loader, file, 2) != 0; if (asked) ((P *(*)(P, P *, uint64_t))(b + 0x1dbbdc0))(loader, &tex, file); if (!tex) { at = GetTickCount() | 1; if (++tries >= 10) can = 0; put("! scope: the pictures of markers were not loaded (%d)", asked); return false; }
    const uint64_t sheet = 0x5eb5445a660dull; ((void (*)(P, uint64_t, P *, float, float, float, float))(b + 0x917960))(fonts, sheet, &tex, .125f, .125f, 1, 1); // this takes the texture over
    static const uint32_t NAMES[3] = { 0xbac67d79, 0x7af645b8, 0x3a5e6602 }; for (int i = 0; i < 3; i++) { const float x = i * .125f, y = .5f; ((void (*)(P, uint32_t, uint32_t, float, float, float, float))(b + 0x1dd62c0))(fonts, NAMES[i], (uint32_t)sheet, x, y, x, y); }
    had = fonts; put("scope: the pictures of markers are there"); return true;
}

// ---- for the controller, on another thread ----
bool chat_there() { return s_made; }
bool chat_found() { return s_there; }
bool chat_open() // never when the game has stopped showing its windows, because the buttons are kept from it while this is true
{
    if (!s_made || GetTickCount() - s_alive > 500) { if (s_ask) { s_ask = false; put("! preset texts: the window is not alive"); } return false; } return s_ask || s_state > CLOSED;
}
void chat_ask() { if (s_made && s_state == CLOSED) { InterlockedExchange(&s_in, 0); s_leave = false; s_ask = true; } }
void chat_leave() { s_ask = false; s_leave = true; }
void chat_press(int what) { InterlockedOr(&s_in, what); }
