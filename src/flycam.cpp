// The no-clip camera: it leaves your character and flies where you want, through everything. The game works out its own
// camera as always, with walls and all, and then hands the result to what draws the picture: a place and a direction. While it
// flies, another place and direction are handed over instead. So nothing in the game changes, and it is back the moment this stops.
#include "common.h"
#include <math.h>
#include <xinput.h>
volatile bool g_cam_on, g_cam_keys; enum { VIEW = 0x380, SET = 1, SLOTS = 64 }; // in the game's camera: the one it is drawn with. In that one's table of functions: the one that takes a place and a direction
typedef uint64_t (*SetFn)(void *, const float *, uint64_t, uint64_t); static SetFn o_set;
static std::mutex s_mtx; static struct { float x = 0, y = 0, up = 0, lx = 0, ly = 0, times = 1; } s_in; // what is pressed, -1 to 1
static float s_mx, s_my; static float s_at[3], s_yaw, s_pitch, s_v[3], s_turn[2]; static bool s_flying; static volatile DWORD s_seen, s_asked;

static float limit(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static void step()
{
    static LARGE_INTEGER last, f; LARGE_INTEGER now; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&now);
    float dt = s_flying ? limit((float)(now.QuadPart - last.QuadPart) / f.QuadPart, 0, .1f) : 0; last = now; s_flying = true;
    decltype(s_in) in; float mx, my; { std::lock_guard<std::mutex> lk(s_mtx); in = s_in; mx = s_mx; my = s_my; s_mx = s_my = 0; }
    const float PI = 3.14159265f, soft = 1 - expf(-dt * 14), softer = 1 - expf(-dt * 8), flip = g_set.cam_invert ? -1 : 1; // it starts and stops softly
    s_turn[0] += (in.lx - s_turn[0]) * soft; s_turn[1] += (in.ly - s_turn[1]) * soft;
    s_yaw -= s_turn[0] * 2.4f * dt + mx * .0016f; s_pitch = limit(s_pitch + (s_turn[1] * 1.7f * dt - my * .0016f) * flip, -1.553f, 1.553f); if (s_yaw > PI) s_yaw -= 2 * PI; else if (s_yaw < -PI) s_yaw += 2 * PI;
    const float c = cosf(s_pitch), fwd[3] = { sinf(s_yaw) * c, sinf(s_pitch), cosf(s_yaw) * c }, right[3] = { -cosf(s_yaw), 0, sinf(s_yaw) }, speed = g_set.cam_speed * in.times;
    for (int i = 0; i < 3; i++) { float want = (fwd[i] * in.y + right[i] * in.x + (i == 1 ? in.up : 0)) * speed; s_v[i] += (want - s_v[i]) * softer; s_at[i] += s_v[i] * dt; }
}
static uint64_t h_set(void *o, const float *t, uint64_t a, uint64_t b) // t: the direction as a quaternion, then the place
{
    bool ok = true; for (int i = 0; i < 7; i++) ok = ok && isfinite(t[i]); if (!ok || !g_cam_on) return o_set(o, t, a, b);
    if (!s_flying) { // from where the game's camera is. It looks along Z, Y is up, and X is on its left
        const float x = t[0], y = t[1], z = t[2], w = t[3]; s_yaw = atan2f(2 * (x * z + w * y), 1 - 2 * (x * x + y * y)); s_pitch = asinf(limit(2 * (y * z - w * x), -1, 1));
        for (int i = 0; i < 3; i++) { s_at[i] = t[4 + i]; s_v[i] = 0; } s_turn[0] = s_turn[1] = 0; std::lock_guard<std::mutex> lk(s_mtx); s_mx = s_my = 0;
    }
    step(); const float sy = sinf(s_yaw / 2), cy = cosf(s_yaw / 2), sx = sinf(-s_pitch / 2), cx = cosf(s_pitch / 2);
    alignas(16) float mine[8] = { cy * sx, sy * cx, -sy * sx, cy * cx, s_at[0], s_at[1], s_at[2], t[7] }; return o_set(o, mine, a, b);
}
void cam_view(uint8_t *cam, void (*view)(uint8_t *)) // the game's own work on its camera, once for every picture
{
    static void *table[1 + SLOTS]; static void **from; s_seen = GetTickCount(); if (!g_cam_on) { s_flying = false; view(cam); return; }
    uint8_t *o = *(uint8_t **)(cam + VIEW); void **vt; HMODULE me = nullptr, exe = GetModuleHandleW(nullptr);
    if (!o || IsBadReadPtr(o, 8) || (vt = *(void ***)o) == nullptr || (vt != from && (IsBadReadPtr(vt - 1, sizeof table) || !GetModuleHandleExW(6, (LPCWSTR)vt[SET], &me) || me != exe))) { g_cam_on = false; put("! no-clip camera: the game's camera is not as expected"); feed("! The no-clip camera doesn't work here"); view(cam); return; }
    if (vt != from) { memcpy(table, vt - 1, sizeof table); o_set = (SetFn)vt[SET]; table[1 + SET] = (void *)h_set; from = vt; }
    *(void ***)o = table + 1; view(cam); if (*(void ***)o == table + 1) *(void ***)o = vt; // only while the game does this, and only for this one
}
void cam_mouse(int dx, int dy, int wheel) { std::lock_guard<std::mutex> lk(s_mtx); s_mx += dx; s_my += dy; static int moved; static DWORD at; if (GetTickCount() - at > 300) moved = 0; at = GetTickCount(); moved += abs(dx) + abs(dy); if (moved > 40 || wheel) g_cam_keys = true; if (wheel) cam_faster(wheel > 0); }
void cam_faster(bool up) { g_set.cam_speed = limit(g_set.cam_speed * (up ? 1.25f : .8f), .5f, 100); g_cam_hint = GetTickCount() + 1500; }
volatile DWORD g_cam_hint;
static void stop() { g_cam_on = false; g_cam_hint = 0; settings_save(); }
void cam_toggle(bool with_key)
{
    g_cam_keys = with_key;
    if (g_cam_on) { stop(); return; }
    if (!g_fov_ok || !g_world_ok) { feed("! The no-clip camera doesn't work with this version of the game"); return; }
    s_asked = mark(GetTickCount()); world_state(); // it starts once it is known that this is no online mission
}
bool cam_poll(const XINPUT_GAMEPAD &p, WORD all) // between two pictures. True: the buttons that are held stay away from the game until they are let go
{
    const DWORD now = GetTickCount(); static DWORD lost; static int step_was; const int step_now = all & 1 ? 1 : all & 2 ? -1 : 0;
    if (!g_cam_on && !s_asked) { step_was = step_now; return false; }
    WorldState w = world_state(); const bool can = w.how == WORLD_OK || w.how == WORLD_ACC;
    if (!g_cam_on) {
        if (w.at && now - w.at < 1000 && (can || w.how == WORLD_ONLINE)) { s_asked = 0; if (!can) feed("! The no-clip camera is off in online missions"); else if (now - s_seen < 500) { input_ui_opened(); lost = 0; { std::lock_guard<std::mutex> lk(s_mtx); s_in = {}; } g_cam_on = true; g_cam_hint = now + 7000; put("no-clip camera: on"); return true; } else feed("! The no-clip camera only works in missions and the Aerial Command Center"); }
        else if (now - s_asked > 2500) { s_asked = 0; feed("! The no-clip camera only works in missions and the Aerial Command Center"); }
        return false;
    }
    if (now - s_seen > 1000 || w.how == WORLD_ONLINE) { stop(); put("no-clip camera: off, the game's camera is gone"); return true; } // a cutscene or a loading screen
    if (can) lost = 0; else if (!lost) lost = mark(now); else if (now - lost > 1500) { stop(); put("no-clip camera: off, not in a mission any more"); return true; }
    decltype(s_in) in; if (!g_ui_open) { // while the window is used, it waits where it is
        if (all & XINPUT_GAMEPAD_B) { stop(); put("no-clip camera: off"); return true; }
        auto stick = [](int x, int y, float *a, float *b, float curve) { float u = x / 32767.f, v = y / 32767.f, r = sqrtf(u * u + v * v); if (r < .2f) { *a = *b = 0; return; } float k = powf(limit((r - .2f) / .75f, 0, 1), curve) / r; *a = u * k; *b = v * k; };
        stick(p.sThumbLX, p.sThumbLY, &in.x, &in.y, 1.3f); stick(p.sThumbRX, p.sThumbRY, &in.lx, &in.ly, 1.7f); in.up = (p.bRightTrigger - p.bLeftTrigger) / 255.f; if (all & XINPUT_GAMEPAD_RIGHT_SHOULDER) in.times = 5; else if (all & XINPUT_GAMEPAD_LEFT_SHOULDER) in.times = .2f;
        if (all || in.x || in.y || in.lx || in.ly || fabsf(in.up) > .1f) g_cam_keys = false;
        if (step_now && step_now != step_was) cam_faster(step_now > 0);
        if (GetForegroundWindow() == g_game_hwnd) {
            auto key = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; }; if (key('W') || key('A') || key('S') || key('D') || key('E') || key('Q') || key(VK_SPACE)) g_cam_keys = true;
            in.x += key('D') - key('A'); in.y += key('W') - key('S'); in.up += (key('E') || key(VK_SPACE)) - (key('Q') || key(VK_CONTROL)); if (key(VK_SHIFT)) in.times = 5; else if (key(VK_MENU)) in.times = .2f;
            float r = sqrtf(in.x * in.x + in.y * in.y); if (r > 1) in.x /= r, in.y /= r; in.up = limit(in.up, -1, 1);
        }
    }
    step_was = step_now; std::lock_guard<std::mutex> lk(s_mtx); s_in = in; if (g_ui_open) s_mx = s_my = 0; return false;
}
