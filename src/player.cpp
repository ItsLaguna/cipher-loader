// Changes the model of the player's character while the game runs. The game can take the character's
// model apart and load all of its packs again: it does so itself when only a detail of it changes.
// Cipher asks for the same when one of those packs would now come from other mods. The request is a
// bit the game checks every frame, set right before it does, on the thread that does.
#include "common.h"
#include "scan.h"
#include <algorithm>
typedef void (*FrameFn)(uint8_t *); static FrameFn o_frame; static uint8_t **s_blocks; // -> what holds the packs of the characters
volatile bool g_player_ok; static std::mutex s_mtx; static std::set<uint64_t> s_pending; // packs about to be loaded again
std::set<uint64_t> player_queue() { std::lock_guard<std::mutex> lk(s_mtx); return s_pending; }

static const uint8_t SIG_FRAME[] = { 0x4c,0x8b,0xb1,0x80,0,0,0,0x48,0x8b,0xf1,0x48,0x89,0x44,0x24,0x68,0x48,0x89,0x4d,0xb0,0xe8 }; // 0x2f into the function
static const uint8_t HEAD[16] = { 0x40,0x55,0x53,0x56,0x41,0x55,0x41,0x56,0x48,0x8d,0xac,0x24,0x40,0xff,0xff,0xff };             // its first 6 instructions
static const uint8_t TEST[] = { 0x41,0x8b,0x8e,0x84,1,0,0,0x85,0xc8,0x74,0x0e,0xf7,0xd0,0x40,0xb7,1,0x23,0xc1,0x41,0x89,0x86,0x84,1,0,0,0x43,0x0f,0xb6,0x0c,7 }; // checks the bit, then the state
static const uint8_t LIST[] = { 0x44,0x3b,0xa6,0x34,2,0,0,0x4c,0x8b,0x86,0xb0,0,0,0 };                                           // where the states are
static const uint8_t FORGET[] = { 0x48,0x8b,0x41,0x10,0x8b,0xca,0x83,0xbc,0x88,0x7c,1,0,0,1 };                                    // the function that lets go of the packs
static const uint8_t SIG_INFO[] = { 0x4b,0x89,0xbc,0xe5,0,0x11,0,0 }, INFO[] = { 0x48,0x8d,0xbb,0xf0,0,0,0 };                     // where a character's packs are

