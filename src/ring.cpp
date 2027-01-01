// The wave of light around the E. Locator. Metal Gear Online draws it with a shader of its own on a six-sided plane that always faces the camera; the shader finds out from the depth where the ground,
// walls and people are at that distance. This game has the same parts for the circle where a grenade will land, so the plane is made and moved in the same way here, and only the shader comes out of the
// player's copy of the other game.
#include "common.h"
#include "ring.h"
#include <math.h>
#include <string.h>
#include <vector>
#include <mutex>
#include <algorithm>
typedef std::vector<uint8_t> Bytes;
static const char NAME[] = "Primitive_MgoTagGrenade"; static const float PULSE = 1.3f, SHOWN = .5f;
struct Shader { Bytes v, p; } static s_shader; static volatile LONG s_state; // 1 it was found, 2 it is in the game, 3 it is not to be had
static uint8_t *s_base; static std::mutex s_mtx;
struct alignas(16) Vec { float x, y, z, w; };
struct Wave { uint64_t key; Vec to, at; float r; DWORD told; bool on; void *plane, *values, *shader; float t; } static s_waves[4];
template <class T> static T get(const void *p, size_t at) { T v; memcpy(&v, (const uint8_t *)p + at, sizeof v); return v; }
template <class F> static F fn(uint32_t at) { return (F)(void *)(s_base + at); }

bool ring_find(const uint8_t *d, size_t n) // a package: names, each with two shaders, which are masked. The length of a name has the 0 at its end in it
{
    int count = 0; for (size_t i = 0; i < n; count++) {
        const size_t len = d[i], name = i + 1, a = name + len; if (a + 4 > n) return false; const uint32_t nv = get<uint32_t>(d, a); if (nv > n - a - 4) return false;
        const size_t b = a + 4 + nv; if (b + 4 > n) return false; const uint32_t np = get<uint32_t>(d, b); if (np > n - b - 4) return false;
        if (len == sizeof NAME && !memcmp(d + name, NAME, len)) {
            Shader s; s.v.assign(d + a + 4, d + b); s.p.assign(d + b + 4, d + b + 4 + np); for (auto x : { &s.v, &s.p }) for (uint8_t &c : *x) c ^= 0x9c;
            if (s.v.size() < 32 || s.p.size() < 32 || memcmp(&s.v[0], "DXBC", 4) || memcmp(&s.p[0], "DXBC", 4)) { put("! gadgets: the wave's shader is not as expected, %u and %u bytes", nv, np); return false; } s_shader = s; InterlockedExchange(&s_state, 1); return true; }
        i = b + 4 + np;
    }
    put("gadgets: a shader package of %u bytes, %d shaders, not the wave", (unsigned)n, count);
    return false;
}
void ring_at(uint64_t key, const float *p, float r)
{
    std::lock_guard<std::mutex> lk(s_mtx); Wave *w = nullptr; for (auto &x : s_waves) if (x.on && x.key == key) w = &x; const bool was = w; if (!w) for (auto &x : s_waves) if (!x.on) { w = &x; break; } if (!w) return;
    w->key = key; w->to = { p[0], p[1], p[2], 1 }; if (!was) w->at = w->to; w->r = r; w->told = GetTickCount(); w->on = true;
}
void ring_off(uint64_t key) { std::lock_guard<std::mutex> lk(s_mtx); for (auto &x : s_waves) if (x.key == key) x.on = false; }

