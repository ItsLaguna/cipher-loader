// A few sounds of Metal Gear Online, for the gadgets. Its packages with sounds are large, and this game has some with the same names. So a small one is made
// here, out of the player's copy: the events that are wanted, what they play, the recordings, and what says how loud they are and how far they are heard. It
// is given to the game's sound engine directly from memory, which can do that by itself. No file of the game is changed.
#include "common.h"
#include "bank.h"
#include <map>
#include <set>
#include <algorithm>
typedef std::vector<uint8_t> Bytes;
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static void w32(Bytes &b, uint32_t v) { const uint8_t *p = (const uint8_t *)&v; b.insert(b.end(), p, p + 4); }
uint32_t bank_name(const std::string &s) { uint32_t h = 0x811c9dc5; for (char c : s) h = (h * 0x1000193) ^ (uint8_t)tolower((unsigned char)c); return h; }
static uint32_t own(uint32_t id) { char t[32]; snprintf(t, sizeof t, "cipher_g_%08x", id); return bank_name(t); } // the game may have the same number for something else
namespace {
struct Thing { uint8_t type; uint32_t id; const uint8_t *d; uint32_t n; };
struct Piece { const uint8_t *d; uint32_t n; };
struct Bank { std::string name; uint32_t id = 0; const uint8_t *head = nullptr; uint32_t nhead = 0; std::vector<Thing> all; std::map<uint32_t, int> at; std::map<uint32_t, Piece> media; };
}
enum { SOUND = 2, ACTION = 3, EVENT = 4, LIST = 5, SWITCH = 6, MIXER = 7, LAYERS = 9 };
static bool is_node(int t) { return t == SOUND || t == LIST || t == SWITCH || t == MIXER || t == LAYERS; }
static bool streamed(const Thing &t) { return u32(t.d + 4) == 1; } // then there is no place in the package
static bool recorded(const Thing &t) { return (u32(t.d) & 15) == 1; } // the other kind is made while it plays, such as the silence between two sounds of a list
static size_t parent_at(const Thing &t) // where it says what it belongs to. In front of that is the bus. 0: it is made in another way
{
    size_t p = 0; if (t.type == SOUND) { if (t.n < 32 || u32(t.d + 4) > 2) return 0; const uint32_t kind = u32(t.d) & 15; if (kind != 1 && kind != 2) return 0; p = streamed(t) ? 17 : 25; if (kind == 2) { const uint32_t more = u32(t.d + p); if (more > t.n) return 0; p += 4 + more; } } else if (!is_node(t.type)) return 0;
    if (p + 10 > t.n) return 0; const uint8_t fx = t.d[p + 1]; if (fx > 4) return 0; p += 2 + (fx ? 1 + fx * 7 : 0) + 4; return p + 4 <= t.n ? p : 0;
}
static bool read(const Bytes &f, Bank &b)
{
    if (f.size() < 48 || memcmp(&f[0], "SBPL", 4)) return false; const uint8_t *k = nullptr, *st = nullptr; uint32_t nk = 0, ns = 0;
    for (int i = 0; i < 3; i++) { const uint8_t *e = &f[8 + i * 12]; const uint32_t at = u32(e + 4), n = u32(e + 8); const bool bnk = !memcmp(e, "bnk", 4), stp = !memcmp(e, "stp", 4); if (!bnk && !stp) { if (memcmp(e, "sab", 4)) break; continue; } if (at > f.size() || n > f.size() - at) return false; (bnk ? k : st) = &f[0] + at; (bnk ? nk : ns) = n; }
    if (!k) return false; const uint8_t *items = nullptr, *index = nullptr, *data = nullptr; uint32_t ni = 0, nx = 0, nd = 0;
    for (size_t p = 0; p + 8 <= nk;) { const uint32_t s = u32(k + p + 4); const uint8_t *d = k + p + 8; if (s > nk - p - 8) break; if (!memcmp(k + p, "BKHD", 4)) b.head = d, b.nhead = s; if (!memcmp(k + p, "HIRC", 4)) items = d, ni = s; if (!memcmp(k + p, "DIDX", 4)) index = d, nx = s; if (!memcmp(k + p, "DATA", 4)) data = d, nd = s; p += 8 + (size_t)s; }
    if (!b.head || b.nhead < 8 || u32(b.head) != 88) return false; b.id = u32(b.head + 4);
    if (items && ni >= 4) for (uint32_t p = 4, c = u32(items); c && p + 9 <= ni; c--) { const uint32_t s = u32(items + p + 1); if (s < 4 || s > ni - p - 5) return false; b.at[u32(items + p + 5)] = (int)b.all.size(); b.all.push_back({ items[p], u32(items + p + 5), items + p + 9, s - 4 }); p += 5 + s; }
    for (uint32_t i = 0; i + 12 <= nx; i += 12) { const uint32_t from = u32(index + i + 4), n = u32(index + i + 8); if (from <= nd && n <= nd - from && n > 32 && !memcmp(data + from, "RIFF", 4)) b.media[u32(index + i)] = { data + from, n }; }
    if (st && ns >= 8 && !memcmp(st, "STPL", 4)) for (uint32_t i = 0, c = u32(st + 4) & 0xffff; i < c && 8 + (i + 1) * 12 <= ns; i++) { // whole recordings. What the package itself has of them is only the start
        const uint32_t snd = u32(st + 8 + i * 12 + 4); if (snd > ns || ns - snd < 32 || memcmp(st + snd, "RIFF", 4)) continue; const uint32_t n = u32(st + snd + 4) + 8; if (n <= ns - snd) b.media[u32(st + 8 + i * 12)] = { st + snd, n }; }
    return true;
}
static bool whole(const Piece &p) { return u32(p.d + 4) + 8 <= p.n; }
Bytes bank_make(const std::vector<std::pair<std::string, Bytes>> &files, const std::vector<std::pair<uint32_t, uint32_t>> &events, uint32_t bank, bool plain, std::string *say, uint32_t *found)
{
    std::vector<Bank> banks(files.size()); char t[200]; auto tell = [&](const char *x) { if (!say->empty()) *say += "; "; *say += x; }; *found = 0;
    for (size_t i = 0; i < files.size(); i++) { banks[i].name = files[i].first; if (!read(files[i].second, banks[i])) banks[i].all.clear(), banks[i].at.clear(); }
    Bytes out, waves, index; uint32_t count = 0; std::set<uint32_t> made; std::map<uint32_t, std::pair<uint32_t, uint32_t>> placed; const uint8_t *head = nullptr; uint32_t nhead = 0; std::vector<std::pair<size_t, uint32_t>> fix; // fix: where a sound says at which place its recording is
    auto put_item = [&](uint8_t type, uint32_t id, const Bytes &b) { out.push_back(type); w32(out, (uint32_t)b.size() + 4); w32(out, id); out.insert(out.end(), b.begin(), b.end()); count++; };
    auto wave = [&](Bank *b, const Thing &n) { const uint32_t src = u32(n.d + 8); const Piece *w = nullptr; auto look = [&](Bank &y) { const auto f = y.media.find(src); if (f != y.media.end() && (!w || (!whole(*w) && whole(f->second)))) w = &f->second; }; look(*b); for (auto &y : banks) look(y); return w; };
    std::vector<int> in(events.size(), -1); for (size_t e = 0; e < events.size(); e++) { for (size_t x = 0; x < banks.size() && in[e] < 0; x++) { const auto f = banks[x].at.find(events[e].first); if (f != banks[x].at.end() && banks[x].all[f->second].type == EVENT) in[e] = (int)x; } if (in[e] < 0) { snprintf(t, sizeof t, "%08x: not there", events[e].first); tell(t); } }
    for (size_t x = 0; x < banks.size(); x++) {
        Bank *b = &banks[x]; std::set<int> keep, up, acts, more; std::vector<std::pair<uint32_t, Bytes>> ends; auto node = [&](uint32_t id) { const auto f = b->at.find(id); return f != b->at.end() && is_node(b->all[f->second].type) ? f->second : -1; };
        for (size_t e = 0; e < events.size(); e++) if (in[e] == (int)x) {
            const Thing &ev = b->all[b->at[events[e].first]]; const uint32_t c = ev.n < 4 ? 0 : u32(ev.d); if (!c || c > 64 || ev.n < 4 + c * 4) { snprintf(t, sizeof t, "%08x: another kind of event", events[e].first); tell(t); continue; }
            std::set<int> mine; bool odd = false; int sounds = 0, missing = 0; std::vector<int> todo; Bytes list; uint32_t m = 0;
            for (uint32_t i = 0; i < c; i++) { const auto a = b->at.find(u32(ev.d + 4 + i * 4)); if (a == b->at.end() || b->all[a->second].type != ACTION || b->all[a->second].n < 7) { odd = true; continue; } acts.insert(a->second); w32(list, own(b->all[a->second].id)); m++; const int n = node(u32(b->all[a->second].d + 2)); if (n >= 0) todo.push_back(n); else if (b->all[a->second].d[1] == 4) missing++; }
            while (!todo.empty()) { // what it plays, and all that belongs to that
                const int i = todo.back(); todo.pop_back(); if (!mine.insert(i).second) continue; const Thing &n = b->all[i]; if (!parent_at(n)) odd = true; if (n.type == SOUND) { sounds++; if (parent_at(n) && recorded(n) && !wave(b, n)) missing++; continue; }
                for (size_t k = 0; k < b->all.size(); k++) if (const size_t p = parent_at(b->all[k]); p && u32(b->all[k].d + p) == n.id) todo.push_back((int)k); }
            keep.insert(mine.begin(), mine.end()); Bytes y; w32(y, m); y.insert(y.end(), list.begin(), list.end()); ends.push_back({ events[e].second, y }); if (!missing && !odd && m) *found |= 1u << e;
            snprintf(t, sizeof t, "%08x: %s, %d sounds%s%s", events[e].first, b->name.c_str(), sounds, missing ? ", not all of them there" : "", odd ? ", partly made in another way" : ""); tell(t);
        }
        if (ends.empty()) continue; if (!head) head = b->head, nhead = b->nhead;
        auto above = [&](int i) { for (int g = 0; g < 32; g++) { const size_t p = parent_at(b->all[i]); const int to = p ? node(u32(b->all[i].d + p)) : -1; if (to < 0) return -1; if (keep.count(to) || b->all[to].type == MIXER) return to; i = to; } return -1; }; // the next one that comes along. Of what is over it only the mixers do, for how loud it is and how far it is heard
        for (int i : std::set<int>(keep)) for (int a = above(i); a >= 0; a = above(a)) if (!keep.count(a) && !up.insert(a).second) break;
        std::map<uint32_t, uint32_t> name; for (auto s : { &keep, &up, &acts }) for (int i : *s) name[b->all[i].id] = own(b->all[i].id);
        for (auto s : { &keep, &up }) for (int i : *s) for (uint32_t p = 0; p + 4 <= b->all[i].n; p++) { const auto f = b->at.find(u32(b->all[i].d + p)); if (f != b->at.end()) if (const int k = b->all[f->second].type; k == 1 || k == 14 || k == 18 || k == 19) more.insert(f->second); } // how it gets quieter with the distance, effects
        for (size_t i = 0; i < b->all.size(); i++) {
            const Thing &n = b->all[i]; const bool k = keep.count((int)i), u = up.count((int)i), a = acts.count((int)i); if (more.count((int)i)) { if (made.insert(n.id).second) put_item(n.type, n.id, Bytes(n.d, n.d + n.n)); continue; } if (!k && !u && !a) continue;
            Bytes x(n.d, n.d + n.n); const uint32_t mine = name[n.id]; if (!made.insert(mine).second) continue;
            if (a) { if (x[1] == 4 && x.size() >= 10) memcpy(&x[x.size() - 4], &bank, 4); if (const auto f = name.find(u32(&x[2])); f != name.end()) memcpy(&x[2], &f->second, 4); put_item(n.type, mine, x); continue; }
            const size_t p = parent_at(n); if (!p) continue;
            if (n.type == MIXER) { // it ends with a list of what belongs to it
                size_t q = p + 4; for (; q + 4 <= x.size(); q++) { const uint32_t m = u32(&x[q]); if (!m || m > 20000 || (size_t)m * 4 != x.size() - q - 4) continue; bool ok = true; for (uint32_t j = 0; j < m && ok; j++) ok = b->at.count(u32(&x[q + 4 + j * 4])) != 0; if (ok) break; }
                if (q + 4 > x.size()) q = x.size() - 4; x.resize(q); Bytes l; uint32_t m = 0; for (size_t j = 0; j < b->all.size(); j++) if ((keep.count((int)j) || up.count((int)j)) && above((int)j) == (int)i) { w32(l, name[b->all[j].id]); m++; } w32(x, m); x.insert(x.end(), l.begin(), l.end()); }
            else for (size_t j = p + 4; j + 4 <= x.size(); j++) if (const auto f = name.find(u32(&x[j])); f != name.end()) { memcpy(&x[j], &f->second, 4); j += 3; } // a list says in several places what is in it
            const int to = above((int)i); const uint32_t parent = to < 0 ? 0 : name[b->all[to].id], none = 0; memcpy(&x[p], &parent, 4); if (plain) memcpy(&x[p - 4], &none, 4);
            if (n.type == SOUND && recorded(n)) { // its recording comes into the package itself
                const Piece *w = wave(b, n); const uint32_t media = own(u32(n.d + 8)), zero = 0; if (w && !placed.count(media)) { waves.resize((waves.size() + 15) & ~(size_t)15); placed[media] = { (uint32_t)waves.size(), w->n }; w32(index, media); w32(index, (uint32_t)waves.size()); w32(index, w->n); waves.insert(waves.end(), w->d, w->d + w->n); }
                if (streamed(n)) x.insert(x.begin() + 16, 8, 0); const uint32_t v[4] = { media, bank, 0, w ? w->n : 0 }; memcpy(&x[4], &zero, 4); memcpy(&x[8], v, 16); if (w) fix.push_back({ out.size() + 9 + 16, media }); }
            if (n.type != SOUND) for (size_t j = p + 4; j + 4 <= x.size(); j++) if (node(u32(&x[j])) >= 0) { snprintf(t, sizeof t, "%08x still wants %08x", n.id, u32(&x[j])); tell(t); break; } // the sound engine takes nothing at all then
            put_item(n.type, mine, x);
        }
        for (auto &e : ends) put_item(EVENT, e.first, e.second);
    }
    if (!head || !count) return Bytes(); Bytes r; auto chunk = [&](const char *n, const Bytes &b) { r.insert(r.end(), n, n + 4); w32(r, (uint32_t)b.size()); r.insert(r.end(), b.begin(), b.end()); };
    Bytes h(head, head + nhead); memcpy(&h[4], &bank, 4); chunk("BKHD", h);
    if (!index.empty()) { const uint32_t start = (uint32_t)(r.size() + 8 + index.size() + 8), at = (start + 15) & ~15u, pad = at - start; for (size_t i = 0; i < index.size(); i += 12) { const uint32_t v = u32(&index[i + 4]) + pad; memcpy(&index[i + 4], &v, 4); } for (auto &f : fix) { const uint32_t v = placed[f.second].first + at; memcpy(&out[f.first], &v, 4); } chunk("DIDX", index); Bytes w(pad); w.insert(w.end(), waves.begin(), waves.end()); chunk("DATA", w); }
    Bytes hirc; w32(hirc, count); hirc.insert(hirc.end(), out.begin(), out.end()); chunk("HIRC", hirc); return r;
}
// The sound engine takes its orders from a list, 56 bytes each: what to do (0 load), whom to tell, from where (1 memory), the number, and the package. It uses it where it lies, so it stays there.
typedef void (*DoneFn)(uint32_t, const void *, uint32_t, int32_t, void *); static volatile LONG s_state; // 1 on its way, 2 there, 3 not taken
static void done(uint32_t, const void *, uint32_t result, int32_t, void *) { put(result == 1 ? "gadgets: the sounds are loaded" : "! gadgets: the sounds were not taken (%u)", result); InterlockedExchange(&s_state, result == 1 ? 2 : 3); }
int bank_state() { return s_state; }
bool bank_load(uint8_t *base, const Bytes &b, uint32_t id) // b: ready, and never changed again
{
    static const uint8_t IS[] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xf1, 0x48, 0x83, 0xc1, 0x50 };
    uint8_t *f = base + 0x360050; static bool told; if (IsBadReadPtr(f, sizeof IS) || memcmp(f, IS, sizeof IS)) { if (!told) put("! gadgets: sounds can't be added in this version"); told = true; InterlockedExchange(&s_state, 3); return false; } void *all = *(void **)(base + 0x2b9ead0); if (!all) return false; // not started yet
    uint8_t *p = (uint8_t *)VirtualAlloc(nullptr, b.size(), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); if (!p) return false; memcpy(p, b.data(), b.size());
    struct { uint32_t what, a; DoneFn tell; void *arg; uint32_t from, c; uint32_t id; int32_t pool; const void *data; uint32_t size, e; } q = { 0, 0, done, p, 1, 0, id, -1, p, (uint32_t)b.size(), 0 }; static_assert(sizeof q == 56, ""); InterlockedExchange(&s_state, 1);
    if (((uint32_t (*)(void *, void *))(void *)f)(all, &q) == 1) return true; InterlockedExchange(&s_state, 3); put("! gadgets: the sound engine takes no more"); return false;
}