template <class T> static bool get(const void *p, T *to) { if ((uintptr_t)p < 0x10000 || IsBadReadPtr(p, sizeof(T))) return false; memcpy(to, p, sizeof(T)); return true; }
enum { NONE, READY = 3, LEAVING = 4, SLOTS = 13, MAX = 8 };
#define NAME ((1ull << 51) - 1) // a path without its type
// The packs of character i, as the game keeps them: 13 paths, then a flag for each, then type, outfit, camo...
static uint8_t *packs_of(uint8_t *wrap, uint32_t i)
{
    uint8_t *c = nullptr, *info = nullptr; uint32_t self = 0, a = 0, b = 0; if (!get(wrap + 0x10, &c) || !c || !get(wrap + 0x18, &self)) return nullptr;
    uint32_t k = i == self ? 0 : i < self ? i + 1 : i; // the player's own come first
    if (!get(c + 0x168, &a) || !get(c + 0x16c, &b) || k >= a + b || k >= 16 || !get(c + 0x1100 + k * 8, &info) || !info || IsBadReadPtr(info - 0xf0, 0x100)) return nullptr;
    return info - 0xf0;
}
struct Char { std::set<uint64_t> held; LONG tried = -1; DWORD asked = 0; bool dress = false; int tries = 0, st = -1, rescued = 0; DWORD since = 0, full = 0; bool ours = false, arm = false; std::vector<uint64_t> want; uint8_t look[3] = {}; };
static Char s_char[MAX];
static bool stale(const Index &x, uint64_t h) { std::string was, is; if (!loaded_get(h, was)) return false; is = x.source(h); return was != is && was != "!" + is; }
static std::string rel_of(uint64_t h) { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) for (auto &f : m->files) if (f.hash == h) return f.rel; char b[24]; snprintf(b, sizeof b, "%016llx", (unsigned long long)h); return b; }
static void look(uint8_t *me)
{
    static DWORD last, changed; static LONG gen = -1; DWORD now = GetTickCount();
    if (gen != g_index_gen) { gen = g_index_gen; changed = now; }
    if (now - last < 100) return;
    last = now; uint8_t *wrap = *s_blocks, *state = nullptr, *vars = nullptr; uint32_t n = 0;
    if (!wrap || !get(me + 0x228, &n) || !get(me + 0xb0, &state) || !get(me + 0x80, &vars) || !state || !vars) return;
    auto x = mods_index(); std::set<uint64_t> pending; uint32_t *flags = (uint32_t *)(vars + 0x184);
    static DWORD picked; static int want_was[10]; int w[10] = {}; w[8] = g_set.hat; for (int i = 0; i < 4; i++) { w[i] = g_set.look[i]; w[i + 4] = g_set.look_camo[i]; }
    w[9] = want_was[9]; if (memcmp(w, want_was, sizeof w)) { memcpy(want_was, w, sizeof w); picked = now; for (auto &c : s_char) c.tries = 0; } // let the choice settle
    bool waiting = false, held_arm = false, marked = false, loading = false; static DWORD calm; static uint8_t *before;
    if (before != me) { before = me; for (auto &c : s_char) c.st = -1; } // a new player, for example in another mission
    for (uint32_t i = 0; i < n && i < MAX; i++) { uint8_t st; if (get(state + i, &st)) { loading |= st == 1 || st == LEAVING; marked |= (st == 1 || st == LEAVING) && (look_shown(i) || s_char[i].dress || (g_set.avatar > 0 && look_is_played(i))); } }
    if (!loading) gear_commit(); w[9] = (int)gear_gen(); if (w[9] != want_was[9]) { want_was[9] = w[9]; picked = now - 250; /* it took a while to make, that is enough */ for (auto &c : s_char) c.tries = 0; }
    bool all = true, arm = false; // two characters change together, or one of them waits for ever for a body that the other had
    for (uint32_t i = 0; n > 1 && i < n && i < MAX; i++) { uint8_t st = 0; all &= get(state + i, &st) && (!st || (st == READY && s_char[i].st == st && now - s_char[i].since >= 500 && !s_char[i].asked)); arm |= look_arm_held(vars, i); }
    if (loading || !calm) calm = now;
    if (marked) look_mark(true); else if (now - calm > 2000) look_mark(false);
    for (uint32_t i = 0; i < n && i < MAX; i++) {
        Char &c = s_char[i]; uint8_t st = 0; if (!get(state + i, &st)) return;
        waiting |= c.dress;
        if (st != c.st) { c.st = st; c.since = now; c.full = 0; if (st == READY) c.rescued = 0; }
        if (c.asked || look_shown(i)) c.ours = true; else if (st == READY) c.ours = false;
        // The safeguard. In state 1 the game waits for the packs and then builds the model. If that goes on
        // and on, something does not fit: it is taken apart and loaded again as the selected outfit.
        // Another character can be what it waits for, so the look of any of them counts.
        int by = -1; if (st == 1) { if (look_shown(i)) by = i; else for (uint32_t k = 0; k < n && k < MAX && by < 0; k++) if (look_shown(k)) by = k; }
        if (st == 1 && (c.ours || by >= 0) && c.rescued < 3) {
            if (!look_loaded(i)) c.full = 0; else if (!c.full) c.full = now;
            if (((c.full && now - c.full > 5000) || now - c.since > 25000) && !IsBadWritePtr(flags, 4)) {
                put("! player: character %u is stuck (%s), loading it again", i, c.full ? "its packs are in" : "its packs do not come in"); c.rescued++;
                if (look_wears_new(i) && gear_give_up()) feed("! Your avatar didn't load with that gear, so it's off now"); else if (int r = look_give_up(by >= 0 ? by : i)) { if (r >= 2) { c.rescued--; feed(r == 3 ? "! Skull Face didn't load, trying him without his hat" : "! Skull Face didn't load, trying him with a stiff coat"); } else feed("! That look didn't load, going back to the selected outfit"); } else feed("! The character didn't load, trying again");
                for (uint32_t k = 0; k < n && k < MAX; k++) { uint8_t ks = 0; if (k != i && look_shown(k) && get(state + k, &ks) && ks == READY) { Char &o = s_char[k]; o.asked = now; o.dress = true; o.want.clear(); InterlockedOr((volatile LONG *)flags, 1l << k); } } // they can share packs
                state[i] = READY; c.st = -1; c.asked = now; c.dress = true; c.want.clear(); InterlockedOr((volatile LONG *)flags, 1l << i); continue;
            }
        }
        if (st != READY) { // on its way
            if (c.asked) { if (now - c.asked > 20000) { put("player: character %u is not back after 20 s (state %d)", i, st); c.asked = 0; c.dress = false; } else pending.insert(c.want.begin(), c.want.end()); }
            continue;
        }
        if (c.asked) { // it is back
            uint32_t bits = 0; if (get(vars + 0x184, &bits) && bits >> i & 1) { pending.insert(c.want.begin(), c.want.end()); continue; } // not noticed yet, for example in a menu
            if (now - c.asked < 200) { pending.insert(c.want.begin(), c.want.end()); continue; }
            if (c.dress) { DWORD was = c.asked; c.dress = false; c.asked = 0; bool more = false; for (auto &o : s_char) more |= o.dress; if (!more) feed("Look changed (%.1f s)", (now - was) / 1000.0); continue; }
            int left = 0; for (uint64_t h : c.want) left += stale(*x, h);
            if (left) feed("! The character was loaded again, but %d of its packs did not change", left); else feed("Character model changed (%.1f s)", (now - c.asked) / 1000.0);
            c.asked = 0;
        }
        uint8_t *p = packs_of(wrap, i); if (!p) continue;
        std::set<uint64_t> held; std::vector<uint64_t> want;
        for (int k = 0; k < SLOTS; k++) { uint64_t h; memcpy(&h, p + k * 8, 8); if (!(h & NAME)) continue; for (uint64_t t : g_pack_type) held.insert((h & NAME) | t << 51); }
        if (held != c.held || memcmp(c.look, p + 0xf0, 3)) { // another outfit
            for (uint64_t h : c.held) if (!held.count(h)) loaded_forget_pack(h); // the next time it is needed, it is read again
            memcpy(c.look, p + 0xf0, 3); c.held = held; put("player: character %u is type %d, outfit %d, camo %d", i, c.look[0], c.look[1], c.look[2]);
            for (uint64_t h : held) { std::string was; if (loaded_get(h, was) && !was.empty()) put("    %s  <  %s", rel_of(h).c_str(), was.c_str()); }
        }
        if (!look_differs(i, p + 0xf0)) { c.tries = 0; c.arm = false; if (now - c.since > 1000 && look_wears_new(i)) gear_proven(); }
        else if (c.tries < 3) { // another look was chosen, or could not be shown before
            waiting = true; if (now - picked < 250 || now - c.since < 500 || (loading && now - picked < 10000) || !all || IsBadWritePtr(flags, 4)) continue; // one at a time
            if (arm || look_arm_held(vars, i)) { if (!c.arm) feed("Put the bionic arm away, then the look changes"); c.arm = held_arm = true; continue; } // its move would never end on another model
            c.arm = false;
            c.tries++; c.asked = now; c.dress = true; c.want.clear(); put("player: character %u gets another look (%d)", i, c.tries); feed("Changing the character's look"); InterlockedOr((volatile LONG *)flags, 1l << i); continue;
        }
        if (!g_set.live_models || c.tried == gen) continue;
        for (uint64_t h : held) if (stale(*x, h)) want.push_back(h);
        if (want.empty()) continue;
        if (look_arm_held(vars, i)) continue;
        pending.insert(want.begin(), want.end()); if (now - changed < 300) continue; // several mods may be changing at once
        if (IsBadWritePtr(flags, 4)) continue;
        c.tried = gen; c.asked = now; c.want = want; for (uint64_t h : want) put("player: %s has to change", rel_of(h).c_str());
        feed("Loading the character's model again"); InterlockedOr((volatile LONG *)flags, 1l << i);
    }
    g_look_waiting = waiting; g_look_arm = held_arm; std::lock_guard<std::mutex> lk(s_mtx); s_pending.swap(pending);
}
// For cipher.log: what the player's character and its weapons are up to, every two seconds if it changed. A
// loading screen that never ends shows here as what it was waiting with.
static volatile DWORD s_beat; volatile LONG g_opens; static std::mutex s_say; static std::string s_state;
static void status(uint8_t *me)
{
    static DWORD last; DWORD now = s_beat = GetTickCount(); if (!now) s_beat = now = 1; if (now - last < 2000) return; last = now;
    uint8_t *vars = nullptr, *state = nullptr, *equip = nullptr, *eq = nullptr, *tab = nullptr, *c = nullptr, *w = *s_blocks; uint32_t self = 0, n = 0, a = 0, b = 0, d = 0, x = 0, y = 0;
    if (!get(me + 0x80, &vars) || !vars || !get(me + 0xb0, &state) || !state || !get(me + 0x228, &n) || !get(me + 0x234, &self) || self > 15) return;
    get(me + 0x224, &a); get(me + 0x27c, &b); get(me + 0x284, &d); get(vars + 0x180, &x); get(vars + 0x184, &y); std::string s; char t[96];
    snprintf(t, sizeof t, "me %u of %u, states", self, n); s = t; for (uint32_t i = 0; i < n && i < 4; i++) { uint8_t st = 0; get(state + i, &st); snprintf(t, sizeof t, " %d", st); s += t; }
    if (w && get(w + 0x10, &c) && c) { s += ", packs"; for (int k = 0; k < 2; k++) { int q = -1, f = -1; get(c + 0x17c + k * 4, &q); get(c + 0x10c0 + k * 4, &f); snprintf(t, sizeof t, " %d/%d", q, f); s += t; } }
    snprintf(t, sizeof t, ", flags %x %x %x, wants %x %x", a & ~0x10000u, b, d, x, y); s += t;
    if (get(vars + 0xc0, &eq) && eq) { uint16_t e[6] = {}; uint8_t h = 0; get(eq + self * 0x3a + 0x36, &h); for (int k = 0; k < 6; k++) get(eq + self * 0x3a + k * 2, &e[k]); snprintf(t, sizeof t, ", carries %x %x %x %x %x %x, in hand %d", e[0], e[1], e[2], e[3], e[4], e[5], h & 15); s += t; }
    if (get(me + 0xe8, &equip) && equip && get(equip + 8, &tab) && tab) { uint32_t per = 0; uint8_t *ob = nullptr; if (get(tab + 0xc, &per) && per < 64 && get(tab + 0x40, &ob) && ob) { s += ", there"; for (uint32_t k = 0; k < 7 && k < per; k++) { uint32_t v = 0; get(ob + (per * self + k) * 4, &v); snprintf(t, sizeof t, " %x", v); s += t; } } }
    uint8_t *who = nullptr, *all = nullptr, *mv = nullptr, *ids = nullptr, *body = nullptr; uint16_t id = 0; uint8_t slot = 0xff, m = 0xff; uint32_t first = 0;
    if (get(me + 0x90, &ids) && get(ids + self * 2, &id) && get(me + 0x98, &who) && get(who + self, &slot) && slot != 0xff && get(me + 0x398, &all) && get(all + slot * 0x6a8 + 0x78, &body) && get(body + 8, &first) && get(body + 0x2d8, &mv) && get(mv + (id - first), &m)) { snprintf(t, sizeof t, ", move %x", m); s += t; }
    static int lines; bool same; { std::lock_guard<std::mutex> lk(s_say); same = s == s_state; s_state = s; } if (!same && lines < 1500) { lines++; put("status: %s", s.c_str()); }
}
static volatile int s_self, s_move; int player_move() { return s_move; } static volatile DWORD s_calm;
static int move_of(uint8_t *me) // which movement it is in
{
    uint8_t *who = nullptr, *all = nullptr, *mv = nullptr, *ids = nullptr, *body = nullptr; uint16_t id = 0; uint8_t slot = 0xff, m = 0xff; uint32_t first = 0, self = 0;
    return get(me + 0x234, &self) && self < 16 && get(me + 0x90, &ids) && get(ids + self * 2, &id) && get(me + 0x98, &who) && get(who + self, &slot) && slot != 0xff && get(me + 0x398, &all) && get(all + slot * 0x6a8 + 0x78, &body) && get(body + 8, &first) && get(body + 0x2d8, &mv) && get(mv + (id - first), &m) ? m : -1;
}
static void self(uint8_t *me) { if (g_dress) s_move = move_of(me); uint8_t *vars = nullptr, *state = nullptr, st = 0; uint32_t i = 0; int r = 0; if (get(me + 0x80, &vars) && vars && get(me + 0xb0, &state) && state && get(me + 0x234, &i) && i < 16 && get(state + i, &st)) r = st != READY ? 2 : look_arm_held(vars, i) ? 3 : 1; s_self = r;
    uint32_t n = 0, d = 0, step = 1; bool calm = r == 1 && get(me + 0x228, &n) && get(me + 0x284, &d) && d & 1 && get(me + 0x278, &step) && !step; for (uint32_t k = 0; calm && k < n && k < MAX; k++) calm = get(state + k, &st) && st == READY;
    if (!calm) s_calm = 0; else if (!s_calm) s_calm = mark(GetTickCount()); }