// The six corners in the world, and the three groups of values for the shader. What is used of the camera: where it is and its axes at 0x30 to 0x60, 0x10c and 0x114 for the angle, 0x168 the closest that it shows
void ring_shape(const uint8_t *frame, const Vec &at, float r, float t, Vec *corner, Vec *value)
{
    const uint8_t *cam = get<const uint8_t *>(frame, 0x570); Vec ax[4]; memcpy(ax, cam + 0x30, 64); const float close = get<float>(cam, 0x168), tall = (float)get<int>(frame, 0x5dc) / (float)get<int>(frame, 0x5d8);
    const float d[3] = { ax[3].x - at.x, ax[3].y - at.y, ax[3].z - at.z }, dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2]; auto put3 = [&](Vec &o, float x, float y, float z, const float *from) { const float *a = &ax[0].x; float *v = &o.x; for (int i = 0; i < 3; i++) v[i] = a[i] * x + a[4 + i] * y + a[8 + i] * z + from[i]; o.w = 1; };
    if (dd < (close + r) * (close + r)) { // the camera is in it: all of the screen
        const float z = close + .0001f, x = cosf(atan2f(9, 16)) * tanf(get<float>(cam, 0x114) * .5f) * z, y = x * tall; static const signed char X[] = { 0, 1, -1, 1, -1, 0 }, Y[] = { 1, 1, 1, -1, -1, -1 }; for (int i = 0; i < 6; i++) put3(corner[i], X[i] * x, Y[i] * y, z, &ax[3].x);
    } else {
        static const float A[] = { 1.5707964f, .5235988f, 2.6179938f, -.5235988f, -2.6179938f, -1.5707964f }; const float l = 1 / sqrtf(dd), wide = r * 2 * .57735026f, from[3] = { at.x + d[0] * l * r, at.y + d[1] * l * r, at.z + d[2] * l * r }; for (int i = 0; i < 6; i++) put3(corner[i], cosf(A[i]) * wide, sinf(A[i]) * wide, 0, from); }
    const float *view = (const float *)(frame + 0x340), *proj = (const float *)(frame + 0x300); float v[4], s[4]; for (int i = 0; i < 4; i++) v[i] = view[i] * at.x + view[4 + i] * at.y + view[8 + i] * at.z + view[12 + i]; for (int i = 0; i < 4; i++) s[i] = proj[i] * v[0] + proj[4 + i] * v[1] + proj[8 + i] * v[2] + proj[12 + i] * v[3];
    const float w = 1 / s[3], e = v[2] / get<float>(cam, 0x10c); value[0] = { (s[0] * w + 1) * .5f, .5f - s[1] * w * .5f, v[2], 0 }; value[1] = { e, e * tall, r, t / PULSE }; value[2] = { -4, .33333334f, 1.8181818f, 0 };
}
static bool add_shader() // the way the game takes in one of its own
{
    struct { char *text; uint64_t no, len, cap; } name = { (char *)NAME, 0, sizeof NAME - 1, 31 }; uint64_t path = 0; fn<void *(*)(void *, void *)>(0x858d0)(&path, &name);
    struct { uint64_t name, path; uint32_t nv, np; const void *v, *p; } s = { fn<uint64_t (*)(void *)>(0x16ce0)(&name), path, (uint32_t)s_shader.v.size(), (uint32_t)s_shader.p.size(), s_shader.v.data(), s_shader.p.data() };
    const uint32_t id = fn<uint32_t (*)(void *)>(0x29a570)(&s); put(id ? "gadgets: the shader of the E. Locator's wave is in" : "! gadgets: the shader of the E. Locator's wave was not taken"); return id != 0;
}
static bool make(Wave &w)
{
    uint64_t none = 0xb8a0bf169f98ull; void *ref = nullptr; fn<void *(*)(void **, uint64_t *)>(0x276ff0)(&ref, &none); if (!ref) return false; w.values = ref; fn<void (*)(void *)>(0x276b50)(w.values);
    struct { char *text; uint64_t no, len, cap; } name = { (char *)NAME, 0, sizeof NAME - 1, 31 }; ref = nullptr; fn<void *(*)(void **, void *)>(0x297b50)(&ref, &name); if (!ref) return false; w.shader = ref;
    if (fn<int (*)(void *, void *, uint32_t, uint32_t, uint32_t)>(0x276da0)(w.values, w.shader, 3, 0, 0) < 0) return false; const Vec zero = {}; for (int i = 0; i < 3; i++) fn<void (*)(void *, uint32_t, const Vec *)>(0x276b70)(w.values, i, &zero);
    struct alignas(16) { uint16_t kind, no; uint32_t how, points, a, b, c, d; } what = { 4, 0, 0x802806, 6, 0, 0x100, 0, 0 }; ref = nullptr; fn<void *(*)(void **, void *)>(0x1e79e0)(&ref, &what); if (!ref) return false;
    fn<void (*)(void *, void *)>(0x1e9290)(ref, w.values); ((uint8_t *)ref)[0x158] = 1; w.plane = ref; put("gadgets: the E. Locator has its wave"); return true;
}
typedef uint64_t (*FrameFn)(void *, uint64_t, uint64_t, uint64_t); static FrameFn o_frame;
static void draw(float dt)
{
    std::lock_guard<std::mutex> lk(s_mtx); const DWORD now = GetTickCount(); bool any = false; for (auto &w : s_waves) { if (w.on && now - w.told > 2000) w.on = false; any = any || w.on || w.plane; } if (!any || !s_state || s_state == 3) return;
    if (s_state == 1) InterlockedExchange(&s_state, add_shader() ? 2 : 3); if (s_state != 2) return;
    uint8_t *ui = fn<uint8_t *(*)()>(0x530200)(); const bool hidden = ui && !((bool (*)(void *))(*(void ***)ui)[0x2b0 / 8])(ui); const uint8_t *frame = fn<uint8_t *(*)()>(0x6ad870)(); if (!frame || !get<void *>(frame, 0x570)) return;
    for (auto &w : s_waves) {
        if (w.on && !w.plane && !make(w)) { InterlockedExchange(&s_state, 3); put("! gadgets: the E. Locator's wave could not be made"); return; } uint8_t *p = (uint8_t *)w.plane; if (!p) continue;
        if (!w.on || hidden) { w.t = 0; if (p[0x20] & 1) fn<void (*)(void *)>(0x1b52d0)(p); continue; }
        if (!(p[0x20] & 1)) { void *scene = fn<void *(*)()>(0x1b5920)(); fn<void (*)(void *, void *)>(0x1b5ae0)(scene, p); }
        const Vec colour = { .105f, .525f, .7f, SHOWN }; memcpy(p + 0x80, &colour, 16); memcpy(p + 0x90, &w.at, 16); w.at = w.to; w.t = fmodf(w.t + (now - w.told < 150 ? dt : 0), PULSE); /* it stands still in a pause */ Vec corner[6], value[3]; ring_shape(frame, w.at, w.r, w.t, corner, value); // the colour of one's own side
        const int k = p[0x159]; Vec *to = get<Vec *>(p, 0xc0 + k * 8); uint8_t *tint = get<uint8_t *>(p, 0xd0 + k * 8); if (!to || !tint) continue; memcpy(to, corner, sizeof corner); for (int i = 0; i < 6; i++) { const uint32_t white = ~0u; memcpy(tint + i * 16 + 8, &white, 4); }
        for (int i = 0; i < 3; i++) fn<void (*)(void *, uint32_t, const Vec *)>(0x276b70)(w.values, i, &value[i]);
    }
}
static uint64_t h_frame(void *me, uint64_t a, uint64_t b, uint64_t c)
{
    const uint64_t r = o_frame(me, a, b, c); static LARGE_INTEGER f, was; LARGE_INTEGER now; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&now); const float dt = was.QuadPart ? std::min(.1f, (float)((double)(now.QuadPart - was.QuadPart) / f.QuadPart)) : 0; was = now; draw(dt); return r;
}
bool ring_start(uint8_t *base)
{
    s_base = base; void **slot = (void **)(base + 0x21f5018); uint8_t *is = base + 0x71f150; static const uint8_t F[] = { 0x4c, 0x8b, 0xdc, 0x55, 0x56 }, R[] = { 0x48, 0x8b, 0xc4, 0x56, 0x57, 0x41, 0x54 };
    if (IsBadReadPtr(slot, 8) || *slot != is || memcmp(is, F, 5) || memcmp(base + 0x29a570, R, 7)) { put("! gadgets: the E. Locator has no wave in this version"); return false; }
    DWORD old; if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return false; o_frame = (FrameFn)(void *)is; InterlockedExchangePointer(slot, (void *)h_frame); VirtualProtect(slot, 8, old, &old); return true;
}
