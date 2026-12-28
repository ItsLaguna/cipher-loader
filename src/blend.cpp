// The movement between the gestures that are held. Metal Gear Online mixes their poses by where the stick is, so turning it makes a dance
// of them. This game can only go from one animation to another. So it plays one that Cipher made, which is a single pose, and that
// pose is mixed here and written into it for every picture. It is in the game's memory with the other animations, and is found when they are loaded.
#include "common.h"
#include "fpk.h"
#include "gestures.h"
#include "scan.h"
#include <math.h>
#include <array>
#include <atomic>
#include <memory>
enum { PARTS = 18, SEGS = 56, FRAMES = 60, BITS = 12, HEADS = 28, BASE = 27 }; // BASE: the gestures that are not swapped ones
static const uint64_t PATH = (1ull << 50) - 1;
typedef std::array<float, 4> V4; typedef std::array<V4, SEGS> Pose;
struct Moves { std::vector<Pose> at; }; // one for each frame, and the first one again
static std::atomic<Moves *> s_moves[BASE][2]; static std::atomic<uint8_t *> s_live, s_table; static std::vector<uint8_t> s_mtar; static std::vector<uint8_t> s_kind; static std::mutex s_mtx;
static uint32_t u32(const void *p) { uint32_t v; memcpy(&v, p, 4); return v; }

// ---- reading and writing a pose ----
static uint32_t bits(const uint8_t *d, size_t at, int n) { uint64_t v = 0; memcpy(&v, d + (at >> 3), 7); return (uint32_t)(v >> (at & 7)) & ((1u << n) - 1); }
static float half(uint16_t h) { uint32_t e = h & 0x7c00, x = (e ? (e + 0x1dc00) << 13 : 0) | (uint32_t)(h & 0x3ff) << 13 | (uint32_t)(h & 0x8000) << 16; float f; memcpy(&f, &x, 4); return f; }
static bool is_turn(int kind) { return kind == 0 || kind == 5; }
static V4 read_key(const uint8_t *d, size_t bit, int kind, int n) // a turn: half the angle, and an axis whose three parts add up to 1, with a sign for each
{
    V4 v = {}; if (!is_turn(kind)) { for (int i = 0; i < 3; i++) if (n == 32) { uint32_t x = bits(d, bit + i * 32, 16) | bits(d, bit + i * 32 + 16, 16) << 16; memcpy(&v[i], &x, 4); } else v[i] = half((uint16_t)bits(d, bit + i * 16, 16)); return v; }
    const float most = (float)((1 << n) - 1), a = bits(d, bit, n) / most * 1.57079633f; float x[3] = { bits(d, bit + n, n) / most, bits(d, bit + 2 * n, n) / most, 0 }; x[2] = 1 - x[0] - x[1];
    const float l = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]), s = sinf(a) / (l > 0 ? l : 1); for (int i = 0; i < 3; i++) v[i] = x[i] * s * (bits(d, bit + 3 * n + i, 1) ? -1 : 1);
    v[3] = cosf(a); return v;
}
static uint64_t turn_key(const V4 &q) // in 39 bits
{
    const float flip = q[3] < 0 ? -1 : 1, l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]), sum = fabsf(q[0]) + fabsf(q[1]) + fabsf(q[2]), most = (1 << BITS) - 1; uint64_t k = 0, x = 0, y = 0;
    if (sum > 1e-7f) { k = (uint64_t)lroundf(atan2f(l, fabsf(q[3])) / 1.57079633f * most); x = (uint64_t)lroundf(fabsf(q[0]) / sum * most); y = std::min((uint64_t)lroundf(fabsf(q[1]) / sum * most), (uint64_t)most - x); }
    k = std::min(k, (uint64_t)most) | x << BITS | y << 2 * BITS; for (int i = 0; i < 3; i++) if (q[i] * flip < 0) k |= 1ull << (3 * BITS + i);
    return k;
}
static size_t seg_size(int kind) { return is_turn(kind) ? ((3 * BITS + 3) * (FRAMES + 1) + 8 * FRAMES + 15) / 16 * 2 : 12 + 13 * FRAMES + (FRAMES * 13 & 1); }
static size_t live_size() { size_t n = HEADS + SEGS * 4 + 16; for (int k : s_kind) n += seg_size(k); return (n + 8 + 15) & ~(size_t)15; }
static void live_write(uint8_t *c, const Pose &p) // the same for each of its frames
{
    size_t at = HEADS + SEGS * 4 + 16;
    for (int s = 0; s < SEGS; s++) {
        uint8_t *o = c + at; at += seg_size(s_kind[s]);
        if (!is_turn(s_kind[s])) { memcpy(o, p[s].data(), 12); for (int f = 0; f < FRAMES; f++) memcpy(o + 13 + f * 13, p[s].data(), 12); continue; } // the byte between them says for how many frames, and is there already
        const uint64_t key = turn_key(p[s]) | 1ull << (3 * BITS + 3); uint64_t have = 0; int n = 0; size_t to = 0; // each with that number after it, which is 1
        for (int f = 0; f <= FRAMES; f++) { // 47 bits at a time
            const int w = f < FRAMES ? 47 : 39; const uint64_t k = f < FRAMES ? key : key & ((1ull << 39) - 1); have |= k << n; n += w;
            while (n >= 8) { o[to++] = (uint8_t)have; have >>= 8; n -= 8; }
        }
        if (n) o[to++] = (uint8_t)have;
    }
}
std::vector<uint8_t> blend_clip(const std::vector<std::vector<uint8_t>> &layout) // as it is before anything is written to it
{
    std::lock_guard<std::mutex> lk(s_mtx); if (layout.size() != PARTS) return {};
    std::vector<uint8_t> kind; for (auto &p : layout) for (uint8_t k : p) kind.push_back(k); if (kind.size() != SEGS) return {};
    if (s_kind.empty()) s_kind = kind; else if (s_kind != kind) return {};
    std::vector<uint8_t> c(live_size()); const uint32_t frames = FRAMES; memcpy(&c[0], &frames, 4); memset(&c[8], 1, PARTS); size_t at = HEADS + SEGS * 4 + 16; // 1, for each part: it starts over at the end. Without it the game stops reading there
    for (int s = 0; s < SEGS; s++) { const size_t head = HEADS + s * 4; const uint32_t h = (uint32_t)(at - head) << 8 | (is_turn(kind[s]) ? BITS : 32); memcpy(&c[head], &h, 4); if (!is_turn(kind[s])) for (int f = 0; f < FRAMES; f++) c[at + 12 + f * 13] = 1; at += seg_size(kind[s]); }
    Pose none; for (auto &v : none) v = { 0, 0, 0, 1 }; live_write(c.data(), none); return c;
}

