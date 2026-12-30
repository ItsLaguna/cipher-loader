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
// The page for clothes in the avatar editor: the avatar at full height on the right side of the picture, or closer where something changes. It looks at
// the avatar from the front, and turns around with the right stick like the editor's own.
static std::mutex s_stage_mtx; static Stage s_stage; static volatile DWORD s_stage_at; static float s_who[4] = { 0, 1000.134f, 0, 0 }; static bool s_staged; enum { STAGE_LENS = 21 };
void cam_stage(const Stage &s) { std::lock_guard<std::mutex> lk(s_stage_mtx); s_stage = s; s_stage_at = GetTickCount() | 1; }
void cam_stage_over() { s_stage_at = 0; }
static volatile DWORD s_away; void cam_stage_hide(bool on) { s_away = on ? GetTickCount() | 1 : 0; } static volatile float s_up; float cam_person_up() { return s_up; }
void cam_person(float x, float y, float z, float turn) // the stage has its floor at 1000.134, around the middle of the world. The game's place for the avatar can be off by how it stands
{
    if (isfinite(y) && fabsf(y - 1000.134f) < 2.5f) s_up = y - 1000.134f; std::lock_guard<std::mutex> lk(s_stage_mtx); if (!isfinite(x) || !isfinite(z) || !isfinite(turn) || !(fabsf(y - 1000.134f) < 2.5f) || fabsf(x) > 1.3f || fabsf(z) > 1.3f) return; static bool said; if (!said) { said = true; put("editor: the avatar stands at %.2f %.3f %.2f, turned %.0f", x, y, z, turn); }
    const float p[4] = { x, 1000.134f, z, turn / 57.29578f }; if (fabsf(p[0] - s_who[0]) + fabsf(p[2] - s_who[2]) > .05f || fabsf(p[3] - s_who[3]) > .05f) memcpy(s_who, p, sizeof s_who);
}
static bool staged() { const DWORD at = s_stage_at; return at && (LONG)(GetTickCount() - at) < 1500; } // signed: the time above can be one ahead, and the menu can stand still for a moment
float cam_lens(float was) { return staged() && !g_cam_on ? (float)STAGE_LENS : was; }
static void stage_view(const float *t, float *to)
{
    Stage s; float at[4]; { std::lock_guard<std::mutex> lk(s_stage_mtx); s = s_stage; memcpy(at, s_who, sizeof at); }
    // As in Metal Gear Online, whose script StageLocation has how far away it is, and up to where it can be turned: the whole avatar, the head, the chest, then the head, the chest, all of him and the face next to
    // the page with all of the gear. Its lens is the game's usual one, 21 mm, on film that is 24.89 mm wide. Where it looks at is measured: the height, and how far right the avatar is
    static const float FAR_[11] = { 0, 4.3f, 2, 3, 2, 3, 4.3f, 1.7f, 1.7f, 4.3f, 4.3f }, MID[11] = { 0, .861f, 1.516f, 1.238f, 1.505f, 1.213f, .865f, 1.468f, 1.514f, .9f, .861f }, SIDE[11] = { 0, .114f, .292f, .261f, -.297f, -.275f, -.325f, -.308f, .274f, .304f, .008f }, LOW[11] = { 0, -5, -40, -20, -40, -20, -5, -40, -40, -5, -5 }; // 10: in the middle, for the gestures
    static LARGE_INTEGER last, f; LARGE_INTEGER now; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&now); const float dt = limit((float)(now.QuadPart - last.QuadPart) / f.QuadPart, 0, .1f); last = now;
    const int k = s.shot < 1 || s.shot > 10 ? 1 : s.shot; const float want[5] = { MID[k], FAR_[k], limit(s.pitch, LOW[k], 40) / 57.29578f, s.yaw / 57.29578f, SIDE[k] }; static float is[5], who[4]; const float go = s_staged ? 1 - expf(-dt * 9) : 1; for (int i = 0; i < 5; i++) is[i] += (want[i] - is[i]) * go; for (int i = 0; i < 4; i++) who[i] += (at[i] - who[i]) * go; memcpy(at, who, sizeof at);
    static int shown; if (!s_staged && shown++ < 12) { const float x = t[0], y = t[1], z = t[2], w = t[3]; put("editor: the game's camera is at %.2f %.2f %.2f, turned %.0f, up %.0f", t[4], t[5], t[6], atan2f(2 * (x * z + w * y), 1 - 2 * (x * x + y * y)) * 57.29578f, asinf(limit(2 * (y * z - w * x), -1, 1)) * 57.29578f); }
    s_staged = true; const float half = 12.445f / STAGE_LENS, far_ = is[1], yaw = at[3] + 3.14159265f + is[3], side = is[4] * far_ * half, sin_ = sinf(yaw), cos_ = cosf(yaw), mid[3] = { at[0], at[1] + is[0], at[2] }; // half: of the width, one metre away
    // The floor of the stage rises on all sides from its middle, up to 1.3 m at the walls. A camera below it only sees white. So it goes up as far as it has to
    auto place = [&](float up, float *o) { const float c = cosf(up); o[0] = mid[0] - sin_ * c * far_ + cos_ * side; o[1] = mid[1] + sinf(up) * far_; o[2] = mid[2] - cos_ * c * far_ - sin_ * side; return g_stage ? o[1] - 1000.134f - .12f /* flat */ : o[1] - (999.58f + .3936f * std::max(fabsf(o[0]), fabsf(o[2]))) - .18f; };
    float up = is[2], o[3]; if (place(up, o) < 0) { float low = up, high = 1; for (int i = 0; i < 16; i++) { up = (low + high) / 2; (place(up, o) < 0 ? low : high) = up; } up = high; } place(up, o); if (s_away && (LONG)(GetTickCount() - s_away) < 500) for (int i = 0; i < 3; i++) o[i] = mid[i] + (i == 1 ? 0 : (i ? cos_ : sin_) * .9f); // she isn't to be seen yet: past her, in the same direction
    const float pitch = -up, sy = sinf(yaw / 2), cy = cosf(yaw / 2), sx = sinf(-pitch / 2), cx = cosf(pitch / 2); to[0] = cy * sx; to[1] = sy * cx; to[2] = -sy * sx; to[3] = cy * cx; for (int i = 0; i < 3; i++) to[4 + i] = o[i]; to[7] = t[7];
}
static uint64_t h_set(void *o, const float *t, uint64_t a, uint64_t b) // t: the direction as a quaternion, then the place
{
    bool ok = true; for (int i = 0; i < 7; i++) ok = ok && isfinite(t[i]); if (ok && !g_cam_on && staged()) { alignas(16) float mine[8]; stage_view(t, mine); return o_set(o, mine, a, b); } if (!ok || !g_cam_on) return o_set(o, t, a, b);
    if (!s_flying) { // from where the game's camera is. It looks along Z, Y is up, and X is on its left
        const float x = t[0], y = t[1], z = t[2], w = t[3]; s_yaw = atan2f(2 * (x * z + w * y), 1 - 2 * (x * x + y * y)); s_pitch = asinf(limit(2 * (y * z - w * x), -1, 1));
        for (int i = 0; i < 3; i++) { s_at[i] = t[4 + i]; s_v[i] = 0; } s_turn[0] = s_turn[1] = 0; std::lock_guard<std::mutex> lk(s_mtx); s_mx = s_my = 0;
    }
    step(); const float sy = sinf(s_yaw / 2), cy = cosf(s_yaw / 2), sx = sinf(-s_pitch / 2), cx = cosf(s_pitch / 2);
    alignas(16) float mine[8] = { cy * sx, sy * cx, -sy * sx, cy * cx, s_at[0], s_at[1], s_at[2], t[7] }; return o_set(o, mine, a, b);
}
void cam_view(uint8_t *cam, void (*view)(uint8_t *)) // the game's own work on its camera, once for every picture
{
    static void *table[1 + SLOTS]; static void **from; s_seen = GetTickCount(); if (!staged()) s_staged = false; if (!g_cam_on) s_flying = false; if (!g_cam_on && !staged()) { view(cam); return; }
    uint8_t *o = *(uint8_t **)(cam + VIEW); void **vt; HMODULE me = nullptr, exe = GetModuleHandleW(nullptr);
    if (!o || IsBadReadPtr(o, 8) || (vt = *(void ***)o) == nullptr || (vt != from && (IsBadReadPtr(vt - 1, sizeof table) || !GetModuleHandleExW(6, (LPCWSTR)vt[SET], &me) || me != exe))) { g_cam_on = false; put("! no-clip camera: the game's camera is not as expected"); feed("! The no-clip camera doesn't work here"); view(cam); return; }
    if (vt != from) { memcpy(table, vt - 1, sizeof table); o_set = (SetFn)vt[SET]; table[1 + SET] = (void *)h_set; from = vt; }
    // The lens: the editor's camera has one that goes before the usual one, there is a zoom, and a step of the way from another one
    enum { OWN = 0x4bc, ZOOM = 0x2f8, WAY = 0x5b8, FROM = 0x5c8 }; float *lens[4] = { (float *)(cam + OWN), (float *)(cam + ZOOM), (float *)(cam + WAY), (float *)(cam + FROM) }, was[4]; const bool mine = !g_cam_on && staged(); static const float SET_TO[4] = { STAGE_LENS, 1, 1, STAGE_LENS };
    if (mine) { static int said; if (said++ < 2) put("editor: the game's lens is %.1f, zoom %.2f, %.2f of the way from %.1f", *lens[0], *lens[1], *lens[2], *lens[3]); for (int i = 0; i < 4; i++) was[i] = *lens[i], *lens[i] = SET_TO[i]; }
    *(void ***)o = table + 1; view(cam); if (*(void ***)o == table + 1) *(void ***)o = vt; if (mine) for (int i = 0; i < 4; i++) if (*lens[i] == SET_TO[i]) *lens[i] = was[i]; // only while the game does this, and only for this one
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
