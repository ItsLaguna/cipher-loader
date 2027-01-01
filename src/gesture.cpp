// The gestures of Metal Gear Online. Their animations are read from the copy of it that is installed next to
// the game, and handed to the game as one more pack of animations for the player, which is how it
// loads extra ones for Mother Base too. Nothing is written to disk. Infinite Heaven brings the same
// animations: with it on, those are used. Asking for the pack and playing a gesture is in world.cpp.
#include "common.h"
#include "fpk.h"
#include "gestures.h"
#include "points.h"
#include <algorithm>
#include <cmath>
#include <atomic>
#include <map>
static_assert(NGESTURES < 64, "a bit for each");
#define PATH ((1ull << 50) - 1) // a path without its type
static uint64_t (*s_hash)(const char *); static uint64_t s_pack_hash[2], s_ih; static std::vector<uint8_t> s_pack[2]; static volatile uint64_t s_have; static volatile bool s_mirror = true; static volatile int s_state = GESTURES_READING;

static uint32_t u32(const void *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t u64(const void *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static uint16_t u16(const void *p) { uint16_t v; memcpy(&v, p, 2); return v; }

// ---- the game's archives (.dat) ----
struct Dat { HANDLE h = INVALID_HANDLE_VALUE; uint32_t version = 0; int shift = 0; std::vector<uint64_t> list; ~Dat() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); } };
static const uint32_t X[4] = { 0x41441043, 0x11c22050, 0xd05608c3, 0x532c7319 };
static bool read_at(HANDLE h, uint64_t at, void *b, uint32_t n)
{
    for (uint32_t done = 0; done < n;) { OVERLAPPED o = {}; o.Offset = (DWORD)(at + done); o.OffsetHigh = (DWORD)((at + done) >> 32); DWORD w = 0; if (!ReadFile(h, (uint8_t *)b + done, n - done, &w, &o) || !w) return false; done += w; }
    return true;
}
static bool dat_open(Dat &d, const std::wstring &path)
{
    uint8_t h[32]; d.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (d.h == INVALID_HANDLE_VALUE || !read_at(d.h, 0, h, 32) || memcmp(h, "SQAR", 4)) return false;
    uint32_t n = u32(h + 8) ^ X[1], x = 0xa2c18ec3; d.shift = (u32(h + 4) ^ X[0]) & 0x800 ? 12 : 10; d.version = u32(h + 24) ^ X[0]; if (!n || n > 1000000) return false;
    d.list.resize(n); if (!read_at(d.h, 32, d.list.data(), n * 8)) return false;
    for (uint32_t i = 0; i < n; i++) { // where each file is, and most of its hash
        uint32_t a = (uint32_t)d.list[i], b = (uint32_t)(d.list[i] >> 32), o = i * 8;
        if (d.version != 2) { a ^= X[(i + o / 5) % 4]; b ^= X[(i + (o + 4) / 5) % 4]; }
        else { a ^= X[(x + o / 5) % 4]; b ^= X[(x + (o + 4) / 5) % 4]; int r = b / 256 % 19; x ^= r ? a >> r | a << (32 - r) : a; }
        d.list[i] = (uint64_t)b << 32 | a;
    }
    return true;
}
static void unlock(uint8_t *p, uint32_t n, uint32_t low, uint64_t seed) // 8 at a time, the end is read past by up to 7, which were allocated
{
    static const uint32_t K[8] = { 0xbb8adedb, 0x65229958, 0x08453206, 0x88121302, 0x4c344955, 0x2c02f10c, 0x4887f823, 0xf3818583 };
    for (uint32_t i = 0; i < n; i += 8) { int k = 2 * (int)(((uint64_t)low + seed + i / 11) % 4); uint32_t v[2]; memcpy(v, p + i, 8); v[0] ^= K[k] ^ (uint32_t)seed; v[1] ^= K[k + 1] ^ (uint32_t)(seed >> 32); memcpy(p + i, v, 8); }
}
static uint8_t *dat_read(const Dat &d, uint64_t entry, uint32_t most, uint64_t *hash, size_t *size, bool say = false) // malloc'd, unpacked
{
    uint8_t h[32]; uint64_t at = (entry >> 40) << d.shift; if (!read_at(d.h, at, h, 32)) return nullptr;
    *hash = (uint64_t)(u32(h + 4) ^ X[0]) << 32 | (u32(h) ^ X[0]); const uint32_t a = u32(h + 8) ^ X[1], b = u32(h + 12) ^ X[2], m5[4] = { u32(h + 16) ^ X[3], u32(h + 20) ^ X[0], u32(h + 24) ^ X[0], u32(h + 28) ^ X[1] }, low = (uint32_t)*hash;
    for (int way = 0; way < 4; way++) { // which of the two is the size it has in there, and how it is locked: the sum says if it was right
        const uint32_t n = way & 1 ? b : a, full = way & 1 ? a : b; if (((way & 1) && a == b) || n < 16 || n > most || full > 0x20000000) continue;
        uint64_t seed = 0; if (way & 2) memcpy(&seed, (const uint8_t *)m5 + low % 2 * 8, 8);
        uint8_t *p = (uint8_t *)malloc(n + 8), sum[16]; if (!p || !read_at(d.h, at + 32, p, n)) { free(p); continue; }
        unlock(p, n, low, seed); if (!(way & 2) && a != b && p[0] == 0x78) if (uint8_t *o = unpack_game(p, n, full, size)) { free(p); return o; } // packed, and it comes with a sum of its own. The other one does not fit for these
        md5_of(p, n, sum); if (!memcmp(sum, m5, 16)) { uint8_t *o = unpack_game(p, n, full, size); if (!o && say) put("gestures: %u and %u bytes, starts %08x %08x %08x %08x", a, b, u32(p), u32(p + 4), u32(p + 8), u32(p + 12)); free(p); return o; }
        if (say) put("gestures: %u and %u bytes, starts %08x %08x, sum %d", a, b, u32(p), u32(p + 4), memcmp(sum, m5, 16)); free(p);
    }
    return nullptr;
}