// ---- the poses of each gesture ----
static Moves *read_moves(const uint8_t *c, size_t n)
{
    const uint32_t frames = u32(c); const size_t flags = 8 + c[5] * 8, heads = flags + 20; if (!frames || frames > 2000 || heads + SEGS * 4 > n) return nullptr;
    auto m = std::make_unique<Moves>(); m->at.resize(frames + 1); static const uint8_t COUNT[PARTS] = { 2, 2, 1, 1, 1, 1, 3, 1, 3, 1, 2, 1, 2, 1, 1, 1, 16, 16 }; std::vector<uint8_t> d(c, c + n); d.resize(n + 16);
    for (int k = 0, s = 0; k < PARTS; k++) for (int j = 0; j < COUNT[k]; j++, s++) {
        const size_t head = heads + s * 4; const uint32_t h = u32(c + head), b = h & 255; const int kind = s_kind[s]; if (!(h >> 8) || !b) { for (auto &p : m->at) p[s] = { 0, 0, 0, 1 }; continue; }
        size_t bit = (head + (h >> 8)) * 8; const size_t wide = is_turn(kind) ? 3 * b + 3 : 3 * b; if (bit + wide > n * 8) return nullptr;
        V4 was = read_key(d.data(), bit, kind, b); m->at[0][s] = was; bit += wide; uint32_t f = 0;
        while (!(c[flags + k] & 4) && f < frames) {
            if (bit + 8 + wide > n * 8) return nullptr;
            const uint32_t step = bits(d.data(), bit, 8); if (!step) return nullptr;
            const V4 now = read_key(d.data(), bit + 8, kind, b); bit += 8 + wide; float dot = 0; for (int i = 0; i < 4; i++) dot += was[i] * now[i];
            const float sign = is_turn(kind) && dot < 0 ? -1 : 1; for (uint32_t i = 1; i <= step && f + i <= frames; i++) for (int x = 0; x < 4; x++) m->at[f + i][s][x] = was[x] + (now[x] * sign - was[x]) * i / step;
            f += step; was = now;
        }
        for (f++; f <= frames; f++) m->at[f][s] = was;
    }
    return m.release();
}
void blend_source(const std::vector<uint8_t> &mtar) { std::lock_guard<std::mutex> lk(s_mtx); s_mtar = mtar; }
static DWORD WINAPI prepare(void *)
{
    std::lock_guard<std::mutex> lk(s_mtx); if (s_kind.empty() || s_mtar.empty()) return 0;
    LARGE_INTEGER a, b, f; QueryPerformanceCounter(&a); int n = 0, bad = 0; const uint32_t count = u32(&s_mtar[4]);
    for (int g = 0; g < BASE; g++) for (int m = 0; m < 2; m++) if (!s_moves[g][m]) for (uint32_t i = 0; i < count; i++) {
        const uint8_t *e = &s_mtar[0x20 + i * 32]; uint64_t name; memcpy(&name, e, 8); if ((name & PATH) != GESTURES[g].hash[1]) continue;
        uint16_t size; memcpy(&size, e + 12, 2); const size_t at = u32(e + 8), len = size * 16u; if (at + len > s_mtar.size()) break;
        std::vector<uint8_t> c(s_mtar.begin() + at, s_mtar.begin() + at + len); if (m && !gesture_swap(c, s_mtar)) { bad++; break; }
        if (Moves *x = read_moves(c.data(), c.size())) { s_moves[g][m] = x; n++; } else bad++;
        break;
    }
    QueryPerformanceCounter(&b); QueryPerformanceFrequency(&f); if (n || bad) put("gestures: %d poses ready to be mixed%s, %.1f ms", n, bad ? ", some could not be read" : "", (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart); return 0;
}
void blend_prepare() { if (HANDLE t = CreateThread(0, 0, prepare, 0, 0, 0)) CloseHandle(t); }

// ---- mixing them ----
static struct { std::mutex mtx; float x = 0, y = 0; int first = -1; int slot[8] = { -1, -1, -1, -1, -1, -1, -1, -1 }; bool swapped = false; } s_in;
static float s_weight[BASE * 2]; static double s_time; static LARGE_INTEGER s_last;
void blend_input(float x, float y, int first, const int *slots, bool swapped) { std::lock_guard<std::mutex> lk(s_in.mtx); s_in.x = x; s_in.y = y; s_in.first = first; memcpy(s_in.slot, slots, sizeof s_in.slot); s_in.swapped = swapped; }
bool gesture_dance(int g) { return g >= 0 && g < NGESTURES && strstr(GESTURES[g].id, "Dance"); }
static int key_of(int g, bool swapped) { if (g < 0 || g >= NGESTURES) return -1; int of = GESTURES[g].of, b = of < 0 ? g : of; return b * 2 + ((of >= 0) != (swapped && !gesture_dance(g))); }
static void wanted(float *w) // how much of each. As in Metal Gear Online, with up to eight directions. An empty one is left out, and its neighbours meet
{
    float x, y; int first, slot[8]; bool swapped; { std::lock_guard<std::mutex> lk(s_in.mtx); x = s_in.x; y = s_in.y; first = s_in.first; memcpy(slot, s_in.slot, sizeof slot); swapped = s_in.swapped; }
    memset(w, 0, sizeof s_weight); auto add = [&](int g, float v) { const int k = key_of(g, swapped); if (k >= 0 && k < BASE * 2) w[k] += v; };
    float t = (std::min(sqrtf(x * x + y * y), .95f) - .25f) / .7f; t = t < 0 ? 0 : t > 1 ? 1 : t; const float rest = (1 - t) * (1 - t); int n = 0; for (int s : slot) n += s >= 0;
    if (!n || t <= 0) { add(first, 1); return; }
    const float a = fmodf(atan2f(x, y) / 6.2831853f * 8 + 8, 8); int lo = (int)a % 8, hi = (lo + 1) % 8; float under = a - (int)a, over = 1 - under; // from the top, clockwise
    for (int i = 0; i < 8 && slot[lo] < 0; i++) { lo = (lo + 7) % 8; under++; }
    for (int i = 0; i < 8 && slot[hi] < 0; i++) { hi = (hi + 1) % 8; over++; }
    const float gap = under + over; float m = gap > 0 ? (under / gap - 1 / 6.f) * 1.5f : 0; m = m < 0 ? 0 : m > 1 ? 1 : m; // it stays the same for a sixth on both sides
    add(first, rest); add(slot[lo], (1 - rest) * (1 - m)); add(slot[hi], (1 - rest) * m);
}
void blend_begin(int g) { memset(s_weight, 0, sizeof s_weight); const int k = key_of(g, false); if (k >= 0) s_weight[k] = 1; s_time = 0; s_last.QuadPart = 0; } // on the game's thread, like blend_step
bool blend_ready(int g) // can it be done with this one?
{
    const int k = key_of(g, false); if (k < 0 || !s_moves[k / 2][k & 1]) return false;
    uint8_t *t = s_table, *c = s_live; if (!t || !c || IsBadReadPtr(t, 0x20) || u32(t) != 0x0c012b72 || IsBadWritePtr(c, live_size())) return false;
    const uint32_t h = u32(c + HEADS); return u32(c) == FRAMES && h == ((uint32_t)(SEGS * 4 + 16) << 8 | BITS);
}
bool blend_swapped(int g) { std::lock_guard<std::mutex> lk(s_in.mtx); return s_in.swapped && !gesture_dance(g); }
uint64_t blend_name() { return GESTURE_LIVE; }
void blend_step(bool started) // for every picture. started: the pose itself plays, not the way to it
{
    LARGE_INTEGER now, f; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&f); float dt = s_last.QuadPart ? (float)(now.QuadPart - s_last.QuadPart) / f.QuadPart : 0; s_last = now; if (dt < 0) dt = 0; if (dt > .1f) dt = .1f;
    if (started) {
        float w[BASE * 2], most = 0, sum = 0; wanted(w); for (int i = 0; i < BASE * 2; i++) { if (w[i] > 0 && !s_moves[i / 2][i & 1]) w[i] = 0; sum += w[i]; }
        if (sum > 0) { for (int i = 0; i < BASE * 2; i++) { w[i] /= sum; most = std::max(most, fabsf(w[i] - s_weight[i])); } const float k = most > 0 ? std::min(1.f, dt * 6 / most) : 0; for (int i = 0; i < BASE * 2; i++) { s_weight[i] += (w[i] - s_weight[i]) * k; if (s_weight[i] < 1e-4f) s_weight[i] = 0; } } // a sixth of a second from one to another
        s_time += dt * 60;
    }
    int top = 0; for (int i = 1; i < BASE * 2; i++) if (s_weight[i] > s_weight[top]) top = i;
    auto at = [&](int i, int s) { const Moves &m = *s_moves[i / 2][i & 1]; const size_t n = m.at.size() - 1; const double t = fmod(s_time, (double)n); const size_t a = std::min((size_t)t, n - 1); const float k = (float)(t - a); const V4 &p = m.at[a][s], &q = m.at[a + 1][s]; float dot = 0; for (int x = 0; x < 4; x++) dot += p[x] * q[x]; const float sign = is_turn(s_kind[s]) && dot < 0 ? -1 : 1; V4 r; for (int x = 0; x < 4; x++) r[x] = p[x] + (q[x] * sign - p[x]) * k; return r; };
    if (!s_moves[top / 2][top & 1]) return;
    Pose out; for (int s = 0; s < SEGS; s++) {
        const V4 ref = at(top, s); V4 r = {}; const bool turn = is_turn(s_kind[s]); float all = 0;
        for (int i = 0; i < BASE * 2; i++) if (const float w = s_weight[i]; w > 0 && s_moves[i / 2][i & 1]) { const V4 v = i == top ? ref : at(i, s); float dot = 0; for (int x = 0; x < 4; x++) dot += v[x] * ref[x]; const float k = turn && dot < 0 ? -w : w; for (int x = 0; x < 4; x++) r[x] += v[x] * k; all += w; }
        float l = turn ? sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2] + r[3] * r[3]) : all; if (!(l > 1e-6f)) { r = ref; l = 1; } for (float &x : r) x /= l;
        out[s] = r;
    }
    live_write(s_live, out);
}

