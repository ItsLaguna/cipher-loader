// The gadgets of Metal Gear Online that this game doesn't have. It has a support weapon that was never finished, the "fake sign", with three
// numbers that nothing hands out. One of them is the E. Locator here, which is thrown, one the Fulton trap and one the plushie, which are placed. The game does the
// throwing, placing, carrying and saving by itself. What they do is here: this looks where they are, and the script in the end does the rest.
#include "common.h"
#include "fpk.h"
#include "points.h"
#include "bank.h"
#include "ring.h"
#include "plush.h"
int mgo_kind(uint64_t like, bool (*use)(const uint8_t *, size_t)); // gesture.cpp
#include <algorithm>
#include <array>
#include <map>
#include <set>
bool unfold_read(const std::vector<uint8_t> &d), unfold_pose(uint8_t *base, uint8_t *pool, uint32_t slot, float seconds, const float *target, float how, float *dist); float unfold_ready(); int unfold_frame(float seconds); // unfold.cpp
enum { LOCATOR = 0x606, TRAP = 0x607, PLUSH = 0x608, ALL = 3 }; // EQP_SWP_FakeSign, _G01, _G02
static const char *const CALLED[ALL] = { "the E. Locator", "the Fulton trap", "the plushie" }; static bool ours(uint32_t id) { return id >= LOCATOR && id <= PLUSH; }
// All numbers are Metal Gear Online's own. The E. Locator starts .6 seconds after it was thrown, works for 8 seconds once it touches the ground, and marks whoever is within 10 m for .9 seconds. The trap
// takes .3 seconds to turn to someone, its pack is .1 seconds on the way, and 2 seconds later it fades out, which takes another 1.5.
static const float FUSE = .6f, LASTS = 8, FLIES = 10, WIDE = 10, AIMS = .3f, ON_WAY = .1f, STAYS = 2, FADES = 1.5f;
struct Item { int id, serial; float at[3]; DWORD since, seen; int step; float to[3]; DWORD then; int frame; float held; }; // step: 1 it turns to someone, 2 it has fired, 3 over
static std::mutex s_mtx; static std::map<uint64_t, Item> s_items; static int s_serial, s_give; static bool s_ok;
static DWORD s_clock, s_real; // the time in the game: it stands still while the game does. s_mtx is held
static void beat() { const DWORD now = GetTickCount(); if (s_real) s_clock += std::min<DWORD>(now - s_real, 100); s_real = now; }
template <class T> static T get(const void *p, size_t at) { T v; memcpy(&v, (const uint8_t *)p + at, sizeof v); return v; }
static Item *found(uint64_t key, int id, const float *at, bool ready) // s_mtx is held
{
    const DWORD now = s_clock; auto i = s_items.find(key); const bool other = i == s_items.end() || i->second.id != id || now - i->second.seen > 500; // the place in the list can be used again for another one
    if (other && !ready) return nullptr;
    Item &t = s_items[key]; if (other) { t = { id, ++s_serial, {}, now, now, 0, {}, 0, -1000000, 0 }; put("gadgets: %s is at %.1f %.1f %.1f", id == LOCATOR ? "an E. Locator" : id == TRAP ? "a Fulton trap" : "a plushie", at[0], at[1], at[2]); }
    t.seen = now; memcpy(t.at, at, 12); return &t;
}
// The lights, and the sounds that come with them. The game has the same thing for that as Metal Gear Online: what is thrown or placed has names for its effects, and each is played, kept, stopped and
// given values by its name.
static bool lights(int which); static volatile LONG s_sounds; static uint64_t (*s_hash)(const char *); static std::vector<std::pair<int, std::array<float, 3>>> s_play; // sounds to be played at a place, by the script
enum : uint64_t { ACTIVATE = 0xc2eb3d28f711ull, IN_AIR = 0xb35d07431537ull, ON_GROUND = 0x7fd511ad60a3ull, FIRE = 0xd74956341965ull, EXPLODE = 0x209ec1cc02b2ull, COLOUR = 0xc3ee9b65c381ull, LENGTH = 0xec6ac265eebcull, LIFE = 0x4da679e4068aull, SPEED = 0x8c41dc5eab89ull }; // Activate, LaserTagging, LaserTaggingGround, Fire, Explode; LaserColor, LaserLength, Life, Speed
struct Light { void *o; uint32_t slot; void *f(int at) const { return (*(void ***)o)[at / 8]; }
    void play(uint64_t name, bool keep) const { ((void (*)(void *, uint32_t, uint64_t, uint64_t, uint32_t))f(keep ? 8 : 0))(o, slot, name, 0, 0xbf169f98); }
    void stop(uint64_t name) const { ((void (*)(void *, uint32_t, uint64_t, uint64_t))f(0x10))(o, slot, name, 0); }
    void set(uint64_t name, uint64_t what, const void *v) const { ((void (*)(void *, uint32_t, uint64_t, uint64_t, const void *))f(0x18))(o, slot, name, what, v); }
    void set4(uint64_t name, uint64_t what, float x, float y, float z, float w) const { struct alignas(16) { uint32_t kind; uint16_t size; uint8_t no[10]; float v[4]; } a = { 0xab93ffab, 0x20, {}, { x, y, z, w } }; set(name, what, &a); }
    void set1(uint64_t name, uint64_t what, float x) const { struct alignas(16) { uint32_t kind; uint16_t size, no; float v; uint32_t no2; } a = { 0x8953e771, 0x10, 0, x, 0 }; set(name, what, &a); }
    void laser(uint64_t name, bool on) const { set4(name, COLOUR, 0, 1, .5f, on ? 1.f : 0.f); set4(name, LENGTH, WIDE, WIDE * .3f, 1, 1); } }; // the colour of one's own side
