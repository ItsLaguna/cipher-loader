// The gestures of Metal Gear Online. Their animations are read from the copy of it that is installed next to
// the game, and handed to the game as one more pack of animations for the player, which is how it
// loads extra ones for Mother Base too. Nothing is written to disk. Infinite Heaven brings the same
// animations: with it on, those are used. Asking for the pack and playing a gesture is in world.cpp.
#include "common.h"
#include "fpk.h"
#include "gestures.h"
#include <algorithm>
static_assert(NGESTURES < 32, "a bit for each");
#define PATH ((1ull << 50) - 1) // a path without its type
static uint64_t (*s_hash)(const char *); static uint64_t s_pack_hash[2], s_ih; static std::vector<uint8_t> s_pack[2]; static volatile uint32_t s_have; static volatile int s_state = GESTURES_READING;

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
static uint8_t *dat_read(const Dat &d, uint64_t entry, uint32_t most, uint64_t *hash, size_t *size) // malloc'd, unpacked
{
    static const uint32_t K[8] = { 0xbb8adedb, 0x65229958, 0x08453206, 0x88121302, 0x4c344955, 0x2c02f10c, 0x4887f823, 0xf3818583 };
    uint8_t h[32]; uint64_t at = (entry >> 40) << d.shift; if (!read_at(d.h, at, h, 32)) return nullptr;
    *hash = (uint64_t)(u32(h + 4) ^ X[0]) << 32 | (u32(h) ^ X[0]); uint32_t a = u32(h + 8) ^ X[1], b = u32(h + 12) ^ X[2], full = d.version != 2 ? a : b, n = d.version != 2 ? b : a, m5[4] = { u32(h + 16) ^ X[3], u32(h + 20) ^ X[0], u32(h + 24) ^ X[0], u32(h + 28) ^ X[1] };
    if (n < 16 || n > most || full > 0x20000000) return nullptr;
    uint8_t *p = (uint8_t *)malloc(n + 8); if (!p || !read_at(d.h, at + 32, p, n)) { free(p); return nullptr; }
    uint32_t low = (uint32_t)*hash, s[2] = {}; uint64_t seed = 0; if (d.version == 2) { memcpy(&seed, (uint8_t *)m5 + low % 2 * 8, 8); s[0] = (uint32_t)seed; s[1] = (uint32_t)(seed >> 32); }
    for (uint32_t i = 0; i < n; i += 8) { // 8 at a time, the end is read past by up to 7, which were allocated
        int k = 2 * (int)(((uint64_t)low + seed + i / 11) % 4); uint32_t v[2]; memcpy(v, p + i, 8); v[0] ^= K[k] ^ s[0]; v[1] ^= K[k + 1] ^ s[1]; memcpy(p + i, v, 8);
    }
    uint8_t *o = unpack_game(p, n, full, size); free(p); return o;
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
static bool wanted(uint64_t name) { for (auto &g : GESTURES) for (auto h : g.hash) if (h == name) return true; return false; }
static bool mtar_cut(const uint8_t *d, size_t n, std::vector<uint8_t> &out) // the same with only the gestures in it: the game has little room for more
{
    std::vector<Clip> all, keep; if (!mtar_list(d, n, all)) return false;
    const uint32_t bones = u32(d + 0x14); std::vector<uint32_t> starts = { (uint32_t)n };
    for (auto &c : all) { starts.push_back(c.at); if (c.end) starts.push_back(c.end); if (wanted(c.name)) keep.push_back(c); }
    std::sort(starts.begin(), starts.end()); auto until = [&](uint32_t at) { auto i = std::upper_bound(starts.begin(), starts.end(), at); return i == starts.end() ? (uint32_t)n : *i; }; // these don't say how long they are: up to what comes next
    const uint32_t stop = until(bones); if (keep.empty() || bones >= n || stop - bones > 0x100000) return false;
    auto pad = [&] { while (out.size() & 15) out.push_back(0); }; auto put32 = [&](size_t at, uint32_t v) { memcpy(&out[at], &v, 4); }; auto add = [&](uint32_t from, uint32_t to) { uint32_t at = (uint32_t)out.size(); out.insert(out.end(), d + from, d + to); pad(); return at; };
    out.assign(0x20 + keep.size() * 32, 0); memcpy(&out[0], d, 0x14); put32(4, (uint32_t)keep.size()); put32(0x14, add(bones, stop)); // what else the header and the entries have points to other places in the file. The game does without
    for (size_t k = 0; k < keep.size(); k++) { const Clip &c = keep[k]; uint32_t at = add(c.at, c.at + c.size + c.extra); memcpy(&out[0x20 + k * 32], c.entry, 18); put32(0x28 + k * 32, at); }
    for (size_t k = 0; k < keep.size(); k++) if (uint32_t e = keep[k].end) { uint32_t at = add(e, until(e)); put32(0x38 + k * 32, at); }
    return true;
}
static uint32_t gestures_in(const uint8_t *d, size_t n) // a bit for each that is complete
{
    std::vector<Clip> v; uint32_t r = 0; if (!mtar_list(d, n, v)) return 0;
    std::set<uint64_t> in; for (auto &c : v) in.insert(c.name);
    for (int i = 0; i < NGESTURES; i++) { bool ok = true; for (auto h : GESTURES[i].hash) ok = ok && in.count(h); if (ok) r |= 1u << i; }
    return r;
}
static std::vector<uint8_t> make_pack(const char *path, const uint8_t *d, size_t n, bool is_fpkd) // with one file in it
{
    size_t len = strlen(path), data = (48 + 48 + len + 1 + 15) & ~(size_t)15, size = (data + n + 15) & ~(size_t)15; std::vector<uint8_t> o(size); auto w = [&](size_t at, size_t v) { uint32_t x = (uint32_t)v; memcpy(&o[at], &x, 4); };
    memcpy(&o[0], "foxfpk", 6); o[6] = is_fpkd ? 'd' : 0; memcpy(&o[7], "win", 3); w(10, size); w(32, 2); w(36, 1); w(48, data); w(56, n); w(64, 96); w(72, len); memcpy(&o[96], path, len); memcpy(&o[data], d, n); return o;
}

// ---- finding them ----
struct Best { int seen = 0; uint32_t have = 0; std::vector<uint8_t> mtar; std::string from; };
static void look_in(void *arg, const char *name, const uint8_t *d, uint32_t n)
{
    Best &b = *(Best *)arg; size_t l = strlen(name); if (l < 5 || strcmp(name + l - 5, ".mtar")) return;
    uint32_t h = gestures_in(d, n); if (b.seen++ < 3 || h) { std::vector<Clip> v; bool ok = mtar_list(d, n, v); put("gestures: %s, %u bytes, %s, %d animations, %d gestures (header %08x %x %x %x %x)", name, n, ok ? "readable" : "another kind", (int)v.size(), __builtin_popcount(h), n >= 32 ? u32(d) : 0, n >= 32 ? u32(d + 4) : 0, n >= 32 ? u32(d + 0x14) : 0, n >= 32 ? u32(d + 0x18) : 0, n >= 32 ? u32(d + 0x1c) : 0); }
    if (__builtin_popcount(h) <= __builtin_popcount(b.have)) return;
    std::vector<uint8_t> o; if (mtar_cut(d, n, o)) { b.have = h; b.mtar.swap(o); b.from = name; } else put("! gestures: %s is laid out in another way", name);
}
static DWORD WINAPI find_thread(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); DWORD t0 = GetTickCount(); std::wstring dir = g_home.substr(0, g_home.find_last_of(L'\\')) + L"\\mgo\\"; Best best; bool any = false; int looked = 0; const uint32_t all = (1u << NGESTURES) - 1;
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
                uint64_t h = 0; size_t n = 0; uint8_t *p = dat_read(d, e, pass ? 0x4000000 : 0x20000000, &h, &n); looked++; uint32_t had = best.have;
                if (p && (pass || h == want)) fpk_list({ p, n }, look_in, &best);
                if (!pass && h == want && !p) put("! gestures: the pack could not be unpacked");
                if (best.have != had) put("gestures: %d in %016llx, %s", __builtin_popcount(best.have), (unsigned long long)h, best.from.c_str());
                free(p); if (best.have == all) break;
            }
        } while (best.have != all && FindNextFileW(f, &fd));
        FindClose(f);
    }
    if (!best.have) { // Infinite Heaven's, also when it is off
        ModP m; ModFile file; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &x : g_mods) for (auto &f : x->files) if (!m && f.hash == s_ih) { m = x; file = f; } }
        size_t n = 0; if (uint8_t *p = m ? mods_read(*m, file, &n) : nullptr) { fpk_list({ p, n }, look_in, &best); free(p); if (best.have) put("gestures: taken from %s", m->name.c_str()); }
    }
    if (best.have) {
        s_pack[0] = make_pack(GESTURE_MTAR, best.mtar.data(), best.mtar.size(), false); s_pack[1] = make_pack(GESTURE_FOX2, GESTURE_DATA, sizeof GESTURE_DATA, true);
        s_have = best.have; MemoryBarrier(); s_state = GESTURES_MGO; put("gestures: %d ready, %u bytes, %lu ms", __builtin_popcount(best.have), (unsigned)s_pack[0].size(), GetTickCount() - t0);
    } else { s_state = any ? GESTURES_UNKNOWN : GESTURES_NO_MGO; put("gestures: none found%s (%d packs looked at, %lu ms)", any ? "" : ", Metal Gear Online is not here", looked, GetTickCount() - t0); }
    return 0;
}
void gesture_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; s_pack_hash[0] = hash(GESTURE_PACK ".fpk"); s_pack_hash[1] = hash(GESTURE_PACK ".fpkd"); s_ih = hash("/Assets/tpp/pack/player/motion/ih/ih_additional_motion.fpk");
    if (HANDLE t = CreateThread(0, 0, find_thread, 0, 0, 0)) CloseHandle(t);
}
int gesture_state() { return s_ih && mods_index()->find(s_ih) >= 0 ? GESTURES_IH : s_state; }
bool gesture_there(int i) { int s = gesture_state(); return i >= 0 && i < NGESTURES && (s == GESTURES_IH || (s == GESTURES_MGO && s_have >> i & 1)); }
const uint8_t *gesture_pack(uint64_t h, size_t *size)
{
    if (s_state != GESTURES_MGO) return nullptr;
    for (int i = 0; i < 2; i++) if (h == s_pack_hash[i]) { *size = s_pack[i].size(); return s_pack[i].data(); }
    return nullptr;
}
int gesture_count() { return NGESTURES; }
const char *gesture_name(int i) { return i >= 0 && i < NGESTURES ? GESTURES[i].name : ""; }
const char *gesture_id(int i) { return i >= 0 && i < NGESTURES ? GESTURES[i].id : "-"; }
int gesture_find(const std::string &id) { for (int i = 0; i < NGESTURES; i++) if (id == GESTURES[i].id) return i; return -1; }
std::string gesture_clip(int i, int part) { return std::string(GESTURE_CLIPS) + GESTURES[i].clip[part] + ".gani"; }
const char *gesture_pack_path() { return GESTURE_PACK ".fpk"; }