// ---- knocking ----
// Soldiers knock with their knuckles, Snake and the avatar on the metal arm: two sets of animations, and the game's data says who has which. In an outfit
// without that arm the avatar gets the soldiers'. For each animation of a loaded set the game has a note: its name, the set, what goes with it, its length
// and its number in the set. From the third on they are swapped, so the game plays the other one under the same name.
static const uint64_t KNOCKS[6][2] = { { 0x29e025682385dull, 0x1ea11b66ae6e5ull }, { 0x2a810a7bdc855ull, 0x116a0882b2870ull }, { 0x113c677cde1ddull, 0x2dbeccc92c873ull }, { 0x296e248a66561ull, 0x2f791542c0591ull }, { 0x624ccc31fd7dull, 0x2814a56abc9abull }, { 0x79bc59e55342ull, 0x1c8eee8cf9dd7ull } }; // for each way to stand, lie or crouch
namespace { struct KnockSet { uint8_t *file, *data; uint32_t count; int at[6][2]; bool swapped; }; } static KnockSet s_knock[4]; static std::mutex s_knock_mtx;
static uint8_t *note(const KnockSet &k, int i) { uint8_t *l; memcpy(&l, k.file + 0x88, 8); return l + i * 40; }
static bool knock_there(const KnockSet &k) // is it still the same one?
{
    uint8_t *d, *l; if (!k.file || IsBadReadPtr(k.file, 0xa0)) return false; memcpy(&d, k.file + 0x98, 8); memcpy(&l, k.file + 0x88, 8); if (d != k.data || u32(k.file + 0x84) != k.count || IsBadReadPtr(d, 0x20 + k.count * 32) || u32(d) != 0x0c012b72 || u32(d + 4) != k.count || IsBadWritePtr(l, k.count * 40)) return false;
    for (auto &p : k.at) for (int i : p) if (i >= 0) { uint8_t *of; memcpy(&of, note(k, i) + 8, 8); if (of != k.file) return false; } return true;
}
static void knock_found(uint8_t *file, uint8_t *d, uint32_t n)
{
    KnockSet k = { file, d, n, {}, false }; int both = 0, one = 0; for (int p = 0; p < 6; p++) { for (int j = 0; j < 2; j++) { k.at[p][j] = -1; for (uint32_t i = 0; i < n; i++) { uint64_t name; memcpy(&name, d + 0x20 + i * 32, 8); if ((name & PATH) == KNOCKS[p][j]) { k.at[p][j] = (int)i; one++; break; } } } if (k.at[p][0] >= 0 && k.at[p][1] >= 0) both++; }
    if (!one) return; put("knocking: %d of 6 animations have the soldiers' next to them, %d in this set", both, one);
    std::lock_guard<std::mutex> lk(s_knock_mtx); if (!knock_there(k)) { put("! knocking: the notes of the set are laid out in another way"); return; } KnockSet *to = nullptr; for (auto &x : s_knock) if (x.file == file) to = &x; if (!to) for (auto &x : s_knock) if (!to && !knock_there(x)) to = &x; if (to) *to = k;
}
void knock_moves(bool soldier) // every frame, on the thread that updates the player
{
    std::lock_guard<std::mutex> lk(s_knock_mtx); for (auto &k : s_knock) if (k.file && k.swapped != soldier) {
        if (!knock_there(k)) { k.file = nullptr; continue; } for (auto &p : k.at) if (p[0] >= 0 && p[1] >= 0) { uint8_t t[16], *a = note(k, p[0]) + 0x18, *b = note(k, p[1]) + 0x18; memcpy(t, a, 16); memcpy(a, b, 16); memcpy(b, t, 16); }
        k.swapped = soldier; static int said; if (said++ < 10) put("knocking: like %s", soldier ? "a soldier" : "Snake"); }
}
// The two of a pair can also be in two sets that are both loaded. Then the soldiers' is handed out when the game asks for the other one
typedef uint8_t *(*FindFn)(uint8_t *, uint64_t); static FindFn o_find;
static uint8_t *h_find(uint8_t *file, uint64_t name)
{
    uint8_t *r = o_find(file, name); if (!r) return r; int p = 0; while (p < 6 && (name & PATH) != KNOCKS[p][0]) p++; if (p == 6 || !look_own_arms()) return r;
    std::lock_guard<std::mutex> lk(s_knock_mtx); for (auto &k : s_knock) if (k.file == file && k.at[p][0] >= 0 && k.at[p][1] >= 0) return r; // these two are swapped
    for (auto &k : s_knock) if (k.file && k.at[p][1] >= 0 && k.at[p][0] < 0 && knock_there(k)) { static int said; if (said++ < 6) put("knocking: the soldiers' animation %d from the other set", p + 1); return note(k, k.at[p][1]); } return r;
}