// What is placed: flags of 3 bytes, the number, the place
typedef uint64_t (*TickFn)(uint8_t *, uint64_t, uint64_t, uint64_t); static TickFn o_placed; static uint8_t *s_base;
static int model_of(uint8_t *me, uint8_t *there, uint32_t i, uint16_t what) // "there" has the lists of all: numbers at -0x18, and at 0x68 which one each of the models is for. The models are at 0x120, their effects at 0x128
{
    const uint32_t all = get<uint32_t>(there, 0x30), parts = get<uint32_t>(there, 0x48), part = get<uint32_t>(me, 0x54), models = get<uint32_t>(there, 0x44); uint8_t *id = get<uint8_t *>(there - 0x18, 0), *whose = get<uint8_t *>(there, 0x68); if (!parts || !id || !whose || !get<uint8_t *>(there, 0x120) || models > 255) return -1;
    const uint32_t at = all / parts * part + std::min(all % parts, part) + i; if (at >= all || at > 254 || get<uint16_t>(id, at * 4) != what) return -1; // as the game counts them
    for (uint32_t k = 0; k < models; k++) if (whose[k] == at) return (int)k; return -1;
}
static void noises(Item &t, float seconds) // the sounds that belong to its animations, and at which frames
{
    static const struct { int frame, which; } AT[] = { { 0x45, 1 }, { 0x6b, 1 }, { 0xbf, 1 }, { 0x147, 1 }, { 0xe7, 2 }, { 1, 3 }, { 0x83, 3 }, { 0xe3, 3 }, { 7, 4 }, { 0x87, 4 } };
    const int f = unfold_frame(seconds), was = t.frame; t.frame = f; if (s_play.size() > 40) return; auto now = [&](int which) { s_play.push_back({ which, { t.at[0], t.at[1], t.at[2] } }); };
    if (was == -1000000) { if (seconds < .5f) now(0); return; } if (f < 0) return; for (auto &a : AT) if (was < 0 || was > f ? a.frame <= f || (was >= 0 && a.frame > was) : a.frame > was && a.frame <= f) now(a.which);
}
static uint64_t h_placed(uint8_t *self, uint64_t a, uint64_t b, uint64_t c)
{
    const uint64_t r = o_placed(self, a, b, c); uint8_t *me = self - 0x20; const uint32_t n = get<uint32_t>(me, 0x50); uint8_t *id = get<uint8_t *>(me, 0x88), *at = get<uint8_t *>(me, 0x78), *how = get<uint8_t *>(me, 0x98), *there = get<uint8_t *>(me, 0xb0);
    if (!id || !at || !how || !there || n > 512) return r;
    { std::lock_guard<std::mutex> lk(s_mtx); beat(); }
    for (uint32_t i = 0; i < n; i++) if ((how[i * 3] & 1) && !(how[i * 3 + 2] & 1) && get<uint16_t>(id, i * 4) == TRAP) {
        std::lock_guard<std::mutex> lk(s_mtx); Item *t = found((uint64_t)me << 10 | i, TRAP, (float *)(at + i * 16), true); if (!t || t->step == 3) continue;
        const DWORD now = s_clock; const float then = (now - t->then) / 1000.f, seconds = t->step ? t->held : (now - t->since) / 1000.f; const int k = model_of(me, there, i, TRAP); uint8_t *pool = get<uint8_t *>(there, 0x120); float dist = 1; bool own = false; // it stops looking around when it turns to someone
        if (k >= 0) { own = unfold_pose(s_base, pool, k, seconds, t->step ? t->to : nullptr, t->step == 2 ? 1 : std::min(1.f, then / AIMS), &dist); static bool told; if (own && !told) { told = true; put("gadgets: the Fulton trap opens"); } } if (!t->step) noises(*t, seconds);
        if (t->step == 1 && then >= AIMS) {
            t->step = 2; t->then = now; void *o = get<void *>(there, 0x128); if (own && o && lights(1)) { const Light l = { o, (uint32_t)k }; l.play(FIRE, false); l.set1(FIRE, LIFE, ON_WAY); l.set4(FIRE, SPEED, 0, 0, dist / ON_WAY, 1); } put("gadgets: the Fulton trap fires, %.1f m", dist);
        } else if (t->step == 2 && then >= STAYS) {
            const float left = 1 - (then - STAYS) / FADES; if (k >= 0 && own) (*(void (***)(void *, uint32_t, float))pool)[0xd0 / 8](pool, k, std::max(0.f, left));
            if (left <= 0) { t->step = 3; put("gadgets: the Fulton trap is used up"); ((void (*)(void *, uint32_t, uint32_t))(*(void ***)there)[2])(there, get<uint32_t>(me, 0x54), i); } // as the game takes away what was used
        }
    }
    // The plushie. Metal Gear Online has a sound for when it is put down, one for when it catches the first one, and an effect for when it is hit. What the guards do with it is the game's own (plush.cpp). In the end they shoot it, or they just leave it, and then it fades out in a second, as there
    uint8_t *turn = get<uint8_t *>(me, 0x80); for (uint32_t i = 0; i < n; i++) if ((how[i * 3] & 1) && !(how[i * 3 + 2] & 1) && get<uint16_t>(id, i * 4) == PLUSH) {
        std::lock_guard<std::mutex> lk(s_mtx); const uint64_t key = (uint64_t)me << 10 | i; Item *t = found(key, PLUSH, (float *)(at + i * 16), true); if (!t || t->step == 3) continue; auto now = [&](int which) { if (s_play.size() < 40) s_play.push_back({ which, { t->at[0], t->at[1] + .2f, t->at[2] } }); };
        if (t->frame < 0) { t->frame = 0; now(5); } const int did = plush_at(key, me, t->at, turn ? (float *)(turn + i * 16) : nullptr); if ((did & PLUSH_NOTICED) && !t->frame) { t->frame = 1; now(6); } if (!did || !(did & (PLUSH_SHOT | PLUSH_LEFT))) continue;
        const int k = model_of(me, there, i, PLUSH); if (!(did & PLUSH_SHOT)) { if (!t->step) { t->step = 1; t->then = s_clock; } const float left = 1 - (s_clock - t->then) / 1000.f; uint8_t *pool = get<uint8_t *>(there, 0x120); if (k >= 0 && pool) (*(void (***)(void *, uint32_t, float))pool)[0xd0 / 8](pool, k, std::max(0.f, left)); if (left > 0) continue; }
        t->step = 3; void *o = get<void *>(there, 0x128); if ((did & PLUSH_SHOT) && k >= 0 && o && lights(2)) Light{ o, (uint32_t)k }.play(EXPLODE, false); put("gadgets: the plushie is gone after %.1f s", (s_clock - t->since) / 1000.f); ((void (*)(void *, uint32_t, uint32_t))(*(void ***)there)[2])(there, get<uint32_t>(me, 0x54), i);
    }
    plush_pass(me); return r;
}
// What was thrown: 36 bytes each. The time that is left in seconds is at 4, and at 8 how close the player has to be for the warning about a grenade, squared. Flags at 0x1c: 1 there, 0x20000000
// out of the hand, 0xf00 how often it hit something, 0x8000000 at work, 0x8000 it fades out during its last second, 0x4000 over. The game counts the time and takes it away in the end.
struct Flight { float at[3]; DWORD still, out, seen; bool down, on; DWORD landed; }; static std::map<uint64_t, Flight> s_flights;
static bool lies(Flight &f, const float *at) // in case that it stops without having hit anything
{
    const DWORD now = s_clock; float d = 0; for (int k = 0; k < 3; k++) d += (at[k] - f.at[k]) * (at[k] - f.at[k]); if (d > .05f * .05f) { memcpy(f.at, at, 12); f.still = now; }
    return now - f.still >= 300 || now - f.out >= 6000;
}
static void shell(uint8_t *me, uint32_t i, bool on) // two parts of its model. Once it works they are gone, and the effect throws them off as two pieces of their own
{
    if (uint8_t *pool = get<uint8_t *>(me, 0x1c0)) for (uint64_t part : { 0x8b3ea9484f28ull, 0x0b2149cafefdull }) (*(void (***)(void *, uint32_t, uint64_t, uint32_t))pool)[0x100 / 8](pool, i, part, on);
}
typedef uint64_t (*ThrownFn)(uint8_t *, uint64_t, uint64_t, uint64_t); static ThrownFn o_thrown;
static uint64_t h_thrown(uint8_t *me, uint64_t a, uint64_t b, uint64_t c)
{
    const uint32_t n = get<uint32_t>(me, 0x50); uint8_t *id = get<uint8_t *>(me, 0x120), *at = get<uint8_t *>(me, 0x110), *how = get<uint8_t *>(me, 0x128); { std::lock_guard<std::mutex> lk(s_mtx); beat(); }
    if (id && at && how && n <= 512) for (uint32_t i = 0; i < n; i++) if (get<uint16_t>(id, i * 4) == LOCATOR) {
        uint8_t *s = how + i * 36; uint32_t &f = *(uint32_t *)(s + 0x1c); float &left = *(float *)(s + 4); std::lock_guard<std::mutex> lk(s_mtx); const uint64_t key = (uint64_t)me << 10 | i; auto w = s_flights.find(key);
        if (!(f & 1) || !(f & 0x20000000)) { if (w != s_flights.end()) s_flights.erase(w), ring_off(key); continue; } *(float *)(s + 8) = -1;
        if (f & 0x4000) { if (w != s_flights.end()) { if (w->second.down) put("gadgets: the E. Locator is used up, it worked for %.1f s after it touched the ground", (s_clock - w->second.landed) / 1000.f); s_flights.erase(w); ring_off(key); if (const auto x = s_items.find(key); x != s_items.end()) x->second.seen = 0; } continue; }
        const float *p = (float *)(at + i * 16); const DWORD now = s_clock; void *o = get<void *>(me, 0x1c8); const Light l = { o, i }; const bool lit = o && lights(0);
        if (w == s_flights.end() || now - w->second.seen > 500) { // it has just left the hand
            s_flights[key] = { { p[0], p[1], p[2] }, now, now, now, false, false, now }; w = s_flights.find(key); left = FUSE; if (lit) shell(me, i, true); }
        Flight &t = w->second; t.seen = now; const bool still = lies(t, p);
        if (!t.on) { // its fuse. The game must not see the end of it, or it would leave the grenade where it is in the air
            if (left > .03f && !(f & 0x8000000)) continue; t.on = true; f &= ~0x8000000u; left = FLIES; if (lit) { shell(me, i, false); l.play(ACTIVATE, false); l.play(IN_AIR, true); l.play(ON_GROUND, true); l.laser(IN_AIR, true); l.laser(ON_GROUND, false); } }
        if (!t.down && ((f & 0xf00) || still)) { t.down = true; t.landed = now; left = LASTS; if (lit) { l.stop(IN_AIR); l.laser(ON_GROUND, true); } }
        if (left < 1) f |= 0x8000; if (left <= .0001f || (f & 0x8000000)) { f |= 0x4000; if (t.down) put("gadgets: the E. Locator is used up, it worked for %.1f s after it touched the ground", (now - t.landed) / 1000.f); s_flights.erase(w); ring_off(key); if (const auto x = s_items.find(key); x != s_items.end()) x->second.seen = 0; continue; }
        ring_at(key, p, WIDE);
        if (t.down) found(key, LOCATOR, p, true);
    }
    return o_thrown(me, a, b, c);
}
// What the game thinks of a number. It has one kind for all three numbers of the fake sign, and nothing works with that one: two of the same kind share a
// place in the loadout, so picking up the second one is only ammunition for the first, it can't be thrown in the usual way, and its model is looked for
// where there is none. So the E. Locator is a stun grenade for the game and the trap a mine, with two exceptions. In the loadout they are something of
// their own, or they would take the place of the real ones. And once the first one lies on the ground, or the second one is placed, nothing happens by itself.
enum { KIND_SIGN = 20, KIND_NONE = 24, KIND_NONE2 = 25, STUN = 3, MINE = 10, THROWN = 12, PLACED = 13 }; // 24 and 25: none of the game's
enum { LOCATOR_LIKE = 0x174, TRAP_LIKE = 0x1a1 }; // whose model they have: the stun grenade and the sleeping gas mine, the plushie too. Both are always loaded
typedef uint32_t (*KindFn)(void *, uint32_t); static KindFn o_kind, o_best, o_type;
uint32_t gadget_kind(uint32_t id, uint32_t from) // from: where the game asks
{
    const bool loadout = (from >= 0x11ab000 && from < 0x11b4000) || (from >= 0x1209000 && from < 0x120b000) || (from >= 0x12a9760 && from < 0x12aa100) || (from >= 0x16720c0 && from < 0x16723a0); // and the menu for it
    if (id == TRAP || id == PLUSH) return (from >= 0x1000000 && from < 0x1110000) || (from >= 0x12ce870 && from < 0x12d0be0) ? MINE : id == PLUSH && loadout ? KIND_NONE2 : KIND_NONE; // the player
    if (loadout) return KIND_SIGN;
    return from == 0x15d90c1 ? KIND_NONE : STUN; // there it would go off
}
static uint32_t h_type(void *me, uint32_t id) { return id == LOCATOR ? THROWN : ours(id) ? PLACED : o_type(me, id); }
static uint32_t h_kind(void *me, uint32_t id)
{
    if (!ours(id)) return o_kind(me, id);
    const uint32_t from = (uint32_t)((uint8_t *)__builtin_return_address(0) - s_base), k = gadget_kind(id, from);
    return k;
}
// The mark for what a weapon does, "STN" for a stun grenade. Neither of them does that. The game has its own number for no mark, 5, for the function that comes next
typedef uint32_t (*MarkNoFn)(void *, uint32_t); static MarkNoFn o_mark_no; static uint32_t h_mark_no(void *me, uint32_t row) { row &= 0xffff; return row >= 784 && row <= 786 ? 5 : o_mark_no(me, row); } // the same in the menus, by the row
typedef uint64_t (*MarkFn)(void *, void *, uint32_t); static MarkFn o_mark;
static uint64_t h_mark(void *me, void *node, uint32_t id) { return ours(id) ? (*(MarkFn **)me)[0x458 / 8](me, node, 5) : o_mark(me, node, id); }
static uint32_t h_best(void *me, uint32_t id) { return ours(id) ? id : o_best(me, id); } // the highest grade of it
// Their models are Metal Gear Online's own, read from the player's copy. The game has a list with a file for each number, and three of the files in it were
// never made: that of the fake sign, and those of the two kinds of "dark matter", which are to be placed. The models go into the game's pack of common things under
// these names (gadget_pack), so the game finds them by itself. Their effects and the few models that these use come along.
typedef std::vector<uint8_t> Bytes; typedef std::vector<std::pair<std::string, Bytes>> Files;
static bool is_pics(const Bytes &t) { return t.size() >= 32 && !memcmp(&t[16], "TEXL", 4) && get<uint32_t>(&t[0], 20) + 16 == t.size(); }
static void pics_add(Bytes &to, const Bytes &t, const std::vector<uint64_t> &want) // the wanted ones of a pack of textures, without its start
{
    if (is_pics(t)) for (size_t at = 32; at + 20 <= t.size() && !memcmp(&t[at], "FTEX", 4); ) { const uint32_t z = get<uint32_t>(&t[at], 4); if (z < 20 || at + z > t.size()) return; if (std::find(want.begin(), want.end(), get<uint64_t>(&t[at], 8)) != want.end()) to.insert(to.end(), t.begin() + at, t.begin() + at + z); at += z; }
}
static struct { uint64_t pack[3]; Files model, parts; Bytes pics; std::map<uint64_t, Bytes> larger; volatile LONG state, given; bool lights; } s_mgo; // state: 1 is read, 2 there, 3 not there. given: a bit for each pack
static const uint64_t PATH = 0x7ffffffffffffull;
static void collect_here(void *arg, const char *name, const uint8_t *d, uint32_t n) { std::string s = name; for (auto &c : s) if (c == '\\') c = '/'; if (s.empty() || s[0] != '/') s = "/" + s; ((Files *)arg)->push_back({ s, Bytes(d, d + n) }); }
bool model_only(Bytes &p) // of a .parts file: the first two things in it, itself and the model. What comes after them is not looked at then
{
    const uint8_t *d = p.data(); if (p.size() < 0x140 || get<uint32_t>(d, 0) != 0x786f62f2 || get<uint32_t>(d, 8) < 2 || get<uint32_t>(d, 16) != 0x20) return false; // the size of a thing is at 0x2c, how many parts it has at 0x24, and where they start at 0
    const uint32_t size = get<uint32_t>(d, 0x20 + 0x2c), n = get<uint16_t>(d, 0x20 + 0x24); if (size < 0x40 || 0x20 + (size_t)size * 2 > p.size() || n > 8) return false;
    size_t at = 0x20 + get<uint16_t>(d, 0x20); for (uint32_t i = 0; i < n && at + 32 <= 0x20 + size; i++) { // the list of what is in the file is the one with names for what it has
        const uint32_t step = get<uint16_t>(d, at + 14); if (d[at + 8] == 13 && d[at + 9] == 2 && get<uint16_t>(d, at + 10) == get<uint32_t>(d, 8) - 1) { p[at + 10] = 1; p[at + 11] = 0; p[8] = 2; p[9] = p[10] = p[11] = 0; return true; } if (step < 16) break; at += step; }
    return false;
}
static bool textures_of(const Bytes &m, std::vector<uint64_t> &to)
{
    if (m.size() < 64 || memcmp(&m[0], "FMDL", 4)) return false; const uint32_t desc = get<uint32_t>(&m[0], 8), n = get<uint32_t>(&m[0], 32), base = get<uint32_t>(&m[0], 40); if (n > 64 || desc + (uint64_t)n * 8 > m.size()) return false;
    for (uint32_t i = 0; i < n; i++) if (const uint8_t *h = &m[desc + i * 8]; h[0] == 21) { const uint64_t at = base + (uint64_t)get<uint32_t>(h, 4); const uint32_t c = get<uint16_t>(h, 2); if (at + c * 8ull > m.size()) return false; for (uint32_t k = 0; k < c; k++) { const uint64_t w = get<uint64_t>(&m[at], k * 8); if (std::find(to.begin(), to.end(), w) == to.end()) to.push_back(w); } return true; }
    return false;
}
bool light_textures(const Bytes &v, uint64_t (*hash)(const char *), std::vector<uint64_t> &to) // the names of the textures are in the effect as they are
{
    if (v.size() < 32 || memcmp(&v[0], "vfx\2", 4)) return false; static const char A[] = "/Assets/";
    for (auto i = v.begin(); (i = std::search(i, v.end(), A, A + 8)) != v.end(); ) { auto e = std::find(i, v.end(), 0); const std::string n(i, e); i = e; if (n.size() < 200 && n.size() > 5 && !n.compare(n.size() - 5, 5, ".ftex")) if (const uint64_t w = (hash(n.c_str()) & 0x7ffffffffffffull) | 0x1568ull << 48; /* the type of a texture */ std::find(to.begin(), to.end(), w) == to.end()) to.push_back(w); }
    return true;
}
static const char *models_read(uint64_t (*hash)(const char *)) // null if all went well
{
    static const char *const MODEL[] = { "/Assets/mgo/weapon/tag/Scenes/tag0_main0_def.fmdl", "/Assets/mgo/weapon/tag/Scenes/tag0_main0_def.fcnp", "/Assets/mgo/weapon/ftp/Scenes/ftp0_main0_def.fmdl", "/Assets/mgo/weapon/ftp/Scenes/ftp0_main0_def.fcnp", "/Assets/mgo/weapon/cty/Scenes/cty0_main_def.fmdl",
        "/Assets/mgo/weapon/tag/Scenes/tag0_bot0_def.fmdl", "/Assets/mgo/weapon/tag/Scenes/tag0_top0_def.fmdl", "/Assets/mgo/weapon/ftp/Scenes/ftp0_pack_def.fmdl" }; // the last three are thrown off or shot by the effects
    static const char *const LIGHT[] = { "/Assets/mgo/effect/vfx_data/weapon/fx_mgo_wepgreejc01_s1.vfx", "/Assets/mgo/effect/vfx_data/light/fx_mgo_lgtlsrtag01_s2.vfx", "/Assets/mgo/effect/vfx_data/light/fx_mgo_lgtlsrscn01_m1.vfx", "/Assets/mgo/effect/vfx_data/ricochet/fx_mgo_rctfltfir01_s1.vfx", "/Assets/mgo/effect/vfx_data/weapon/fx_mgo_weptrpexp01_s2.vfx", "/Assets/mgo/effect/vfx_data/weapon/fx_mgo_wepctyexp01_s1.vfx" };
    static const char *const PARTS[][2] = { { "/Assets/mgo/parts/weapon/tag/tag0_main0_def_v00.parts", "/Assets/tpp/parts/weapon/thr/tr07_main0_def_v00.parts" }, { "/Assets/mgo/parts/weapon/ftp/ftp0_main0_def.parts", "/Assets/tpp/parts/weapon/put/pt20_main0_def_v00.parts" }, { "/Assets/mgo/parts/item/bok/bok0_main0_def_v00.parts", "/Assets/tpp/parts/weapon/put/pt20_main1_def_v00.parts" } };
    const std::string at = "/Assets/mgo/pack/collectible/common/col_common_mgo"; Files f[2]; for (int k = 0; k < 2; k++) { size_t n = 0; uint8_t *p = mgo_read(hash((at + (k ? ".fpkd" : ".fpk")).c_str()), &n); const bool ok = p && fpk_check(p, n) && fpk_list({ p, n }, collect_here, &f[k]); free(p); if (!ok) return "Metal Gear Online is not there"; }
    std::vector<uint64_t> want; for (auto m : MODEL) { bool in = false; for (auto &x : f[0]) if (x.first == m) { if (x.first.back() == 'l' && !textures_of(x.second, want)) return "a model is laid out in another way"; s_mgo.model.push_back(x); in = true; break; } if (!in) return "a model is not in its pack"; }
    Files light; for (auto m : LIGHT) for (auto &x : f[1]) if (x.first == m) { light.push_back(x); break; } s_mgo.lights = light.size() == 6; for (auto &x : light) s_mgo.lights = s_mgo.lights && light_textures(x.second, hash, want); if (s_mgo.lights) for (auto &x : light) s_mgo.parts.push_back(x); else put("! gadgets: the lights are not as expected");
    for (auto &m : PARTS) { bool in = false; for (auto &x : f[1]) if (x.first == m[0]) { Bytes b = x.second; if (!s_mgo.lights && !model_only(b)) return "a setup is laid out in another way"; s_mgo.parts.push_back({ m[1], b }); in = true; break; } if (!in) return "a setup is not in its pack"; }
    bool moves = false; for (auto &x : f[0]) if (x.first == "/Assets/mgo/motion/mtar/equip/FultonTrap.mtar") moves = unfold_read(x.second); if (!moves) put("! gadgets: the Fulton trap's animations are not as expected");
    const uint64_t pack = hash((at + ".pftxs").c_str()); { size_t n = 0; uint8_t *p = mgo_read(pack, &n); if (p) pics_add(s_mgo.pics, Bytes(p, p + n), want); free(p); } mgo_pictures(want, s_mgo.larger, pack);
    int none = 0; for (uint64_t w : want) { bool in = s_mgo.larger.count(w); for (size_t g = 0; !in && g + 20 <= s_mgo.pics.size(); g += std::max(20u, get<uint32_t>(&s_mgo.pics[g], 4))) in = get<uint64_t>(&s_mgo.pics[g], 8) == w; none += !in; }
    put("gadgets: their models are there, with %d textures%s", (int)want.size() - none, none ? ", some of them are this game's" : ""); return nullptr;
}
static DWORD WINAPI sounds_thread(void *);
static DWORD WINAPI models_thread(void *hash) { const char *why = models_read((uint64_t (*)(const char *))hash); if (why) put("gadgets: with models of this game, %s", why); InterlockedExchange(&s_mgo.state, why ? 3 : 2); if (!why && !InterlockedExchange(&s_sounds, 1)) if (HANDLE t = CreateThread(0, 0, sounds_thread, 0, 0, 0)) CloseHandle(t); return 0; }
bool gadget_uses(uint64_t h) { return h && s_mgo.state && (h == s_mgo.pack[0] || h == s_mgo.pack[1] || h == s_mgo.pack[2]); }
bool gadget_pack(uint64_t h, const uint8_t *d, size_t n, Bytes *to)
{
    for (int i = 0; i < 500 && s_mgo.state == 1; i++) Sleep(10); if (s_mgo.state != 2) return false; Bytes was(d, d + n); const int k = h == s_mgo.pack[0] ? 0 : h == s_mgo.pack[1] ? 1 : 2;
    if (k == 2) {
        if (!is_pics(was)) return false; std::set<uint64_t> had; auto walk = [](const Bytes &b, size_t at, auto each) { for (; at + 20 <= b.size() && !memcmp(&b[at], "FTEX", 4); ) { const uint32_t z = get<uint32_t>(&b[at], 4); if (z < 20 || at + z > b.size()) break; each(at, z, get<uint64_t>(&b[at], 8)); at += z; } };
        walk(was, 32, [&](size_t, uint32_t, uint64_t w) { had.insert(w); }); uint32_t c = get<uint32_t>(&was[0], 24); walk(s_mgo.pics, 0, [&](size_t at, uint32_t z, uint64_t w) { if (had.insert(w).second) { was.insert(was.end(), s_mgo.pics.begin() + at, s_mgo.pics.begin() + at + z); c++; } });
        const uint32_t z = (uint32_t)was.size() - 16; memcpy(&was[20], &z, 4); memcpy(&was[24], &c, 4); *to = was;
    } else {
        Files f; if (!fpk_check(d, n) || !fpk_list({ d, n }, collect_here, &f)) return false; std::set<std::string> had; for (auto &x : f) had.insert(x.first); for (auto &x : k ? s_mgo.parts : s_mgo.model) if (had.insert(x.first).second) f.push_back(x);
        std::vector<std::pair<std::string, Blob>> out; for (auto &x : f) out.push_back({ x.first, { x.second.data(), x.second.size() } }); std::stable_sort(out.begin(), out.end(), [k](auto &a, auto &b) { return fpk_rank(a.first.c_str(), k) < fpk_rank(b.first.c_str(), k); }); *to = pack_of(out, k);
    }
    if (to->empty()) return false; InterlockedOr(&s_mgo.given, 1 << k); return true;
}
// The game has tables of functions for the models, which get the number as the second or the third argument. In front of each goes a piece of code that puts
// another number in its place: at first the stun grenade and the sleeping gas mine, which are always there, and once the game has the models from
// above, the ones that they are for. The list itself is not changed: V Framework, for one, has its own and the game doesn't look at the first any more.
static const uint32_t MINE_OWN[ALL] = { LOCATOR, 0x164, 0x190 }; // EQP_SWP_DarkMatter, EQP_SWP_StunDarkMatter
static volatile uint32_t *s_like; typedef void *(*PartsFn)(void *, uint32_t); static PartsFn o_parts; static void *volatile s_blocks;
static size_t like(uint8_t *p, void *to)
{
    static const uint8_t CODE[] = { 0x81, 0xfa, 0, 0, 0, 0, 0x75, 6, 0x8b, 0x15, 0, 0, 0, 0, 0x41, 0x81, 0xf8, 0, 0, 0, 0, 0x75, 7, 0x44, 0x8b, 0x05, 0, 0, 0, 0 }; size_t n = 0; // cmp edx, id; jne; mov edx, [other]; the same with r8d
    static const uint32_t IDS[ALL] = { LOCATOR, TRAP, PLUSH };
    for (int i = 0; i < ALL; i++) { uint8_t *c = p + n; memcpy(c, CODE, sizeof CODE); memcpy(c + 2, &IDS[i], 4); memcpy(c + 17, &IDS[i], 4); int32_t a = (int32_t)((uint8_t *)&s_like[i] - (c + 14)), b = (int32_t)((uint8_t *)&s_like[i] - (c + 30)); memcpy(c + 10, &a, 4); memcpy(c + 26, &b, 4); n += sizeof CODE; }
    static const uint8_t JMP[6] = { 0xff, 0x25 }; memcpy(p + n, JMP, 6); memcpy(p + n + 6, &to, 8); return (n + 14 + 15) & ~(size_t)15;
}
static void models_try(void *blocks) // are they really there? Only then they are used, as the game doesn't check that
{
    if (s_mgo.given != 7 || !blocks || !o_parts(blocks, LOCATOR_LIKE)) return;
    for (int i = 0; i < ALL; i++) if (s_like[i] != MINE_OWN[i] && o_parts(blocks, MINE_OWN[i])) { s_like[i] = MINE_OWN[i]; put("gadgets: %s has its own model", CALLED[i]); }
}
static bool lights(int which) { return s_mgo.lights && s_like && s_like[which] == MINE_OWN[which]; }
static void *h_parts(void *blocks, uint32_t id) // the setup of a model, null if it is not there
{
    if (ours(id)) { models_try(blocks); id = s_like[id - LOCATOR]; }
    void *r = o_parts(blocks, id); if (r && id == LOCATOR_LIKE) s_blocks = blocks; return r;
}
// Its name, what is said about it, and its picture
typedef uint64_t *(*KeyFn)(uint64_t *, uint32_t, uint64_t); static KeyFn o_name, o_about, o_icon; typedef const char *(*TextFn)(void *, uint64_t, uint64_t, uint64_t); static TextFn o_text, o_text2;
static const uint64_t KEY = 0xc1f4e2b00100ull; // our own texts: name and description of each
static const char *const TEXT[ALL * 2] = { "E. LOCATOR", "Throw it. For 8 seconds, enemies who stay close to it are marked.", "FULTON TRAP", "Place it. The first enemy who comes close is taken away by Fulton.", "PLUSHIE", "Place it. Enemies who see it come closer and can't take their eyes off it for a while." };
static uint64_t s_icon[ALL], s_icon_usual[ALL]; static volatile LONG s_icons; static std::map<uint64_t, std::vector<uint8_t>> s_pics; 
static const char *h_text(void *me, uint64_t key, uint64_t a, uint64_t b) { return key >= KEY && key < KEY + ALL * 2 ? TEXT[key - KEY] : o_text(me, key, a, b); }
static const char *h_text2(void *me, uint64_t key, uint64_t a, uint64_t b) { return key >= KEY && key < KEY + ALL * 2 ? TEXT[key - KEY] : o_text2(me, key, a, b); } // the slots before a mission ask here instead
static bool texts() // the object with the game's texts is there once it shows one
{
    static volatile LONG done; if (done) return done == 1; void ***o = (void ***)((void *(*)())(s_base + 0x50b580))(); if (!o || IsBadReadPtr(o, 8) || IsBadReadPtr(*o, 0x760)) return false;
    void **slot = &(*o)[0x750 / 8]; DWORD old, tmp; if (!VirtualProtect(slot, 16, PAGE_READWRITE, &old)) { done = 2; return false; }
    if (*slot != (void *)h_text) { o_text = (TextFn)*slot; InterlockedExchangePointer(slot, (void *)h_text); } if (slot[1] != (void *)h_text2) { o_text2 = (TextFn)slot[1]; InterlockedExchangePointer(slot + 1, (void *)h_text2); } VirtualProtect(slot, 16, old, &tmp); done = 1; return true;
}
static uint64_t *h_name(uint64_t *to, uint32_t id, uint64_t real) { if (!ours(id) || !texts()) return o_name(to, id, real); *to = KEY + (id - LOCATOR) * 2; return to; }
static uint64_t *h_about(uint64_t *to, uint32_t id, uint64_t c) { if (!ours(id) || !texts()) return o_about(to, id, c); *to = KEY + (id - LOCATOR) * 2 + 1; return to; }
static uint64_t *h_icon(uint64_t *to, uint32_t id, uint64_t how) { if (!ours(id)) return o_icon(to, id, how); const int i = id - LOCATOR; *to = s_icons == 2 && s_icon[i] ? s_icon[i] : s_icon_usual[i]; return to; }
static DWORD WINAPI icon_thread(void *) // Metal Gear Online's own, out of the player's copy
{
    Sleep(3000); std::map<uint64_t, std::vector<uint8_t>> got; for (auto &i : s_icon) if (!mgo_pictures({ i }, got, 0) && !got.count(i)) i = 0;
    put("gadgets: %d of 3 pictures", (s_icon[0] != 0) + (s_icon[1] != 0) + (s_icon[2] != 0)); s_pics.swap(got); InterlockedExchange(&s_icons, 2); return 0;
}
const std::vector<uint8_t> *gadget_picture(uint64_t h) // also the larger sizes of the models' textures, which are files of their own
{
    if (s_mgo.state == 2) { const auto f = s_mgo.larger.find(h); if (f != s_mgo.larger.end()) return &f->second; }
    if (s_icons != 2 || ((h & PATH) != (s_icon[0] & PATH) && (h & PATH) != (s_icon[1] & PATH) && (h & PATH) != (s_icon[2] & PATH))) return nullptr; const auto f = s_pics.find(h); return f == s_pics.end() ? nullptr : &f->second; // never changes after that
}
void gadget_files(uint64_t (*hash)(const char *))
{
    s_hash = hash; s_icon[0] = hash("/Assets/mgo/ui/texture/EquipIcon/weapon/ui_swp_taggrenade_alp.ftex"); s_icon[1] = hash("/Assets/mgo/ui/texture/EquipIcon/item/ui_it_mgo_fultontrap_alp.ftex"); s_icon[2] = hash("/Assets/mgo/ui/texture/EquipIcon/item/ui_it_cutedecoy_alp.ftex"); s_icon_usual[2] = hash("/Assets/tpp/ui/texture/EquipIcon/supportweapon/ui_swp_decoy_00_10_alp.ftex");
    s_icon_usual[0] = hash("/Assets/tpp/ui/texture/EquipIcon/supportweapon/ui_swp_stungrenade_00_10_alp.ftex"); s_icon_usual[1] = hash("/Assets/tpp/ui/texture/EquipIcon/supportweapon/ui_swp_mine_00_10_alp.ftex");
    static const char *const END[3] = { ".fpk", ".fpkd", ".pftxs" }; for (int i = 0; i < 3; i++) s_mgo.pack[i] = hash((std::string("/Assets/tpp/pack/collectible/common/col_common_tpp") + END[i]).c_str());
    if (!InterlockedExchange(&s_mgo.state, 1)) { if (HANDLE t = CreateThread(0, 0, models_thread, (void *)hash, 0, 0)) CloseHandle(t); else s_mgo.state = 3; }
    if (!InterlockedExchange(&s_icons, 1)) if (HANDLE t = CreateThread(0, 0, icon_thread, 0, 0, 0)) CloseHandle(t);
}
// The sounds: those of the lights have their names in them, and those of the trap's animations and of the plushie a number each. Which package has them is not known, so all that could are looked through.
static Bytes s_bank[2]; static const char OWN_BANK[] = "cipher_gadgets";
static DWORD WINAPI sounds_thread(void *) // s_sounds: 1 being made, 2 ready, 3 loaded, 4 not to be had
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); Sleep(6000); const DWORD t0 = GetTickCount(); std::vector<std::pair<uint32_t, uint32_t>> ev; for (auto n : { "Tag_grenade_start", "Tag_Grenade_Air_LP", "Tag_Grenade_Start_LP", "Tag_Grenade_end", "sfx_Fulton_trap_Fire", "sfx_Fulton_Trap_explode" }) ev.push_back({ bank_name(n), bank_name(n) });
    static const uint32_t MOVES[] = { 0x62d0fab4, 0xbaad170e, 0xe840feb2, 0xb133d0fc, 0x5050f204, 0xf267835b, 0xecf7c47f }; for (int i = 0; i < 7; i++) ev.push_back({ MOVES[i], bank_name("cipher_trap_" + std::to_string(i)) }); const uint32_t all = (1u << ev.size()) - 1;
    static const char *const FROM[] = { "sfx_common_collectibles", "sfx_add_v110", "sfx_000_common", "common_bank_01", "system_SE_bank_01", "system_SE_bank_02", "w_gl02", "w_gl03", "se_b_mgm", "bgm_add_d90", "bgm_mgo_common", "vox_add_v110", "cutscene_common" };
    Files f; std::string say, names; uint32_t got = 0; Bytes b; size_t bytes = 0; for (auto n : FROM) { size_t z = 0; uint8_t *p = mgo_read(s_hash(("/Assets/mgo/sound/asset/" + std::string(n) + ".sbp").c_str()), &z); if (!p) continue; f.push_back({ n, Bytes(p, p + z) }); free(p); bytes += z; names += (names.empty() ? "" : ", ") + std::string(n); say.clear(); b = bank_make(f, ev, bank_name(OWN_BANK), false, &say, &got); if (got == all) break; }
    if (!b.empty()) { s_bank[0] = b; std::string no; uint32_t g; s_bank[1] = bank_make(f, ev, bank_name(OWN_BANK), true, &no, &g); }
    put("%sgadgets: sounds %x of %x, %u bytes, out of %s (%u MB, %lu ms). %s", got == all ? "" : "! ", got, all, (unsigned)b.size(), names.c_str(), (unsigned)(bytes >> 20), GetTickCount() - t0, say.c_str()); InterlockedExchange(&s_sounds, b.empty() ? 4 : 2);
    const int n = mgo_kind(s_hash("/Assets/tpp/shaders.fsop"), ring_find); put(n > 0 ? "gadgets: the E. Locator's wave is in shader package %d" : "! gadgets: the E. Locator's wave is in none of the shader packages (%d)", n > 0 ? n : -1 - n); return 0;
}
static void sounds_load() // on the thread of the game's scripts, once a mission runs
{
    static int tries; if (s_sounds != 2) return; const int st = bank_state(); if (st == 2) { InterlockedExchange(&s_sounds, 3); return; } if (st == 1) return; if (tries == 2) { InterlockedExchange(&s_sounds, 4); if (FILE *f = _wfopen((g_home + L"\\gadget_sounds.bin").c_str(), L"wb")) { fwrite(s_bank[0].data(), 1, s_bank[0].size(), f); fclose(f); put("! gadgets: the sounds are in cipher\\gadget_sounds.bin, to find out why"); } return; }
    if (bank_load(s_base, s_bank[tries], bank_name(OWN_BANK)) || bank_state() == 3) tries++; // the second one is without the busses
}
void gadget_give(int which) { std::lock_guard<std::mutex> lk(s_mtx); s_give |= 1 << which; }
bool gadget_ok() { return s_ok; }

