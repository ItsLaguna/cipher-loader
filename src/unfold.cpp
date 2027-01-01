// How the Fulton trap opens its legs once it is placed, and looks around after that. Both are Metal Gear Online's own animations, read from the player's
// copy. This game shows what is placed without any animation, but with the same class as Metal Gear Online, and that can still turn each bone. So the
// turns are read here, and given to the bones one by one.
#include "common.h"
#include <algorithm>
#include <map>
#include <memory>
#include <cmath>
typedef std::vector<uint8_t> Bytes; struct Turn { float x = 0, y = 0, z = 0, w = 1; };
struct Clip { uint32_t frames = 0; std::map<uint32_t, std::vector<Turn>> turn; }; // for each bone, by its name, one for each frame
static Clip s_open, s_look; static bool s_read; static const float RATE = 60; // frames in a second
template <class T> static T get(const void *p, size_t at) { T v; memcpy(&v, (const uint8_t *)p + at, sizeof v); return v; }
static bool clip_read(const Bytes &d, size_t at, const std::vector<std::pair<uint32_t, int>> &units, Clip *to) // frames, a flag for each unit, then where each track is
{
    if (at + 64 > d.size()) return false; const uint8_t *c = &d[at]; const size_t n = d.size() - at, flags = 8 + (size_t)c[5] * 8, heads = flags + (units.size() + 3) / 4 * 4; to->frames = get<uint32_t>(c, 0); to->turn.clear(); if (!to->frames || to->frames > 2000) return false;
    auto bits = [&](size_t bit, int k) { uint32_t v = 0; for (int i = 0; i < k; i++) v |= (uint32_t)(c[(bit + i) >> 3] >> ((bit + i) & 7) & 1) << i; return v; };
    for (size_t u = 0, s = 0; u < units.size(); u++) for (int j = 0; j < units[u].second; j++, s++) {
        if (flags + u >= n || heads + s * 4 + 4 > n) return false; const uint32_t h = get<uint32_t>(c, heads + s * 4), b = h & 255; if (j || !(h >> 8)) continue; // the first track of a unit is how it is turned. The second one is where it is, and nothing moves here
        if (b != 12 && b != 13 && b != 15) return false; size_t bit = (heads + s * 4 + (h >> 8)) * 8; const size_t wide = 3 * b + 3; const float most = (float)((1 << b) - 1);
        auto key = [&](Turn *t) { // half the angle, and an axis whose three parts add up to 1, with a sign for each
            if (bit + wide > n * 8) return false; const float a = bits(bit, b) / most * 1.57079633f; float x[3] = { bits(bit + b, b) / most, bits(bit + 2 * b, b) / most, 0 }; x[2] = 1 - x[0] - x[1]; const float l = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]), k = l > 0 ? sinf(a) / l : 0;
            for (int i = 0; i < 3; i++) x[i] *= bits(bit + 3 * b + i, 1) ? -k : k; *t = { x[0], x[1], x[2], cosf(a) }; bit += wide; return true; };
        std::vector<Turn> &all = to->turn[units[u].first]; all.resize(to->frames + 1); Turn was; if (!key(&was)) return false; all[0] = was; uint32_t f = 0;
        while (!(c[flags + u] & 4) && f < to->frames) { // 4: it stays the same
            if (bit + 8 > n * 8) return false; const uint32_t step = bits(bit, 8); bit += 8; Turn now; if (!step || !key(&now)) return false; if (was.x * now.x + was.y * now.y + was.z * now.z + was.w * now.w < 0) now = { -now.x, -now.y, -now.z, -now.w };
            for (uint32_t i = 1; i <= step && f + i <= to->frames; i++) { const float p = (float)i / step; Turn t = { was.x + (now.x - was.x) * p, was.y + (now.y - was.y) * p, was.z + (now.z - was.z) * p, was.w + (now.w - was.w) * p }; const float l = sqrtf(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w); if (!(l > .1f)) return false; all[f + i] = { t.x / l, t.y / l, t.z / l, t.w / l }; }
            f += step; was = now;
        }
        for (f++; f <= to->frames; f++) all[f] = was;
    }
    return !to->turn.empty();
}
bool unfold_read(const Bytes &d) // a file with animations: a list of them, and which bones they are for
{
    s_read = false; if (d.size() < 0x100) return false; const uint32_t clips = get<uint32_t>(&d[0], 4), units = get<uint16_t>(&d[0], 8); const size_t at = (size_t)get<uint32_t>(&d[0], 0x14) + 16; if (clips > 64 || units > 64 || 0x20 + clips * 32 > d.size() || at + 20 + units * 4 > d.size() || get<uint32_t>(&d[0], at) != units) return false;
    std::vector<std::pair<uint32_t, int>> u; for (uint32_t i = 0; i < units; i++) { const size_t o = at + get<uint32_t>(&d[0], at + 20 + i * 4); if (o + 8 > d.size()) return false; u.push_back({ get<uint32_t>(&d[0], o), d[o + 4] }); }
    bool open = false, look = false; for (uint32_t i = 0; i < clips; i++) { const uint64_t name = get<uint64_t>(&d[0], 0x20 + i * 32); const uint32_t o = get<uint32_t>(&d[0], 0x28 + i * 32); if (name == 0xfc519bd0602c4c25ull) open = clip_read(d, o, u, &s_open); if (name == 0xfc52a77d50175ef9ull) look = clip_read(d, o, u, &s_look); }
    return s_read = open && look;
}
static const float REST = 1.2f; // Metal Gear Online's ActivationTime: from when it is open until it is ready
float unfold_ready() { return s_read ? s_open.frames / RATE + REST : REST; } // seconds after it was placed
int unfold_frame(float seconds) { if (!s_read) return -1; const float f = (seconds < 0 ? 0 : seconds) * RATE; return f < s_open.frames + REST * RATE ? -1 - (int)f : (int)fmodf(f - s_open.frames - REST * RATE, (float)s_look.frames); } // of looking around, below 0 before that
struct Mat { alignas(16) float c[4][4]; }; // three axes and the place
static Mat times(const Mat &a, const Turn &q, const float *at)
{
    const float x = q.x, y = q.y, z = q.z, w = q.w, r[4][4] = { { 1 - 2 * (y * y + z * z), 2 * (x * y + w * z), 2 * (x * z - w * y), 0 }, { 2 * (x * y - w * z), 1 - 2 * (x * x + z * z), 2 * (y * z + w * x), 0 }, { 2 * (x * z + w * y), 2 * (y * z - w * x), 1 - 2 * (x * x + y * y), 0 }, { at[0], at[1], at[2], 1 } };
    Mat m; for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) m.c[i][k] = a.c[0][k] * r[i][0] + a.c[1][k] * r[i][1] + a.c[2][k] * r[i][2] + a.c[3][k] * r[i][3]; return m;
}
// The object that holds the models of what is placed: the models at 0x58. A model: where it is at 0x40, its bones from 0xa0 on, how they are kept at 0x1a0.
// A model is only drawn anew if something says that it changed. Setting its place does, at 0x90, and with the last argument the bones are left as they are. Metal Gear Online does it that way, too.
// The bones: their names at 0x48, their parents and places at 0x50, how many at 0x58. Turning one is the function at 0x170, which wants to know where it is in the world.
// When someone comes close it turns to him: one bone turns all of the upper part, another one tilts the barrel. The barrel is on that one, too, and points along its second axis once it is open.
static const int TURNS = 9, TILTS = 10;
static void swing(Mat *all, const int *up, int n, int from, const float *axis, float a) // that bone and all that hang on it, around where it is
{
    const float c = cosf(a), s = sinf(a), x = axis[0], y = axis[1], z = axis[2], t = 1 - c, r[3][3] = { { t * x * x + c, t * x * y + s * z, t * x * z - s * y }, { t * x * y - s * z, t * y * y + c, t * y * z + s * x }, { t * x * z + s * y, t * y * z - s * x, t * z * z + c } }; bool with[12] = {}; const float at[3] = { all[from].c[3][0], all[from].c[3][1], all[from].c[3][2] };
    for (int i = 0; i < n; i++) { with[i] = i == from || (up[i] >= 0 && with[up[i]]); if (!with[i]) continue; for (int k = 0; k < 4; k++) { float *v = all[i].c[k], w[3]; for (int j = 0; j < 3; j++) w[j] = k == 3 ? v[j] - at[j] : v[j]; for (int j = 0; j < 3; j++) v[j] = w[0] * r[0][j] + w[1] * r[1][j] + w[2] * r[2][j] + (k == 3 ? at[j] : 0); } }
}
static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static bool aim(Mat *all, const int *up, int n, const float *at, float how) // how: 0 to 1
{
    float y[3] = { all[0].c[1][0], all[0].c[1][1], all[0].c[1][2] }; float l = sqrtf(dot(y, y)); if (!(l > .01f)) return false; for (float &v : y) v /= l;
    for (int step = 0; step < 2; step++) {
        const int bone = step ? TILTS : TURNS; float f[3], d[3], axis[3]; for (int i = 0; i < 3; i++) { f[i] = all[TILTS].c[1][i]; d[i] = at[i] - all[step ? TILTS : TURNS].c[3][i]; } const float fu = dot(f, y), du = dot(d, y); float a, b; float fh[3], dh[3]; for (int i = 0; i < 3; i++) { fh[i] = f[i] - y[i] * fu; dh[i] = d[i] - y[i] * du; }
        const float fl = sqrtf(dot(fh, fh)), dl = sqrtf(dot(dh, dh)); if (!(fl > .01f) || !(dl > .01f)) continue; const float side[3] = { y[1] * fh[2] - y[2] * fh[1], y[2] * fh[0] - y[0] * fh[2], y[0] * fh[1] - y[1] * fh[0] };
        if (!step) { a = atan2f(dot(side, dh), dot(fh, dh)); for (int i = 0; i < 3; i++) axis[i] = y[i]; }
        else { a = -(atan2f(du, dl) - atan2f(fu, fl)); b = sqrtf(dot(side, side)); for (int i = 0; i < 3; i++) axis[i] = side[i] / b; }
        swing(all, up, n, bone, axis, a * how);
    }
    return true;
}
bool unfold_pose(uint8_t *base, uint8_t *pool, uint32_t slot, float seconds, const float *target, float how, float *dist)
{
    static int no; auto stop = [&](const char *why) { if (no++ < 3) put("! gadgets: the Fulton trap can't open: %s", why); return false; }; if (!s_read || no > 2) return false;
    if (IsBadReadPtr(pool, 0x60) || *(uint8_t **)pool != base + 0x22e2970) return stop("another holder"); uint8_t **models = get<uint8_t **>(pool, 0x58); if (IsBadReadPtr(models, (slot + 1) * 8)) return stop("no models"); uint8_t *m = models[slot]; if (!m) return false; // not there yet
    if (IsBadReadPtr(m, 0x1a4) || get<uint32_t>(m, 0x1a0) != 1) return stop("its bones are kept in another way"); const int n = get<int16_t>(m, 0xf8); const uint32_t *name = get<uint32_t *>(m, 0xe8); const uint8_t *rest = get<uint8_t *>(m, 0xf0); if (n != 12 || IsBadReadPtr(name, n * 4) || IsBadReadPtr(rest, n * 32)) return false; // that of the mine, while there is no other
    const float f = (seconds < 0 ? 0 : seconds) * RATE, end = (float)s_open.frames, wait = REST * RATE; const bool opens = f < end + wait; const Clip &c = opens ? s_open : s_look; const float at = opens ? std::min(f, end) : fmodf(f - end - wait, (float)s_look.frames); const uint32_t a = std::min((uint32_t)at, c.frames), b = std::min(a + 1, c.frames); const float p = at - a;
    Mat all[12], here; int ups[12]; memcpy(&here, m + 0x40, 64);
    for (int i = 0; i < n; i++) {
        const int up = get<int32_t>(rest, i * 32); if (up >= i || up < -1) return stop("its bones come in another order"); ups[i] = up; Turn t; const auto k = c.turn.find(name[i]);
        if (k != c.turn.end()) { const Turn &q = k->second[a]; Turn r = k->second[b]; if (q.x * r.x + q.y * r.y + q.z * r.z + q.w * r.w < 0) r = { -r.x, -r.y, -r.z, -r.w }; t = { q.x + (r.x - q.x) * p, q.y + (r.y - q.y) * p, q.z + (r.z - q.z) * p, q.w + (r.w - q.w) * p }; const float l = sqrtf(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w); t = { t.x / l, t.y / l, t.z / l, t.w / l }; }
        all[i] = times(up < 0 ? here : all[up], t, (const float *)(rest + i * 32 + 16));
    }
    if (target) { if (how > 0) aim(all, ups, n, target, how); if (dist) { float d = 0; for (int i = 0; i < 3; i++) d += (target[i] - all[TILTS].c[3][i]) * (target[i] - all[TILTS].c[3][i]); *dist = sqrtf(d); } }
    (*(void (***)(void *, uint32_t, const Mat *, bool))pool)[0x90 / 8](pool, slot, &here, true);
    auto turn = (void (*)(void *, uint32_t, uint32_t, const Mat *))(*(void ***)pool)[0x170 / 8]; for (int i = 0; i < n; i++) turn(pool, slot, i, &all[i]); return true;
}