// ---- where it is ----
typedef void *(*LoadFn)(uint8_t *, void *); static LoadFn o_load;
static void *h_load(uint8_t *file, void *result) // each time the game has loaded a set of animations
{
    void *r = o_load(file, result); uint8_t *d = *(uint8_t **)(file + 0x60);
    if (d && !IsBadReadPtr(d, 0x20) && u32(d) == 0x0c012b72 && (u32(d + 0x10) >> 16 & 0x1000)) { const uint32_t n = u32(d + 4); if (n < 100000 && !IsBadReadPtr(d, 0x20 + n * 32)) knock_found(file, d, n); if (n < 4096 && !IsBadReadPtr(d, 0x20 + n * 32)) for (uint32_t i = 0; i < n; i++) { uint64_t name; memcpy(&name, d + 0x20 + i * 32, 8); if ((name & PATH) != GESTURE_LIVE) continue; s_table = d; s_live = d + u32(d + 0x28 + i * 32); put("gestures: the pose to mix is at %p", (void *)s_live.load()); break; } }
    return r;
}
void blend_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    // MtarFile's. CaarFile, for the camera's animations, has one that looks much the same
    static const uint8_t SIG[] = { 0x4c,0x89,0xbb,0x98,0,0,0,0x41,0x8b,0x47,0x04,0xba,0x08,0,0,0 }, HEAD[] = { 0x40,0x53,0x41,0x56,0x48,0x83,0xec,0x28,0x4c,0x8b,0xf2,0x48,0x8d,0x54,0x24,0x50,0x48,0x8b,0xd9,0xe8 };
    uint8_t *f = nullptr; const int n = scan_one(base, SIG, sizeof SIG, &f); if (n == 1 && !memcmp(f - 0x5d, HEAD, sizeof HEAD)) o_load = (LoadFn)hook(f - 0x5d, 16, (void *)h_load); // 16 bytes are 5 whole instructions
    static const uint8_t FIND[] = { 0x48,0x83,0xec,0x28,0x48,0x8b,0x81,0x98,0,0,0,0x4c,0x8b,0xd9,0x48,0x85,0xc0,0x74,0x3b,0xb9,0,0x10,0,0 }; uint8_t *g = base + 0x1a754c0; // 14 bytes are 3 whole instructions
    if (o_load && !IsBadReadPtr(g, sizeof FIND) && !memcmp(g, FIND, sizeof FIND)) o_find = (FindFn)hook(g, 14, (void *)h_find); if (!o_find) put("! knocking: animations can't be looked up in this version");
    put(o_load ? "gestures: their poses can be mixed" : "! gestures: their poses can't be mixed in this version (%d)", n);
}