int game_archives(std::map<uint64_t, bool> &want)
{
    std::vector<std::wstring> dirs = { g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\master\\" }; int count = 0;
    for (size_t i = 0; i < dirs.size() && i < 64; i++) {
        WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((dirs[i] + L"*").c_str(), &fd); if (f == INVALID_HANDLE_VALUE) return -1;
        bool ok = true; do {
            const std::wstring n = fd.cFileName; if (n[0] == L'.') continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { dirs.push_back(dirs[i] + n + L"\\"); continue; }
            if (n.size() < 5 || _wcsicmp(n.c_str() + n.size() - 4, L".dat") || !_wcsnicmp(n.c_str(), L"texture", 7)) continue;
            Dat d; if (!dat_open(d, dirs[i] + n)) { char m[4] = {}; if (d.h != INVALID_HANDLE_VALUE && read_at(d.h, 0, m, 4) && memcmp(m, "SQAR", 4)) continue; /* a movie: some of those are called .dat too */ put("! %s could not be read", narrow(n).c_str()); ok = false; break; }
            count++; std::unordered_map<uint64_t, bool *> parts; for (auto &w : want) parts[w.first >> 32 | (w.first & 0xff) << 32] = &w.second; // the list has this much of a hash
            for (uint64_t e : d.list) { auto p = parts.find(e & 0xffffffffffull); if (p != parts.end()) *p->second = true; }
        } while (FindNextFileW(f, &fd));
        FindClose(f); if (!ok) return -1;
    }
    return count;
}

static uint8_t *mgo_find(uint64_t hash, size_t *size, bool pictures)
{
    const std::wstring dir = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\mgo\\"; uint8_t *r = nullptr; WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((dir + L"*.dat").c_str(), &fd); if (f == INVALID_HANDLE_VALUE) return nullptr;
    do {
        Dat d; if (!wcsncmp(fd.cFileName, L"texture", 7) != pictures || !dat_open(d, dir + fd.cFileName)) continue;
        for (uint64_t e : d.list) if ((uint32_t)e == (uint32_t)(hash >> 32) && (uint8_t)(e >> 32) == (uint8_t)hash) { uint64_t h = 0; uint8_t *p = dat_read(d, e, 0x10000000, &h, size); if (p && h == hash) { r = p; break; } free(p); }
    } while (!r && FindNextFileW(f, &fd));
    FindClose(f); return r;
}
int mgo_kind(uint64_t like, bool (*use)(const uint8_t *, size_t)) // all files of the same kind, whatever their names are, until one is right. The kind is at the top of the hash. Returns how many there were, below 0 if none was
{
    const std::wstring dir = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\mgo\\"; WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((dir + L"*.dat").c_str(), &fd); if (f == INVALID_HANDLE_VALUE) return -1; int n = 0; bool ok = false;
    do {
        Dat d; if (!wcsncmp(fd.cFileName, L"texture", 7) || !dat_open(d, dir + fd.cFileName)) continue;
        for (uint64_t e : d.list) { if ((uint32_t)e >> 19 != (uint32_t)(like >> 51)) continue; uint64_t h = 0; size_t z = 0; uint8_t *p = dat_read(d, e, 0x10000000, &h, &z); if (!p) continue; n++; ok = h >> 51 == like >> 51 && use(p, z); free(p); if (ok) break; }
    } while (!ok && FindNextFileW(f, &fd));
    FindClose(f); return ok ? n : -1 - n;
}
uint8_t *mgo_read(uint64_t hash, size_t *size) { return mgo_find(hash, size, false); }
uint8_t *mgo_big(uint64_t hash, size_t *size) { return mgo_find(hash, size, true); } // from the archives with textures

// Pictures are in a pack (.pftxs), which has groups of a list and what is in it, each starting with FTEX. Their larger sizes are files of their own
static bool pack_picture(const uint8_t *d, size_t n, uint64_t want, std::map<uint64_t, std::vector<uint8_t>> &got)
{
    const uint64_t path = 0x7ffffffffffffull;
    for (size_t i = 8; i + 16 <= n; i += 4) {
        if (u64(d + i) != want) continue;
        for (size_t g = i; g + 4 > 4 && i - g < 0x400; g -= 4) {
            if (memcmp(d + g, "FTEX", 4)) { if (g < 4) break; continue; } bool any = false;
            for (int order = 0; order < 2 && !any; order++) for (size_t e = i; e + 16 <= n && (u64(d + e) & path) == (want & path); e += 16) {
                const uint32_t at = u32(d + e + (order ? 12 : 8)), size = u32(d + e + (order ? 8 : 12)); if (!size || size > 0x4000000 || g + (uint64_t)at + size > n) break; const uint8_t *p = d + g + at; if (e == i && (size < 80 || memcmp(p, "FTEX", 4) || at < 16)) break; got[u64(d + e)].assign(p, p + size); any = true;
            }
            if (any) return true; if (g < 4) break;
        }
    }
    return false;
}
bool mgo_there() { static const bool there = GetFileAttributesW((g_home + L"\\..\\mgo\\chunk0.dat").c_str()) != INVALID_FILE_ATTRIBUTES; return there; }
bool mgo_pictures(const std::vector<uint64_t> &want, std::map<uint64_t, std::vector<uint8_t>> &got, uint64_t pack)
{
    size_t n = 0; const uint64_t path = 0x7ffffffffffffull; if (uint8_t *p = mgo_read(pack, &n)) { for (uint64_t w : want) pack_picture(p, n, w, got); free(p); } bool all = true;
    for (uint64_t w : want) { all = all && got.count(w); for (uint64_t t : g_tex_type) { const uint64_t h = (w & path) | t << 51; if (got.count(h)) continue; if (uint8_t *p = mgo_find(h, &n, true)) { got[h].assign(p, p + n); free(p); } } } // the larger sizes are on their own
    return all;
}

// ---- a set of animations (.mtar) ----
// A header, 32 bytes for each animation, how the bones are laid out, the animations, and what goes with some of them.
struct Clip { uint64_t name; uint32_t at, size, extra, end; const uint8_t *entry; }; // extra: right after it. end: one more part, near the end of the file
static bool mtar_list(const uint8_t *d, size_t n, std::vector<Clip> &v)
{
    if (n < 0x40 || u32(d) != 0x0c012b72 || !u32(d + 0x14)) return false; // without the last one it is the simple kind, which the player's are not
    uint32_t c = u32(d + 4); if (!c || c > 100000 || 0x20 + (uint64_t)c * 32 > n) return false;
    for (uint32_t i = 0; i < c; i++) { const uint8_t *e = d + 0x20 + i * 32; Clip x = { u64(e) & PATH, u32(e + 8), u16(e + 12) * 16u, u16(e + 16) * 16u, u32(e + 24), e }; if (x.at && (uint64_t)x.at + x.size + x.extra <= n && x.end < n) v.push_back(x); }
    return !v.empty();
}
// Some gestures of Metal Gear Online are others with left and right swapped. It does that while they play, which this game can't, so
// they are made here. A clip has one part for each part of the body: a place, or a turn as an angle and an axis with a sign bit for
// each of x, y and z. X points to the left, so a place gets the other x, and a turn the other signs for y and z. Elbows and knees
// have a turn that brings the x axis to where they point: this one gets the other half of a half turn. Then the sides are swapped.
static const uint8_t SIDES[][2] = { { 6, 8 }, { 7, 9 }, { 10, 12 }, { 11, 13 }, { 14, 15 }, { 16, 17 } }; // arms, hands, legs, feet, toes, fingers
static bool points_a_joint(int part, int i) { return ((part == 6 || part == 8) && i == 2) || ((part == 10 || part == 12) && i == 1); }
static std::vector<std::vector<uint8_t>> layout_of(const uint8_t *d, size_t n) // the kinds of what each part has. Empty if it is not a body as known here
{
    std::vector<std::vector<uint8_t>> v; const size_t at = u32(d + 0x14) + 16ull; if (u16(d + 8) != 18 || u16(d + 10) != 56 || at + 20 + 18 * 4 > n || u32(d + at) != 18) return v;
    size_t all = 0; for (int k = 0; k < 18; k++) { size_t o = at + u32(d + at + 20 + k * 4); if (o + 8 > n || o + 8 + d[o + 4] * 8 > n) return {}; std::vector<uint8_t> x; for (int j = 0; j < d[o + 4]; j++) x.push_back(d[o + 8 + j * 8 + 6] & 15); all += x.size(); v.push_back(x); }
    if (all != 56) return {};
    for (auto &s : SIDES) if (v[s[0]] != v[s[1]]) return {};
    return v;
}
static bool swap_sides(uint8_t *c, size_t n, const std::vector<std::vector<uint8_t>> &layout)
{
    if (layout.size() != 18 || n < 8) return false;
    const uint32_t frames = u32(c); const size_t flags = 8 + c[5] * 8, heads = flags + 20; if (heads + 56 * 4 > n) return false;
    auto get = [&](size_t bit, int count) { uint32_t v = 0; for (int i = 0; i < count; i++) v |= (uint32_t)(c[(bit + i) >> 3] >> ((bit + i) & 7) & 1) << i; return v; };
    auto flip = [&](size_t bit) { c[bit >> 3] ^= 1 << (bit & 7); };
    std::set<size_t> seen; size_t first[19] = {}; for (int k = 0; k < 18; k++) first[k + 1] = first[k] + layout[k].size();
    for (int k = 0; k < 18; k++) for (size_t j = 0; j < layout[k].size(); j++) {
        const size_t head = heads + (first[k] + j) * 4; const uint32_t h = u32(c + head), bits = h & 255; if (!(h >> 8) || !bits) continue;
        const int kind = layout[k][j]; const bool turn = kind == 0 || kind == 5; if (!turn && kind != 3 && kind != 6) return false;
        if (turn ? bits != 12 && bits != 13 && bits != 15 : bits != 16 && bits != 32) return false;
        size_t at = head + (h >> 8), bit = at * 8, wide = turn ? 3 * bits + 3 : 3 * bits; if (!seen.insert(at).second) return false; // used twice
        for (uint32_t f = 0;;) {
            if (bit + wide > n * 8) return false;
            if (!turn) flip(bit + bits - 1); else if (points_a_joint(k, (int)j)) for (uint32_t i = 0; i < bits; i++) flip(bit + i); else { flip(bit + 3 * bits + 1); flip(bit + 3 * bits + 2); }
            bit += wide; if (c[flags + k] & 4 || f >= frames) break; // 4: it stays the same
            if (bit + 8 > n * 8) return false;
            const uint32_t s = get(bit, 8); if (!s) return false;
            f += s; bit += 8;
        }
    }
    for (auto &s : SIDES) {
        std::swap(c[flags + s[0]], c[flags + s[1]]);
        for (size_t j = 0; j < layout[s[0]].size(); j++) { // where it is, is told from here
            const size_t a = heads + (first[s[0]] + j) * 4, b = heads + (first[s[1]] + j) * 4; const uint32_t x = u32(c + a), y = u32(c + b), away = (uint32_t)(b - a);
            const uint32_t na = y >> 8 ? y + (away << 8) : y, nb = x >> 8 ? x - (away << 8) : x; if (x >> 8 && x >> 8 < away) return false;
            memcpy(c + a, &na, 4); memcpy(c + b, &nb, 4);
        }
    }
    return true;
}

bool gesture_swap(std::vector<uint8_t> &clip, const std::vector<uint8_t> &mtar) { return swap_sides(clip.data(), clip.size(), layout_of(mtar.data(), mtar.size())); }
// What Metal Gear Online's characters do while they stand around in its menus: two moves for her and two for him, one after the other. All four start and end in the
// same pose, and there is a way to stand that goes with it, which is found by that pose. They come along with the gestures, under names of their own
static const struct { uint64_t name; bool her; } MOVES[4] = { { 0x174291ec4fea9, true }, { 0x0ca16f0adc853, true }, { 0x04c7265cafb20, false }, { 0x30434682b96ca, false } }; // a stretch, her hands. His neck and elbows, a look around
struct Along { uint64_t name; uint8_t entry[32]; std::vector<uint8_t> body, tail; }; static std::vector<Along> s_extra; static std::vector<Idle> s_idles; static volatile LONG s_idles_there; static std::string s_stands, s_rises; static float s_rise_takes; static float s_rise_from;
struct Spot { uint32_t f; float at[3]; };
static float half(uint32_t v) { const int e = v >> 10 & 31; const float m = v & 1023, r = e ? (1 + m / 1024) * powf(2, e - 15) : m / 1024 * powf(2, -14); return v & 0x8000 ? -r : r; }
static std::vector<Spot> places(const uint8_t *c, size_t n, const std::vector<std::vector<uint8_t>> &layout, int part, int which) // where the hips, a hand or a foot are
{
    std::vector<Spot> r; if (n < 64) return r; size_t at = which; for (int k = 0; k < part; k++) at += layout[k].size(); const size_t flags = 8 + c[5] * 8, head = flags + 20 + at * 4; if (head + 4 > n) return r; const uint32_t frames = u32(c), h = u32(c + head), bits = h & 255; if (!(h >> 8) || (bits != 16 && bits != 32) || frames > 20000) return r;
    size_t bit = (head + (h >> 8)) * 8; auto get = [&](int count) { uint32_t v = 0; for (int i = 0; i < count; i++, bit++) v |= (uint32_t)(c[bit >> 3] >> (bit & 7) & 1) << i; return v; };
    for (uint32_t f = 0;;) { if (bit + bits * 3 + 8 > n * 8) return r; Spot p; p.f = f; for (float &x : p.at) { const uint32_t v = get(bits); if (bits == 16) x = half(v); else memcpy(&x, &v, 4); } r.push_back(p); if (c[flags + part] & 4 || f >= frames) return r; const uint32_t s = get(8); if (!s) return r; f += s; }
}
static float apart(const float *a, const float *b) { return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2])); }
struct Stand { bool usual = false, good = false, both = false, stays = false; /* on its feet, and ends as it starts */ float seconds = 0, high = 0; /* what both hands reach */ std::vector<Spot> hips, hand[2]; };
static Stand stand_of(const uint8_t *c, size_t n, const std::vector<std::vector<uint8_t>> &layout)
{
    static const float LEFT[3] = { .16f, .92f, .33f }, RIGHT[3] = { -.35f, .86f, -.01f }, LEFT_2[3] = { .35f, .86f, -.01f }, RIGHT_2[3] = { -.16f, .92f, .33f }; // the hands of who stands in the usual way, or the other way around
    Stand r; if (n < 64 || layout.empty()) return r; r.seconds = u32(c) / 60.f; if (!(r.seconds > .5f && r.seconds < 30)) return r; r.hips = places(c, n, layout, 1, 1); r.hand[0] = places(c, n, layout, 6, 1); r.hand[1] = places(c, n, layout, 8, 1); if (r.hips.empty() || r.hand[0].empty() || r.hand[1].empty()) return r;
    const float *l = r.hand[0][0].at, *g = r.hand[1][0].at; r.usual = (apart(l, LEFT) < .13f && apart(g, RIGHT) < .13f) || (apart(l, LEFT_2) < .13f && apart(g, RIGHT_2) < .13f); 
    float low = 9, feet = 0; for (auto &p : r.hips) low = std::min(low, p.at[1]); float top[2] = {}; for (int k = 0; k < 2; k++) for (auto &p : r.hand[k]) top[k] = std::max(top[k], p.at[1]); r.high = std::min(top[0], top[1]); r.both = r.high > 1.8f && low > .8f && l[1] < 1.2f && g[1] < 1.2f; for (int k : { 10, 12 }) { const auto f = places(c, n, layout, k, 0); for (auto &p : f) feet = std::max(feet, apart(p.at, f[0].at)); }
    r.stays = low > .7f && feet < .6f && l[1] > .7f && l[1] < 1.2f && g[1] > .7f && g[1] < 1.2f && fabsf(l[0]) < .6f && fabsf(g[0]) < .6f && apart(r.hand[0].back().at, l) < .2f && apart(r.hand[1].back().at, g) < .2f;
    r.good = r.both && !(c[8] & 1) && r.seconds > 4 && r.seconds < 14 && feet < .45f && apart(r.hand[0].back().at, l) < .16f && apart(r.hand[1].back().at, g) < .16f; return r;
}
static void stand_say(const char *from, uint64_t name, const uint8_t *c, const Stand &x, int parts = 8)
{
    std::string t; char b[60]; for (int i = 0; i <= parts; i++) { const uint32_t f = (uint32_t)(u32(c) * i / parts); t += i ? " | " : ""; for (auto &h : x.hand) { const Spot *p = &h[0]; for (auto &q : h) if (q.f <= f) p = &q; snprintf(b, sizeof b, " %.1f,%.1f,%.1f", p->at[0], p->at[1], p->at[2]); t += b; } } put("gestures: %s standing around: %013llx%s, %.1f s,%s", from, (unsigned long long)name, x.good ? " fits" : c[8] & 1 ? " goes round" : "", x.seconds, t.c_str());
}
static void idles_take(const uint8_t *d, size_t n)
{
    std::vector<Clip> all; const auto layout = layout_of(d, n); if (layout.empty() || !mtar_list(d, n, all) || !s_extra.empty()) return; std::vector<uint32_t> starts = { (uint32_t)n }; for (auto &c : all) { starts.push_back(c.at); if (c.end) starts.push_back(c.end); } std::sort(starts.begin(), starts.end());
    const Clip *four[4] = {}, *base = nullptr; Stand pose, how[4], still; for (auto &c : all) for (int i = 0; i < 4; i++) if (c.name == MOVES[i].name) { Stand x = stand_of(d + c.at, c.size, layout); if (!x.hand[0].empty() && !x.hand[1].empty()) four[i] = &c, how[i] = x, pose = x; }
    float best = .06f; int said = 0; if (!pose.hand[0].empty()) for (auto &c : all) { // goes round, and both hands stay where those four have them at first
        if (c.size < 64 || !(d[c.at + 8] & 1)) continue; const Stand x = stand_of(d + c.at, c.size, layout); if (x.hand[0].empty() || x.hand[1].empty() || x.seconds < 1.2f || x.seconds > 6) continue; float off = 0; for (int k = 0; k < 2; k++) for (auto &p : x.hand[k]) off = std::max(off, apart(p.at, pose.hand[k][0].at));
        if (off < .15f && said++ < 12) put("gestures: standing the same way: %013llx, %.1f s, %.3f away", (unsigned long long)c.name, x.seconds, off); if (off < best) best = off, base = &c, still = x; }
    size_t bytes = 0; auto take = [&](const Clip &c, const char *as) { Along x; const std::string path = std::string(GESTURE_CLIPS) + "cipher/idle/" + as + ".gani"; x.name = s_hash(path.c_str()) & PATH; memcpy(x.entry, c.entry, 32); x.body.assign(d + c.at, d + c.at + c.size + c.extra);
        if (c.end) { const auto i = std::upper_bound(starts.begin(), starts.end(), c.end); const uint32_t to = i == starts.end() ? (uint32_t)n : *i; if (to - c.end > 60000) return std::string(); x.tail.assign(d + c.end, d + to); } bytes += x.body.size() + x.tail.size(); s_extra.push_back(x); return path; };
    int got = 0; for (int i = 0; i < 4; i++) if (four[i]) { const std::string path = take(*four[i], std::to_string(i).c_str()); if (!path.empty()) s_idles.push_back({ path, how[i].seconds, MOVES[i].her }), got++; } if (base) s_stands = take(*base, "base");
    { // How they come in there: squatting on both feet, his right hand near the floor and the left arm on the knee, and up to standing in about .6 s. It has no name that is known, so it is what comes closest to where the hands and the hips are there, after 0, .2, .35 and .6 s
        static const float AT[4] = { 0, .2f, .35f, .6f }, LEFT_Y[4] = { .46f, .50f, .64f, .93f }, RIGHT_Y[4] = { .27f, .50f, .66f, .93f }, HIPS_Y[4] = { .42f, .55f, .70f, .92f };
        struct Way { float off, from; const Clip *c; std::string say; }; std::vector<Way> ways; auto in = [](const std::vector<Spot> &t, float f) { Spot r = t[0]; for (size_t i = 0; i < t.size(); i++) { if (t[i].f <= f) { r = t[i]; continue; } const Spot &a = t[i ? i - 1 : 0]; const float k = t[i].f > a.f ? (f - a.f) / (t[i].f - a.f) : 0; for (int x = 0; x < 3; x++) r.at[x] = a.at[x] + (t[i].at[x] - a.at[x]) * k; break; } return r; };
        if (!pose.hand[0].empty()) for (auto &c : all) {
            if (c.size < 64 || d[c.at + 8] & 1) continue; const Stand x = stand_of(d + c.at, c.size, layout); if (x.hand[0].empty() || x.hand[1].empty() || x.hips.empty() || x.seconds < .55f || x.seconds > 6 || x.hips.back().at[1] < .84f) continue; float low = 9; for (auto &h : x.hips) low = std::min(low, h.at[1]); if (low > .66f || low < .15f) continue;
            const float end = std::max(apart(x.hand[0].back().at, pose.hand[0][0].at), apart(x.hand[1].back().at, pose.hand[1][0].at)); if (end > .4f) continue; const auto foot = places(d + c.at, c.size, layout, 10, 0), foot2 = places(d + c.at, c.size, layout, 12, 0);
            float least = 9, from = 0; for (float s = 0; s + .5f <= x.seconds; s += 1 / 30.f) { float o = 0; for (int k = 0; k < 4; k++) { const float f = (s + AT[k]) * 60; o += fabsf(in(x.hand[0], f).at[1] - LEFT_Y[k]) + fabsf(in(x.hand[1], f).at[1] - RIGHT_Y[k]) + fabsf(in(x.hips, f).at[1] - HIPS_Y[k]) * .7f; } if (o < least) least = o, from = s; }
            float feet = 0; for (auto *t : { &foot, &foot2 }) if (!t->empty()) { const Spot a = in(*t, from * 60), b = in(*t, (from + .3f) * 60); feet += apart(a.at, t->back().at) + apart(b.at, t->back().at); } // they stay where they are, and flat
            Way w{ least + feet + end * .5f + from * .2f, from, &c, "" }; char b[120]; snprintf(b, sizeof b, "%013llx, %.2f s, like it from %.2f on, %.2f away, feet %.2f, end %.2f:", (unsigned long long)c.name, x.seconds, from, least, feet, end); if (!(w.off < 99)) continue; w.say = b;
            for (int k = 0; k < 5; k++) { const float f = (from + (k < 4 ? AT[k] : 9)) * 60; const Spot l = in(x.hand[0], f), r = in(x.hand[1], f); snprintf(b, sizeof b, " | %.2f: %.1f,%.2f,%.1f %.1f,%.2f,%.1f", in(x.hips, f).at[1], l.at[0], l.at[1], l.at[2], r.at[0], r.at[1], r.at[2]); w.say += b; } ways.push_back(w); }
        std::sort(ways.begin(), ways.end(), [](const Way &a, const Way &b) { return a.off < b.off; }); for (size_t i = 0; i < ways.size() && i < 14; i++) put("gestures: gets up, %.2f: %s", ways[i].off, ways[i].say.c_str());
        if (!ways.empty()) { const Clip *up = ways[0].c; s_rises = take(*up, "up"); s_rise_takes = u32(d + up->at) / 60.f; s_rise_from = ways[0].from; put("gestures: %d ways to get up, %013llx is taken, %.2f s, from %.2f on", (int)ways.size(), (unsigned long long)up->name, s_rise_takes, s_rise_from); } }
    static const uint64_t RISES[2] = { 0x82a6e9ac5339, 0x198a84cb6f6a7 }; // crouching (snapnon_q_idl_l), and from there to standing (snapnon_q_idl_q2s_l)
    for (int i = 1; i < 2 && s_rises.empty(); i++) for (auto &c : all) if (c.name == RISES[i]) { const auto hips = places(d + c.at, c.size, layout, 1, 1); std::string t; char b[40]; for (int q = 0; q <= 8 && !hips.empty(); q++) { const Spot *p = &hips[0]; for (auto &x : hips) if (x.f <= u32(d + c.at) * q / 8) p = &x; snprintf(b, sizeof b, " %.2f", p->at[1]); t += b; } s_rises = take(c, "up"); s_rise_takes = u32(d + c.at) / 60.f; put("gestures: %s, %.2f s%s, how high:%s", i ? "getting up" : "crouching", u32(d + c.at) / 60.f, d[c.at + 8] & 1 ? ", goes round" : "", t.c_str()); break; }
    if (s_rises.empty()) put("! gestures: Metal Gear Online's way to get up isn't there, it is this game's");
    put("%sgestures: %d of 4 ways to stand around, %s, %u bytes", got < 4 ? "! " : "", got, s_stands.empty() ? "but not how they stand" : "and how they stand", (unsigned)bytes);
}
static bool wanted(uint64_t name) { for (auto &g : GESTURES) for (auto h : g.hash) if (h == name) return true; return false; }
static bool mtar_make(const uint8_t *d, size_t n, bool everything, std::vector<uint8_t> &out) // the same with only the gestures in it, as the game has little room for more, or with everything. And with the ones that have their sides swapped
{
    std::vector<Clip> all; struct Keep { uint64_t name; Clip c; bool swapped, live; const Along *own = nullptr; }; std::vector<Keep> keep; if (!mtar_list(d, n, all)) return false;
    const uint32_t bones = u32(d + 0x14); std::vector<uint32_t> starts = { (uint32_t)n }; auto layout = layout_of(d, n); std::set<uint64_t> had; if (everything && all.size() != u32(d + 4)) return false;
    for (auto &c : all) { starts.push_back(c.at); if (c.end) starts.push_back(c.end); had.insert(c.name); if (everything || wanted(c.name)) keep.push_back({ c.name, c, false, false }); }
    if (!layout.empty()) for (auto &g : GESTURES) if (g.of >= 0) for (int i = 0; i < 2; i++) for (auto &c : all) if (c.name == GESTURES[g.of].hash[i] && !had.count(g.hash[i])) { keep.push_back({ g.hash[i], c, true, false }); break; }
    const auto live = blend_clip(layout); if (!live.empty() && !had.count(GESTURE_LIVE) && !all.empty()) keep.push_back({ GESTURE_LIVE, all[0], false, true });
    if (!layout.empty()) for (auto &x : s_extra) if (!had.count(x.name)) keep.push_back({ x.name, all[0], false, false, &x });
    std::sort(starts.begin(), starts.end()); auto until = [&](uint32_t at) { auto i = std::upper_bound(starts.begin(), starts.end(), at); return i == starts.end() ? (uint32_t)n : *i; }; // these don't say how long they are: up to what comes next
    const uint32_t stop = until(bones); if (keep.empty() || bones >= n || stop - bones > 0x100000) return false;
    std::sort(keep.begin(), keep.end(), [](const Keep &a, const Keep &b) { return a.name < b.name; }); // it is searched by halves
    auto pad = [&] { while (out.size() & 15) out.push_back(0); }; auto put32 = [&](size_t at, uint32_t v) { memcpy(&out[at], &v, 4); }; auto add = [&](uint32_t from, uint32_t to) { uint32_t at = (uint32_t)out.size(); out.insert(out.end(), d + from, d + to); pad(); return at; };
    out.assign(0x20 + keep.size() * 32, 0); memcpy(&out[0], d, 0x14); put32(4, (uint32_t)keep.size()); put32(0x14, add(bones, stop)); // what else the header and the entries have points to other places in the file. The game does without
    for (size_t k = 0; k < keep.size(); k++) {
        if (keep[k].live) { const uint32_t at = (uint32_t)out.size(); const uint64_t name = (u64(keep[k].c.entry) & ~PATH) | GESTURE_LIVE; const uint16_t size = (uint16_t)(live.size() / 16); out.insert(out.end(), live.begin(), live.end()); memcpy(&out[0x20 + k * 32], &name, 8); put32(0x28 + k * 32, at); memcpy(&out[0x2c + k * 32], &size, 2); continue; }
        if (const Along *x = keep[k].own) { const uint32_t at = (uint32_t)out.size(); out.insert(out.end(), x->body.begin(), x->body.end()); pad(); const uint64_t name = (u64(x->entry) & ~PATH) | x->name; memcpy(&out[0x20 + k * 32], x->entry, 18); memcpy(&out[0x20 + k * 32], &name, 8); put32(0x28 + k * 32, at); continue; }
        const Clip &c = keep[k].c; const uint32_t at = add(c.at, c.at + c.size + c.extra); if (keep[k].swapped && !swap_sides(&out[at], c.size, layout)) return false;
        const uint64_t name = (u64(c.entry) & ~PATH) | keep[k].name; memcpy(&out[0x20 + k * 32], c.entry, 18); memcpy(&out[0x20 + k * 32], &name, 8); put32(0x28 + k * 32, at);
    }
    for (size_t k = 0; k < keep.size(); k++) if (keep[k].own) { if (!keep[k].own->tail.empty()) { const uint32_t at = (uint32_t)out.size(); out.insert(out.end(), keep[k].own->tail.begin(), keep[k].own->tail.end()); pad(); put32(0x38 + k * 32, at); } } else if (uint32_t e = keep[k].live ? 0 : keep[k].c.end) { uint32_t at = add(e, until(e)); put32(0x38 + k * 32, at); }
    return true;
}
static uint64_t gestures_in(const uint8_t *d, size_t n) // a bit for each that is complete, or can be made
{
    std::vector<Clip> v; uint64_t r = 0; if (!mtar_list(d, n, v)) return 0;
    std::set<uint64_t> in; for (auto &c : v) in.insert(c.name);
    const bool can = !layout_of(d, n).empty(); for (int i = 0; i < NGESTURES; i++) { bool ok = GESTURES[i].of < 0 || can; for (int k = 0; k < 3; k++) ok = ok && in.count(GESTURES[i].of >= 0 && k < 2 ? GESTURES[GESTURES[i].of].hash[k] : GESTURES[i].hash[k]); if (ok) r |= 1ull << i; }
    return r;
}
static std::vector<uint8_t> make_pack(const char *path, const uint8_t *d, size_t n, bool is_fpkd) // with one file in it
{
    size_t len = strlen(path), data = (48 + 48 + len + 1 + 15) & ~(size_t)15, size = (data + n + 15) & ~(size_t)15; std::vector<uint8_t> o(size); auto w = [&](size_t at, size_t v) { uint32_t x = (uint32_t)v; memcpy(&o[at], &x, 4); };
    memcpy(&o[0], "foxfpk", 6); o[6] = is_fpkd ? 'd' : 0; memcpy(&o[7], "win", 3); w(10, size); w(32, 2); w(36, 1); w(48, data); w(56, n); w(64, 96); w(72, len); memcpy(&o[96], path, len); memcpy(&o[data], d, n); return o;
}