// W.give: into the hands of the player. W.items: number, kind, place, for how long it is there.
// t[7]: what a trap does, 0 it waits, 1 it turns to someone, 2 it has fired. W.play: sounds, and where. W.snd: the sounds of Metal Gear Online are there.
// The answer: whom the traps turn to and where he is, and what happened, for the log.
static const char SCRIPT[] = R"LUA(
local ok,E=pcall(function() return TppEquip end) if not ok or not E or not E.AddToEquipIdTable then return "?" end
local M,G=TppMission,GameObject if type(M)~="table" or not G then return "?" end
local S=M.cipherGadgets if not S then S={near={},done={},aim={}} M.cipherGadgets=S end
local used,say={}, {}
if not S.rows then S.rows=true say[#say+1]="ready" end
if W.give and vars.missionCode==50050 then say[#say+1]="not in an online base" elseif W.give then for i,id in ipairs(W.give) do -- in front of the player, to pick up. The game finds a slot for it then
  local ok,e=pcall(function() local a=math.rad(vars.playerRotY or 0)
    TppPickable.DropItem{equipId=id,number=3,position=Vector3(vars.playerPosX+math.sin(a),vars.playerPosY+.6,vars.playerPosZ+math.cos(a)),rotation=Quat.RotationY(0),linearVelocity=Vector3(0,.5,0),angularVelocity=Vector3(0,1,0)} end)
  say[#say+1]="dropped "..id..(ok and "" or " "..tostring(e))
end end
if W.play then for _,p in ipairs(W.play) do pcall(function() TppSoundDaemon.PostEvent3D(p[1],Vector3(p[2],p[3],p[4])) end) end end
if W.items then
  local m=vars.missionCode or 0 local home=m==30050 or m==30150 or m==30250
  -- The game doesn't say how many soldiers there are. The numbers start again after the last one, or asking where he is fails
  if S.m~=m then S.m,S.ids,S.close=m end S.age=(S.age or 9)+W.dt if S.age>5 or not S.ids then S.age=0 local ids,seen={}, {} local why="all"
    for i=0,511 do local ok,id=pcall(G.GetGameObjectIdByIndex,"TppSoldier2",i) if not ok or not id or id==G.NULL_ID or seen[id] then why=ok and "no more" or tostring(id) break end
      local ok,p=pcall(G.SendCommand,id,{id="GetPosition"}) if not ok then why=tostring(p) break end seen[id]=true ids[#ids+1]=id end
    if S.count~=#ids then S.count=#ids say[#say+1]=#ids.." soldiers ("..why:sub(1,90)..")" end S.ids=ids S.look=9 end
  local function where(id) local ok,p=pcall(G.SendCommand,id,{id="GetPosition"}) if not ok or not p then return end local ok,x,y,z=pcall(function() return p:GetX(),p:GetY(),p:GetZ() end) if ok and x and not (x==0 and y==0 and z==0) then return x,y,z end end
  -- All of them now and then, and those who are not far away each time
  S.look=(S.look or 9)+W.dt local from=S.ids if S.look<.5 and S.close then from=S.close else S.look=0 S.close={} end
  local all={} for _,id in ipairs(from) do local x,y,z=where(id) if x then
    for _,t in ipairs(W.items) do local dx,dy,dz=x-t[3],y-t[4],z-t[5] local d=dx*dx+dy*dy+dz*dz if d<900 then all[#all+1]={id,x,y,z} break end end end end
  if from~=S.close then for _,s in ipairs(all) do S.close[#S.close+1]=s[1] end end
  local keep={}
  for _,t in ipairs(W.items) do
    local key,kind,x,y,z,age,step=t[1],t[2],t[3],t[4],t[5],t[6],t[7] local was=S.near[key] or {} local now={} keep[key]=now
    if kind==1 then -- one has to stay for a moment, then he is marked
      for _,s in ipairs(all) do local dx,dy,dz=s[2]-x,s[3]-y,s[4]-z if dx*dx+dy*dy+dz*dz<=100 then
        local id=s[1] if G.SendCommand(id,{id="GetLifeStatus"})~=1 then local w=(was[id] or 0) if w>=0 then w=w+W.dt if w>=.9 then w=-1 local ok,e=pcall(TppMarker2System.EnableMarker,{gameObjectId=id}) say[#say+1]="marked "..id..(ok and "" or " "..tostring(e)) end end now[id]=w end
      end end
    elseif step==0 and age>=W.arm and not home then -- the closest one who is awake. Who sleeps is taken once he wakes up
      local best,at for _,s in ipairs(all) do local dx,dy,dz=s[2]-x,s[3]-y,s[4]-z local d=dx*dx+dy*dy+dz*dz if d<=12.25 and (not best or d<best) and G.SendCommand(s[1],{id="GetLifeStatus"})==0 then best=d at=s end end
      if at then S.aim[key]=at[1] used[#used+1]=string.format("%d:%.3f:%.3f:%.3f",key,at[2],at[3]+1,at[4]) end
    elseif step==1 and S.aim[key] then local ax,ay,az=where(S.aim[key]) if ax then used[#used+1]=string.format("%d:%.3f:%.3f:%.3f",key,ax,ay+1,az) end
    elseif step==2 and S.aim[key] and not S.done[key] then S.done[key]=true local id=S.aim[key]
      if G.SendCommand(id,{id="GetLifeStatus"})==0 then local ok,e=pcall(G.SendCommand,id,{id="RequestForceFulton"}) if not W.snd then pcall(function() TppSoundDaemon.PostEvent"sfx_s_rescue_pow" end) end say[#say+1]="took "..id..(ok and "" or " "..tostring(e)) else say[#say+1]="missed "..id end
    end
  end
  S.near=keep
end
return table.concat(used," ")..";"..table.concat(say,", ")
)LUA";
// In the lists of the game. Each thing that can be developed has a row, and the fake sign has had its rows all along, hidden and without a place in the
// menus: 11090 to 11092. They become a stun grenade's and two mines' rows, with a name and a picture of their own, ready from the start and for nothing.
// Because the rows are the game's own, a save is as good without Cipher: there they are hidden again. Not one of them can be taken to an online base,
// which the game sees to by itself. Its server can change rows, and loading a save what is developed, so this looks again now and then.
struct Listed { int at, like; uint16_t id, model; }; static const Listed LISTED[ALL] = { { 784, 379, 11090, 10060 }, { 785, 399, 11091, 11050 }, { 786, 399, 11092, 11050 } };
static uint64_t s_lists_are; // for the log: what was found instead
uint8_t *gadget_lists() // all these rows are in there, 0x68 each, from 8 on. Its class has two tables of functions, and the second one is what is used
{
    uint8_t *p = ((uint8_t *(*)())(s_base + 0xbff050))(); for (int o : { 0x98, 0x110, 0xac8 }) { if (!p || IsBadReadPtr(p + o, 8)) return nullptr; p = get<uint8_t *>(p, o); }
    if (!p || IsBadReadPtr(p, 8 + 1024 * 0x68)) return nullptr; uint8_t *const is = get<uint8_t *>(p, 0); s_lists_are = (uint64_t)(is - s_base); return is == s_base + 0x239bda0 || is == s_base + 0x239b530 ? p : nullptr;
}
int gadget_list(uint8_t *c, int i) // 0 it is as it should be, 1 it is prepared and the script does the rest, below 0 it can't be
{
    const Listed &l = LISTED[i]; uint8_t *row = c + 8 + l.at * 0x68; const uint8_t *like = c + 8 + l.like * 0x68; if (get<uint16_t>(row, 0) != l.id || get<uint16_t>(row, 4) >> 4 != LOCATOR + i) return -1; if (get<uint16_t>(like, 0) != l.model) return -2;
    if (s_icons == 1 || !texts()) return -3; const uint64_t picture = s_icons == 2 && s_icon[i] ? s_icon[i] : s_icon_usual[i], shown = (get<uint64_t>(like, 0x60) & ~PATH) | (picture & PATH);
    if (get<uint64_t>(row, 0x20) == KEY + i * 2 && get<uint64_t>(row, 0x60) == shown && (row[0x50] & 0x87) == 0 && ((bool (*)(void *, uint32_t))(*(void ***)c)[0x1c8 / 8])(c, l.at)) return 0;
    uint8_t to[0x68]; memcpy(to, like, sizeof to); auto set = [&](int at, auto v) { memcpy(to + at, &v, sizeof v); }; set(0, l.id); set(2, (uint16_t)0); set(4, (uint16_t)((LOCATOR + i) << 4 | (get<uint16_t>(row, 4) & 15))); set(0x20, KEY + i * 2); set(0x28, KEY + i * 2 + 1); set(0x58, KEY + i * 2); set(0x60, shown); memcpy(row, to, sizeof to); return 1;
}
static void lists(bool (*run)(void *, const std::string &, std::string *), void *L)
{
    static DWORD last; static int was[ALL] = { 9, 9, 9 }, times; const DWORD now = GetTickCount(); if (now - last < 1000 || times > 200) return; last = now; uint8_t *c = gadget_lists(); static int waits; if (!c) { if (++waits == 20) put("! gadgets: the lists of the game are not there (%llx)", (unsigned long long)s_lists_are); return; } std::string w; int how[ALL];
    for (int i = 0; i < ALL; i++) { how[i] = gadget_list(c, i); if (how[i] == 1) w += std::to_string(LISTED[i].at) + ","; if (how[i] < 0 && how[i] != -3 && how[i] != was[i]) put("! gadgets: %s can't be listed (%d)", CALLED[i], how[i]); was[i] = how[i]; }
    if (how[0] == -3 && ++waits == 60) put("! gadgets: still no pictures or texts for the lists (%d)", (int)s_icons); if (w.empty()) return; times++; std::string say; const bool ok = run(L, "for _,i in ipairs{" + w + "} do TppMotherBaseManagement.RegFlwDev{p50=i,p51=0,p52=1,p53=0,p54=0,p55=0,p56=0,p57=0,p58=\"\",p59=0,p60=\"\",p61=0,p62=1,p63=0,p64=0,p65=\"\",p66=0,p67=\"\",p68=0,p69=0,p70=0,p71=0,p72=0,p73=0,p74=0} end return \"ok\"", &say);
    for (int i = 0; i < ALL; i++) if (how[i] == 1) { void **v = *(void ***)c; ((void (*)(void *, uint32_t, bool))v[0x258 / 8])(c, LISTED[i].at, false); // it isn't "new", and the lists are made again
        const uint8_t *row = c + 8 + LISTED[i].at * 0x68; if (times <= 6) put("%sgadgets: %s is in the lists (kind %d, grade %d, %s, %s)%s", ok ? "" : "! ", CALLED[i], row[0x36], row[0xd] & 15, ((bool (*)(void *, uint32_t))v[0x1c8 / 8])(c, LISTED[i].at) ? "developed" : "not developed", ((bool (*)(void *, uint32_t))v[0x100 / 8])(c, LISTED[i].at) ? "shown" : "hidden", ok ? "" : (" " + say).c_str()); }
}
void gadget_script(bool (*run)(void *, const std::string &, std::string *), void *L, bool playing) // on the thread of the game's scripts
{
    static DWORD last, ready_at; static bool rows; const DWORD now = GetTickCount(); if (!s_ok || now - last < 100) return; static DWORD beaten; const float dt = std::min(.5f, (s_clock - beaten) / 1000.f); std::string w; char b[160]; bool any = false; int give = 0;
    lists(run, L); if (!playing) { ready_at = now; rows = false; plush_clear(); } else if (now - ready_at > 1000) sounds_load();
    {
        std::lock_guard<std::mutex> lk(s_mtx); for (auto i = s_items.begin(); i != s_items.end();) if (s_clock - i->second.seen > 1000) i = s_items.erase(i); else ++i; beaten = s_clock;
        if (playing && now - ready_at > 1000) { give = s_give; s_give = 0; }
        if (playing) for (auto &x : s_items) { const Item &t = x.second; if (t.step == 3 || t.id == PLUSH) continue; if (!any) w += "items={"; any = true; snprintf(b, sizeof b, "{%d,%d,%.3f,%.3f,%.3f,%.2f,%d},", t.serial, t.id == LOCATOR ? 1 : 2, t.at[0], t.at[1], t.at[2], (s_clock - t.since) / 1000.f, t.step); w += b; }
        if (any) w += "},"; if (s_sounds == 3 && playing && !s_play.empty()) { w += "play={"; for (auto &p : s_play) { snprintf(b, sizeof b, "{\"cipher_trap_%d\",%.2f,%.2f,%.2f},", p.first, p.second[0], p.second[1], p.second[2]); w += b; } w += "},"; } s_play.clear();
    }
    if (give) { w += "give={"; for (int i = 0; i < ALL; i++) if (give >> i & 1) w += std::to_string(LOCATOR + i) + ","; w += "},"; }
    if (rows && !any && !give && w.empty()) return; last = now; if (give && s_blocks) models_try(s_blocks);
    snprintf(b, sizeof b, "dt=%.3f,arm=%.2f%s", dt, s_like && s_like[1] == MINE_OWN[1] ? unfold_ready() : 1.2f, s_sounds == 3 ? ",snd=1" : ""); std::string say; const bool ok = run(L, "local W={" + w + b + "}" + SCRIPT, &say); static int bad;
    if (!ok || say == "?") { if (!ok && bad++ < 5) put("! gadgets: %s", say.c_str()); if (give) { std::lock_guard<std::mutex> lk(s_mtx); s_give |= give; } return; }
    rows = true; const size_t cut = say.find(';'); if (cut == std::string::npos) return; if (cut + 1 < say.size()) put("gadgets: %s", say.c_str() + cut + 1);
    std::lock_guard<std::mutex> lk(s_mtx); const char *p = say.c_str(); while (*p >= '0' && *p <= '9') { int k, len = 0; float to[3]; if (sscanf(p, "%d:%f:%f:%f%n", &k, &to[0], &to[1], &to[2], &len) != 4 || !len) break; for (auto &x : s_items) if (Item &t = x.second; t.serial == k && t.id == TRAP && t.step < 2) { memcpy(t.to, to, 12); if (!t.step) { t.step = 1; t.then = s_clock; t.held = (s_clock - t.since) / 1000.f; } } p += len; if (*p == ' ') p++; }
}
void gadget_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t TICK[] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8d, 0x59, 0xe0 }, THROWN[] = { 0x48, 0x8b, 0xc4, 0x53, 0x57, 0x48, 0x83, 0xec, 0x68, 0x33, 0xff, 0x48, 0x8b, 0xd9, 0x39, 0x79, 0x50 };
    uint8_t *tick = nullptr, *f = base + 0x15d8ff0; void **slot[2] = { (void **)(base + 0x23a9430), (void **)(base + 0x23a94a0) }; tick = base + 0xfc2cd0; if (IsBadReadPtr(tick, sizeof TICK) || memcmp(tick, TICK, sizeof TICK)) tick = nullptr;
    bool ok = tick && !IsBadReadPtr(f, sizeof THROWN) && !memcmp(f, THROWN, sizeof THROWN); for (auto s : slot) ok = ok && !IsBadReadPtr(s, 8) && *s == tick;
    if (!ok) { put("! gadgets: not in this version"); return; }
    o_thrown = (ThrownFn)hook(f, 14, (void *)h_thrown); if (!o_thrown) { put("! gadgets: throwing is changed by something else"); return; }
    ring_start(base); plush_start(base);
    auto swap = [](void **s, void *to) { DWORD old, tmp; if (!VirtualProtect(s, 8, PAGE_READWRITE, &old)) return; InterlockedExchangePointer(s, to); VirtualProtect(s, 8, old, &tmp); };
    static const uint8_t KIND[] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x01, 0x8b, 0xda, 0xff, 0x10, 0x83, 0xc0, 0xf4 }, BEST[] = { 0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 0x01, 0xff, 0x50, 0x48, 0x83, 0xf8, 0x16 };
    void **kind = (void **)(base + 0x22ad1c8), **best = (void **)(base + 0x22ad1b0); s_base = base;
    void **type = (void **)(base + 0x22ad180); struct Slot { uint32_t at, is; }; static const Slot MODELS[] = { { 0x22a2660, 0xa06700 }, { 0x22a2668, 0xa06440 }, { 0x22a2670, 0xa05520 }, { 0x22a2678, 0xa054f0 }, { 0x22a2680, 0xa05550 }, { 0x22a2688, 0xa05b40 }, { 0x22a2690, 0xa05d80 }, { 0x22a2698, 0xa057c0 }, { 0x22a26a0, 0xa05a80 }, { 0x22a26a8, 0xa05ab0 }, { 0x22a26b0, 0xa05e30 }, { 0x22a26b8, 0xa05df0 }, { 0x22a26c0, 0xa05ba0 }, { 0x22a26c8, 0xa055e0 },
        { 0x22a26e8, 0xa04780 }, { 0x22a26f0, 0xa054a0 }, { 0x22a2748, 0xa05460 }, { 0x22a2d78, 0xa08140 }, { 0x22a2d90, 0xa07970 }, { 0x22a2da8, 0xa07520 } };
    for (auto &m : MODELS) if (IsBadReadPtr(base + m.at, 8) || *(void **)(base + m.at) != (void *)(base + m.is)) { put("! gadgets: the models are changed by something else (%x)", m.at); return; }
    if (IsBadReadPtr(type, 8) || *type != (void *)(base + 0xa2a3e0)) { put("! gadgets: the types of weapons are changed by something else"); return; }
    if (IsBadReadPtr(kind, 8) || IsBadReadPtr(best, 8) || *kind != (void *)(base + 0xa2a710) || *best != (void *)(base + 0xa2a5b0) || memcmp(base + 0xa2a710, KIND, sizeof KIND) || memcmp(base + 0xa2a5b0, BEST, sizeof BEST)) { put("! gadgets: the kinds of weapons are changed by something else"); return; }
    uint8_t *code = (uint8_t *)VirtualAlloc(nullptr, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!code) return; s_like = (volatile uint32_t *)(code + 4096); s_like[0] = LOCATOR_LIKE; s_like[1] = s_like[2] = TRAP_LIKE; // the second page stays writable
    size_t used = 0; std::vector<uint8_t *> made; o_parts = (PartsFn)(void *)(base + 0xa05b40); for (auto &m : MODELS) { made.push_back(m.is == 0xa05b40 ? (uint8_t *)(void *)h_parts : code + used); if (m.is != 0xa05b40) used += like(code + used, *(void **)(base + m.at)); }
    DWORD was; if (used > 4096 || !VirtualProtect(code, 4096, PAGE_EXECUTE_READ, &was)) return; FlushInstructionCache(GetCurrentProcess(), code, used); for (size_t i = 0; i < made.size(); i++) swap((void **)(base + MODELS[i].at), made[i]);
    o_type = (KindFn)*type; swap(type, (void *)h_type); o_kind = (KindFn)*kind; o_best = (KindFn)*best; swap(kind, (void *)h_kind); swap(best, (void *)h_best);
    o_placed = (TickFn)(void *)tick; for (auto s : slot) swap(s, (void *)h_placed);
    static const uint8_t MARK[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20, 0x41, 0x56 };
    void **mark = (void **)(base + 0x2275440); auto is = [&](void **s, uint32_t at, const uint8_t *c, size_t n) { return !IsBadReadPtr(s, 8) && *s == (void *)(base + at) && !memcmp(base + at, c, n); };
    if (is(mark, 0x93d950, MARK, sizeof MARK)) { o_mark = (MarkFn)*mark; swap(mark, (void *)h_mark); } else put("! gadgets: their marks can't be hidden in this version");
    void **no[2] = { (void **)(base + 0x239ba30), (void **)(base + 0x239c2a0) }; bool fits = true; for (auto x : no) fits = fits && !IsBadReadPtr(x, 8) && *x == (void *)(base + 0xf66930);
    if (fits) { o_mark_no = (MarkNoFn)*no[0]; for (auto x : no) swap(x, (void *)h_mark_no); } else put("! gadgets: their marks can't be hidden in the menus in this version");
    static const uint8_t NAME[] = { 0x48, 0x89, 0x6c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20 }, ABOUT[] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x8b, 0xf2 }, ICON[] = { 0x48, 0x89, 0x5c, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20, 0x8b, 0xfa, 0x48, 0x8b, 0xd9 };
    auto on = [&](uint32_t at, const uint8_t (&is)[15], void *to) { return memcmp(base + at, is, 15) ? nullptr : (KeyFn)hook(base + at, 15, to); };
    if (!(o_name = on(0x915130, NAME, (void *)h_name)) || !(o_about = on(0x914fe0, ABOUT, (void *)h_about)) || !(o_icon = on(0x912330, ICON, (void *)h_icon))) put("! gadgets: their names can't be shown in this version");
    s_ok = true; put("gadgets ready");
}