bool player_settled() { DWORD c = s_calm; return player_state() == 1 && c && GetTickCount() - c > 100; }
int player_state() { return !s_beat || GetTickCount() - s_beat > 500 ? 0 : s_self; }
bool player_updated() { return !g_player_ok || (s_beat && GetTickCount() - s_beat < 500); } // is there a character that the game works on?
void player_pulse() // on the thread that draws: says so when the game stops updating the player, and that it goes on again
{
    gear_poll(); static DWORD said; static bool gone; static LONG opens; DWORD now = GetTickCount(), b = s_beat; if (!b) return;
    if (gone && now - b < 1000) { gone = false; put("status: the player is updated again"); }
    if (!gone && now - b > 5000) { gone = true; put("status: the game stopped updating the player"); }
    if (now - said < 10000) return;
    said = now; LONG o = g_opens; std::string s; { std::lock_guard<std::mutex> lk(s_say); s = s_state; } static std::string was; static int still;
    if (o == opens && s == was && !gone) still++; else { if (still > 2) put("status: nothing changed for %d s", still * 10); still = 0; }
    if (gone && o != opens) put("status: %ld files opened meanwhile", (long)(o - opens)); 
    opens = o; was = s;
}
// In the avatar editor, the weapons come and go with the model. The game keeps them while the model is loaded again, so they would hang in the air.
// This is what Player.SetVisibilityToEquip ends in, but right after the game's update and not whenever a script runs, so it is the same picture
static uint8_t *s_exe;
static void weapons(uint8_t *me) // in the sortie preparation too, where they would hang in the air as well, and where hidden ones are hidden
{
    static bool was_there; const bool there = gear_sortie_any(); if (!g_dress && !there && !was_there) return; const bool leave = was_there && !there && !g_dress; was_there = there; uint8_t *state = nullptr, *all = nullptr, *c = nullptr, *t = nullptr, *u = nullptr, st = 0, slot = 0xff; void **vt = nullptr; uint32_t i = 0; if (!get(me + 0x234, &i) || i >= 16 || !get(me + 0xb0, &state) || !state || !get(state + i, &st)) return;
    static DWORD gone; if (st != READY) gone = GetTickCount() | 1; else if (gone && (int)(GetTickCount() - gone) > 150) gone = 0; const int want = g_dress ? gear_arms(st == READY) : leave ? 1 : !gone && !(there && gear_flipped(250)); if (want < 0) return; static DWORD away; if (!want) away = GetTickCount() | 1; if (!g_dress && !leave && want && !g_set.hide_back && !g_set.hide_hip && !(away && (int)(GetTickCount() - away) < 1000)) return; /* nothing to hide, so the game decides */ if (!get(me + 0xe8, &c) || !c || !get(c, &vt)) return;
    static const uint8_t IS[] = { 0x48,0x83,0xec,0x08,0x4d,0x8b,0xd9,0x4c,0x8b,0x49,0x18 }; static void **is = nullptr; static int said; if (is != vt) { if (IsBadReadPtr(vt + 0x32, 8) || IsBadReadPtr(vt[0x32], sizeof IS) || memcmp(vt[0x32], IS, sizeof IS)) { if (said++ < 3) put("! editor: the weapons can't be hidden while the avatar is loaded (%llx)", (unsigned long long)((uint8_t *)vt - s_exe)); return; } is = vt; }
    if (!get(c + 0x18, &all) || !all || !get(all + 0x78, &t) || !get(t + i, &slot) || slot == 0xff || !get(all + 0x50, &t) || !get(t + slot * 8, &u) || !u || !get(u + 0x78, &u) || !u || !get(u + 0x240, &u) || !u || !get(u + 8, &u) || !u) return;
    struct { uint64_t name; uint8_t kind, which, on, pad[5]; } say = { 0xb764bcef1e7ull, 2, 0, 0, {} }; for (int k = 0; k < 2; k++) { say.which = (uint8_t)(1 << k); say.on = want && (leave || !(k ? g_set.hide_back : g_set.hide_hip)); int r = 0; ((int *(*)(void *, int *, uint32_t, const void *))vt[0x32])(c, &r, i, &say); }
    static int was = -1, n; if (want != was) { was = want; if (n++ < 40) put("weapons: %s, state %d", want ? "back with the avatar" : "away with the avatar", st); }
}
// In the sortie preparation the player sleeps, and the game only wakes it up for two seconds when another uniform is selected. Asleep, a model isn't loaded, and one that is ready
// isn't shown. So it is woken up in the same way here, for all of the game's update and not only for this part of it, and is put to sleep again two seconds after it is back
static void awake(uint8_t *me)
{
    uint32_t *f = (uint32_t *)(me + 0x284); static bool ours; static DWORD last; static int said; const DWORD now = GetTickCount(); bool wants = false; for (auto &c : s_char) wants |= c.dress || c.asked || (c.st >= 0 && c.st != READY && c.st != NONE); if (wants || gear_flipped(600)) last = now;
    if (IsBadWritePtr(f, 4)) return; if (!gear_sortie()) { ours = false; return; } // it is over, or another page: the game knows what it wants there
    if (gear_flipped(20000) && now - last < 2000) { if (*f & 0x80) { *f &= ~0x80u; ours = true; if (said++ < 20) put("sortie: the character is woken up"); } } else if (ours) { ours = false; if (!wants) { *f |= 0x80; if (said++ < 20) put("sortie: the character sleeps again"); } }
}
static void h_frame(uint8_t *me) { look_me(me); look_faces(); look(me); effect_frame(me); self(me); status(me); lips_frame(); awake(me); o_frame(me); weapons(me); gear_sortie_poll(); menu_texts(); }
void player_start(uint8_t *base)
{
    s_exe = base;
    uint8_t *m = nullptr, *f = nullptr, *info = nullptr, *t; int32_t d; DWORD old, tmp; int a = scan_one(base, SIG_FRAME, sizeof SIG_FRAME, &m), b = scan_one(base, SIG_INFO, sizeof SIG_INFO, &info), ok = 0;
    if (a == 1 && b == 1) {
        f = m - 0x2f; ok = !memcmp(f, HEAD, 16) && !memcmp(m - 7, "\x48\x8b\x05", 3) && !memcmp(m + 0x1d0, TEST, sizeof TEST) && !memcmp(m + 0x8a, LIST, sizeof LIST) && m[0x249] == 0xe8 && !memcmp(info - 0xc5, INFO, sizeof INFO);
        if (ok) { memcpy(&d, m + 0x24a, 4); ok = !memcmp(m + 0x24e + d + 0x18, FORGET, sizeof FORGET); }
    }
    if (!ok || !(t = (uint8_t *)VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))) { put("! live character models are not available (%d %d %d)", a, b, ok); return; }
    memcpy(&d, m - 4, 4); s_blocks = (uint8_t **)(m + d);
    auto jump = [](uint8_t *at, const void *to) { static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 }; memcpy(at, j, 6); memcpy(at + 6, &to, 8); };
    memcpy(t, f, 16); jump(t + 16, f + 16); o_frame = (FrameFn)t;
    if (!VirtualProtect(f, 14, PAGE_EXECUTE_READWRITE, &old)) return;
    jump(f, (void *)h_frame); VirtualProtect(f, 14, old, &tmp); FlushInstructionCache(GetCurrentProcess(), f, 14); g_player_ok = true; put("live character models ready"); look_start(m, s_blocks);
}