// ---- finding them ----
struct Best { int seen = 0; uint64_t have = 0; std::vector<uint8_t> mtar; std::string from; };
static void look_in(void *arg, const char *name, const uint8_t *d, uint32_t n)
{
    Best &b = *(Best *)arg; size_t l = strlen(name); if (l < 5 || strcmp(name + l - 5, ".mtar")) return;
    uint64_t h = gestures_in(d, n); if (b.seen++ < 3 || h) { std::vector<Clip> v; bool ok = mtar_list(d, n, v); put("gestures: %s, %u bytes, %s, %d animations, %d gestures (header %08x %x %x %x %x)", name, n, ok ? "readable" : "another kind", (int)v.size(), __builtin_popcountll(h), n >= 32 ? u32(d) : 0, n >= 32 ? u32(d + 4) : 0, n >= 32 ? u32(d + 0x14) : 0, n >= 32 ? u32(d + 0x18) : 0, n >= 32 ? u32(d + 0x1c) : 0); }
    if (strstr(name, "mgoplayer_resident")) idles_take(d, n);
    if (__builtin_popcountll(h) <= __builtin_popcountll(b.have)) return;
    std::vector<uint8_t> o; if (mtar_make(d, n, false, o)) { b.have = h; b.mtar.swap(o); b.from = name; } else put("! gestures: %s is laid out in another way", name);
}
static DWORD WINAPI find_thread(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); DWORD t0 = GetTickCount(); std::wstring dir = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\mgo\\"; Best best; bool any = false; int looked = 0; const uint64_t all = (1ull << NGESTURES) - 1;
    for (int pass = 0; pass < 2 && best.have != all; pass++) { // first the pack it should be in, then every one of them
        if (pass && best.have) break;
        WIN32_FIND_DATAW fd; HANDLE f = FindFirstFileW((dir + L"*.dat").c_str(), &fd); if (f == INVALID_HANDLE_VALUE) break;
        const uint64_t want = s_hash("/Assets/mgo/pack/player/motion/mgo_player_resident_motion.fpk"), type = s_pack_hash[0] >> 51;
        do {
            if (!wcsncmp(fd.cFileName, L"texture", 7)) continue;
            Dat d; if (!dat_open(d, dir + fd.cFileName)) { put("! gestures: mgo\\%ls could not be read", fd.cFileName); continue; }
            any = true; if (!pass) put("gestures: mgo\\%ls has %d files", fd.cFileName, (int)d.list.size());
            for (uint64_t e : d.list) {
                uint32_t high = (uint32_t)e; uint8_t low = (uint8_t)(e >> 32); if (pass ? high >> 19 != type : (high != (uint32_t)(want >> 32) || low != (uint8_t)want)) continue;
                uint64_t h = 0; size_t n = 0; uint8_t *p = dat_read(d, e, pass ? 0x4000000 : 0x20000000, &h, &n, !pass); looked++; uint64_t had = best.have;
                if (p && (pass || h == want)) fpk_list({ p, n }, look_in, &best);
                if (!pass && h == want && !p) put("! gestures: the pack could not be unpacked");
                if (best.have != had) put("gestures: %d in %016llx, %s", __builtin_popcountll(best.have), (unsigned long long)h, best.from.c_str());
                free(p); if (best.have == all) break;
            }
        } while (best.have != all && FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (best.have) put("gestures: %d can be read from Metal Gear Online", __builtin_popcountll(best.have));
    { // Infinite Heaven's first, also when it is off. It is what is loaded if it is on
        ModP m; ModFile file; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &x : g_mods) for (auto &f : x->files) if (!m && f.hash == s_ih) { m = x; file = f; } }
        size_t n = 0; if (uint8_t *p = m ? mods_read(*m, file, &n) : nullptr) { Best ih; fpk_list({ p, n }, look_in, &ih); free(p); if (ih.have && __builtin_popcountll(ih.have) >= __builtin_popcountll(best.have)) { best = ih; put("gestures: taken from %s", m->name.c_str()); } }
    }
    if (best.have) {
        s_pack[0] = make_pack(GESTURE_MTAR, best.mtar.data(), best.mtar.size(), false); s_pack[1] = make_pack(GESTURE_FOX2, GESTURE_DATA, sizeof GESTURE_DATA, true);
        s_have = best.have; blend_source(best.mtar); blend_prepare(); MemoryBarrier(); InterlockedExchange(&s_idles_there, 1); s_state = GESTURES_MGO; put("gestures: %d ready, %u bytes, %lu ms", __builtin_popcountll(best.have), (unsigned)s_pack[0].size(), GetTickCount() - t0);
    } else { s_state = any ? GESTURES_UNKNOWN : GESTURES_NO_MGO; put("gestures: none found%s (%d packs looked at, %lu ms)", any ? "" : ", Metal Gear Online is not here", looked, GetTickCount() - t0); }
    return 0;
}
void gesture_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; s_pack_hash[0] = hash(GESTURE_PACK ".fpk"); s_pack_hash[1] = hash(GESTURE_PACK ".fpkd"); s_ih = hash("/Assets/tpp/pack/player/motion/ih/ih_additional_motion.fpk");
    if (HANDLE t = CreateThread(0, 0, find_thread, 0, 0, 0)) CloseHandle(t);
}
int gesture_state() { return s_ih && mods_index()->find(s_ih) >= 0 ? GESTURES_IH : s_state; }
bool gesture_there(int i) { int s = gesture_state(); return i >= 0 && i < NGESTURES && ((s == GESTURES_IH && (GESTURES[i].of < 0 || (s_mirror && s_have >> i & 1))) || (s == GESTURES_MGO && s_have >> i & 1)); }
const uint8_t *gesture_pack(uint64_t h, size_t *size)
{
    if (s_state != GESTURES_MGO) return nullptr;
    for (int i = 0; i < 2; i++) if (h == s_pack_hash[i]) { *size = s_pack[i].size(); return s_pack[i].data(); }
    return nullptr;
}
uint8_t *gesture_more(uint64_t h, const uint8_t *pack, size_t *size) // Infinite Heaven's pack, with the swapped ones as well. The game loads that one already, so it needs no other
{
    if (!h || h != s_ih) return nullptr;
    struct Found { std::string name; std::vector<uint8_t> mtar; int files = 0; } f; fpk_list({ pack, *size }, [](void *arg, const char *name, const uint8_t *d, uint32_t n) { Found &f = *(Found *)arg; f.files++; if (gestures_in(d, n) && f.name.empty() && mtar_make(d, n, true, f.mtar)) f.name = name; }, &f);
    uint8_t *b = nullptr; if (!f.name.empty()) { for (auto &c : f.name) if (c == '\\') c = '/'; if (f.name[0] != '/') f.name = "/" + f.name; auto p = pack_of({ { f.name, { f.mtar.data(), f.mtar.size() } } }, false); Blob m = { p.data(), p.size() }; int rep = 0, add = 0; size_t n = 0; b = fpk_merge({ pack, *size }, &m, 1, 0, &n, &rep, &add); if (b && rep == 1 && !add) *size = n; else { free(b); b = nullptr; } }
    s_mirror = b != nullptr; put(b ? "gestures: the mirrored ones were added to Infinite Heaven's (%u bytes)" : "! gestures: the mirrored ones could not be added to Infinite Heaven's (%u bytes)", (unsigned)*size); return b;
}
// How one stands: the game's usual way, if it goes round, or the one for its editor. This looks into the game's big set of animations, once
static volatile LONG s_base_state; static const char *const STANDS[2] = { "/Assets/tpp/motion/SI_game/fani/bodies/snap/snapnon/snapnon_s_edit_idl.gani", "/Assets/tpp/motion/SI_game/fani/bodies/snap/snapnon/snapnon_s_idl_l.gani" };
static DWORD WINAPI base_thread(void *)
{
    size_t n = 0; const DWORD t0 = GetTickCount(); uint8_t *p = s_hash ? game_read(s_hash("/Assets/tpp/pack/player/motion/player2_resident_motion.fpk"), &n) : nullptr; int found = 0;
    if (p && fpk_check(p, n)) fpk_list({ p, n }, [](void *arg, const char *name, const uint8_t *d, uint32_t size) {
        std::vector<Clip> v; if (strlen(name) < 5 || strcmp(name + strlen(name) - 5, ".mtar") || !mtar_list(d, size, v)) return; const auto layout = layout_of(d, size); const uint64_t want = s_hash(STANDS[1]) & PATH; 
        for (auto &c : v) { if (c.name != want) continue; const Stand x = stand_of(d + c.at, c.size, layout); if (c.name == want) { *(int *)arg = c.size > 64 && d[c.at + 8] & 1 ? 2 : 1; put("gestures: the usual way to stand%s", x.usual ? "" : " is not as expected"); if (!x.hand[0].empty() && !x.hand[1].empty()) stand_say("the usual way,", c.name, d + c.at, x); } }
    }, &found);
    free(p); put("gestures: standing with the game's %s, %lu ms", found == 2 ? "usual animation" : "one for its editor", GetTickCount() - t0); InterlockedExchange(&s_base_state, found == 2 ? 3 : 2); return 0;
}
static volatile bool s_stands_off; void gesture_base_off() { if (!s_stands_off && !s_stands.empty()) { s_stands_off = true; put("! gestures: the way Metal Gear Online's characters stand doesn't start, it is the game's"); } }
const char *gesture_rise() { return s_idles_there && !s_rises.empty() ? s_rises.c_str() : nullptr; } float gesture_rise_from() { return s_rise_from; } float gesture_rise_takes() { return s_idles_there ? s_rise_takes : 0; }
bool gesture_stands() { return s_idles_there && !s_stands.empty() && !s_stands_off; }
const char *gesture_base() { if (s_idles_there && !s_stands.empty() && !s_stands_off) return s_stands.c_str(); if (!InterlockedCompareExchange(&s_base_state, 1, 0)) { if (HANDLE h = CreateThread(nullptr, 0, base_thread, nullptr, 0, nullptr)) CloseHandle(h); } return s_base_state < 2 ? nullptr : STANDS[s_base_state - 2]; }
const std::vector<Idle> &gesture_idles() { static const std::vector<Idle> none; return s_idles_there ? s_idles : none; }
int gesture_count() { return NGESTURES; }
const char *gesture_name(int i) { return i >= 0 && i < NGESTURES ? GESTURES[i].name : ""; }
const char *gesture_id(int i) { return i >= 0 && i < NGESTURES ? GESTURES[i].id : "-"; }
int gesture_find(const std::string &id) { for (int i = 0; i < NGESTURES; i++) if (id == GESTURES[i].id) return i; return -1; }
std::string gesture_clip(int i, int part) { return std::string(GESTURE_CLIPS) + GESTURES[i].clip[part] + ".gani"; }
const char *gesture_pack_path() { return GESTURE_PACK ".fpk"; }
