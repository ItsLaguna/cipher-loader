// The metals among the colours of Metal Gear Online are no textures, but kinds of surface: a model says which of 256 it has, and a small picture
// (with a list next to it) says how light behaves on each. That game has some that this one doesn't. When the game loads its picture and its list,
// they get those as well, in places that nothing uses, and the gear gets the numbers of these places.
#include "common.h"
#include "ftex.h"
#include <zlib.h>
#include <algorithm>
typedef std::vector<uint8_t> Bytes; typedef std::map<uint64_t, Bytes> Pics;
#define PATH 0x7ffffffffffffull
static const char DIR[] = "/Assets/fox/effect/gr_pic/", PICTURE[] = "materials_alp_rgba32_nomip_nrt.ftex", LIST[] = "material_params.fmtt"; enum { ALL = 256, ONE = 32 };
static const uint8_t WANTED[] = { 64, 65, 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 91, 92 };
static uint64_t (*s_hash)(const char *); static uint64_t s_pic, s_list; static std::mutex s_mtx; static bool s_built; static Pics s_new; static int s_number[ALL]; static volatile LONG s_taken;
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static bool read_one(Pics &to, uint64_t h, bool mgo) { size_t n = 0; uint8_t *b = nullptr; if (mgo) { b = mgo_read(h, &n); if (!b) b = mgo_big(h, &n); } if (!b) b = game_read(h, &n); if (!b) return false; to[h].assign(b, b + n); free(b); return true; } // some of what both games use is only in this one
static void read_pic(Pics &to, uint64_t name, bool mgo) // with the piece that has its pixels
{
    FtexInfo t; if (!read_one(to, name, mgo)) return; const Bytes &b = to[name]; if (!ftex_info(b.data(), b.size(), &t)) return; const int k = ftex_part(b.data(), 0); if (k > 0 && k < 7) read_one(to, (name & PATH) | g_tex_type[k] << 51, mgo);
}
static Bytes pixels(const Pics &p, uint64_t name, FtexInfo *t)
{
    const auto b = p.find(name); if (b == p.end() || !ftex_info(b->second.data(), b->second.size(), t) || t->format || t->cube || t->depth > 1) return {}; const int k = ftex_part(b->second.data(), 0); if (k > 6) return {};
    const auto f = k ? p.find((name & PATH) | g_tex_type[k] << 51) : b; if (f == p.end()) return {}; uint32_t n = 0; uint8_t *d = ftex_mip(b->second.data(), b->second.size(), 0, f->second.data(), f->second.size(), &n); if (!d) return {}; Bytes r(d, d + n); free(d); if (r.size() != (size_t)t->width * t->height * 4) r.clear(); return r;
}
static bool put_back(Pics &p, uint64_t name, const Bytes &px) // in the same number of pieces as before, packed again
{
    Bytes &b = p[name]; const int k = ftex_part(b.data(), 0); Bytes &f = k ? p[(name & PATH) | g_tex_type[k] << 51] : b; uint8_t *m = &b[64]; const uint32_t at = u32(m), count = m[14] | m[15] << 8; Bytes table, data; size_t from = 0;
    if (!count) { if (at + px.size() > f.size()) return false; memcpy(&f[at], px.data(), px.size()); return true; } if (!k && (b[16] != 1 || at < 80)) return false; // other sizes would be behind it
    for (uint32_t i = 0; i < count; i++) {
        if (at + i * 8 + 8 > f.size()) return false; const uint8_t *c = &f[at + i * 8]; uint32_t plain = c[2] | c[3] << 8; if (!plain) plain = 0x10000; if (from + plain > px.size()) return false;
        uLongf n = compressBound(plain); Bytes z(n); const bool packed = compress2(z.data(), &n, &px[from], plain, 9) == Z_OK && n < plain && n < 0x10000; if (packed) z.resize(n); else z.assign(&px[from], &px[from] + plain);
        const uint16_t size[2] = { (uint16_t)z.size(), (uint16_t)plain }; const uint32_t to = (uint32_t)(count * 8 + data.size()) | (packed ? 0 : 0x80000000u); table.insert(table.end(), (const uint8_t *)size, (const uint8_t *)size + 4); table.insert(table.end(), (const uint8_t *)&to, (const uint8_t *)&to + 4); data.insert(data.end(), z.begin(), z.end()); while (data.size() % 8) data.push_back(0); from += plain;
    }
    if (from != px.size()) return false; f.resize(at); /* m is gone from here on */ f.insert(f.end(), table.begin(), table.end()); f.insert(f.end(), data.begin(), data.end()); const uint32_t all = (uint32_t)(table.size() + data.size()); memcpy(&b[72], &all, 4); return true;
}
static void build(bool say) // s_mtx held. Right after the start, some of the game's files can't be read yet. Then it is tried again the next time
{
    if (s_built) return; for (int i = 0; i < ALL; i++) s_number[i] = i; const DWORD t0 = GetTickCount();
    const uint64_t mp = s_hash((std::string(DIR) + PICTURE).c_str()), ml = s_hash((std::string(DIR) + LIST).c_str()); Pics ours, theirs; read_pic(theirs, mp, true); read_one(theirs, ml, true); if (theirs.empty()) { s_built = true; return; } read_pic(ours, s_pic, false); read_one(ours, s_list, false);
    FtexInfo a, b; Bytes x = pixels(ours, s_pic, &a), y = pixels(theirs, mp, &b); Bytes &lx = ours[s_list], &ly = theirs[ml];
    const bool early = x.empty() || lx.empty(); if (early && !say) return; s_built = !early;
    if (x.empty() || y.empty() || a.width != b.width || a.height != b.height || (a.width != ALL && a.height != ALL) || lx.size() != ALL * ONE || ly.size() != ALL * ONE) { static bool said; if (!said || !early) put("! surfaces: not as expected (%u and %u bytes, lists of %u and %u)", (unsigned)x.size(), (unsigned)y.size(), (unsigned)lx.size(), (unsigned)ly.size()); said = true; return; }
    const bool across = a.width == ALL; const int deep = across ? a.height : a.width; auto cell = [&](Bytes &p, int i, int k) { return &p[(across ? k * a.width + i : i * a.width + k) * 4]; };
    auto key = [&](Bytes &p, Bytes &l, int i) { std::string s((const char *)&l[i * ONE], ONE); for (int k = 0; k < deep; k++) s.append((const char *)cell(p, i, k), 4); return s; };
    std::map<std::string, int> seen; for (int i = 0; i < ALL; i++) seen[key(x, lx, i)]++; std::string empty; int most = 0; for (auto &s : seen) if (s.second > most) { most = s.second; empty = s.first; }
    std::string differ; int nd = 0; for (int i = 0; i < ALL; i++) if (key(x, lx, i) != key(y, ly, i)) { nd++; differ += " " + std::to_string(i); } std::vector<int> open; for (int i = ALL - 1; i >= 0; i--) if (most >= 8 && key(x, lx, i) == empty) open.push_back(i);
    put("surfaces: %d x %d, %d of this game's 256 are free, %d are another one in Metal Gear Online:%s", a.width, a.height, (int)open.size(), nd, differ.substr(0, 1000).c_str()); int done = 0; std::string where; std::set<int> used;
    for (uint8_t w : WANTED) { const std::string k = key(y, ly, w); if (key(x, lx, w) == k) { where += " " + std::to_string(w) + " is there"; continue; } int to = -1; for (int i : open) if (i == w) to = i; for (size_t i = 0; to < 0 && i < open.size(); i++) if (!used.count(open[i]) && std::find(WANTED, std::end(WANTED), open[i]) == std::end(WANTED)) to = open[i];
        if (to < 0) { where += " " + std::to_string(w) + " has no place"; continue; } used.insert(to); s_number[w] = to; memcpy(&lx[to * ONE], &ly[w * ONE], ONE); for (int n = 0; n < deep; n++) memcpy(cell(x, to, n), cell(y, w, n), 4); where += " " + std::to_string(w) + ">" + std::to_string(to); done++; }
    if (done && !put_back(ours, s_pic, x)) { put("! surfaces: the picture could not be put together"); for (int i = 0; i < ALL; i++) s_number[i] = i; return; }
    if (done) s_new.swap(ours); put("surfaces: %d added,%s, %lu ms", done, where.c_str(), GetTickCount() - t0);
}
void surface_start(uint64_t (*hash)(const char *)) { s_hash = hash; s_pic = hash((std::string(DIR) + "steam/" + PICTURE).c_str()); s_list = hash((std::string(DIR) + "steam/" + LIST).c_str()); }
bool surface_file(uint64_t h, Bytes *to) // is it one of those two? Not asked for what Cipher reads itself
{
    if (!s_hash || (h != s_list && (h & PATH) != (s_pic & PATH))) return false; std::lock_guard<std::mutex> lk(s_mtx); build(true); const auto f = s_new.find(h); if (f == s_new.end()) return false; *to = f->second; if (InterlockedIncrement(&s_taken) < 9) put("surfaces: the game gets %016llx, %u bytes", (unsigned long long)h, (unsigned)to->size()); return true;
}
int surface_number(int n) // the gear is read on a thread of its own, so it can wait for the game's files. Not for ever, the avatar waits for the gear
{
    if (!s_hash || n < 0 || n >= ALL) return n; static volatile LONG waited; for (;;) { { std::lock_guard<std::mutex> lk(s_mtx); build(waited >= 7000); if (s_built || waited >= 7000) return s_number[n]; } Sleep(50); InterlockedExchangeAdd(&waited, 50); }
}
