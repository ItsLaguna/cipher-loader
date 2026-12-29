// Shows another outfit on the character than the one that is selected. The game turns the number of
// the outfit into files in 29 places, by calling a handful of functions. Those calls go through here,
// where the number is exchanged. The number itself stays as it is, so everything else in the game
// (stats, menus, the save) still goes by the selected outfit. What a character was loaded with is
// kept, and its model is put together from the same, whatever is chosen in the meantime.
#include "common.h"
volatile bool g_look_ok; static uint8_t *s_me, **s_wrap; // s_wrap -> what holds the packs of the characters

#define OCELOT 26
#define QUIET 27
#define HEADLESS(p) ((p) == 3 || (p) == 4 || (p) == 5 || (p) == 6 || (p) == 10 || (p) >= OCELOT) // the outfit has a head of its own
#define ARMLESS(p) (((p) >= 3 && (p) <= 6) || (p) == 14 || ((p) >= 19 && (p) <= 22)) // and these their own left arm
#define OWN_ARM(p) (ARMLESS(p) || (p) >= OCELOT) // no bionic arm on these
#define ALL 7
static int base_of(int p) { return p == LOOK_BODY ? 14 : p == LOOK_SKULL || p == LOOK_SKHAT ? OCELOT : p >= LOOK_XOF ? QUIET : p; } // which outfit of the game it is, in everything but its files
static const LookOutfit OUTFITS[] = { // who: 1 Snake, 2 male soldiers, 4 female soldiers, 8 Quiet
    { 0, ALL, "Standard fatigues" }, { 1, 1, "Fatigues with scarf" }, { 7, 1, "Naked fatigues" }, { 8, ALL, "Sneaking Suit" }, { 2, 1, "SV-Sneaking Suit" }, { 9, ALL, "Battle Dress" }, { 10, ALL, "Parasite Suit" },
    { 11, 1, "Leather Jacket" }, { 12, 1, "Naked Gold" }, { 13, 1, "Naked Silver" }, { 4, ALL, "Solid Snake (MGS1)" }, { 5, ALL, "Cyborg Ninja" }, { 6, ALL, "Raiden" },
    { 15, 3, "Fatigues (Naked Snake)" }, { 16, 3, "Fatigues, naked (Naked Snake)" }, { 17, 3, "Sneaking Suit (Naked Snake)" }, { 18, 3, "Tuxedo" }, { 19, 4, "Jumpsuit (EVA)" }, { 20, 4, "Jumpsuit, open (EVA)" },
    { 21, 4, "Sneaking Suit (The Boss)" }, { 22, 4, "Sneaking Suit, open (The Boss)" }, { 23, 6, "Swimsuit" }, { 24, 6, "Goblin Swimsuit" }, { 25, 6, "Megalodon Swimsuit" },
    { 3, ALL, "Hospital (prologue)" }, { LOOK_SKULL, ALL, "Skull Face" }, // the special ones are last
    { LOOK_HOSP, 8, "Quiet, hospital" }, { LOOK_XOF, 8, "Quiet, Gray XOF" }, { LOOK_WOLF, 8, "Quiet, Sniper Wolf" } }; // she and Ocelot can be played as, so they are no looks for others
static const struct { uint8_t id; const char *name; } CAMOS[] = {
    { 0, "Olive Drab" }, { 1, "Splitter" }, { 2, "Square" }, { 3, "Tiger Stripe" }, { 4, "Gold Tiger" }, { 5, "Desert Fox" }, { 6, "Woodland" }, { 7, "Wetwork" }, { 8, "Gray Urban" }, { 9, "Blue Urban" }, { 10, "APD" }, { 13, "Black Ocelot" }, { 26, "Animals" },
    { 36, "Woodland Fleck" }, { 37, "Ambush" }, { 38, "Solum" }, { 39, "Dead Leaf" }, { 40, "Lichen" }, { 41, "Stone" }, { 42, "Parasite Mist" }, { 43, "Old Rose" }, { 44, "Brick Red" }, { 45, "Iron Blue" }, { 46, "Steel Grey" }, { 47, "Tselinoyarsk" },
    { 48, "Night Splitter" }, { 49, "Rain" }, { 50, "Green Tiger Stripe" }, { 51, "Birch Leaf" }, { 52, "Desert Ambush" }, { 53, "Dark Leaf Fleck" }, { 54, "Night Bush" }, { 55, "Grass" }, { 56, "Ripple" }, { 57, "Citrullus" }, { 58, "Digital Bush" },
    { 59, "Zebra" }, { 60, "Desert Sand" }, { 61, "Steel Khaki" }, { 62, "Dark Rubber" }, { 63, "Gray" }, { 64, "Camouflage Yellow" }, { 65, "Camouflage Green" }, { 66, "Iron Green" }, { 67, "Light Rubber" }, { 68, "Red Rust" }, { 69, "Steel Green" },
    { 70, "Steel Orange" }, { 71, "Mud" }, { 72, "Steel Blue" }, { 73, "Dark Rust" }, { 74, "Citrullus Two-tone" }, { 75, "Gold Tiger Stripe Two-tone" }, { 76, "Birch Leaf Two-tone" }, { 77, "Stone Two-tone" }, { 78, "Khaki Urban Two-tone" } };
static const char *const SWIM[] = { "Olive Drab", "Tiger Stripe", "Gold Tiger", "Desert Fox", "Wetwork", "Splitter", "Parasite Mist", "Old Rose", "Camouflage Green", "Iron Blue", "Red Rust", "Mud" };
static const uint8_t OWN[26] = { 0, 0, 14, 23, 20, 21, 22, 18, 15, 16, 17, 19, 24, 25, 27, 28, 29, 30, 31, 32, 33, 34, 35, 79, 91, 103 }; // the camo of outfits that have just one, or the first
static bool fatigues(uint32_t p) { return p < 2 || p == 7; }
static bool swim(uint32_t p) { return p >= 23 && p <= 25; }
std::vector<LookOutfit> look_outfits(int who) { std::vector<LookOutfit> v; for (auto &o : OUTFITS) if (o.who >> who & 1) v.push_back(o); return v; }
std::vector<std::pair<int, const char *>> look_camos(int o) { std::vector<std::pair<int, const char *>> v; if (o >= 0 && fatigues(o)) for (auto &c : CAMOS) v.push_back({ c.id, c.name }); else if (o >= 0 && swim(o)) for (int i = 0; i < 12; i++) v.push_back({ OWN[o] + i, SWIM[i] }); return v; }
static bool camo_fits(int camo, int o) { for (auto &c : look_camos(o)) if (c.first == camo) return true; return false; }
void look_check(int who, int *outfit, int *camo) // drops what does not exist
{
    bool ok = false; for (auto &o : OUTFITS) ok |= o.id == *outfit && o.who >> who & 1;
    if (!ok) *outfit = -1;
    if (!camo_fits(*camo, *outfit)) *camo = -1;
}
static int group(uint32_t type) { return type == 6 ? 3 : type == 0 || type == 3 ? 0 : type == 1 ? 1 : type == 2 ? 2 : -1; }
template <class T> static bool get(const void *p, T *to) { if ((uintptr_t)p < 0x10000 || IsBadReadPtr(p, sizeof(T))) return false; memcpy(to, p, sizeof(T)); return true; }
static uint8_t *control() { uint8_t *w, *c; return s_wrap && get(s_wrap, &w) && w && get(w + 0x10, &c) ? c : nullptr; }
int look_slot(uint32_t i) // where character i has its packs: the player's own come first
{
    uint8_t *w; uint32_t self; if (!s_wrap || !get(s_wrap, &w) || !w || !get(w + 0x18, &self)) return -1;
    uint32_t k = i == self ? 0 : i < self ? i + 1 : i; return k < 16 ? (int)k : -1;
}
// An avatar's face is prepared once, on a model that has room for it, and the game does not go on
// before that is done. Until then an outfit with a head of its own has to wait.
static bool face_done(int k) { uint8_t *c = control(), a = 0, b = 1; return c && k >= 0 && get(c + 0x1180 + k, &a) && get(c + 0x1190 + k, &b) && a == 1 && !b; }
// In the Aerial Command Center the avatar is there as a second character. It brings only its head and
// takes the body out of the packs of the player, as both wear the same selected outfit. Those packs then
// have to hold it: with a look that has a head of its own the avatar's body is missing, and the game waits
// for it for ever. So the avatar wears the same look, and both change at the same time. That is how it is for an
// outfit with its own head that was selected in the game: it needs no face then. If it does not load, these looks pause there.
static bool company() { uint32_t n = 0; return s_me && get(s_me + 0x228, &n) && n > 1 && n < 16; }
static int s_never = -1; // the look that was tried there, and did not load
bool look_paused(int who) { return who == 0 && g_set.look[0] >= 0 && HEADLESS(g_set.look[0]) && company() && s_never == g_set.look[0]; }
struct Dress { bool set; uint8_t type, parts, camo, as_type, as_parts, as_camo; }; // what was selected, and what is shown for it
static int s_dress_type0(), type_now(); static bool s_dds; // the uniforms of female soldiers can be worn
static void choose_look(int k, Dress *d) // from type and parts
{
    d->as_type = d->type; d->as_parts = d->parts; if (g_dress && d->type == 0 && d->parts == 14 && gear_body()) { d->as_parts = LOOK_BODY; return; } if (g_edit || d->parts == 14) return; int g = group(d->type), p = d->parts; if (g == 3 && p == QUIET && base_of(g_set.look[3]) == QUIET) { d->as_parts = g_set.look[3]; return; }
    if (d->type == 3 && p != 3 && p != 14 && p < OCELOT && gear_body() && !(k > 0 && company() && (type_now() < 0 ? s_dress_type0() : type_now()) != 3)) { d->as_parts = LOOK_BODY; return; } // next to Snake, the avatar takes its body out of his packs. Who is played counts, as this one can be loaded before the other
    if (g < 0 || g == 3 || p == 3 || p == 14 || p >= OCELOT) return; // the prologue, the avatar editor, Ocelot, Quiet
    int l = g_set.look[g]; if (l < 0 || (l != p && look_paused(g)) || (d->type == 3 && HEADLESS(l) && !(k > 0 && company()) && !face_done(k))) return;
    d->as_parts = l == LOOK_SKULL && g_set.hat ? LOOK_SKHAT : l; if (base_of(l) == OCELOT) d->as_type = 5; else if (base_of(l) == QUIET) d->as_type = 6; // to the game they are characters, not outfits
}
// A woman as the avatar, without an outfit from Metal Gear Online. The game has most uniforms for its female soldiers too, so she wears those, with her
// own head on them. What there is only for men becomes the fatigues. An outfit that brings its own head stays as it is.
static bool her_uniform(const Dress &d) { return d.type == 3 && d.as_type == 2; }
static bool for_women(uint32_t p) { return p < 2 || (p >= 8 && p <= 10) || (p >= 19 && p <= 25); }
static void choose(int k, Dress *d)
{
    choose_look(k, d); const uint32_t p = d->as_parts; if (d->type != 3 || d->as_type != 3 || p >= OCELOT || (p >= 3 && p <= 6) || p == 14 || !gear_her_uniform() || !s_dds || (k > 0 && company() && (type_now() < 0 ? s_dress_type0() : type_now()) != 3)) return;
    d->as_type = 2; if (!for_women(p)) d->as_parts = 0;
}
static uint8_t choose_camo(const Dress &d, uint8_t camo) // no choice made: the one that is worn, if this outfit comes in it
{
    if (her_uniform(d) && !d.as_parts && !fatigues(d.parts)) return 0; // these come from an outfit that is only for men
    int g = group(d.type), l = d.as_parts, p = d.parts, c = g < 0 ? -1 : g_set.look_camo[g]; if (g < 0 || g == 3 || p == 3 || p == 14 || p >= OCELOT || g_set.look[g] != l) return camo;
    if (c >= 0 && camo_fits(c, l)) return c;
    if (l == p || (fatigues(l) && fatigues(p))) return camo;
    if (swim(l) && swim(p) && camo >= OWN[p] && camo < OWN[p] + 12) return OWN[l] + (camo - OWN[p]);
    return l < 26 ? OWN[l] : camo;
}
static Dress s_dress[16]; static int s_dress_type0() { return s_dress[0].set ? s_dress[0].type : -1; }
// The horn has three stages, by the points for what you did. The avatar's is a model of its own, Snake has a face for each. The packs and what
// is taken out of them later have to be for the same one, so what a character was loaded with is kept here.
static struct { uint32_t stage; bool small; } s_horn[16];
static uint32_t horn(int k, uint32_t stage, bool pack) { if (k < 0 || k > 15) k = s_dress[0].type == 3 || s_dress[1].type != 3 ? 0 : 1; if (pack) s_horn[k] = { stage, g_set.horn_small }; return s_horn[k].small ? 0 : stage; }
static bool horn_differs(int k, uint8_t type) { return (type == 0 || type == 3) && s_horn[k].stage && s_horn[k].small != g_set.horn_small; }
// The avatar's gear (gear.cpp) is put into the packs of its head while they are loaded. So this is what it was then.
static struct { bool on; long gen; } s_wear[16];
static bool wear_differs(int k) { return s_wear[k].on && s_wear[k].gen != gear_gen(); }
bool look_body() { for (auto &d : s_dress) if (d.set && d.type == 3 && d.as_parts == LOOK_BODY) return true; return false; } // the avatar was loaded with an outfit from Metal Gear Online
bool look_wears() { for (auto &w : s_wear) if (w.on && w.gen == gear_gen()) return true; return false; }
bool look_wears_new(uint32_t i) { int k = look_slot(i); return k >= 0 && s_wear[k].on && s_wear[k].gen == gear_gen(); }
bool look_differs(uint32_t i, const uint8_t *info) // would this character look different if it were loaded now?
{
    int k = look_slot(i); if (k < 0 || !g_look_ok || (g_edit_here && !g_dress)) return false; // never under the hands of the editor, nor on the way there: everything is loaded again then
    if (horn_differs(k, info[0]) || wear_differs(k)) return true;
    Dress d = { true, info[0], info[1], info[2] }, was = s_dress[k]; choose(k, &d); d.as_camo = choose_camo(d, d.camo);
    if (!was.set || was.type != d.type || was.parts != d.parts) { was = d; was.as_type = d.type; was.as_parts = d.parts; was.as_camo = d.camo; }
    return d.as_type != was.as_type || d.as_parts != was.as_parts || (d.as_camo != was.as_camo && (fatigues(d.as_parts) || swim(d.as_parts)));
}
bool look_uses(uint64_t pack)
{
    int o = pack == 0x522b03b70b9d0885 ? 3 : pack == 0x522bccff1af25b27 ? OCELOT : pack == 0x522862b4ee0a7498 ? QUIET : -1; if (o < 0 || !g_look_ok) return false;
    if (g_set.avatar == (o == OCELOT ? 2 : o == QUIET ? 3 : 9)) return true;
    for (int l : g_set.look) if (l == o) return true;
    return false;
}
volatile bool g_look_waiting, g_look_arm; const char *volatile g_look_note;
bool look_shown(uint32_t i) { int k = look_slot(i); return k >= 0 && s_dress[k].set && (s_dress[k].as_parts != s_dress[k].parts || s_dress[k].as_type != s_dress[k].type); }
bool look_is_played(uint32_t i) { int k = look_slot(i); return k >= 0 && s_dress[k].set && (k ? s_dress[k].type >= 5 : s_dress[k].type >= 3); }
int look_give_up(uint32_t i)
{
    if (int s = look_slot(i); s >= 0 && s_dress[s].set && base_of(s_dress[s].as_parts) == OCELOT && s_dress[s].as_parts != OCELOT) { // with less on him, until it works
        static DWORD last; static int any; DWORD now = GetTickCount(); if (any && now - last < 3000) return any; // two characters, one problem
        if (s_dress[s].as_parts == LOOK_SKHAT || g_set.skull) { last = now; if (s_dress[s].as_parts == LOOK_SKHAT) any = 3, g_set.hat = false; else any = 2, g_set.skull = 0; settings_save(); extra_again(); put("! look: Skull Face did not load, now %s", extra_how()); return any; }
    }
    int k = look_slot(i), g = k < 0 || !s_dress[k].set ? -1 : group(s_dress[k].type); if (g < 0 || (g_set.look[g] < 0 && !look_shown(i))) return false;
    if (int l = s_dress[k].as_parts == LOOK_SKHAT ? LOOK_SKULL : s_dress[k].as_parts; g == 0 && s_never != l && HEADLESS(l) && company()) { s_never = l; put("! look: outfit %d as %d did not load next to the avatar, it waits for the next mission", s_dress[k].parts, s_dress[k].as_parts); return true; }
    put("! look: outfit %d as %d did not load, look turned off", s_dress[k].parts, s_dress[k].as_parts); g_set.look[g] = g_set.look_camo[g] = -1; settings_save();
    g_look_note = "That look didn't load, so Cipher went back to the outfit you selected."; return true;
}
bool look_loaded(uint32_t i)
{
    int k = look_slot(i); uint8_t *c = control(); int st = 0, face = 0; if (k < 0 || !c || !get(c + 0x17c + k * 4, &st) || st != 3) return false;
    return !s_dress[k].set || s_dress[k].type != 3 || (get(c + 0x10c0 + k * 4, &face) && face == 3);
}
static std::wstring mark_file() { return g_home + L"\\look.tmp"; }
static volatile LONG s_marked;
void look_mark(bool on)
{
    if (InterlockedExchange(&s_marked, on) == (LONG)on) return;
    if (!on) DeleteFileW(mark_file().c_str()); else { HANDLE h = CreateFileW(mark_file().c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
}
bool look_waiting() { return g_look_waiting; }
void look_me(uint8_t *me) { s_me = me; }
uint32_t look_me_index() { uint32_t i; return s_me && get(s_me + 0x234, &i) ? i : 99; }
// For what an outfit does (effect.cpp). Not online, and not for the looks that are characters: these have nothing of their own.
static const Dress *worn(uint32_t i, int parts)
{
    uint32_t f; int k; if (!g_set.look_fx || !g_look_ok || i > 15 || !s_me || !get(s_me + 0x224, &f) || f >> 18 & 1 || (k = look_slot(i)) < 0) return nullptr;
    const Dress &d = s_dress[k]; return d.set && d.parts == parts && d.as_type == d.type && d.as_parts < OCELOT ? &d : nullptr;
}
int look_parts_worn(uint32_t i, int parts) { const Dress *d = worn(i, parts); return d ? d->as_parts : parts; }
int look_camo_worn(uint32_t i, int parts, int camo)
{
    const Dress *d = worn(i, parts); if (!d) return camo;
    if (fatigues(d->as_parts) || swim(d->as_parts)) return d->camo == camo && camo_fits(d->as_camo, d->as_parts) ? d->as_camo : camo;
    return d->as_parts == d->parts ? camo : OWN[d->as_parts];
}
static int type_now() // the character type of whoever is played, or -1
{
    uint8_t *me = s_me, *vars, *t, r; uint32_t i; if (!me || !get(me + 0x80, &vars) || !get(me + 0x234, &i) || i > 15 || !vars || !get(vars + 0x40, &t) || !t || !get(t + i, &r)) return -1;
    return r;
}
bool look_is_avatar() { return type_now() == 3; }
int look_who() { int t = type_now(); return t < 0 ? -1 : group(t); } // 0 to 2, or -1

// Which character is being worked on, for each thread: its slot + 1, and LOADING while its packs are chosen
enum { LOADING = 0x100, CHOSEN = 0x200 }; static DWORD s_tls = TLS_OUT_OF_INDEXES;
struct Busy { uintptr_t old; Busy(int k, uintptr_t fl) { old = (uintptr_t)TlsGetValue(s_tls); TlsSetValue(s_tls, (void *)(k < 0 ? 0 : k + 1 + fl)); } ~Busy() { TlsSetValue(s_tls, (void *)old); } };
static Dress *dress(uint32_t type, uint32_t parts) // null: leave it as it is
{
    uintptr_t b = (uintptr_t)TlsGetValue(s_tls); int k = (int)(b & 0xff) - 1; if (k < 0 || k > 15) return nullptr;
    Dress &d = s_dress[k];
    if (b & LOADING && !(b & CHOSEN)) { s_horn[k].stage = 0; s_wear[k].on = false; d = { true, (uint8_t)type, (uint8_t)parts }; if (type == 3) gear_wait(); choose(k, &d); TlsSetValue(s_tls, (void *)(b | CHOSEN)); if (d.as_parts != d.parts) look_mark(true), put("look: type %d, outfit %d is shown as %d", d.type, d.parts, d.as_parts); }
    return d.set && d.type == type && d.parts == parts ? &d : nullptr;
}

bool g_voice_ok;
enum { PLAIN, CAMO, HAND, AVATAR, HEAD, HEAD_ME, VOICE, HORN };
struct Fn { uint32_t at; int kind; }; // what each one makes: a pack, or the file in it
static const uint32_t ANCHOR = 0x9cd05f;
static const Fn FNS[] = { { 0xae9a20, PLAIN }, { 0xae9980, PLAIN }, { 0xae9080, CAMO }, { 0xae8fb0, CAMO }, { 0xae98d0, HAND }, { 0xae9820, HAND }, { 0xae95d0, PLAIN }, { 0xae94c0, PLAIN }, { 0xae8d40, PLAIN },
    { 0xae9280, PLAIN }, { 0xae9140, PLAIN }, { 0xae9320, PLAIN }, { 0xae91e0, PLAIN }, { 0xae9440, PLAIN }, { 0xae93c0, PLAIN }, { 0xae7ed0, AVATAR }, { 0xae7e70, AVATAR }, { 0xae8c90, HEAD }, { 0xae8ce0, HEAD }, { 0xae8c90, HEAD_ME }, { 0xae9ac0, VOICE }, { 0xae7440, HORN }, { 0xae73d0, HORN } };
enum { FACE_PACK = 6, FACE_FILE = 7, AVATAR_PACK = 15, HORN_PACK = 21, HORN_FILE = 22 }; static_assert(sizeof FNS / sizeof *FNS == 23, "their numbers");
enum { NFN = sizeof FNS / sizeof *FNS, NCTX = 5 }; // The face's movements stay the character's own: the game has a list of them for each character, which has to fit the file they are in
static const uint32_t CTX[NCTX] = { 0x9b47d0, 0x9b3360, 0x9cb200, 0x9b2750, 0x9b3170 }; // these are told, or say, which character it is about
struct Site { uint32_t at; int fn; };
static const Site SITES[] = { { 0x9b438e, 0 }, { 0x9b33c4, 1 }, { 0x9b43c0, 2 }, { 0x9b27e9, 3 }, { 0x9b43f1, 4 }, { 0x9b27fc, 5 }, { 0x9b3ad8, 5 }, { 0x9b4565, 6 }, { 0x9b295f, 7 }, { 0x9b3a23, 7 }, { 0x9b2987, 8 }, { 0x9b2ab0, 8 },
    { 0x9b2ca2, 9 }, { 0x9b38e3, 9 }, { 0x9b2cb8, 10 }, { 0x9b3904, 10 }, { 0x9b46ab, 11 }, { 0x9b46c3, 12 }, { 0x9b46f8, 13 }, { 0x9b2d24, 14 }, { 0x9b44ff, 15 }, { 0x9b2923, 16 },
    { 0x9b29ac, 17 }, { 0x9b3989, 17 }, { 0x9b3a42, 17 }, { 0x9b458c, 17 }, { 0x9cdc5f, 19 }, { 0x9c179e, 19 }, { 0x9c17b2, 19 },
    { 0x9b4450, 18 }, { 0x9b2871, 18 }, { 0x9b3895, 18 }, { 0x9b3941, 18 }, { 0x9b39d9, 18 },
    { 0x9b4755, 20 }, { 0x9b44ca, HORN_PACK }, { 0x9b28ed, HORN_FILE }, { 0x9b38b1, HORN_FILE }, { 0x9cda62, NFN }, { 0x9cb257, NFN + 1 }, { 0x9c79c3, NFN + 1 }, { 0x9cd49b, NFN + 2 }, { 0x9b2e06, NFN + 3 }, { 0x9b2e21, NFN + 3 }, { 0x9b37ba, NFN + 4 } };
typedef uint64_t (*PathFn)(void *, uint32_t, uint32_t, uint32_t, uint64_t); static PathFn s_fn[NFN]; static uint64_t (*s_path)(void *, uint64_t);
static bool at_fob() { uint32_t f = 0; return s_me && get(s_me + 0x224, &f) && f >> 18 & 1; }
bool look_can_face(); template <int N> static uint64_t via(void *out, uint32_t type, uint32_t parts, uint32_t x, uint64_t y)
{
    const int k = FNS[N].kind; Dress *d; const int slot = (int)((uintptr_t)TlsGetValue(s_tls) & 0xff) - 1;
    if (N == AVATAR_PACK && slot >= 0 && slot < 16) s_wear[slot] = { true, gear_gen() };
    if (k == HORN) return s_fn[N](out, horn(slot, type, N == HORN_PACK), parts, x, y); // (out, stage)
    if (k == VOICE) { if ((type == 0 || type == 3 || type == 5 || type == 6) && !at_fob()) if (uint64_t h = voice_for(type)) { s_path(out, h); return (uint64_t)(uintptr_t)out; } return s_fn[N](out, type, parts, x, y); } // a FOB brings their sounds itself
    if (k == HEAD || k == HEAD_ME) { // (outfit) -> does it take a separate head? For soldiers, and for an avatar
        uint32_t p = (uint32_t)(uintptr_t)out; uintptr_t b = k == HEAD ? (uintptr_t)TlsGetValue(s_tls) & 0xff : 1; d = &s_dress[b ? (b - 1) & 15 : 0]; // HEAD_ME: asked from elsewhere, about the player
        if (d->set && d->parts == p && d->as_parts != p) { p = d->as_parts; if (p == LOOK_BODY) p = base_of(p); else if (HEADLESS(p)) return 0; }
        return s_fn[N]((void *)(uintptr_t)p, type, parts, x, y);
    }
    if ((d = dress(k == AVATAR ? 3 : type, parts))) {
        if (k == CAMO && x != 0xff) { if ((uintptr_t)TlsGetValue(s_tls) & LOADING) { d->camo = x; d->as_camo = choose_camo(*d, x); } if (d->camo == x) x = d->as_camo; }
        if (k == HAND && !x && d->as_parts != d->parts && ARMLESS(d->parts)) x = 1; // the selected outfit has its own arm, so there is none chosen: the usual one
        if (k == AVATAR && her_uniform(*d)) { s_path(out, 0); return (uint64_t)(uintptr_t)out; } // the skin of his bodies. Hers comes from the uniform (her_skin)
        if (k != AVATAR) type = d->as_type;
        parts = d->as_parts;
        if (parts >= LOOK_SKULL) { if (N < 2) if (uint64_t h = parts == LOOK_BODY ? body_file(N ? 3 : 0) : extra_file(parts, N)) { s_path(out, h); return (uint64_t)(uintptr_t)out; } parts = base_of(parts); }
    }
    if ((N == FACE_PACK || N == FACE_FILE) && type == 0) x = horn(slot, x & 0xffff, N == FACE_PACK);
    return s_fn[N](out, type, parts, x, y);
}
template <int... I> static PathFn pick(int n, std::integer_sequence<int, I...>) { static const PathFn f[] = { via<I>... }; return f[n]; }
typedef uint64_t (*CtxFn)(uint8_t *, uint64_t, uint64_t, uint64_t, uint64_t); static CtxFn s_ctx[NCTX];
// The game keeps the packs of a character from one mission to the next if the same outfit is selected. If it
// has to look different now, they are of no use, so the game is made to see another outfit in them.
static void renew(int k, const uint8_t *want)
{
    uint8_t *c = control(), *p = nullptr, now[2]; int st = 0; if (k < 0 || k > 15 || !s_dress[k].set || !c || !get(c + 0x17c + k * 4, &st) || st != 3) return;
    if (!get(c + 0x1100 + k * 8, &p) || !p || !get(want, &now) || IsBadWritePtr(p, 3) || p[0] != now[0] || p[1] != now[1]) return;
    if (now[0] == 0 && now[1] == 14 && g_edit_here) { put("look: slot %d is loaded again for the editor", k); p[0] = 0xff; return; } // it can be the other body
    Dress &was = s_dress[k], d = { true, now[0], now[1] }; if (was.type != d.type || was.parts != d.parts) return;
    choose(k, &d); if (d.as_type == was.as_type && d.as_parts == was.as_parts) { if (horn_differs(k, now[0])) { put("look: slot %d is loaded again for the horn", k); p[0] = 0xff; } else if (wear_differs(k)) { put("look: slot %d is loaded again for the gear", k); p[0] = 0xff; } return; }
    put("look: slot %d holds outfit %d for %d, now %d is needed", k, was.as_parts, d.parts, d.as_parts); p[0] = 0xff;
}
static bool idle(int but) { uint8_t *c = control(); int st; if (!c) return false; for (int k = 0; k < 16; k++) if (k != but && (!get(c + 0x17c + k * 4, &st) || (st && st != 3))) return false; return true; } // none of the others is being loaded
// The game shapes the face of the avatar once and keeps the points and textures of it. If the avatar has another head now, they are of no use. It marks
// them as such itself when the avatar was changed in its editor, and this is the same. The second character takes them over from the first. If that
// one was not done yet, it has to be loaded again.
static int s_head[16]; static bool s_early; static DWORD s_early_at;
static void reface(int k, const uint8_t *want)
{
    uint8_t *c = control(), t = 0; if (k < 0 || k > 15 || !c || !get(want, &t) || t != 3) return; const int now = gear_face(); uint8_t *f = c + 0x1180 + k; if (IsBadWritePtr(f, 0x11)) return;
    if (k && s_dress[0].set && s_dress[0].type == 3 && !face_done(0) && (now || s_head[0] || s_head[k])) { s_early = true; s_early_at = GetTickCount(); }
    if (s_head[k] == now) return; put("look: slot %d has another head (%d, now %d), its face is made again (was %d %d)", k, s_head[k], now, f[0], f[0x10]); s_head[k] = now; f[0] = f[0x10] = 0;
}
// Before that, the game checks whether the face that a character has is still the wanted one, by the same choices. So it has to see the changed ones there too.
typedef uint64_t (*SameFn)(void *, uint32_t, const uint8_t *); static SameFn o_same;
// The character of the avatar editor counts as Snake and shapes its own face, but the game does this with the avatar's face there too. If that is of
// another body or was changed, it would put the avatar in the place of that character to make it again, and the editor loses the body that it works on.
// So it is left alone there, and made again when the avatar comes back.
static uint64_t h_same(void *c, uint32_t k, const uint8_t *want)
{
    uint8_t other[96] = {}; const bool editor = g_edit_here && !g_dress && want[0] == 0 && want[1] == 14 && k < 16; if (!at_fob() && gear_look(want, other)) want = other; if (!editor) return o_same(c, k, want);
    uint8_t *f = (uint8_t *)c + 0x1180 + k; const uint8_t a = f[0], b = f[0x10]; const uint64_t r = o_same(c, k, want); if (f[0] != a || f[0x10] != b) { f[0] = a; f[0x10] = b; s_head[k] = -1; static int said; if (said++ < 20) put("look: the avatar's face is another one than in the editor, it is made again after it"); } return r;
}
// The second character takes its face over from the first, if both have the same choices. When both change at once, it can be its turn before the first
// one has a face, and the game closes: it doesn't look. So here it does, and until then the second one makes its own, as it does with other choices.
static uint8_t h_share(uint8_t *c)
{
    static bool own; static int said; const uint8_t *a = *(uint8_t **)(c + 0x1100), *b = *(uint8_t **)(c + 0x1108); if (!a || !b || a[7] != b[7] || a[8] != b[8]) return 0;
    void *const *f = (void *const *)(c + 0x228); if (!f[0] || !f[1] || !f[2] || !f[10]) { if (!own && said++ < 10) put("look: slot 0 has no face to share yet, slot 1 makes its own"); own = true; return 0; }
    if (own && c[0x1181] && c[0x1191]) return 0; // in the middle of it
    own = false; return 1;
}
void look_hook(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t WAS[20] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20 }; if (!g_look_ok) return;
    if (memcmp(base + 0x9b7e90, WAS, 20)) put("! look: the avatar's face can't be changed in this version"); else o_same = (SameFn)hook(base + 0x9b7e90, 20, (void *)h_same);
    static const uint8_t SHARE[] = { 0x48, 0x8b, 0x91, 0x00, 0x11, 0x00, 0x00, 0x48, 0x85, 0xd2, 0x74, 0x21 }; if (memcmp(base + 0x9b1fb0, SHARE, sizeof SHARE) || !hook(base + 0x9b1fb0, 10, (void *)h_share)) put("! look: sharing the face is another one in this version");
}
bool look_can_face() { return o_same; }
static bool look_dds() { for (auto &d : s_dress) if (d.set && her_uniform(d)) return true; return false; }
bool look_neck() { for (auto &d : s_dress) if (d.set && her_uniform(d) && !(d.as_parts >= 8 && d.as_parts <= 10)) return true; return false; } // the uniforms of female soldiers have no neck, but for those that are closed up to the chin
bool look_own_arms() { return (look_body() || look_dds()) && look_is_avatar() && !at_fob(); } // the avatar is played, in an outfit that has no metal arm
void look_faces() // every frame
{
    knock_moves(look_own_arms());
    uint8_t *c; int st = 0, face = 0; if (!s_early || !(c = control()) || !face_done(0) || !get(c + 0x10c0, &face) || face != 3 || !get(c + 0x17c + 4, &st) || !get(c + 0x10c4, &face) || st != 3 || face != 3) return;
    s_early = false; if (!s_dress[1].set || s_dress[1].type != 3 || !s_wear[1].on) return; s_wear[1].gen = -1; put("look: slot 1 was there before the face, %lu ms, it is loaded again", GetTickCount() - s_early_at);
}
// How the sound engine knows the player: the group of his lines, his sounds, and who he is. The game knows Snake, its eight soldiers, Ocelot and Quiet, and takes Snake for the avatar
typedef void (*NamesFn)(uint8_t *, uint32_t, uint8_t *); static NamesFn s_names; enum { NAMES_SITE = 0x9cd4b0, NAMES_FN = 0x9ce930 };
static void c_names(uint8_t *w, uint32_t i, uint8_t *block)
{
    static const uint32_t NAMES[8][3] = { { 0x5e29e20c, 0x1a2f6442, 0x2eed93d9 }, { 0x5e29e20f, 0x16b798c3, 0x2eed93da }, { 0x5e29e20e, 0x3779e444, 0x2eed93db }, { 0x5e29e209, 0x3748111d, 0x2eed93dc }, { 0xb2788b57, 0x81316adb, 0x80400afa }, { 0xb2788b54, 0xf6769b1a, 0x80400af9 }, { 0xb2788b55, 0x6e44bb79, 0x80400af8 }, { 0xb2788b52, 0xf5757188, 0x80400aff } };
    s_names(w, i, block); if (i == ~0u || (*(uint8_t **)(block + 0x40))[i] != 3 || at_fob()) return; const int v = gear_voice(); if (v < 0 || v > 7) return;
    for (int k = 0; k < 3; k++) (*(uint32_t **)(w + 0x640 + k * 8))[i - *(uint32_t *)(w + 0xc)] = NAMES[v][k]; static int said = -1; if (said != v) { said = v; put("voice: the avatar sounds like soldier %c, %s", "ABCD"[v & 3], v < 4 ? "a man" : "a woman"); }
}
static uint64_t c_load(uint8_t *w, uint64_t i, uint64_t c, uint64_t d, uint64_t e) { if (idle(look_slot((uint32_t)i))) gear_commit(); renew(look_slot((uint32_t)i), (const uint8_t *)c); reface(look_slot((uint32_t)i), (const uint8_t *)c); uint8_t other[96] = {}; if (look_can_face() && !at_fob() && gear_look((const uint8_t *)c, other)) c = (uint64_t)other; Busy b(look_slot((uint32_t)i), LOADING); return s_ctx[0](w, i, c, d, e); }
// The outfit the model is built as. It decides if the face moves, which needs the bones of a separate
// head, and how the cloth looks. Characters of their own are built the way Raiden is.
#define RAIDEN 6
static uint32_t built(const Dress &d) { return her_uniform(d) ? d.as_parts : d.as_type != d.type || (d.type == 3 && d.as_parts == 3) ? RAIDEN : base_of(d.as_parts); }
typedef uint64_t (*BuildFn)(void *, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t);
// The game asks each frame if the character has the bionic arm, going by the selected outfit. The arm's
// gadgets are only there if so. On a model without it they would start and wait for ever for an arm that
// never comes, so for those looks the answer is no, as it is for Raiden.
typedef uint64_t (*ArmFn)(void *, uint32_t, uint8_t);
// Ocelot and Quiet as characters of their own are for FOBs: each frame, the game turns them back into Snake if this is
// not one. That goes through a small check here, which lets them be if Cipher asked for them. g_lock[0]: 1 for that.
#define LOCK_SITE 0x9cd364
static const uint8_t LOCK[18] = { 0x8b,0x8e,0x24,0x02,0,0, 0xc1,0xe9,0x12, 0xf6,0xc1,0x01, 0x0f,0x85,0x9c,0x07,0,0 }, PATH_HEAD[] = { 0x40,0x53,0x48,0x83,0xec,0x20,0x4c,0x8b,0xca,0x4c,0x8b,0xd2 }; static volatile uint8_t *s_lock;
// The Aerial Command Center loads one more pack for the player, by type of character, and waits for it before it shows anybody. Ocelot and
// Quiet have none, so it would wait forever, unless Snake's was there already: that is so right after starting the game, when it makes the
// avatar's face, but not after a mission. So they get Snake's.
#define ACC_PACK 0x9b412e // lea rdi, [the list]
static void acc_pack_start(uint8_t *b)
{
    uint8_t *at = b + ACC_PACK; int32_t d; memcpy(&d, at + 3, 4); uint64_t *list = (uint64_t *)(at + 7 + d); DWORD old, tmp;
    static const uint8_t LEA[] = { 0x48,0x8d,0x3d }, USE[] = { 0x48,0x8b,0x3c,0xd7,0x48,0x3b,0xbb,0x20,0x02,0,0 };
    if (memcmp(at, LEA, 3) || memcmp(at + 7, USE, sizeof USE) || IsBadReadPtr(list, 56) || !list[0] || list[0] != list[3] || list[5] || list[6]) { g_set.acc_direct = false; put("! Ocelot and Quiet come into the Aerial Command Center after it has loaded: no list of packs"); return; }
    if (VirtualProtect(list, 56, PAGE_READWRITE, &old)) { list[5] = list[6] = list[0]; VirtualProtect(list, 56, old, &tmp); }
}
// Ocelot's second TORNADO-6 is a weapon of its own, in a slot that nothing else uses. The game hands it out in online missions only. Anywhere
// else he waits for it, and can't aim. The function that does it checks who the player is and with which weapon, so it can always run, and it
// has to go on after Ocelot too, to take the second one away again.
#define GUNS_SITE 0x12cc769
static const uint8_t GUNS[23] = { 0xc1,0xe8,0x12, 0xa8,0x01, 0x74,0x10, 0x48,0x8b,0x89,0xc8,0,0,0, 0x48,0x8b,0x01, 0xff,0x90,0x18,0x02,0,0 }; static volatile uint8_t *s_guns;
static void guns_start(uint8_t *b, uint8_t *t) // eax: the flags of the mission. 0x40000: online, 0x2000: the Aerial Command Center
{
    uint8_t *at = b + GUNS_SITE; if (memcmp(at, GUNS, sizeof GUNS)) { put("! Ocelot's second revolver is not possible in this version"); return; }
    uint8_t *p = t; auto w = [&](std::initializer_list<int> l) { for (int x : l) *p++ = (uint8_t)x; }; auto rel = [&](uint8_t *to) { int32_t d = (int32_t)(to - (p + 4)); memcpy(p, &d, 4); p += 4; };
    s_guns = t + 64; *s_guns = g_set.avatar == 2;
    w({ 0xa9, 0, 0, 4, 0 }); w({ 0x0f, 0x85 }); rel(at + 5);        // online: Z is off, so it goes on
    w({ 0x35, 0, 0x20, 0, 0, 0xa9, 0, 0x20, 0, 0 }); w({ 0x0f, 0x84 }); rel(at + 5); // in the Aerial Command Center: Z is on, so it doesn't
    w({ 0x80, 0x3d }); { int32_t d = (int32_t)(t + 64 - (p + 5)); memcpy(p, &d, 4); p += 4; } w({ 0 }); w({ 0xe9 }); rel(at + 5); // elsewhere: once Ocelot was played
    uint8_t j[5] = { 0xe9 }; int32_t d = (int32_t)(t - (at + 5)); memcpy(j + 1, &d, 4); DWORD old, tmp; if (!VirtualProtect(at, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(at, j, 5); VirtualProtect(at, 5, old, &tmp);
}
// Quiet's own camo makes parts of her body glow and fade. The game notes where these parts are in her model, but skips the ones that a model
// doesn't have, so the note of the model before stays, which is gone by then. It writes there right after, and crashes. So the notes are
// cleared first: everything that uses them copes with empty ones. Her other outfits don't have all of the parts.
#define NOTES_AT 0x22e5898 // in the table of functions of what does that: the first one
typedef void (*NotesFn)(uint8_t *, uint32_t, void *); static NotesFn s_notes;
static void c_notes(uint8_t *o, uint32_t i, void *model)
{
    uint8_t **list; uint32_t n; uint8_t who; if (get(o + 0x30, &list) && list && get(o + 0x40, &n) && n <= 64 && get(o + 0x54, &who) && i < who && !IsBadWritePtr(list + n * i, n * 8)) memset(list + n * i, 0, n * 8);
    s_notes(o, i, model);
}
static void notes_start(uint8_t *b)
{
    static const uint8_t SET[9] = { 0x4c,0x8b,0xdc,0x41,0x54,0x41,0x57,0x48,0x81 }; void **at = (void **)(b + NOTES_AT); DWORD old, tmp;
    if (IsBadReadPtr(at, 8) || *at != b + 0xaef620 || memcmp(b + 0xaef620, SET, sizeof SET)) { put("! Quiet's other outfits: the notes about her body are not where they should be"); return; }
    s_notes = (NotesFn)*at; void *to = (void *)c_notes; if (VirtualProtect(at, 8, PAGE_READWRITE, &old)) { memcpy(at, &to, 8); VirtualProtect(at, 8, old, &tmp); }
}
volatile bool g_play_ok; void look_unlock(bool on) { if (s_lock) *s_lock = on; if (s_guns && g_set.avatar == 2) *s_guns = 1; }
static void lock_start(uint8_t *b, uint8_t *t)
{
    uint8_t *at = b + LOCK_SITE, *yes = at + 18 + 0x79c, *no = at + 18; if (memcmp(at, LOCK, sizeof LOCK) || memcmp(b + 0x85700, PATH_HEAD, sizeof PATH_HEAD)) { put("! playing as Ocelot and Quiet is not possible in this version"); return; }
    auto rel = [](uint8_t *p, uint8_t *to) { int32_t d = (int32_t)(to - (p + 4)); memcpy(p, &d, 4); };
    memcpy(t, LOCK, 12); t[12] = 0x0f; t[13] = 0x85; rel(t + 14, yes);                       // online: fine
    t[18] = 0x80; t[19] = 0x3d; { int32_t d = (int32_t)(t + 64 - (t + 25)); memcpy(t + 20, &d, 4); } t[24] = 0; // cmp byte [the lock], 0
    t[25] = 0x0f; t[26] = 0x85; rel(t + 27, yes); t[31] = 0xe9; rel(t + 32, no); s_lock = t + 64; *s_lock = g_set.avatar != 0;
    uint8_t c[18]; memset(c, 0x90, sizeof c); c[0] = 0xe9; { int32_t d = (int32_t)(t - (at + 5)); memcpy(c + 1, &d, 4); } DWORD old, tmp; if (!VirtualProtect(at, sizeof c, PAGE_EXECUTE_READWRITE, &old)) return;
    memcpy(at, c, sizeof c); VirtualProtect(at, sizeof c, old, &tmp); g_play_ok = true; acc_pack_start(b); guns_start(b, t + 128);
}
#define ARM_SITE 0x9cdd3e // call qword ptr [rax + 0x1f8]
bool look_armless(int o) { return o >= 0 && OWN_ARM(o); }
static bool armless(uint32_t i) { int k = look_slot(i); return k >= 0 && look_shown(i) && (OWN_ARM(s_dress[k].as_parts) || her_uniform(s_dress[k])); }
static uint64_t c_arm(void *o, uint32_t i, uint8_t has) { return (*(ArmFn **)o)[0x1f8 / 8](o, i, has && !armless(i)); }
bool look_arm_held(const uint8_t *vars, uint32_t i) { uint8_t *e, s; return get(vars + 0xc0, &e) && e && get(e + i * 0x3a + 0x36, &s) && (s & 15) == 6; } // what is in hand: 6 is the arm
static uint64_t c_build(void *m, uint64_t i, uint64_t type, uint64_t parts, uint64_t camo, uint64_t hand, uint64_t face, uint64_t avatar)
{
    int k = look_slot((uint32_t)i); if (k >= 0) { const Dress &d = s_dress[k]; if (d.set && look_shown((uint32_t)i) && d.type == (uint8_t)type && d.parts == (uint32_t)parts) { parts = built(d); if (OWN_ARM(d.as_parts) || her_uniform(d)) hand = 0; } }
    return ((BuildFn)s_ctx[2])(m, i, type, parts, camo, hand, face, avatar);
}
static uint64_t c_model(uint8_t *w, uint64_t i, uint64_t c, uint64_t d, uint64_t e)
{
    int k = look_slot((uint32_t)i); if (k >= 0 && look_shown((uint32_t)i) && s_dress[k].type == (uint8_t)c && (uint32_t)d == built(s_dress[k])) d = s_dress[k].parts; // asked by c_build's
    { Busy b(k, 0); if (uint64_t r = s_ctx[1](w, i, c, d, e)) return r; }
    if (static int said; k > 0 && said < 20) { said++; put("look: character %u has no body in its packs yet (type %d, outfit %d as %d, asked for %d)", (uint32_t)i, s_dress[k].type, s_dress[k].parts, s_dress[k].as_parts, (int)d); }
    if (!look_shown((uint32_t)i)) return 0;
    if (s_dress[k].as_parts >= LOOK_SKULL) put("! look: the setup of outfit %d is not in the packs that were loaded", s_dress[k].as_parts);
    Busy b(-1, 0); uint64_t r = s_ctx[1](w, i, c, d, e); // not in its packs: do they hold the selected outfit after all?
    if (r) { Dress &x = s_dress[k]; put("look: the packs hold outfit %d itself", x.parts); x.as_type = x.type; x.as_parts = x.parts; x.as_camo = x.camo; }
    return r;
}
// Finds the files in the packs of a character. For the avatar's head and hair it goes by the face in what the game keeps about the players (79 bytes
// for each). They have to be the ones that were loaded, so it gets those choices, from the notes of what was loaded.
static uint64_t files_of(uint8_t *w, uint64_t o, uint64_t v, uint64_t i, uint64_t e)
{
    const int k = look_slot((uint32_t)i); Busy b(k, 0); enum { VARS = 0x188, EACH = 0x4f, REAL = 0x4d }; uint8_t *c = control(), *p, *was, copy[VARS], face[EACH];
    if (k < 0 || k > 15 || i > 15 || !c || !get(c + 0x1100 + k * 8, &p) || !p || IsBadReadPtr(p, 7 + EACH) || p[0] != 3 || IsBadReadPtr((void *)v, VARS) || !get((uint8_t *)v + 0xe8, &was) || !was || IsBadReadPtr(was + i * EACH, EACH) || (i == 0 && !at_fob() && (gear_own(was), false)) || !memcmp(p + 7, was + i * EACH, REAL)) return s_ctx[3](w, o, v, i, e);
    memcpy(face, was + i * EACH, EACH); memcpy(face, p + 7, REAL); memcpy(copy, (void *)v, VARS); uint8_t *at = (uint8_t *)((uintptr_t)face - i * EACH); memcpy(copy + 0xe8, &at, 8);
    static int said; if (said < 6) { said++; put("look: character %u has the head %d and haircut %d in its packs, not %d and %d", (uint32_t)i, face[1], face[4], was[i * EACH + 1], was[i * EACH + 4]); } return s_ctx[3](w, o, (uint64_t)copy, i, e);
}
// The uniforms of soldiers come with a file for the skin that they show, in five colours, which the game picks by the soldier's face. For the avatar it doesn't
// look for it, so that is done here. The colours of an avatar go from light to dark, those are numbered in another way.
static uint8_t *s_exe, *s_as_dds, *s_her_list; enum { SKIN_FILE = 8 };
static void her_skin(uint8_t *w, uint8_t *o, uint32_t i, int k)
{
    if (!s_as_dds || i > 15) return; s_as_dds[i] = 0; if (k < 0 || k > 15 || !s_dress[k].set || !her_uniform(s_dress[k])) return; s_as_dds[i] = 1;
    uint32_t mine = 0, n = 0; uint8_t *list = nullptr, *files = nullptr, *c = control(), *p = nullptr; uint64_t path = 0; const Dress &d = s_dress[k]; if (!get(w + 0x168, &mine) || !get(w + (i < mine ? 0x148 : 0x150), &list) || !list || !get(list + 0x50, &files) || !files) return;
    uint8_t *b = ((uint8_t *(*)(uint8_t *, uint64_t))(s_exe + 0x9b3670))(list, i < mine ? 0x298f727bc63bull + i : 0x5b7bbff0fe05ull + i - mine); if (!b || !get(b + 0xe0, &n)) return; uint8_t *in = ((uint8_t *(*)(uint8_t *, uint32_t))(s_exe + 0x6d790))(files, n); if (!in) return;
    static const uint32_t TONE[5] = { 0, 2, 1, 3, 4 }; int tone = 0; if (c && get(c + 0x1100 + k * 8, &p) && p && !IsBadReadPtr(p, 12)) tone = std::min<int>(4, p[10]);
    s_fn[SKIN_FILE](&path, 2, d.as_parts, 0, 0); uint64_t file = path ? ((uint64_t (*)(uint8_t *, const uint64_t *))(s_exe + 0x6d990))(in, &path) : 0; ((void (*)(uint64_t *))(s_exe + 0x85760))(&path); if (IsBadWritePtr(o, 0xbc)) return;
    const uint32_t t[3] = { 0, TONE[tone], 0 }; memcpy(o + 0x38, &file, 8); memcpy(o + 0xb0, t, 12); static int said; if (said++ < 12) put("look: she wears uniform %d (of %d) with camouflage %d, skin %d%s", d.as_parts, d.parts, d.as_camo, tone, file ? "" : ", which has no file for it");
}
static uint64_t c_files(uint8_t *w, uint64_t o, uint64_t v, uint64_t i, uint64_t e) { const uint64_t r = files_of(w, o, v, i, e); if ((uint8_t)r) her_skin(w, (uint8_t *)o, (uint32_t)i, look_slot((uint32_t)i)); return r; }
static void dds_start(uint8_t *b, uint8_t *t) // where the model is put together: for her uniform the avatar counts as a female soldier, but only for the skin and the camouflage
{
    static const uint8_t WAS[8] = { 0x44, 0x0f, 0xb6, 0x86, 0x23, 1, 0, 0 }, FIND[8] = { 0x48, 0x8b, 0x12, 0xe9, 0x08, 0, 0, 0 }, LIST[10] = { 0x48, 0x89, 0x54, 0x24, 0x10, 0x4c, 0x8b, 0xdc, 0x57, 0x48 }, FILES[5] = { 0x3b, 0x51, 0x1c, 0x73, 0x0e }; uint8_t *at = b + 0xaed6ec; s_exe = b;
    if (memcmp(at, WAS, 8) || memcmp(b + 0x6d990, FIND, 8) || memcmp(b + 0x9b3670, LIST, 10) || memcmp(b + 0x6d790, FILES, 5)) { put("! look: a woman can't wear this game's uniforms in this version"); return; }
    static const uint8_t CODE[] = { 0x44, 0x0f, 0xb6, 0x86, 0x23, 1, 0, 0, /* cmp r8b, 3 */ 0x41, 0x80, 0xf8, 3, /* jne out */ 0x75, 0x1f, /* push rax */ 0x50, /* movzx eax, [rsi + 0x120] */ 0x0f, 0xb6, 0x86, 0x20, 1, 0, 0, /* and eax, 15 */ 0x83, 0xe0, 0x0f, /* lea rcx, [the list] */ 0x48, 0x8d, 0x0d, 0, 0, 0, 0, /* cmp byte [rcx + rax], 0 */ 0x80, 0x3c, 1, 0, /* pop rax */ 0x58, /* je out */ 0x74, 6, /* mov r8d, 2 */ 0x41, 0xb8, 2, 0, 0, 0, /* out: ret */ 0xc3 };
    memcpy(t, CODE, sizeof CODE); const int32_t to = 128 - 32; memcpy(t + 28, &to, 4); memset(t + 128, 0, 16); s_as_dds = t + 128;
    uint8_t c[8] = { 0xe8, 0, 0, 0, 0, 0x0f, 0x1f, 0 }; const int32_t d = (int32_t)(t - (at + 5)); memcpy(c + 1, &d, 4); DWORD old, tmp; if (!VirtualProtect(at, 8, PAGE_EXECUTE_READWRITE, &old)) return; memcpy(at, c, 8); VirtualProtect(at, 8, old, &tmp); FlushInstructionCache(GetCurrentProcess(), at, 8); s_dds = true;
    // The list of uniforms offers fatigues with a scarf and without the upper part to Snake and the avatar. There are none of these for women
    static const uint32_t ASKS[4] = { 0x16a0bc0, 0x16a0be0, 0x16a0cc5, 0x16a0ce5 }; for (int i = 0; i < 4; i++) { const uint8_t was[7] = { 0x0f, 0xb6, (uint8_t)(i ? 0x88 : 0x8a), 0xfb, 0, 0, 0 }; if (memcmp(b + ASKS[i], was, 7)) { put("! look: the list of uniforms offers her a scarf in this version"); return; } }
    uint8_t *k = t + 160, *on = t + 144; for (int v = 0; v < 2; v++) { uint8_t x[22] = { 0x0f, 0xb6, (uint8_t)(v ? 0x88 : 0x8a), 0xfb, 0, 0, 0, /* cmp cl, 3 */ 0x80, 0xf9, 3, /* jne out */ 0x75, 11, /* cmp byte [on], 0 */ 0x80, 0x3d, 0, 0, 0, 0, 0, /* je out */ 0x74, 2, 0 }; const int32_t to_on = (int32_t)(on - (k + v * 32 + 19)); memcpy(x + 14, &to_on, 4); memcpy(k + v * 32, x, 21); static const uint8_t END[3] = { 0xb1, 2, 0xc3 }; /* mov cl, 2; out: ret */ memcpy(k + v * 32 + 21, END, 3); }
    *on = 0; s_her_list = on; for (int i = 0; i < 4; i++) { uint8_t *q = b + ASKS[i], y[7] = { 0xe8, 0, 0, 0, 0, 0x66, 0x90 }; const int32_t far_ = (int32_t)(k + (i ? 32 : 0) - (q + 5)); memcpy(y + 1, &far_, 4); if (!VirtualProtect(q, 7, PAGE_EXECUTE_READWRITE, &old)) continue; memcpy(q, y, 7); VirtualProtect(q, 7, old, &tmp); } FlushInstructionCache(GetCurrentProcess(), b + 0x16a0b00, 0x200);
}
static uint64_t c_block(uint8_t *w, uint64_t a, uint64_t b, uint64_t d, uint64_t e) // -> the packs of a character. What follows, until this is called again, is about that one
{
    uint64_t r = s_ctx[4](w, a, b, d, e); int k = -1; uint8_t *c = r ? control() : nullptr, *p; if (c) for (int i = 0; i < 16 && k < 0; i++) if (get(c + 0x1100 + i * 8, &p) && p && p == (uint8_t *)r + 0xf0) k = i;
    TlsSetValue(s_tls, (void *)(intptr_t)(k + 1)); return r;
}
static const CtxFn CTX_TO[NCTX] = { c_load, c_model, (CtxFn)c_build, c_files, c_block };
void look_start(uint8_t *anchor, uint8_t **wrap) // anchor: 0x9cd05f into the exe this was made for. Everything is checked against that before anything changes
{
    uint8_t *b = anchor - ANCHOR; s_wrap = wrap;
    if (DeleteFileW(mark_file().c_str())) {
        bool any = false, skull = false; for (int l : g_set.look) skull |= l == LOOK_SKULL;
        if (skull && (g_set.hat || g_set.skull)) { if (g_set.hat) g_set.hat = false; else g_set.skull = 0; settings_save(); put("look: closed while loading Skull Face, from now on %s", extra_how()); }
        else { for (int i = 0; i < 4; i++) { any |= g_set.look[i] >= 0; g_set.look[i] = g_set.look_camo[i] = -1; }
        if (!any && g_set.acc_direct && (g_set.avatar == 2 || g_set.avatar == 3)) { g_set.acc_direct = false; settings_save(); put("look: closed while loading, from now on they come into the Aerial Command Center after it has loaded"); }
        else if (g_set.avatar > 0) { g_set.avatar = -1; any = true; }
        }
        if (any) { settings_save(); g_look_note = "The game closed while it was loading your last look, so Cipher turned it off."; feed("! The game closed while loading your last look, so it is off now"); }
    }
    auto target = [](int f) { return f < NFN ? FNS[f].at : CTX[f - NFN]; };
    for (auto &s : SITES) { int32_t d; memcpy(&d, b + s.at + 1, 4); if ((b[s.at] != 0xe8 && b[s.at] != 0xe9) || (uint32_t)(s.at + 5 + d) != target(s.fn)) { put("! the look of the character can't be changed in this version (%x)", s.at); return; } }
    if (memcmp(b + ARM_SITE, "\xff\x90\xf8\x01\0\0", 6)) { put("! the look of the character can't be changed in this version (arm)"); return; }
    uint8_t *t = nullptr; for (uint64_t at = ((uint64_t)b + 0x10000000) & ~0xffffull; !t && at < (uint64_t)b + 0x70000000; at += 0x100000) t = (uint8_t *)VirtualAlloc((void *)at, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!t || (s_tls = TlsAlloc()) == TLS_OUT_OF_INDEXES) { put("! the look of the character can't be changed: no memory near the game"); return; }
    s_path = (decltype(s_path))(void *)(b + 0x85700);
    for (int i = 0; i < NFN + NCTX + 1; i++) {
        static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 }; void *f;
        if (i < NFN) { s_fn[i] = (PathFn)(b + FNS[i].at); f = (void *)pick(i, std::make_integer_sequence<int, NFN>()); } else if (i == NFN + NCTX) f = (void *)c_arm; else { s_ctx[i - NFN] = (CtxFn)(b + CTX[i - NFN]); f = (void *)CTX_TO[i - NFN]; }
        memcpy(t + i * 16, j, 6); memcpy(t + i * 16 + 6, &f, 8);
    }
    for (auto &s : SITES) { DWORD old, tmp; int32_t d = (int32_t)(t + s.fn * 16 - (b + s.at + 5)); if (!VirtualProtect(b + s.at, 5, PAGE_EXECUTE_READWRITE, &old)) continue; memcpy(b + s.at + 1, &d, 4); VirtualProtect(b + s.at, 5, old, &tmp); }
    { uint8_t c[6] = { 0xe8, 0, 0, 0, 0, 0x90 }; DWORD old, tmp; int32_t d = (int32_t)(t + (NFN + NCTX) * 16 - (b + ARM_SITE + 5)); memcpy(c + 1, &d, 4); if (VirtualProtect(b + ARM_SITE, 6, PAGE_EXECUTE_READWRITE, &old)) { memcpy(b + ARM_SITE, c, 6); VirtualProtect(b + ARM_SITE, 6, old, &tmp); } }
    { int32_t d; memcpy(&d, b + NAMES_SITE + 1, 4); if (b[NAMES_SITE] == 0xe8 && (uint32_t)(NAMES_SITE + 5 + d) == NAMES_FN) { static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 }; void *f = (void *)c_names; uint8_t *x = t + (NFN + NCTX + 1) * 16; s_names = (NamesFn)(b + NAMES_FN); memcpy(x, j, 6); memcpy(x + 6, &f, 8); d = (int32_t)(x - (b + NAMES_SITE + 5)); DWORD old, tmp; if (VirtualProtect(b + NAMES_SITE, 5, PAGE_EXECUTE_READWRITE, &old)) { memcpy(b + NAMES_SITE + 1, &d, 4); VirtualProtect(b + NAMES_SITE, 5, old, &tmp); g_voice_ok = true; } } if (!g_voice_ok) put("! voice: the avatar keeps Snake's in this version"); }
    notes_start(b); lock_start(b, t + 2048); dds_start(b, t + 1024); FlushInstructionCache(GetCurrentProcess(), b + 0x9b0000, 0x20000); FlushInstructionCache(GetCurrentProcess(), b + GUNS_SITE, 5); g_look_ok = true; put("character looks ready");
}

// ---- which uniforms the avatar can choose ----
// The game goes by the kind of character: Snake and the avatar get those for men, and a list says which ones a soldier can have. A woman gets those of the
// female soldiers. What was selected before stays valid, or the game would put something else in its place.
typedef uint8_t (*ItemFn)(void *, uint32_t, uint16_t); typedef uint8_t (*WearFn)(void *, uint32_t, uint32_t); typedef uint8_t (*SwimFn)(void *, uint16_t); static ItemFn o_item; static WearFn o_wear; static SwimFn o_swim;
static uint8_t h_item(void *m, uint32_t type, uint16_t id) { if (s_her_list) *s_her_list = gear_woman(); return o_item(m, (uint8_t)type == 3 && gear_woman() ? 2 : type, id); }
static uint8_t h_wear(void *m, uint32_t type, uint32_t camo) { const uint8_t r = o_wear(m, type, camo); return r || type != 3 || !gear_woman() ? r : o_wear(m, 2, camo); }
static uint8_t h_swim(void *m, uint16_t id) { return look_is_avatar() && gear_woman() ? 0 : o_swim(m, id); } // only for soldiers: left out of the list for Snake and the avatar
void wear_rules(uint8_t *b, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t ITEM[15] = { 0x48, 0x89, 0x5c, 0x24, 8, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 1, 0x8b, 0xda }, WEAR[15] = { 0x48, 0x89, 0x5c, 0x24, 8, 0x57, 0x48, 0x83, 0xec, 0x20, 0x41, 0x8b, 0xf8, 0x8b, 0xda }, SWIM[18] = { 0x48, 0x83, 0xec, 0x28, 0x48, 0x8b, 1, 0xff, 0x90, 0x28, 1, 0, 0, 0xb9, 0xcf, 0x4a, 0, 0 };
    if (memcmp(b + 0xf6d010, ITEM, 15) || memcmp(b + 0xf6d050, WEAR, 15) || memcmp(b + 0xf6dbe0, SWIM, 18)) { put("! look: a woman gets the list of uniforms for men in this version"); return; }
    if (!s_dds) return; o_item = (ItemFn)hook(b + 0xf6d010, 15, (void *)h_item); o_wear = (WearFn)hook(b + 0xf6d050, 15, (void *)h_wear); o_swim = (SwimFn)hook(b + 0xf6dbe0, 18, (void *)h_swim); if (!o_item || !o_wear || !o_swim) put("! look: the list of uniforms could not be changed");
}
