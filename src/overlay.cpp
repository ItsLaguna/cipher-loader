// The window (F9), drawn with ImGui on Direct3D 11.
// A throwaway swap chain shows where its functions are, and Present is swapped there. That table is
// shared with the game's own swap chain, so no code is patched, and the game's check of the
// graphics device finds nothing changed.
#include "common.h"
#include "sliders.h"
#include "list.h"
#include "scan.h"
#include <math.h>
#include <float.h>
#include <algorithm>
#include <functional>
#include <map>
#include <set>
#include <shellapi.h>
#include <xinput.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "font_roboto.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
void imgui_failed(const char *e, const char *f, int l) { static int n; if (n++ < 20) put("! imgui: %s (%s:%d)", e, f, l); }

// ImGui builds its shaders with this. Loaded when needed, so a missing DLL can't stop the game from starting.
extern "C" HRESULT WINAPI D3DCompile(LPCVOID d, SIZE_T n, LPCSTR nm, const D3D_SHADER_MACRO *m, ID3DInclude *inc, LPCSTR e, LPCSTR t, UINT f1, UINT f2, ID3DBlob **c, ID3DBlob **err)
{
    static pD3DCompile fn;
    if (!fn) for (auto l : { L"d3dcompiler_47.dll", L"d3dcompiler_46.dll", L"d3dcompiler_43.dll" }) if (HMODULE h = LoadLibraryW(l)) if ((fn = (pD3DCompile)(void *)GetProcAddress(h, "D3DCompile"))) break;
    HRESULT r = fn ? fn(d, n, nm, m, inc, e, t, f1, f2, c, err) : E_FAIL; if (FAILED(r)) put("! overlay: shader not built (%08lx, compiler %s)", (unsigned long)r, fn ? "found" : "missing"); return r;
}

typedef HRESULT (STDMETHODCALLTYPE *Present_t)(IDXGISwapChain *, UINT, UINT);
static Present_t o_Present;
HWND g_game_hwnd; static WNDPROC s_oldproc; static ID3D11Device *s_dev; static ID3D11DeviceContext *s_ctx;
static bool s_init, s_visible, s_restyle, s_failed; static volatile int s_capture_key; // 1: the key for the window, 2: for the no-clip camera
static float s_scale = 1; static UINT s_bh = 1080; static DWORD s_toast_until; static std::string s_sel, s_ini;

static std::string key_name(int vk)
{
    UINT sc = MapVirtualKeyA((UINT)vk, 0); LONG lp = (LONG)(sc << 16);
    switch (vk) { case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_DIVIDE: lp |= 1 << 24; }
    char b[64] = {}; if (sc && GetKeyNameTextA(lp, b, sizeof b) > 0) return b;
    snprintf(b, sizeof b, "Key 0x%02X", vk); return b;
}
static volatile bool s_opened; // since the last frame, or highlighted again
// Input goes to one of the two: to the window while it is highlighted, otherwise to the game.
static volatile bool s_away, s_leaving;
static void show(bool on) // highlighted, or not at all
{
    s_visible = on; s_away = false;
    if (s_visible) { input_ui_opened(); s_opened = true; } g_ui_open = s_visible; if (s_init) ImGui::GetIO().MouseDrawCursor = s_visible;
}
static void toggle() { show(!s_visible); }
static void leave() { s_away = s_leaving = true; s_capture_key = 0; g_ui_open = false; ImGui::GetIO().MouseDrawCursor = false; } // back to the game, the window stays open

// The triggers are analog: counted as buttons (bits XInput leaves unused) when pressed past half.
// ImGui opens and closes headers and folders with left and right on the controller. That gets in the way of moving
// between the list and the details, so while one of these exists only the button does it.
struct Steady {
    ImGuiDir dir = ImGui::GetCurrentContext()->NavMoveDir;
    Steady(const char *id) { ImGuiContext &g = *ImGui::GetCurrentContext(); if (g.NavId && g.NavId == ImGui::GetID(id) && (dir == ImGuiDir_Left || dir == ImGuiDir_Right)) g.NavMoveDir = ImGuiDir_None; }
    ~Steady() { ImGui::GetCurrentContext()->NavMoveDir = dir; }
};
// On the controller: right goes from the list to the details, left goes back to the selected mod. By itself ImGui only
// moves to something at the same height, and between these two there often is nothing.
enum { GO_NOWHERE, GO_DETAILS, GO_LIST }; static int s_go;
static void go_details() { if (s_go == GO_DETAILS) { s_go = GO_NOWHERE; ImGui::SetKeyboardFocusHere(); ImGui::SetNavCursorVisible(true); } } // before the first item there
static void nav_here() // to the last item. Set directly, as the details come later in the frame and would keep a request for themselves
{
    ImGuiContext &g = *ImGui::GetCurrentContext(); ImGuiWindow *w = g.CurrentWindow; if (!g.LastItemData.ID) return;
    ImGui::SetNavWindow(w); ImGui::SetNavID(g.LastItemData.ID, w->DC.NavLayerCurrent, g.CurrentFocusScopeId, ImGui::WindowRectAbsToRel(w, g.LastItemData.NavRect)); g.NavIdIsAlive = true; ImGui::SetNavCursorVisible(true); ImGui::ScrollToItem(ImGuiScrollFlags_KeepVisibleEdgeY);
}
static void go_row() { if (s_go == GO_LIST) { s_go = GO_NOWHERE; nav_here(); } } // after the row
// Down from the tabs. ImGui prefers what is directly in the window, so it would go to the recent activity (which can be
// scrolled, and so can be gone to) instead of the list, which is in a box of its own. After the boxes, before what is below them.
static void boxes_first()
{
    ImGuiContext &g = *ImGui::GetCurrentContext(); if (!g.NavMoveScoringItems || (g.NavMoveFlags & ImGuiNavMoveFlags_IsTabbing) || g.NavMoveDir != ImGuiDir_Down || g.NavWindow != g.CurrentWindow) return;
    ImGuiNavItemData &a = g.NavMoveResultLocal, &b = g.NavMoveResultOther; if (b.ID && (!a.ID || b.DistBox < a.DistBox)) a = b;
}
struct Unseen { // rows of the list that are scrolled out of view are not gone to from outside of it
    bool on; Unseen() { ImGuiContext &g = *ImGui::GetCurrentContext(); ImGuiWindow *w = g.CurrentWindow; float y = ImGui::GetCursorScreenPos().y + ImGui::GetFrameHeight() * .5f; on = g.NavMoveScoringItems && g.NavWindow != w && !g.OpenPopupStack.Size && (y < w->ClipRect.Min.y || y > w->ClipRect.Max.y); if (on) ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true); }
    ~Unseen() { if (on) ImGui::PopItemFlag(); }
};
static bool within(ImGuiWindow *w, ImGuiWindow *in) { for (; w; w = w->ParentWindow) if (w == in) return true; return false; }
static void sideways(ImGuiWindow *list, ImGuiWindow *details, bool any) // after both. any: is a mod selected?
{
    ImGuiContext &g = *ImGui::GetCurrentContext(); s_go = GO_NOWHERE; if (!g.NavMoveScoringItems || (g.NavMoveFlags & ImGuiNavMoveFlags_IsTabbing) || !g.NavId || !any) return;
    ImGuiWindow *from = g.NavMoveDir == ImGuiDir_Right ? list : g.NavMoveDir == ImGuiDir_Left ? details : nullptr; if (!from || !within(g.NavWindow, from)) return;
    if (g.NavMoveResultLocal.ID || (g.NavMoveResultOther.ID && within(g.NavMoveResultOther.Window, from))) return; // there is something in the same half
    ImGui::NavMoveRequestCancel(); s_go = from == list ? GO_DETAILS : GO_LIST;
}
static bool header(const char *name, ImGuiTreeNodeFlags flags = 0) { Steady s(name); return ImGui::CollapsingHeader(name, flags); }
template <class... A> static bool node(const char *id, ImGuiTreeNodeFlags flags, const char *fmt, A... a) { Steady s(id); return ImGui::TreeNodeEx(id, flags, fmt, a...); }

static int s_pad_capture;  // setting the shortcut: 0 off, 3 waiting for all buttons to be let go (the press on Change), 1 waiting for buttons, 2 holding
static int s_pad_which;    // which one: 0 opens and closes, 1 switches between the game and the window, 2 for gestures, 3 the no-clip camera
static int &pad_of(int which) { return which == 3 ? g_set.pad_cam : which == 2 ? g_set.pad_wheel : which ? g_set.pad_back : g_set.pad_combo; }
static int pad_clash(int which, int c) // another shortcut that is in this one, or the other way round: that would always do both
{
    for (int i = 0; i < 4; i++) { int o = pad_of(i); if (i != which && ((c & o) == o || (c & o) == c)) return o; }
    return 0;
}
static WORD s_pad_held; static std::string s_pad_msg; // the buttons held so far, and what setting it said last
static std::string pad_combo_name(int c)
{
    static const struct { int bit; const char *name; } n[] = { { 0x20, "Back" }, { 0x10, "Start" }, { 0x40, "L3" }, { 0x80, "R3" }, { 0x1000, "A" }, { 0x2000, "B" }, { 0x4000, "X" }, { 0x8000, "Y" }, { 0x100, "LB" }, { 0x200, "RB" },
        { PAD_LT, "LT" }, { PAD_RT, "RT" }, { 1, "Up" }, { 2, "Down" }, { 4, "Left" }, { 8, "Right" } };
    std::string s; for (auto &x : n) if (c & x.bit) s += (s.empty() ? "" : " + ") + std::string(x.name);
    return s.empty() ? "(none)" : s;
}
static XINPUT_GAMEPAD s_act; /* and with the keys that are for gestures */ static XINPUT_GAMEPAD s_pad; static int s_pads; // all controllers taken together, and how many there are
// The gesture wheel: its buttons open it, the right stick chooses, letting go plays. One of the buttons is enough to keep
// it open, or the thumb would be missing for the stick. The game sees them being let go when it opens. A single button has to be held for a moment.
// s_wheel: 0 closed, 1 Y is held, 2 open, 3 closed again but the stick is not back in the middle.
static int s_wheel, s_wheel_at = -1; static bool s_wheel_hint; static DWORD s_wheel_since;
// While a gesture is held: the left stick shows what is on the wheel in that direction, and goes back to the chosen one when it is
// let go. Metal Gear Online has the left stick for it too, with four directions. B ends it, or A if B opens the wheel. R3 is for zooming.
static DWORD s_pose_hint;
static void pose_tone(float x, float y) // RT plays a note while the stick is pushed. Its direction is the note, eight of them all the way around, and LT is for the higher ones
{
    static const float NOTES[16] = { -12, -10, -8, -7, -5, -3, -1, 0, 0, 2, 4, 5, 7, 9, 11, 12 }; static int at; static DWORD last; const DWORD now = GetTickCount(); if (!g_set.tone) return;
    const bool far1 = x * x + y * y >= .25f; if (far1) last = now;
    if (far1) { float a = fmodf(atan2f(x, y) / 6.2831853f * 8 - .5f + 16, 8); float v = fmodf(12 - a, 8); const float mid = at + .5f; float d = fabsf(v - mid); if (d > 4) d = 8 - d; if (d > .58f) at = std::min(7, (int)v); } // from the bottom, against the clock. It holds on to a note a little
    tone_set(s_act.bRightTrigger > 60 && now - last < 100, NOTES[at + (s_act.bLeftTrigger > 60 ? 8 : 0)]);
}
static volatile LONG s_mouse_x, s_mouse_y; static bool s_by_key, s_pose_stop; static DWORD s_pose_note; void wheel_mouse(int dx, int dy) { InterlockedExchangeAdd(&s_mouse_x, dx); InterlockedExchangeAdd(&s_mouse_y, dy); }
// The keyboard does it, too. Its key counts as the buttons of the controller: held it opens the wheel, for which the mouse is the right stick, and without the wheel
// a tap is enough. While a gesture is held, W A S D are the left stick, the left mouse button and Shift play notes, Q mirrors, and the right one ends it
static WORD gesture_keys(WORD all, bool busy) // the buttons that they stand for
{
    static bool was, spoiled; static DWORD since, pulse; const DWORD now = GetTickCount(); s_act = s_pad; const WORD Y = (WORD)g_set.pad_wheel; const bool on = pose_on();
    if (busy || !g_set.gestures || (s_visible && !s_away) || g_typing || s_capture_key || GetForegroundWindow() != g_game_hwnd) { const bool open = g_key_wheel; was = false; pulse = 0; s_by_key = false; return open ? all | XINPUT_GAMEPAD_B : all; }
    auto key = [](int k) { return (GetAsyncKeyState(k) & 0x8000) != 0; }; const bool down = key(g_set.gesture_key); WORD out = all;
    if (down && !was) since = now, spoiled = false; if (down && g_set.gesture_key == VK_MENU && (key(VK_TAB) || key(VK_F4) || key(VK_RETURN) || key(VK_ESCAPE))) spoiled = true; // Alt + Tab
    if (!g_set.wheel_shown) { if (!down && was && !spoiled && now - since < 600) pulse = mark(now + 900); if (pulse && (s_wheel > 1 || (int)(now - pulse) > 0)) pulse = 0; s_by_key = pulse != 0; if (pulse) out = Y; }
    else if (down && now - since > 120) { s_by_key = true; out = spoiled || (s_wheel == 2 && key(VK_RBUTTON)) ? (WORD)((all | XINPUT_GAMEPAD_B) & ~Y) : Y; } else if (!down && s_wheel != 2) s_by_key = false;
    was = down;
    if (g_key_wheel && s_wheel == 3) s_mouse_x = s_mouse_y = 0; // the stick is back in the middle
    if (g_key_wheel) { const float R = 110 * std::max(1.f, s_scale); float x = (float)s_mouse_x, y = (float)s_mouse_y; const float l = sqrtf(x * x + y * y); if (l > R) { x *= R / l; y *= R / l; InterlockedExchange(&s_mouse_x, (LONG)x); InterlockedExchange(&s_mouse_y, (LONG)y); } s_act.sThumbRX = (SHORT)(x / R * 32767); s_act.sThumbRY = (SHORT)(-y / R * 32767); }
    if (on && !g_key_wheel) {
        float x = (float)(key('D') - key('A')), y = (float)(key('W') - key('S')); static float sx, sy; static DWORD last; const float step = std::min(1.f, (now - last) / 130.f); last = now; const float l = sqrtf(x * x + y * y); if (l > 1) x /= l, y /= l; sx += std::max(-step, std::min(step, x - sx)); sy += std::max(-step, std::min(step, y - sy)); // a stick takes its time, too
        if (sx || sy) s_act.sThumbLX = (SHORT)(sx * 32767), s_act.sThumbLY = (SHORT)(sy * 32767); if (key(VK_LBUTTON)) s_act.bRightTrigger = 255; if (key(VK_SHIFT)) s_act.bLeftTrigger = 255;
        if (key('Q') && !(Y & XINPUT_GAMEPAD_LEFT_SHOULDER)) out |= XINPUT_GAMEPAD_LEFT_SHOULDER; if (key('E') && !(Y & XINPUT_GAMEPAD_X)) out |= XINPUT_GAMEPAD_X; if (key(VK_RBUTTON)) out |= Y & XINPUT_GAMEPAD_B ? XINPUT_GAMEPAD_A : XINPUT_GAMEPAD_B;
    }
    return out;
}
static void pose_poll(WORD all, bool busy)
{
    static bool on, still, swapped; static WORD was; static int at = -1, next = -1; static DWORD since, asked, ended; const DWORD now = GetTickCount(); const WORD down = all & ~was, wheel = (WORD)g_set.pad_wheel; was = all;
    if (!pose_asked()) asked = 0; else if (!asked) asked = mark(now); else if (now - asked > 3000) { asked = 0; pose_ask(-1); world_gesture_stop(); g_pose_ok = false; put("! gestures: the one that was asked for was not found, they are not held any more"); } // or it would never end
    const bool now_on = pose_on(); if (now_on != on) { on = now_on; still = swapped = false; at = next = -1; ended = 0; if (!on && !pose_ending()) put("! gestures: the game left it before its end"); s_pose_hint = on ? now + 6000 : 0; if (!on) tone_off(); } if (!on) return;
    const bool stop = s_pose_stop; s_pose_stop = false;
    if (!g_set.gestures || stop || (!busy && !s_wheel && down & (wheel & XINPUT_GAMEPAD_B ? XINPUT_GAMEPAD_A : XINPUT_GAMEPAD_B))) pose_end(), ended = ended ? ended : mark(now);
    if (ended && now - ended > 3000) { ended = mark(now); world_gesture_stop(); }
    if (busy || ended || (s_visible && !s_away)) { tone_off(); if (pose_mixed()) { int none[8]; for (int &i : none) i = -1; blend_input(0, 0, pose_first(), none, swapped); } return; }
    const float x = s_act.sThumbLX / 32767.f, y = s_act.sThumbLY / 32767.f, far2 = x * x + y * y; if (far2 < .09f) still = true; // it may still be pushed from walking
    if (still && !s_wheel && far2 > .12f) if (const int rest = gesture_find(g_set.neutral); gesture_there(rest) && rest != pose_first()) pose_want(rest, true); // another one that was chosen stays until the stick moves
    if (!s_wheel && down & XINPUT_GAMEPAD_LEFT_SHOULDER & ~wheel) swapped = !swapped;
    if (!s_wheel && down & XINPUT_GAMEPAD_X & ~wheel) { g_set.tone = (g_set.tone + 1) % 5; if (!g_set.tone) tone_off(); settings_save(); s_pose_hint = std::max(s_pose_hint, now + 4000); }
    pose_tone(still && !s_wheel ? x : 0, still && !s_wheel ? y : 0);
    if (pose_mixed()) { int slot[8]; for (int i = 0; i < 8; i++) { slot[i] = gesture_find(g_set.wheel[i]); if (!gesture_there(slot[i])) slot[i] = -1; } blend_input(still ? x : 0, still ? y : 0, pose_first(), slot, swapped); return; }
    if (!still) return;
    int want = far2 > .3f ? (int)(atan2f(x, y) / 6.2831853f * 8 + 8.5f) % 8 : far2 < .16f ? -1 : at; if (want != next) { next = want; since = now; }
    if (next == at || now - since < 50) return; // not on the way from one to the other
    at = next; int g = at >= 0 ? gesture_find(g_set.wheel[at]) : -1; pose_want(gesture_there(g) ? g : pose_first(), false);
}
static void wheel_poll(WORD all, bool busy)
{
    static DWORD played, length; DWORD now = GetTickCount(); const WORD Y = (WORD)g_set.pad_wheel, B = XINPUT_GAMEPAD_B; const bool one = !(Y & (Y - 1)); const float x = s_act.sThumbRX / 32767.f, y = s_act.sThumbRY / 32767.f, far2 = x * x + y * y;
    if (played && now - played > length) played = 0;
    if (played && !g_pose_ok && now - played > 700 && s_act.sThumbLX * (float)s_act.sThumbLX + s_act.sThumbLY * (float)s_act.sThumbLY > 20000.f * 20000) { played = 0; world_gesture_stop(); } // walking away ends it
    if (!g_set.gestures || busy || (s_visible && !s_away)) { s_wheel = 0; g_pad_wheel = g_key_wheel = false; return; }
    if (!s_wheel && all & Y && !one) world_wheel(); // so that it is known by then if it can open
    if (!s_wheel && all == Y) { s_wheel = 1; s_wheel_since = now; }
    if (s_wheel == 1) {
        world_wheel(); if (all != Y || now - s_wheel_since > 1000) { s_wheel = all & Y ? 4 : 0; return; } // 4: too late, or something else was pressed too
        if (g_set.wheel_shown ? false : pose_on() && (!one || s_by_key || now - s_wheel_since >= 350)) { s_pose_stop = true; s_wheel = 4; return; } // the same again ends it
        if ((!one || s_by_key || now - s_wheel_since >= 350) && (world_state().can || pose_on())) { WorldState w = world_state();
            if (!g_set.wheel_shown) { // as in Metal Gear Online: Neutral, and the left stick goes to the others. Without a Neutral, the first one that there is
                int g = gesture_find(g_set.neutral); for (int i = 0; i < 8 && !gesture_there(g); i++) g = gesture_find(g_set.wheel[(int[]){ 0, 2, 4, 6, 1, 3, 5, 7 }[i]]);
                if (!w.gestures) s_pose_note = now + 4000; else if (gesture_there(g)) { world_gesture(g); played = now; length = 4200; } s_wheel = 4; return; }
            g_key_wheel = s_by_key; s_mouse_x = s_mouse_y = 0; s_wheel = 2; s_wheel_at = -1; s_wheel_hint = !w.gestures && !pose_on(); g_pad_wheel = true; }
    } else if (s_wheel == 2) {
        world_wheel(); if (far2 > .3f) s_wheel_at = (int)(atan2f(x, y) / 6.2831853f * 8 + 8.5f) % 8; // from the top, clockwise
        if (all & B & ~Y) { s_wheel = 3; s_wheel_since = now; }
        else if (!(all & Y)) {
            int g = s_wheel_hint ? -1 : gesture_find(s_wheel_at >= 0 ? g_set.wheel[s_wheel_at] : g_set.neutral); if (gesture_there(g)) { if (pose_on()) pose_want(g, true); else world_gesture(g); played = now; length = 4200; }
            s_wheel = 3; s_wheel_since = now;
        }
    } else if (s_wheel == 3) { if (!(all & (Y | B)) && (far2 < .06f || now - s_wheel_since > 600)) { s_wheel = 0; g_pad_wheel = g_key_wheel = false; } }
    else if (s_wheel == 4 && !(all & Y)) s_wheel = 0;
}
static void wheel_draw()
{
    ImDrawList *d = ImGui::GetForegroundDrawList(); const ImVec2 size = ImGui::GetIO().DisplaySize, c(size.x / 2, size.y / 2); const float R = 215 * s_scale, r = 78 * s_scale, PI = 3.14159265f; const ImGuiStyle &st = ImGui::GetStyle();
    auto col = [&](int i, float a) { ImVec4 v = st.Colors[i]; v.w = a; return ImGui::ColorConvertFloat4ToU32(v); };
    auto wrap = [](const char *t, float wide) { std::vector<std::string> lines; std::string line; for (const char *p = t; ; p++) { if (!*p || (*p == ' ' && ImGui::CalcTextSize((line + " " + std::string(p + 1, strcspn(p + 1, " "))).c_str()).x > wide)) { lines.push_back(line); line.clear(); if (!*p) break; } else line += *p; } return lines; };
    for (int i = 0; i < 8; i++) {
        const float gap = .018f, a = (i - 2.5f) * PI / 4 + gap, b = (i - 1.5f) * PI / 4 - gap, m = (i - 2) * PI / 4; bool on = i == s_wheel_at && !s_wheel_hint; int g = gesture_find(g_set.wheel[i]); bool there = gesture_there(g);
        d->PathClear(); d->PathArcTo(c, R, a, b, 24); d->PathArcTo(c, r, b, a, 12); d->PathFillConcave(col(on && there ? ImGuiCol_CheckMark : ImGuiCol_WindowBg, on && there ? .92f : .78f));
        const char *t = there ? gesture_name(g) : "-"; const float wide = 84 * s_scale; ImVec2 n = ImGui::CalcTextSize(t, nullptr, false, wide), at(c.x + cosf(m) * (R + r) * .515f, c.y + sinf(m) * (R + r) * .515f); // lines in the middle of their own part
        const auto lines = wrap(t, wide);
        float ty = at.y - ImGui::GetTextLineHeight() * lines.size() / 2; (void)n;
        for (auto &l : lines) { ImVec2 s = ImGui::CalcTextSize(l.c_str()); ImVec2 p((float)(int)(at.x - s.x / 2), (float)(int)ty); d->AddText(p, on && there ? IM_COL32_WHITE : col(there ? ImGuiCol_Text : ImGuiCol_TextDisabled, s_wheel_hint ? .45f : 1), l.c_str()); ty += ImGui::GetTextLineHeight(); }
    }
    const int rest = gesture_find(g_set.neutral); const bool there = gesture_there(rest) && !s_wheel_hint, on = there && s_wheel_at < 0; // Neutral, for letting go without the stick
    d->AddCircleFilled(c, r - 7 * s_scale, col(on ? ImGuiCol_CheckMark : ImGuiCol_WindowBg, on ? .92f : .78f), 48);
    auto lines = wrap(s_wheel_hint ? "Not loaded yet" : there ? gesture_name(rest) : "Gestures", 100 * s_scale); const size_t names = lines.size(); lines.push_back(s_wheel_hint ? "next mission" : g_key_wheel ? "Right click: cancel" : "B: cancel");
    float ty = c.y - ImGui::GetTextLineHeight() * lines.size() / 2; for (size_t i = 0; i < lines.size(); i++) { const ImVec2 s = ImGui::CalcTextSize(lines[i].c_str()); d->AddText(ImVec2((float)(int)(c.x - s.x / 2), (float)(int)ty), on ? IM_COL32_WHITE : col(i >= names ? ImGuiCol_TextDisabled : ImGuiCol_Text, 1), lines[i].c_str()); ty += ImGui::GetTextLineHeight(); }
}
// The radio of Metal Gear Online, for the avatar, Snake and Ocelot. It is in the game's own menu, see menu.cpp. RB changes between the two while the
// menu is open, and the one that was used last is there the next time. Y is for calm or loud. s_radio: the menu is open, and can have it
static bool with_keys(); static bool s_radio, s_scoped; static const char *const PING[] = { "Enemy", "Attack", "Defend", "No line" }; // s_scoped: the Int-Scope is up
static void ping_next() { g_set.ping_type = (g_set.ping_type + 1) % 4; settings_save(); }
static WORD chat_poll(WORD all, WORD down, bool busy) // the preset texts, while they are open. Returns the buttons that are not for the game
{
    enum { UP = XINPUT_GAMEPAD_DPAD_UP, DOWN = XINPUT_GAMEPAD_DPAD_DOWN }; static const struct { WORD pad; int what; } KEYS[] = { { UP, CHAT_UP }, { DOWN, CHAT_DOWN }, { XINPUT_GAMEPAD_DPAD_LEFT, CHAT_LEFT }, { XINPUT_GAMEPAD_DPAD_RIGHT, CHAT_RIGHT }, { XINPUT_GAMEPAD_A, CHAT_YES }, { XINPUT_GAMEPAD_B, CHAT_NO }, { XINPUT_GAMEPAD_X, CHAT_MODE }, { XINPUT_GAMEPAD_Y, CHAT_WHO }, { XINPUT_GAMEPAD_RIGHT_THUMB, CHAT_LOG } };
    static DWORD next; if (!chat_open()) return 0; const DWORD now = GetTickCount(); WORD ours = 0; const int how = world_state().how; world_wheel();
    if (busy || !g_set.chat || !g_set.radio || (s_visible && !s_away) || how == WORLD_WAIT || down & (XINPUT_GAMEPAD_START | XINPUT_GAMEPAD_BACK)) chat_leave();
    for (auto &k : KEYS) { ours |= k.pad; if (down & k.pad) { chat_press(k.what); if (k.pad & (UP | DOWN)) next = now + 400; } else if (all & k.pad & (UP | DOWN) && (int)(now - next) >= 0) { chat_press(k.what); next = now + 90; } }
    return ours;
}
static void radio_poll(WORD all, bool busy)
{
    enum { LB = XINPUT_GAMEPAD_LEFT_SHOULDER, RB = XINPUT_GAMEPAD_RIGHT_SHOULDER, X = XINPUT_GAMEPAD_X, Y = XINPUT_GAMEPAD_Y }; static WORD was, held; const WORD down = all & ~was; was = all;
    if (!g_set.radio || !radio_ready() || !menu_ok()) { if (chat_open()) chat_leave(); s_radio = false; menu_radio(false); head_mode(0); g_radio_hide = 0; return; }
    const bool open = menu_open(); if (g_set.radio_side || open || all & LB) world_wheel(); const int who = world_state().type; const bool me = radio_has(who); if (who >= 0) radio_who(who); menu_radio(me && g_set.radio_side);
    const WORD chat = chat_poll(all, down, busy); s_radio = me && open && !chat && !busy && !(s_visible && !s_away); const bool texts = s_radio && g_set.radio_side && g_set.chat && chat_there(); WORD ours = chat | (!s_radio ? 0 : g_set.radio_side ? RB | Y : RB) | (texts ? X : 0);
    static DWORD scoped; if (world_state().use & 128) scoped = GetTickCount() | 1; const bool may = g_set.ping && me && ping_ok() && !open && !chat && !busy && !(s_visible && !s_away), scope = may && scoped && (int)(GetTickCount() - scoped) < 700 && scope_live(); menu_scope(scope); // X changes what a marker says, as in Metal Gear Online
    s_scoped = scope; scope_say(may, g_set.ping_type, with_keys() ? g_set.ping_key : 0); if (scope) { ours |= X; if (down & X) ping_next(); }
    if (s_radio && down & RB) { g_set.radio_side = !g_set.radio_side; menu_radio(g_set.radio_side); settings_save(); }
    else if (texts && down & X) { menu_quiet(); chat_ask(); held |= LB; } // the menu closes, because the game thinks that LB is let go
    else if (s_radio && g_set.radio_side && down & Y) { g_set.radio_loud = !g_set.radio_loud; settings_save(); }
    head_mode(!me ? 0 : g_set.radio_side ? 2 : 1); held = (held | (down & ours)) & all; g_radio_hide = ours | held; // until they are let go
}
static bool cam_hinted() { return g_cam_on && (int)(g_cam_hint - GetTickCount()) > 0 && !g_ui_open; }
static bool pose_noted() { return s_pose_note && (int)(s_pose_note - GetTickCount()) > 0 && !g_ui_open; }
static bool pose_hinted() { return pose_noted() || (s_pose_hint && (int)(s_pose_hint - GetTickCount()) > 0 && pose_on() && !g_ui_open && s_wheel != 2); }
static bool ping_hinted() { return s_scoped && !scope_shown() && !g_ui_open; }
// Whether the hints show keys or buttons: what was used last
static bool with_keys()
{
    static bool keys; const XINPUT_GAMEPAD &p = s_pad; if (!s_pads) return keys = true;
    if (p.wButtons || p.bLeftTrigger > 60 || p.bRightTrigger > 60 || abs(p.sThumbLX) > 12000 || abs(p.sThumbLY) > 12000 || abs(p.sThumbRX) > 12000 || abs(p.sThumbRY) > 12000) return keys = false;
    for (int k : { (int)'W', (int)'A', (int)'S', (int)'D', (int)'E', (int)'F', (int)'Q', (int)'R', (int)VK_LBUTTON, (int)VK_RBUTTON, (int)VK_SHIFT, (int)VK_CONTROL, (int)VK_SPACE, (int)VK_TAB, g_set.ping_key, g_set.gesture_key }) if (GetAsyncKeyState(k) & 0x8000) keys = true; return keys;
}
// The game sees every controller as an Xbox one. So this asks Windows for the maker, and looks for a mod that changes the game's pictures of buttons
static bool with_shapes(); int pad_kind() { return with_keys() ? 0 : with_shapes() ? 2 : 1; }
static bool with_shapes()
{
    static bool ps; static DWORD at; if (g_set.pad_icons) return g_set.pad_icons == 1; const DWORD now = GetTickCount(); if (at && now - at < 5000) return ps; at = now | 1; ps = false;
    UINT n = 0; if (GetRawInputDeviceList(nullptr, &n, sizeof(RAWINPUTDEVICELIST)) != (UINT)-1 && n) {
        std::vector<RAWINPUTDEVICELIST> v(n); n = GetRawInputDeviceList(v.data(), &n, sizeof v[0]); if (n == (UINT)-1) n = 0;
        for (UINT i = 0; i < n && i < v.size(); i++) if (v[i].dwType == RIM_TYPEHID) { RID_DEVICE_INFO d = {}; UINT z = d.cbSize = sizeof d; if ((int)GetRawInputDeviceInfoW(v[i].hDevice, RIDI_DEVICEINFO, &d, &z) > 0 && d.hid.dwVendorId == 0x054c) ps = true; }
    }
    std::unique_lock<std::mutex> lk(g_mods_mtx, std::try_to_lock); if (!lk) { at = now - 4000; return ps; }
    for (auto &m : g_mods) if (m->enabled && !ps) { std::string s = m->name + " " + m->id; for (char &c : s) c = (char)tolower((unsigned char)c); if (s.find("button") == std::string::npos && s.find("icon") == std::string::npos) continue; for (auto w : { "dualshock", "dualsense", "ds4", "ds5", "ps4", "ps5", "playstation" }) ps |= s.find(w) != std::string::npos; }
    return ps;
}
// Hints at the bottom, in the way the game shows its own: light text on a dark band that fades out to the sides, and buttons as pictures. {X} is a button, {#B} a key
struct HintBit { std::string text; int kind; float wide; }; // 0 text, 1 round, 2 shoulder, 3 key
static ImFont *s_hint_font; static float hint_px() { return floorf(std::max(12.f, s_bh * .0165f) + .5f); } // for the hints: in the size that they are shown in, or they are blurred, and close to the letters of the game
static std::vector<HintBit> hint_bits(const std::string &t, float px, bool shapes)
{
    std::vector<HintBit> v; ImFont *f = s_hint_font ? s_hint_font : ImGui::GetFont(); auto wide = [&](const std::string &x, float z) { return f->CalcTextSizeA(z, FLT_MAX, 0, x.c_str()).x; };
    for (size_t i = 0; i < t.size();) {
        const size_t a = t.find('{', i), b = a == std::string::npos ? a : t.find('}', a); if (b == std::string::npos) { v.push_back({ t.substr(i), 0, wide(t.substr(i), px) }); break; }
        if (a > i) v.push_back({ t.substr(i, a - i), 0, wide(t.substr(i, a - i), px) });
        std::string k = t.substr(a + 1, b - a - 1); i = b + 1; if (k.empty()) continue;
        if (k[0] == '#') { k.erase(0, 1); v.push_back({ k, 3, std::max(px * 1.15f, wide(k, px * .8f) + px * .6f) }); continue; }
        if (k.size() == 1) { v.push_back({ k, 1, px * 1.2f }); continue; }
        if (shapes) k = k == "LB" ? "L1" : k == "RB" ? "R1" : k == "LT" ? "L2" : k == "RT" ? "R2" : k; v.push_back({ k, 2, px * 1.5f });
    }
    return v;
}
static void bottom_text(const char *const *text, int n, float left = -1, float under = .972f) // left: where it starts, as a part of the width, or in the middle
{
    ImDrawList *d = ImGui::GetForegroundDrawList(); ImFont *f = s_hint_font ? s_hint_font : ImGui::GetFont(); const ImVec2 size = ImGui::GetIO().DisplaySize; const float px = hint_px(), line = floorf(px * 1.55f), bottom = floorf(size.y * under); const bool shapes = with_shapes();
    const ImU32 light = IM_COL32(226, 246, 243, 255), dark = IM_COL32(38, 46, 46, 255), shade = IM_COL32(0, 0, 0, 190); float wide = 0; std::vector<std::vector<HintBit>> rows;
    for (int i = 0; i < n; i++) { rows.push_back(hint_bits(text[i], px, shapes)); float w = 0; for (auto &b : rows.back()) w += b.wide; wide = std::max(wide, w); }
    const float top = bottom - line * n - px * .3f, fade = px * 5, l = left >= 0 ? floorf(size.x * left) : (size.x - wide) / 2 - px, r = l + wide + px * 2; const ImU32 in = IM_COL32(0, 0, 0, 140), out = IM_COL32(0, 0, 0, 0);
    if (left < 0) d->AddRectFilledMultiColor(ImVec2(l - fade, top), ImVec2(l, bottom), out, in, in, out); d->AddRectFilled(ImVec2(l, top), ImVec2(r, bottom), in); d->AddRectFilledMultiColor(ImVec2(r, top), ImVec2(r + fade, bottom), in, out, out, in);
    for (int i = 0; i < n; i++) {
        float x = size.x / 2, w = 0; for (auto &b : rows[i]) w += b.wide; x = left >= 0 ? l + px : floorf(x - w / 2); const float y = top + px * .15f + line * i, mid = floorf(y + line / 2) + .5f;
        for (auto &b : rows[i]) {
            const float z = b.kind ? px * (b.kind == 1 ? .85f : .8f) : px; const ImVec2 t = f->CalcTextSizeA(z, FLT_MAX, 0, b.text.c_str()), at(floorf(x + (b.wide - t.x) / 2), floorf(mid - t.y / 2)); const float c = x + b.wide / 2, e = px * .56f;
            if (!b.kind) { d->AddText(f, z, ImVec2(floorf(x) + 1, at.y + 1), shade, b.text.c_str()); d->AddText(f, z, ImVec2(floorf(x), at.y), light, b.text.c_str()); }
            else if (b.kind == 1) {
                d->AddCircleFilled(ImVec2(c, mid), e, light, 32); const float k = px * .27f, th = std::max(1.5f, px * .09f);
                if (!shapes) d->AddText(f, z, at, dark, b.text.c_str());
                else if (b.text == "X") d->AddRect(ImVec2(c - k, mid - k), ImVec2(c + k, mid + k), dark, 0, 0, th);
                else if (b.text == "B") d->AddCircle(ImVec2(c, mid), k * 1.1f, dark, 24, th);
                else if (b.text == "A") { d->AddLine(ImVec2(c - k, mid - k), ImVec2(c + k, mid + k), dark, th); d->AddLine(ImVec2(c + k, mid - k), ImVec2(c - k, mid + k), dark, th); }
                else d->AddTriangle(ImVec2(c, mid - k * 1.25f), ImVec2(c + k * 1.2f, mid + k * .8f), ImVec2(c - k * 1.2f, mid + k * .8f), dark, th);
            } else { const float h = b.kind == 2 ? e * .95f : e; d->AddRectFilled(ImVec2(x + px * .04f, mid - h), ImVec2(x + b.wide - px * .04f, mid + h), light, b.kind == 2 ? px * .4f : px * .2f, b.kind == 2 ? ImDrawFlags_RoundCornersBottom : 0); d->AddText(f, z, at, dark, b.text.c_str()); }
            x += b.wide;
        }
    }
}
static void fit_take(Settings::Fit &f) { f.there = true; f.voice = g_set.avatar_voice; f.pitch = g_set.voice_pitch; for (int k = 0; k < GEAR_SLOTS; k++) { f.gear[k] = g_set.gear[k]; for (int c = 0; c < 2; c++) { const auto i = g_set.gear_colour[c].find(f.gear[k]); f.colour[k][c] = i == g_set.gear_colour[c].end() ? "" : i->second; } } }
static void fit_wear(const Settings::Fit &f) { g_set.avatar_voice = f.voice; if (f.voice >= 0) g_set.radio_voice = f.voice; g_set.voice_pitch = f.pitch; for (auto &m : g_set.gear_colour) m.clear(); for (int k = 0; k < GEAR_SLOTS; k++) { g_set.gear[k] = f.gear[k]; if (!f.gear[k].empty()) for (int c = 0; c < 2; c++) if (!f.colour[k][c].empty()) g_set.gear_colour[c][f.gear[k]] = f.colour[k][c]; } }
static bool put_on_for_her; // the outfit that she got because she had none
void set_body(bool woman)
{
    static bool spoke; if (g_set.woman != woman) { // each body has its own clothes and voice, and comes back as it was. The first time it gets those of the other
        fit_take(g_set.fit[!woman]); if (g_set.fit[woman].there) { g_set.woman = woman; fit_wear(g_set.fit[woman]); spoke = put_on_for_her = false; if (woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; return; } }
    g_set.woman = woman; if (woman && g_set.avatar_voice < 0) { g_set.avatar_voice = g_set.radio_voice = g_set.radio_voice < 4 ? 4 : g_set.radio_voice; spoke = true; } else if (!woman && spoke) { g_set.avatar_voice = -1; spoke = false; }
    if (woman && g_set.gear[3].empty()) { g_set.gear[3] = "inb_m03"; put_on_for_her = true; } else if (!woman && put_on_for_her) { g_set.gear[3].clear(); put_on_for_her = false; }
}
static const char *const TONES[] = { "None", "Melody", "Guitar", "Bass", "Drums" };
static void pose_draw()
{
    if (pose_noted()) { const char *t = "Gestures are not loaded yet, they come with the next mission or area"; bottom_text(&t, 1); return; }
    const int w = g_set.pad_wheel; const bool keys = with_keys(), a = w & XINPUT_GAMEPAD_B, mirror = pose_mixed() && !(w & XINPUT_GAMEPAD_LEFT_SHOULDER), kind = !(w & XINPUT_GAMEPAD_X); const std::string sound = std::string("Sound: ") + TONES[g_set.tone];
    if (hint_live()) { // the game's own rows. A key is its number there: A is 68, the mouse has 99 and 100
        std::vector<HintRow> v; auto row = [&](int k, int b, int key, const std::string &t, bool flash = false) { HintRow r; if (keys) r.key = key; else r.kind = k, r.button = b; r.text = t; r.flash = flash; v.push_back(r); };
        row(1, 0, 90, keys ? "Other gestures (W A S D)" : "Other gestures"); if (mirror) row(0, 6, 84, "Mirror"); if (kind) row(0, 0, 72, sound, true); if (g_set.tone) row(0, 5, 99, g_set.tone == 4 ? "Play the drums" : "Play a note"), row(0, 4, 9, g_set.tone == 4 ? "Cymbals" : "Higher notes"); row(0, a ? 1 : 2, 100, "Stop"); hint_say(v); return; }
    std::string one = keys ? "{#W} {#A} {#S} {#D}  Other gestures" : "Left stick  Other gestures", two; if (mirror) one += keys ? "      {#Q}  Mirror" : "      {LB}  Mirror"; one += keys ? "      Right click  Stop" : a ? "      {A}  Stop" : "      {B}  Stop";
    if (kind) two = std::string(keys ? "{#E}  " : "{X}  ") + sound; if (g_set.tone) two += keys ? "      Left click with a direction  Play a note      {#Shift}  Higher" : "      {RT} with the left stick  Play a note      {LT}  Higher"; const char *t[] = { one.c_str(), two.c_str() }; bottom_text(t, two.empty() ? 1 : 2);
}
// In the avatar editor, where Metal Gear Online has them: a face at random at the bottom right, and the voice below its list
static bool sortie_hinted() { return gear_sortie() && !g_ui_open && !g_typing; }
static void sortie_draw() // next to the game's own "Viewer ON/OFF"
{
    const bool keys = with_keys(), front = GetForegroundWindow() == g_game_hwnd, on = front && GetAsyncKeyState('V') & 0x8000; static bool held; if (on && !held) gear_flip(); held = on;
    const std::string t = std::string(keys ? "{#V}" : "{Y}") + (gear_worn() ? "  Disable Customization" : "  Enable Customization"); const char *one = t.c_str(); bottom_text(&one, 1, .248f, .925f);
}
static bool edit_hinted() { return gear_edit_hint() && !g_ui_open && !g_typing; }
static void edit_poll(WORD all, bool no) { static WORD was; const WORD down = all & ~was; was = all; if (g_typing == 1 && !no) { if (down & XINPUT_GAMEPAD_A) name_end(true); else if (down & XINPUT_GAMEPAD_B) name_end(false); } if (g_typing) name_let_go(all || GetAsyncKeyState(VK_RETURN) & 0x8000 || GetAsyncKeyState(VK_ESCAPE) & 0x8000);
    if (!no && !g_ui_open && !g_typing && gear_sortie() && down & XINPUT_GAMEPAD_Y) gear_flip(); const int h = no || g_ui_open || g_typing ? 0 : gear_edit_hint(); if (h & 2048 && down & XINPUT_GAMEPAD_Y) gear_edit_press(2048); if (h & 1 && down & XINPUT_GAMEPAD_X) gear_edit_press(1); if (h & 2 && down & XINPUT_GAMEPAD_Y) gear_edit_press(2); if (h & 20 && down & XINPUT_GAMEPAD_Y) gear_edit_press(h & 20); if (h & 8 && down & XINPUT_GAMEPAD_X) gear_edit_press(8); if (h & 32 && down & XINPUT_GAMEPAD_X) gear_edit_press(32); if (h & 64) { if (down & XINPUT_GAMEPAD_LEFT_SHOULDER) gear_edit_press(64); if (down & XINPUT_GAMEPAD_RIGHT_SHOULDER) gear_edit_press(128); } if (h & 512 && down & XINPUT_GAMEPAD_RIGHT_THUMB) gear_edit_press(512); }
int gear_held() // up, down, left and right, as long as they are held
{
    int r = 0; const WORD b = s_pad.wButtons; const int x = s_pad.sThumbLX, y = s_pad.sThumbLY; if (b & XINPUT_GAMEPAD_DPAD_UP || y > 16000) r |= 1; if (b & XINPUT_GAMEPAD_DPAD_DOWN || y < -16000) r |= 2; if (b & XINPUT_GAMEPAD_DPAD_LEFT || x < -16000) r |= 4; if (b & XINPUT_GAMEPAD_DPAD_RIGHT || x > 16000) r |= 8;
    static const int K[8] = { VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, 'W', 'S', 'A', 'D' }; if (GetForegroundWindow() == g_game_hwnd) for (int i = 0; i < 8; i++) if (GetAsyncKeyState(K[i]) & 0x8000) r |= 1 << (i & 3); return r;
}
static void edit_tabs(bool keys) // the kinds of gear above the list, the one that is open is light
{
    static const char *const T[4] = { "OUTFIT", "HEADGEAR", "EYEWEAR", "CHEST" }; ImDrawList *d = ImGui::GetForegroundDrawList(); ImFont *f = s_hint_font ? s_hint_font : ImGui::GetFont(); const ImVec2 size = ImGui::GetIO().DisplaySize; const float px = hint_px(), z = floorf(px * .8f), h = floorf(px * 1.5f), y = floorf(size.y * .185f), gap = std::max(2.f, floorf(px * .12f)); float x = floorf(size.x * .085f);
    auto key = [&](const char *t) { const float w = f->CalcTextSizeA(z, FLT_MAX, 0, t).x + px * .7f; d->AddRectFilled(ImVec2(x, y + h * .14f), ImVec2(x + w, y + h * .86f), IM_COL32(226, 246, 243, 255), px * .3f); const ImVec2 s = f->CalcTextSizeA(z, FLT_MAX, 0, t); d->AddText(f, z, ImVec2(floorf(x + (w - s.x) / 2), floorf(y + (h - s.y) / 2)), IM_COL32(38, 46, 46, 255), t); x += w; };
    key(keys ? "Q" : with_shapes() ? "L1" : "LB"); x += px * .5f; const int on = gear_edit_tab();
    for (int i = 0; i < 4; i++) { const ImVec2 s = f->CalcTextSizeA(z, FLT_MAX, 0, T[i]); const float w = floorf(s.x + px * 1.1f); d->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), i == on ? IM_COL32(240, 244, 244, 245) : IM_COL32(20, 24, 26, 130)); d->AddText(f, z, ImVec2(floorf(x + (w - s.x) / 2), floorf(y + (h - s.y) / 2)), i == on ? IM_COL32(24, 28, 30, 255) : IM_COL32(200, 208, 208, 200), T[i]); x += w + gap; }
    x += px * .5f - gap; key(keys ? "E" : with_shapes() ? "R1" : "RB");
}
static void edit_draw()
{
    const int h = gear_edit_hint(); const bool keys = with_keys(); static bool was[8]; static const int K[8] = { 'R', 'U', 'V', 'C', 'V', 'C', 'Q', 'E' }; /* not W, A, S or D, they move in the menu */ const bool front = GetForegroundWindow() == g_game_hwnd; for (int i = 0; i < 8; i++) { const bool on = front && GetAsyncKeyState(K[i]) & 0x8000; if (on && !was[i] && (i == 7 ? h >> 6 : h >> i) & 1) gear_edit_press(1 << i); was[i] = on; }
    if (h & 512) { static bool held; const bool on = front && GetAsyncKeyState('R') & 0x8000; if (on && !held) gear_edit_press(512); held = on; } if (h & 2048) { static bool held; const bool on = front && GetAsyncKeyState('R') & 0x8000; if (on && !held) gear_edit_press(2048); held = on; } if (h & 256) return; if (h & 64) { edit_tabs(keys); if (h & 32) { const char *t = keys ? "{#C}  Colors" : "{X}  Colors"; bottom_text(&t, 1, .082f, .925f); } return; }
    if (h & 4) { const char *t = keys ? "{#V}  Preview voice" : "{Y}  Preview voice"; bottom_text(&t, 1, .082f, .925f); return; }
    if (h & 16) { const char *t = keys ? "{#V}  Preview gesture" : "{Y}  Preview gesture"; bottom_text(&t, 1, .082f, .925f); return; } if (h & 8) { const std::string s = std::string(keys ? "{#C}" : "{X}") + "  Save this avatar here" + (h & 2048 ? std::string(keys ? "      {#R}  " : "      {Y}  ") + name_word() : ""); const char *t = s.c_str(); bottom_text(&t, 1, .082f, .925f); return; }
    if (h == 2048) { const std::string s = std::string(keys ? "{#R}  " : "{Y}  ") + name_word(); const char *t = s.c_str(); bottom_text(&t, 1, .082f, .925f); return; }
    const std::string t = std::string(keys ? "{#R}" : "{X}") + "  Randomize" + (h & 2 ? keys ? "      {#U}  Undo" : "      {Y}  Undo" : ""); const char *one = t.c_str(); bottom_text(&one, 1, .777f, .925f);
}
static void ping_draw() // as long as the Int-Scope is up
{
    const int k = g_set.ping_type, l = k > 2 ? -1 : g_set.ping_line[k]; const std::string t = (with_keys() ? "{#" + key_name(g_set.ping_key) + "}" : std::string("{X}")) + "  Marker: " + PING[k] + (l < 0 ? "" : "  \"" + radio_text(l, g_set.radio_loud) + "\""); const char *one = t.c_str(); bottom_text(&one, 1);
}
static void cam_draw() // how the no-clip camera works, at the bottom
{
    char a[200], b[200]; const std::string key = key_name(g_set.cam_key); const char *t[] = { a, b };
    if (!g_cam_keys && s_pads) { snprintf(a, sizeof a, "Left stick  Fly      Right stick  Look      {RT} {LT}  Up / down      {LB} {RB}  Slow / fast"); snprintf(b, sizeof b, "D-pad up / down  Speed, now %.3g m/s      {B}  Back to your character", g_set.cam_speed); }
    else { snprintf(a, sizeof a, "{#W} {#A} {#S} {#D}  Fly      Mouse  Look      {#E} {#Q}  Up / down      {#Shift} {#Alt}  Fast / slow"); snprintf(b, sizeof b, "Mouse wheel  Speed, now %.3g m/s      {#%s}  Back to your character", g_set.cam_speed, key.c_str()); }
    bottom_text(t, 2);
}
static void pad_poll() // the controller shortcut opens and closes the window
{
    static DWORD (WINAPI *get)(DWORD, XINPUT_STATE *); static bool tried, held, held2, held3, release; static DWORD on; static unsigned frame;
    if (!tried) { tried = true; for (auto n : { "xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll" }) if (HMODULE m = LoadLibraryA(n)) if ((get = (decltype(get))(void *)GetProcAddress(m, "XInputGetState"))) break; }
    if (!get) return;
    WORD all = 0, want = (WORD)g_set.pad_combo, want2 = (WORD)g_set.pad_back; bool combo = false, combo2 = false; frame++; XINPUT_GAMEPAD p = {}; int n = 0; auto more = [](SHORT &a, SHORT b) { if (abs(b) > abs(a)) a = b; };
    for (DWORD i = 0; i < 4; i++) {
        if (!(on & (1u << i)) && (frame + i * 15) % 60) continue; // free slots are looked at about once a second
        XINPUT_STATE s = {}; if (get(i, &s)) { on &= ~(1u << i); continue; }
        WORD b = s.Gamepad.wButtons | (s.Gamepad.bLeftTrigger > 128 ? PAD_LT : 0) | (s.Gamepad.bRightTrigger > 128 ? PAD_RT : 0);
        const XINPUT_GAMEPAD &q = s.Gamepad; n++; p.wButtons |= q.wButtons; p.bLeftTrigger = std::max(p.bLeftTrigger, q.bLeftTrigger); p.bRightTrigger = std::max(p.bRightTrigger, q.bRightTrigger); more(p.sThumbLX, q.sThumbLX); more(p.sThumbLY, q.sThumbLY); more(p.sThumbRX, q.sThumbRX); more(p.sThumbRY, q.sThumbRY);
        on |= 1u << i; all |= b; if (want && (b & want) == want) combo = true; if ((b & want2) == want2) combo2 = true;
    }
    s_pad = p; s_pads = n;
    if (s_pad_capture && (!s_visible || s_away)) { s_pad_capture = 0; s_pad_held = 0; }
    if (s_pad_capture) { // every button held together counts, saved when all are let go
        if (s_pad_capture == 3) { if (!all) s_pad_capture = 1; }
        else if (all) { s_pad_held |= all; s_pad_capture = 2; }
        else if (s_pad_capture == 2) {
            int n = 0; for (WORD b = s_pad_held; b; b &= b - 1) n++;
            const int least = s_pad_which == 2 ? 1 : 2, other = pad_clash(s_pad_which, s_pad_held);
            if (n >= least && other) s_pad_msg = "Too close to the other shortcut, " + pad_combo_name(other) + ".";
            else if (n >= least) { pad_of(s_pad_which) = s_pad_held; settings_save(); s_pad_msg = "Saved."; } else s_pad_msg = "Use at least two buttons.";
            s_pad_held = 0; s_pad_capture = 0;
        }
        held = held2 = held3 = true; return;
    }
    if (g_set.pad_toggle && combo && !held) { toggle(); release = true; }
    else if (g_set.pad_toggle && combo2 && !held2 && s_visible) { if (s_away) show(true); else leave(); release = true; }
    const bool combo3 = (all & g_set.pad_cam) == g_set.pad_cam; if (g_set.cam_fly && combo3 && !held3 && !release && (!s_visible || s_away)) { cam_toggle(false); release = true; }
    held = combo; held2 = combo2; held3 = combo3; if (!all) release = false;
    if (cam_poll(s_pad, release ? 0 : all)) release = all != 0;
    const bool no = release || g_cam_on; const WORD with = gesture_keys(all, no); pose_poll(with, no); wheel_poll(with, no); radio_poll(all, no); edit_poll(all, no);
    if (release) s_pad = {}; // and do nothing in the window that just opened
    g_pad_hold = release; // the shortcut's own buttons don't reach the game
}

// ---- input for the window ----
// The game handles messages on one thread and draws on another, so ImGui's list of input is only touched
// with this held. Never while drawing: that could wait for a message, and the game would hang.
static std::recursive_mutex s_in; static volatile LONG s_mouse_msgs; static volatile DWORD s_fps;
static void pad_feed() // ImGui itself only looks at the first controller, and misses one that is connected later
{
    ImGuiIO &io = ImGui::GetIO(); if (!s_pads) { if (io.BackendFlags & ImGuiBackendFlags_HasGamepad) { io.BackendFlags &= ~ImGuiBackendFlags_HasGamepad; s_pad = {}; } else return; } else io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
    static const struct { ImGuiKey k; WORD b; } B[] = { { ImGuiKey_GamepadStart, XINPUT_GAMEPAD_START }, { ImGuiKey_GamepadBack, XINPUT_GAMEPAD_BACK }, { ImGuiKey_GamepadFaceLeft, XINPUT_GAMEPAD_X }, { ImGuiKey_GamepadFaceRight, XINPUT_GAMEPAD_B }, { ImGuiKey_GamepadFaceUp, XINPUT_GAMEPAD_Y }, { ImGuiKey_GamepadFaceDown, XINPUT_GAMEPAD_A },
        { ImGuiKey_GamepadDpadLeft, XINPUT_GAMEPAD_DPAD_LEFT }, { ImGuiKey_GamepadDpadRight, XINPUT_GAMEPAD_DPAD_RIGHT }, { ImGuiKey_GamepadDpadUp, XINPUT_GAMEPAD_DPAD_UP }, { ImGuiKey_GamepadDpadDown, XINPUT_GAMEPAD_DPAD_DOWN }, { ImGuiKey_GamepadL1, XINPUT_GAMEPAD_LEFT_SHOULDER }, { ImGuiKey_GamepadR1, XINPUT_GAMEPAD_RIGHT_SHOULDER }, { ImGuiKey_GamepadL3, XINPUT_GAMEPAD_LEFT_THUMB }, { ImGuiKey_GamepadR3, XINPUT_GAMEPAD_RIGHT_THUMB } };
    for (auto &b : B) io.AddKeyEvent(b.k, (s_pad.wButtons & b.b) != 0);
    auto axis = [&](ImGuiKey k, int v, int from, int to) { float f = (float)(v - from) / (to - from); io.AddKeyAnalogEvent(k, f > .1f, f < 0 ? 0 : f > 1 ? 1 : f); }; const int L = XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE;
    axis(ImGuiKey_GamepadL2, s_pad.bLeftTrigger, XINPUT_GAMEPAD_TRIGGER_THRESHOLD, 255); axis(ImGuiKey_GamepadR2, s_pad.bRightTrigger, XINPUT_GAMEPAD_TRIGGER_THRESHOLD, 255);
    axis(ImGuiKey_GamepadLStickLeft, s_pad.sThumbLX, -L, -32768); axis(ImGuiKey_GamepadLStickRight, s_pad.sThumbLX, L, 32767); axis(ImGuiKey_GamepadLStickUp, s_pad.sThumbLY, L, 32767); axis(ImGuiKey_GamepadLStickDown, s_pad.sThumbLY, -L, -32768);
    axis(ImGuiKey_GamepadRStickLeft, s_pad.sThumbRX, -L, -32768); axis(ImGuiKey_GamepadRStickRight, s_pad.sThumbRX, L, 32767); axis(ImGuiKey_GamepadRStickUp, s_pad.sThumbRY, L, 32767); axis(ImGuiKey_GamepadRStickDown, s_pad.sThumbRY, -L, -32768);
}
// Mouse messages can fail to arrive: another mod may keep them, or replace the function that gets them.
// The mouse is then read directly, until messages come in again.
static bool s_direct; // reading it directly right now
static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp);
static void mouse_check(bool opened)
{
    static ImVec2 last; static DWORD moved, wrong[3]; static LONG msgs, had[3]; static bool ready[3]; ImGuiIO &io = ImGui::GetIO(); DWORD now = GetTickCount();
    if (opened) for (auto &r : ready) r = false; // held since before the window opened: not a click in it
    if (GetForegroundWindow() != g_game_hwnd) { moved = now; for (auto &w : wrong) w = now; return; }
    if (opened || s_mouse_msgs != msgs) { msgs = s_mouse_msgs; moved = now; if (s_direct) put("overlay: mouse messages arrive again"); s_direct = false; }
    if (io.MousePos.x != last.x || io.MousePos.y != last.y) { last = io.MousePos; if (!s_direct) moved = now; }
    POINT p; if (!GetCursorPos(&p) || !ScreenToClient(g_game_hwnd, &p)) return;
    if (opened) { io.AddMousePosEvent((float)p.x, (float)p.y); return; } // no message says where it is until it moves
    bool off = fabsf(p.x - io.MousePos.x) > 2 || fabsf(p.y - io.MousePos.y) > 2; if (!off && !s_direct) moved = now;
    auto direct = [] { s_direct = true; put("! overlay: mouse messages don't arrive, reading the mouse directly"); }; if (!s_direct && off && now - moved > 200) direct();
    if (s_direct) io.AddMousePosEvent((float)p.x, (float)p.y);
    static const int K[3] = { VK_LBUTTON, VK_RBUTTON, VK_MBUTTON }; bool swap = GetSystemMetrics(SM_SWAPBUTTON);
    for (int b = 0; b < 3; b++) {
        bool down = GetAsyncKeyState(K[swap && b < 2 ? 1 - b : b]) & 0x8000;
        if (!down) ready[b] = true;
        if (down == io.MouseDown[b] || !ready[b]) { wrong[b] = now; had[b] = s_mouse_msgs; continue; }
        if (!s_direct && now - wrong[b] > 60 && had[b] == s_mouse_msgs) direct(); // not one message since it was pressed
        if (s_direct || now - wrong[b] > 150) { io.AddMouseButtonEvent(b, down); if (!s_direct) put("! overlay: mouse button %d was stuck %s", b, down ? "up" : "down"); wrong[b] = now; }
    }
}
static LRESULT CALLBACK wndproc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DROPFILES) { // files or folders dropped on the game window
        HDROP d = (HDROP)wp; UINT n = DragQueryFileW(d, 0xFFFFFFFF, NULL, 0); std::vector<std::wstring> v;
        for (UINT k = 0; k < n; k++) { UINT len = DragQueryFileW(d, k, NULL, 0); std::wstring s(len, 0); DragQueryFileW(d, k, &s[0], len + 1); v.push_back(s); }
        DragFinish(d); mods_add(v); return 0;
    }
    if (g_typing && (msg == WM_KEYDOWN || msg == WM_CHAR)) { // a name is typed
        if (msg == WM_KEYDOWN && !(lp & 0x40000000)) { if (wp == VK_RETURN) name_end(true); else if (wp == VK_ESCAPE) name_end(false); }
        if (msg == WM_CHAR) { wchar_t c = (wchar_t)wp; if (!IsWindowUnicode(h) && wp < 256) { const char one = (char)wp; if (MultiByteToWideChar(CP_ACP, 0, &one, 1, &c, 1) != 1) c = 0; } if (c) name_char(c, (lp & 0x40000000) != 0); } return 0;
    }
    bool down = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN;
    if (wp == VK_MENU && g_set.gestures && g_set.gesture_key == VK_MENU && !s_capture_key && (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP || msg == WM_KEYUP)) return 0; // or the window goes to its menu, and the game stands still
    if (s_capture_key && down) { int *const K[] = { &g_set.toggle_key, &g_set.cam_key, &g_set.ping_key, &g_set.gesture_key }; bool free = wp != VK_ESCAPE; for (int i = 0; i < 4; i++) if (i != s_capture_key - 1 && *K[i] == (int)wp) free = false; if (free) { *K[s_capture_key - 1] = (int)wp; settings_save(); } s_capture_key = 0; return 0; }
    if (s_scoped && down && (int)wp == g_set.ping_key && !(lp & 0x40000000) && (!s_visible || s_away)) ping_next();
    if (down && (int)wp == g_set.toggle_key && !(lp & 0x40000000)) { if (s_visible && s_away) show(true); else toggle(); return 0; } // the only key there is, so it also highlights the window
    if (g_set.cam_fly && down && (int)wp == g_set.cam_key && !(lp & 0x40000000) && (!s_visible || s_away)) { cam_toggle(true); return 0; }
    if (s_visible && !s_away && s_init) {
        if (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) InterlockedIncrement(&s_mouse_msgs);
        { std::lock_guard<std::recursive_mutex> lk(s_in); ImGui_ImplWin32_WndProcHandler(h, msg, wp, lp); }
        bool mouse = msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST, key = msg == WM_KEYDOWN || msg == WM_KEYUP || msg == WM_CHAR; ImGuiIO &io = ImGui::GetIO();
        if (g_set.block_input ? mouse || key : (mouse && io.WantCaptureMouse) || (key && io.WantTextInput)) return 0;
    }
    return CallWindowProcW(s_oldproc, h, msg, wp, lp);
}

// ---- appearance ----
static ImVec4 C_OK, C_INFO, C_WARN, C_BAD;
static ImVec4 part(int i, float alpha) { float *c = g_set.part[i]; return ImVec4(c[0], c[1], c[2], alpha); }
// Tick boxes and sliders have the same background as the fields, so theirs is set only while they are drawn.
// Without a colour of their own they get the one of the theme or the accent, not the one of the fields.
static ImVec4 s_frame[3];
struct Tint {
    bool on; Tint(int i) : on(g_set.custom_part[i] || g_set.custom_part[3]) { if (!on) return;
        if (!g_set.custom_part[i]) { for (int k = 0; k < 3; k++) ImGui::PushStyleColor(ImGuiCol_FrameBg + k, s_frame[k]); return; }
        ImGui::PushStyleColor(ImGuiCol_FrameBg, part(i, .28f)); ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, part(i, .45f)); ImGui::PushStyleColor(ImGuiCol_FrameBgActive, part(i, .6f)); }
    ~Tint() { if (on) ImGui::PopStyleColor(3); }
};
static bool check(const char *label, bool *v) { Tint t(0); return ImGui::Checkbox(label, v); }
static bool slider(const char *label, float *v, float lo, float hi, const char *fmt) { Tint t(1); return ImGui::SliderFloat(label, v, lo, hi, fmt); }
struct Arrow { // the arrow of a dropdown is a button to ImGui
    bool on; Arrow() : on(g_set.custom_part[3]) { if (on) { ImGui::PushStyleColor(ImGuiCol_Button, part(3, .4f)); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, part(3, .6f)); } }
    ~Arrow() { if (on) ImGui::PopStyleColor(2); }
};
static bool begin_combo(const char *label, const char *now, int flags = 0) { Arrow a; return ImGui::BeginCombo(label, now, flags); }
static bool combo(const char *label, int *v, const char *const items[], int n) { Arrow a; return ImGui::Combo(label, v, items, n); }
// Fonts of one's own: .ttf and .otf files in cipher\fonts
static bool font_ok(const std::vector<uint8_t> &b) // would ImGui get along with it? It stops the game with some that it can't read
{
    auto u32 = [&](size_t o) { return (uint32_t)b[o] << 24 | b[o + 1] << 16 | b[o + 2] << 8 | b[o + 3]; }; if (b.size() < 12) return false; const uint32_t kind = u32(0); if (kind != 0x00010000 && kind != 0x74727565 && kind != 0x4f54544f) return false; const size_t n = b[4] << 8 | b[5]; if (b.size() < 12 + n * 16) return false;
    int have = 0; bool shapes = false; for (size_t i = 0; i < n; i++) { const size_t o = 12 + i * 16; const uint32_t t = u32(o), at = u32(o + 8), len = u32(o + 12); if (at > b.size() || len > b.size() - at) return false; for (uint32_t w : { 0x636d6170u, 0x68656164u, 0x68686561u, 0x686d7478u }) have += t == w && len; shapes |= (t == 0x676c7966 || t == 0x43464620) && len; } return have == 4 && shapes;
}
static std::vector<uint8_t> font_read(const std::wstring &p) { std::vector<uint8_t> b; FILE *f = _wfopen(p.c_str(), L"rb"); if (!f) return b; fseek(f, 0, SEEK_END); const long n = ftell(f); if (n > 0 && n < 64 << 20) { fseek(f, 0, SEEK_SET); b.resize(n); if (fread(b.data(), 1, n, f) != (size_t)n) b.clear(); } fclose(f); return b; }
static std::wstring font_dir() { return g_home + L"\\fonts"; }
static std::vector<std::string> s_fonts; static volatile bool s_font_new; static std::string s_font_picked; static std::mutex s_font_mtx; static volatile LONG s_font_asking;
static void fonts_look()
{
    s_fonts.clear(); WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((font_dir() + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do { const std::string n = narrow(d.cFileName); const size_t e = n.rfind('.'); if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && e != std::string::npos && (!_stricmp(n.c_str() + e, ".ttf") || !_stricmp(n.c_str() + e, ".otf"))) s_fonts.push_back(n); } while (FindNextFileW(h, &d)); FindClose(h); std::sort(s_fonts.begin(), s_fonts.end());
}
static DWORD WINAPI font_ask(void *)
{
    static wchar_t b[MAX_PATH]; b[0] = 0; OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = g_game_hwnd; o.lpstrFilter = L"Fonts (*.ttf, *.otf)\0*.ttf;*.otf\0"; o.lpstrFile = b; o.nMaxFile = MAX_PATH; o.lpstrTitle = L"A font for Cipher"; o.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&o)) { const std::wstring from = b, name = from.substr(from.find_last_of(L"\\/") + 1); if (!font_ok(font_read(from))) feed("! %s is not a font that Cipher can use", narrow(name).c_str()); else { CreateDirectoryW(font_dir().c_str(), 0); const std::wstring to = font_dir() + L"\\" + name; if (_wcsicmp(to.c_str(), from.c_str()) && !CopyFileW(from.c_str(), to.c_str(), FALSE)) feed("! %s could not be copied to cipher\\fonts", narrow(name).c_str()); else { std::lock_guard<std::mutex> lk(s_font_mtx); s_font_picked = narrow(name); s_font_new = true; } } }
    InterlockedExchange(&s_font_asking, 0); return 0;
}
static void apply_look()
{
    float base = std::min(2.5f, std::max(0.85f, s_bh / 1440.0f)); s_scale = base * g_set.ui_scale; // 1.0 at 1440p
    ImGuiIO &io = ImGui::GetIO(); io.Fonts->Clear(); ImFont *f = nullptr; float px = 15.0f * s_scale;
    static const ImWchar R[] = { 0x20, 0x17F, 0x370, 0x3FF, 0x400, 0x4FF, 0x2010, 0x2044, 0x20AC, 0x20AC, 0x2122, 0x2122, 0 }; // mod descriptions like to use bullets and other signs
    if (g_set.font == 0) {
        char win[MAX_PATH] = {}; GetWindowsDirectoryA(win, MAX_PATH);
        for (auto n : { "segoeui.ttf", "arial.ttf", "tahoma.ttf" }) { std::string p = std::string(win) + "\\Fonts\\" + n; if (GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES && (f = io.Fonts->AddFontFromFileTTF(p.c_str(), px, nullptr, R))) break; }
    }
    if (g_set.font == 3 && !g_set.font_file.empty() && g_set.font_file.find_first_of("/\\:") == std::string::npos) {
        const std::vector<uint8_t> b = font_read(font_dir() + L"\\" + wide(g_set.font_file)); if (!font_ok(b)) feed("! The font %s can't be used", g_set.font_file.c_str()); else { void *own = IM_ALLOC(b.size()); memcpy(own, b.data(), b.size()); f = io.Fonts->AddFontFromMemoryTTF(own, (int)b.size(), px, nullptr, R); }
    }
    if (!f && g_set.font == 2) { ImFontConfig c; c.SizePixels = floorf(px * 13 / 15 + .5f); f = io.Fonts->AddFontDefault(&c); }
    if (!f) f = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, roboto_compressed_size, px, nullptr, R);
    s_hint_font = nullptr; { char win[MAX_PATH] = {}; GetWindowsDirectoryA(win, MAX_PATH); ImFontConfig c; c.OversampleH = 3; c.OversampleV = 2; c.PixelSnapH = true; for (auto n : { "arial.ttf", "segoeui.ttf" }) { const std::string p = std::string(win) + "\\Fonts\\" + n; if (!s_hint_font && GetFileAttributesA(p.c_str()) != INVALID_FILE_ATTRIBUTES) s_hint_font = io.Fonts->AddFontFromFileTTF(p.c_str(), hint_px(), &c, R); } if (!s_hint_font) s_hint_font = io.Fonts->AddFontFromMemoryCompressedTTF(roboto_compressed_data, roboto_compressed_size, hint_px(), &c, R); }
    ImGuiStyle &st = ImGui::GetStyle(); st = ImGuiStyle(); if (g_set.theme == 1) ImGui::StyleColorsLight(); else if (g_set.theme == 2) ImGui::StyleColorsClassic(); else ImGui::StyleColorsDark();
    if (g_set.theme == 1) { C_OK = ImVec4(.10f, .50f, .15f, 1); C_INFO = ImVec4(.10f, .35f, .75f, 1); C_WARN = ImVec4(.62f, .38f, 0, 1); C_BAD = ImVec4(.78f, .15f, .10f, 1); }
    else { C_OK = ImVec4(.45f, .85f, .45f, 1); C_INFO = ImVec4(.5f, .75f, 1, 1); C_WARN = ImVec4(1, .8f, .3f, 1); C_BAD = ImVec4(1, .5f, .4f, 1); }
    if (g_set.custom_accent) {
        float *a = g_set.accent; auto c = [&](float al, float k = 1) { return ImVec4(a[0] * k, a[1] * k, a[2] * k, al * a[3]); }; ImVec4 *o = st.Colors;
        o[ImGuiCol_Button] = c(.40f); o[ImGuiCol_ButtonHovered] = c(1); o[ImGuiCol_ButtonActive] = c(1, .85f); o[ImGuiCol_Header] = c(.31f); o[ImGuiCol_HeaderHovered] = c(.80f); o[ImGuiCol_HeaderActive] = c(1);
        o[ImGuiCol_CheckMark] = c(1); o[ImGuiCol_SliderGrab] = c(1, .9f); o[ImGuiCol_SliderGrabActive] = c(1); o[ImGuiCol_FrameBg] = c(.28f); o[ImGuiCol_FrameBgHovered] = c(.40f); o[ImGuiCol_NavCursor] = c(1); o[ImGuiCol_FrameBgActive] = c(.67f); o[ImGuiCol_TitleBgActive] = c(1, .5f);
        o[ImGuiCol_Tab] = c(.86f, .6f); o[ImGuiCol_TabHovered] = c(.80f); o[ImGuiCol_TabSelected] = c(1, .75f); o[ImGuiCol_TabSelectedOverline] = c(1); o[ImGuiCol_SeparatorHovered] = c(.78f); o[ImGuiCol_SeparatorActive] = c(1);
        o[ImGuiCol_ResizeGrip] = c(.20f); o[ImGuiCol_ResizeGripHovered] = c(.67f); o[ImGuiCol_ResizeGripActive] = c(.95f); o[ImGuiCol_TextSelectedBg] = c(.35f); o[ImGuiCol_TextLink] = c(1);
    }
    for (int k = 0; k < 3; k++) s_frame[k] = st.Colors[ImGuiCol_FrameBg + k];
    if (g_set.custom_part[3]) { st.Colors[ImGuiCol_FrameBg] = part(3, .28f); st.Colors[ImGuiCol_FrameBgHovered] = part(3, .45f); st.Colors[ImGuiCol_FrameBgActive] = part(3, .6f); }
    if (g_set.custom_part[0]) st.Colors[ImGuiCol_CheckMark] = part(0, 1);
    if (g_set.custom_part[1]) { st.Colors[ImGuiCol_SliderGrab] = part(1, .85f); st.Colors[ImGuiCol_SliderGrabActive] = part(1, 1); }
    if (g_set.custom_part[2]) { st.Colors[ImGuiCol_WindowBg] = part(2, 1); st.Colors[ImGuiCol_PopupBg] = part(2, .96f); st.Colors[ImGuiCol_TextDisabled] = st.Colors[ImGuiCol_Text]; st.Colors[ImGuiCol_TextDisabled].w = .6f; }
    st.Colors[ImGuiCol_WindowBg].w = g_set.opacity; st.Colors[ImGuiCol_ModalWindowDimBg].w = 0; /* dialogs dim only Cipher's window */ st.WindowRounding = g_set.rounding; st.ChildRounding = st.FrameRounding = st.GrabRounding = st.PopupRounding = st.TabRounding = g_set.rounding * .5f;
    st.WindowPadding = ImVec2(12, 12); st.FramePadding = ImVec2(8, 4); st.ItemSpacing = ImVec2(9, 7); st.CellPadding = ImVec2(6, 4); st.ItemInnerSpacing = ImVec2(8, 4); st.ScrollbarSize = 13; st.ScaleAllSizes(s_scale);
    st.MouseCursorScale = std::max(1.0f, s_scale); // ImGui rounds this down, which hides the pointer below 1440p
}
static void note(const char *fmt, ...)
{
    char b[900]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); ImGui::TextWrapped("%s", b); ImGui::PopStyleColor();
}
static float button_width(const char *label) { return ImGui::CalcTextSize(label, nullptr, true).x + ImGui::GetStyle().FramePadding.x * 2; }
static void next_button(const char *label) // the next one in a row of buttons: beside the last one, or below if there is no room
{
    const float edge = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x; if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + button_width(label) <= edge + .5f) ImGui::SameLine();
}
static int button_rows(float first, std::initializer_list<const char *> labels) // how many rows that makes. first: the width of what comes before them
{
    const float all = ImGui::GetContentRegionAvail().x + .5f, gap = ImGui::GetStyle().ItemSpacing.x; float x = first; int n = 1; for (auto l : labels) { const float w = button_width(l); if (x + gap + w <= all) x += gap + w; else n++, x = w; } return n;
}
static std::string wrapped(const std::string &t, float width) // with line breaks where it would not fit, for what ImGui does not wrap by itself
{
    std::string r; ImFont *f = ImGui::GetFont(); const float size = ImGui::GetFontSize(); const char *p = t.c_str(), *end = p + t.size(); width = std::max(width, size * 4);
    while (p < end) { const char *e = f->CalcWordWrapPositionA(size / f->FontSize, p, end, width); if (e <= p) { unsigned c; e = p + std::max(1, ImTextCharFromUtf8(&c, p, end)); } r.append(p, e); p = e; while (p < end && *p == ' ') p++; if (p < end) r += '\n'; } return r;
}
static void tip(const char *t) { if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", t); }
static void help_text(const std::string &t) { if (!ImGui::IsItemHovered()) return; ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * s_scale, 14 * s_scale)); if (ImGui::BeginTooltip()) { ImGui::PushTextWrapPos(430 * s_scale); ImGui::TextUnformatted(t.c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); } ImGui::PopStyleVar(); }
static void help_circle(const char *text) // a small "?" in a circle that shows a tooltip on hover
{
    float d = ImGui::GetFrameHeight(); ImGui::InvisibleButton("##help", ImVec2(d, d), ImGuiButtonFlags_EnableNav); ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), c((a.x + b.x) * .5f, (a.y + b.y) * .5f);
    ImU32 col = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled); ImDrawList *dl = ImGui::GetWindowDrawList(); dl->AddCircle(c, d * .40f, col, 0, 1.5f * s_scale);
    ImFont *f = ImGui::GetFont(); float fs = ImGui::GetFontSize() * .85f; ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, "?");
    dl->AddText(f, fs, ImVec2(floorf(c.x - ts.x * .5f + .5f), floorf(c.y - ts.y * .5f + fs * .06f + .5f)), col, "?"); if (text) tip(text);
}

// ---- updates ----
static void open_url(const std::string &u) { if (!u.compare(0, 8, "https://") || !u.compare(0, 7, "http://")) ShellExecuteW(NULL, L"open", wide(u).c_str(), NULL, NULL, SW_SHOWNORMAL); }
static size_t find_link(const std::string &s, size_t from, size_t *end) // the next web address in a text
{
    size_t a = std::min(s.find("http://", from), s.find("https://", from)); if (a == std::string::npos) return a;
    size_t e = a; while (e < s.size() && (unsigned char)s[e] > 32 && !strchr("<>\"[]{}|", s[e])) e++;
    while (e > a && (strchr(".,;:!?'*_", s[e - 1]) || (s[e - 1] == ')' && std::count(s.begin() + a, s.begin() + e, '(') < std::count(s.begin() + a, s.begin() + e, ')')))) e--; // the end of the sentence isn't part of it
    *end = e; return a;
}
static void text_links(const std::string &t) // wrapped text in which web addresses can be clicked
{
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0)); const float full = ImGui::GetContentRegionAvail().x, space = ImGui::CalcTextSize(" ").x; std::string plain; int id = 0;
    auto flush = [&]() { if (plain.empty()) return; plain.pop_back(); if (plain.empty()) ImGui::NewLine(); else { ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(plain.c_str()); ImGui::PopTextWrapPos(); } plain.clear(); };
    for (size_t p = 0; p < t.size();) {
        size_t nl = std::min(t.find('\n', p), t.size()), e = 0; std::string line = t.substr(p, nl - p); p = nl + 1;
        if (find_link(line, 0, &e) == std::string::npos) { plain += line + "\n"; continue; }
        flush(); float x = 0; size_t i = 0;
        auto put_word = [&](const std::string &w, float before, const std::string *url) {
            std::string rest = w; while (!rest.empty()) {
                float n = ImGui::CalcTextSize(rest.c_str()).x; if (x > 0 && x + before + n > full) { x = 0; before = 0; }
                size_t fit = rest.size(); if (n > full) { while (fit > 1 && ImGui::CalcTextSize(rest.c_str(), rest.c_str() + fit).x > full) fit--; while (fit > 1 && fit < rest.size() && ((unsigned char)rest[fit] & 0xc0) == 0x80) fit--; }
                std::string part = rest.substr(0, fit); rest.erase(0, fit); if (x > 0) ImGui::SameLine(0, before); else before = 0;
                if (url) { ImGui::PushID(id++); if (ImGui::TextLink(part.c_str())) open_url(*url); if (part != *url) tip(url->c_str()); ImGui::PopID(); } else ImGui::TextUnformatted(part.c_str());
                x += before + ImGui::CalcTextSize(part.c_str()).x; before = 0;
            }
        };
        while (i < line.size()) {
            float before = 0; while (i < line.size() && line[i] == ' ') { before += space; i++; }
            if (i >= line.size()) break;
            size_t a = find_link(line, i, &e), w = std::min(line.find(' ', i), line.size());
            if (a == i) { std::string u = line.substr(a, e - a); put_word(u, before, &u); i = e; } else { size_t end = std::min(a, w); put_word(line.substr(i, end - i), before, nullptr); i = end; }
        }
    }
    flush(); ImGui::PopStyleVar(); ImGui::Dummy(ImVec2(0, 0));
}
static bool page_button(const char *label, const Mod &m, int *page) // asks for the mod's page. True when it was changed: a number, or 0 for the one its file names
{
    static char buf[300]; static bool wrong, again; bool done = false; int own = nexus_page(m.website);
    if (ImGui::Button(label)) { buf[0] = 0; if (mod_page(m)) snprintf(buf, sizeof buf, "%s", nexus_url(mod_page(m)).c_str()); wrong = false; ImGui::OpenPopup("page"); }
    tip("For when the mod's file names no page, or the wrong one.");
    if (!ImGui::BeginPopup("page")) return false;
    ImGui::TextUnformatted(m.shown().c_str()); ImGui::TextDisabled("The link of its page on Nexus Mods:"); if (ImGui::IsWindowAppearing() || again) ImGui::SetKeyboardFocusHere();
    again = false; ImGui::SetNextItemWidth(430 * s_scale); bool go = ImGui::InputText("##link", buf, sizeof buf, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::SameLine(); if (ImGui::Button("Paste")) { const char *c = ImGui::GetClipboardText(); snprintf(buf, sizeof buf, "%s", c ? c : ""); wrong = false; }
    if (ImGui::Button("Save") || go) { int n = nexus_page(buf); if (n) { *page = n == own ? 0 : n; done = true; } else wrong = again = true; }
    if (m.page) { ImGui::SameLine(); if (ImGui::Button(own ? "Use the one from its file" : "Forget it")) { *page = 0; done = true; } }
    ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    if (wrong) ImGui::TextColored(C_BAD, "That isn't the page of a mod for MGSV: The Phantom Pain.");
    if (done) ImGui::CloseCurrentPopup();
    ImGui::EndPopup(); return done;
}
static void page_set(Mod &m, int page) { m.page = page; g_set.ignored.erase(m.id); if (page_version(m.id)[0] != '?') page_version_set(m.id, ""); mods_changed(); if (updates_state().checked) updates_check(); } // g_mods_mtx held
static void open_page(int page) { ShellExecuteW(NULL, L"open", wide(nexus_url(page)).c_str(), NULL, NULL, SW_SHOWNORMAL); }
static bool ignored(const UpdateItem &it) { auto i = g_set.ignored.find(it.id); return i != g_set.ignored.end() && i->second == it.next; }
static std::string ver_key(const std::string &v, int page) { return v + "|" + std::to_string(page); }
static int new_mods(const UpdateState &u, const std::map<std::string, std::string> &have, std::vector<const UpdateItem *> *out) // still as they were at the check, and not ignored
{
    int n = 0; for (auto &it : u.mods) { auto h = have.find(it.id); if (it.st != IT_NEWER || h == have.end() || h->second != ver_key(it.now, it.page) || ignored(it)) continue; n++; if (out) out->push_back(&it); }
    return n;
}
static std::map<std::string, std::string> versions() { std::map<std::string, std::string> v; std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) if (!m->sep) v[m->id] = ver_key(m->version, mod_page(*m)); return v; }

// ---- mods tab ----
struct Count { int loaded = 0, waiting = 0, later = 0, soon = 0, lost = 0, failed = 0, applying = 0; bool dll_bad = false; std::string dll; };
static std::map<const Mod *, Count> s_counts;
static bool read_once(const std::string &rel) // does the game read this only when it starts? Packs of places, missions and characters are read again with the next area
{
    if (rel.compare(0, 16, "Assets/tpp/pack/")) return true;
    for (auto p : { "Assets/tpp/pack/ui/", "Assets/tpp/pack/mbdvc/", "Assets/tpp/pack/mission2/init/", "Assets/tpp/pack/fova/" }) if (!rel.compare(0, strlen(p), p)) return true;
    return false;
}
static void count_files(const Index &x) // g_mods_mtx held. Counted about once a second, or after a change
{
    static DWORD at; static LONG gen = -1; DWORD now = GetTickCount(); if (gen == g_index_gen && now - at < 150) return;
    at = now; gen = g_index_gen; s_counts.clear();
    std::set<uint64_t> live; if (g_live_ok && g_set.live_textures) live = live_queue();
    std::set<uint64_t> packs; if (g_player_ok && g_set.live_models) packs = player_queue();
    auto gl = gamedir_get(); const uint64_t again = gl ? gl->live_file : 0;
    for (auto &m : g_mods) {
        Count c;
        for (auto &f : m->files) {
            std::string was, is; bool pack = mods_is_pack(f.hash) != 0;
            if (!live.empty() && live.count(f.hash & ((1ull << 50) - 1))) { c.applying++; continue; }
            if (pack && packs.count(f.hash)) { c.applying++; continue; }
            if (!loaded_get(f.hash, was)) continue;
            is = x.source(f.hash); if (loaded_same(f.hash, was, is, m->id)) { if (m->enabled && (pack || is == m->id)) c.loaded++; continue; }
            if (again && f.hash == again) { if (is == m->id || was == m->id) c.soon++; continue; }
            if (was[0] == '!') { if (m->enabled && was == "!" + is) c.failed++; else if (m->enabled) (read_once(f.rel) ? c.waiting : c.later)++; continue; }
            if (("|" + was + "|" + is + "|").find("|" + m->id + "|") != std::string::npos) (read_once(f.rel) ? c.waiting : c.later)++;
        }
        if (auto g = gamedir_get()) {
            if (m->enabled) for (auto &l : g->clash) c.lost += l.lose == m->id;
            if (g->restart.count(m->id)) (g->soon.count(m->id) ? c.soon : c.waiting)++;
            auto f = g->failed.find(m->id); if (f != g->failed.end()) c.failed += f->second;
        }
        c.dll = gamedir_dll_note(*m, &c.dll_bad); s_counts[m.get()] = c;
    }
}
// ---- folders and separators, as in Fabula. All with g_mods_mtx held ----
typedef std::vector<std::function<void()>> Later; // changes to the list, made after it is drawn
static char s_name_buf[200];
static std::vector<std::string> split_folder(const std::string &f) { std::vector<std::string> r; for (size_t p = 0; p < f.size();) { size_t q = std::min(f.find('/', p), f.size()); if (q > p) r.push_back(f.substr(p, q - p)); p = q + 1; } return r; }
static std::string parent_of(const std::string &f) { size_t s = f.rfind('/'); return s == std::string::npos ? "" : f.substr(0, s); }
static std::string trim(std::string t) { for (char &c : t) if (c == '\t') c = ' '; while (!t.empty() && t[0] == ' ') t.erase(0, 1); while (!t.empty() && t.back() == ' ') t.pop_back(); return t; }
static std::string clean_folder(std::string f) { for (auto &c : f) if (c == '\\') c = '/'; std::string r; for (auto &x : split_folder(f)) { std::string t = trim(x); if (!t.empty()) r += (r.empty() ? "" : "/") + t; } return r; }
static ModP new_sep(const std::string &title, const std::string &folder) { auto p = std::make_shared<Mod>(); p->sep = true; p->enabled = false; p->name = title; p->folder = folder; return p; }
static void rename_folder(const std::string &from, const std::string &to)
{
    if (to.empty() || from == to) return;
    for (auto &m : g_mods) if (in_folder(m->folder, from)) m->folder = to + m->folder.substr(from.size());
    std::set<std::string> ex; for (auto &x : g_exclusive) ex.insert(in_folder(x, from) ? to + x.substr(from.size()) : x);
    g_exclusive.swap(ex);
}
static void move_item(ModP m, ModP next_to, bool below, const std::string &folder) // next_to: null for the end of the list
{
    if (m->sep && index_of(g_mods, m) >= 0) { move_section(g_mods, m, next_to, below, folder); return; } // with everything under it
    g_mods.erase(std::remove(g_mods.begin(), g_mods.end(), m), g_mods.end()); m->folder = folder;
    auto at = std::find(g_mods.begin(), g_mods.end(), next_to); if (at != g_mods.end() && below) ++at;
    g_mods.insert(at, m);
}
// Holding A on a row of the list picks it up, and up and down then move it. Letting go leaves it there, B puts it back.
// A short press does what it always did, but when the button is let go. The game gets the new order at the end.
struct Row { ModP mod; std::string folder; bool any() const { return mod || !folder.empty(); } bool operator==(const Row &o) const { return mod == o.mod && folder == o.folder; } }; // a mod or separator, or a folder
static Row s_nav_row, s_held, s_put; // the row the controller is on, the one that is held, and the one that was just let go
struct Was { ModP mod; std::string folder; bool closed; }; static std::vector<Was> s_was; static ModList s_kept; // the list before it was picked up, and what keeps a folder there that it was the last thing in
static bool folder_open(const std::string &f) { auto it = g_set.open.find("folder:" + f); return it == g_set.open.end() || it->second; }
static void held_begin(const Row &r) { std::lock_guard<std::mutex> lk(g_mods_mtx); s_was.clear(); s_kept.clear(); for (auto &m : g_mods) s_was.push_back({ m, m->folder, m->sep_closed }); s_held = r; }
static void held_step(int dir)
{
    std::lock_guard<std::mutex> lk(g_mods_mtx); bool ok; ModP m = s_held.mod;
    if (!m) ok = step_folder(g_mods, s_held.folder, dir); else if (m->sep) ok = step_section(g_mods, m, dir);
    else {
        std::string from = m->folder; int at = index_of(g_mods, m); ok = step_mod(g_mods, m, dir, folder_open);
        if (ok && m->folder != from && in_folder(from, m->folder)) { bool empty = true; for (auto &o : g_mods) empty &= !in_folder(o->folder, from); if (empty) { ModP k = new_sep("", from); s_kept.push_back(k); g_mods.insert(g_mods.begin() + std::min(at + (dir < 0), (int)g_mods.size()), k); } }
    }
    if (!ok) return;
    mods_normalize(g_mods); int i = 0; while (i < (int)g_mods.size() && (m ? g_mods[i] != m : !in_folder(g_mods[i]->folder, s_held.folder))) i++;
    if (i < (int)g_mods.size() && !(m && m->sep && m->folder.empty())) show_row(g_mods, i, !m ? outer(s_held.folder) : m->sep ? outer(m->folder) : m->folder, [](const ModP &s) { s->sep_closed = false; });
}
static void held_end(bool back)
{
    std::lock_guard<std::mutex> lk(g_mods_mtx); g_mods.erase(std::remove_if(g_mods.begin(), g_mods.end(), [](const ModP &m) { return index_of(s_kept, m) >= 0; }), g_mods.end()); s_put = s_held; s_held = {}; s_kept.clear();
    bool same = g_mods.size() == s_was.size(); if (back) for (auto &w : s_was) same &= index_of(g_mods, w.mod) >= 0; // a rescan may have changed the list in the meantime
    if (back) { for (auto &w : s_was) { w.mod->folder = w.folder; w.mod->sep_closed = w.closed; } if (same) for (size_t i = 0; i < s_was.size(); i++) g_mods[i] = s_was[i].mod; else mods_normalize(g_mods); }
    for (size_t i = 0; same && i < s_was.size(); i++) same = g_mods[i] == s_was[i].mod && g_mods[i]->folder == s_was[i].folder && g_mods[i]->sep_closed == s_was[i].closed;
    s_was.clear(); if (!same) mods_changed();
}
static void pad_hold() // before ImGui gets the buttons
{
    static enum { NONE, DOWN, HELD, UP } st; static DWORD at, next; static int dir; static bool was_a; static Row row; const WORD A = XINPUT_GAMEPAD_A, B = XINPUT_GAMEPAD_B; DWORD now = GetTickCount(); WORD b = s_pad.wButtons; bool a = b & A, here = s_visible && !s_away && !s_pad_capture;
    int d = b & XINPUT_GAMEPAD_DPAD_UP || s_pad.sThumbLY > 16000 ? -1 : b & XINPUT_GAMEPAD_DPAD_DOWN || s_pad.sThumbLY < -16000 ? 1 : 0;
    if (st == NONE && a && !was_a && here && s_nav_row.any() && b == A) { st = DOWN; at = now; row = s_nav_row; }
    was_a = a;
    if (st == DOWN) {
        if (!here || !(s_nav_row == row)) st = a ? UP : NONE;
        else if (!a) { st = NONE; s_pad.wButtons |= A; return; } // a short press
        else if (d || now - at > 350) { st = HELD; dir = 0; held_begin(row); }
    }
    if (st == HELD) {
        if (!a || !here) { held_end(false); st = a ? UP : NONE; }
        else if (b & B) { held_end(true); st = UP; }
        else if (d != dir) { dir = d; next = now + 350; if (d) held_step(d); }
        else if (d && (int)(now - next) >= 0) { next = now + 90; held_step(d); }
        s_pad = {};
    }
    if (st == UP) { if (b & (A | B)) s_pad.wButtons &= ~(A | B); else st = NONE; }
    if (st == DOWN) s_pad.wButtons &= ~A;
}
static void row_pad(const ModP &m, const std::string &folder, ImGuiID box = 0) // after the row. box: its tick box
{
    ImGuiContext &g = *ImGui::GetCurrentContext(); Row r = { m, folder }; if (s_put.any() && s_put == r) { s_put = {}; nav_here(); }
    if (s_held.any() ? !(s_held == r) : !g.NavId || (g.NavId != g.LastItemData.ID && g.NavId != box)) return;
    s_nav_row = r; if (!s_held.any()) return;
    nav_here(); ImGui::SetNavCursorVisible(true); ImRect q = g.LastItemData.Rect; ImDrawList *dl = ImGui::GetWindowDrawList(); q.Expand(ImVec2(-1, -1)); // stands out from a row that is only gone to
    dl->AddRect(q.Min, q.Max, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 3 * s_scale, 0, 2.5f * s_scale);
}
struct RowY { float x0, x1, top, bottom; }; static std::map<const Mod *, RowY> s_row, s_row_new; static std::map<std::string, RowY> s_folder_row, s_folder_row_new; // where each row was drawn the last time, and this time
static std::set<std::string> s_picked; static std::string s_pick_from; static std::vector<std::string> s_rows, s_rows_new; // mods selected together (ids), where a Shift selection starts, and the mods that are shown
static void pick(const std::string &id)
{
    ImGuiIO &io = ImGui::GetIO(); auto a = std::find(s_rows.begin(), s_rows.end(), s_pick_from), b = std::find(s_rows.begin(), s_rows.end(), id);
    if (io.KeyShift && a != s_rows.end() && b != s_rows.end()) { if (!io.KeyCtrl) s_picked.clear(); if (b < a) std::swap(a, b); s_picked.insert(a, b + 1); s_sel = id; return; }
    s_pick_from = id;
    if (io.KeyCtrl) { if (!s_picked.erase(id)) { s_picked.insert(id); s_sel = id; } else if (s_sel == id) s_sel = s_picked.empty() ? "" : *s_picked.begin(); return; }
    s_picked = { id }; s_sel = id;
}
static ModList held_mods(const ModP &m) // what is moved when this one is dragged: all the selected ones, if it is one of them
{
    if (!s_picked.count(m->id)) return { m };
    ModList r; for (auto &o : g_mods) if (!o->sep && s_picked.count(o->id)) r.push_back(o); return r;
}
static bool last_row(int from, int to, const std::string &folder, RowY *r) // the lowest one drawn of g_mods[from..to)
{
    bool any = false; auto take = [&](const RowY &y) { if (!any || y.bottom > r->bottom) *r = y; any = true; };
    for (int i = from; i < to; i++) {
        auto m = s_row.find(g_mods[i].get()); if (m != s_row.end()) take(m->second);
        for (std::string f = g_mods[i]->folder; f != folder && !f.empty(); f = parent_of(f)) { auto y = s_folder_row.find(f); if (y != s_folder_row.end()) take(y->second); }
    }
    return any;
}
static char s_find[100]; static bool s_found; // what is searched for in the list of mods, and if it was the last time
static void drag_source(int i)
{
    if (s_find[0] || !ImGui::BeginDragDropSource()) return; // not while searching: what is between the rows is not shown
    const Mod &m = *g_mods[i]; ImGui::SetDragDropPayload("ITEM", &i, sizeof i); if (m.sep) ImGui::Text("--  %s  --", m.name.c_str());
    else { ModList all = held_mods(g_mods[i]); if (all.size() > 1) ImGui::TextDisabled("%d mods", (int)all.size()); int n = 0; for (auto &o : all) { if (n++ == 8 && all.size() > 9) { ImGui::TextDisabled("and %d more", (int)all.size() - 8); break; } ImGui::TextUnformatted(o->shown().c_str()); } }
    ImGui::EndDragDropSource();
}
// On a row, a mod lands above or below it. On a folder it goes inside, first. On the bar under the list
// (at and first both -1) it leaves its folder. A folder always goes into `folder`.
static void drop_target(int at, const std::string &folder, Later &later, int first = -1)
{
    if (!ImGui::BeginDragDropTarget()) return;
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); bool below = at >= 0 && ImGui::GetMousePos().y > (a.y + b.y) * .5f;
    const ImGuiPayload *held = ImGui::GetDragDropPayload(); // a separator goes before or after other sections, never into one
    if (held && held->IsDataType("ITEM")) {
        int src = *(const int *)held->Data; ModP m = src >= 0 && src < (int)g_mods.size() ? g_mods[src] : nullptr;
        if (m && m->sep) {
            if ((at >= 0 && in_section(g_mods, m, g_mods[at])) || (at < 0 && folder_in_section(g_mods, m, folder))) { ImGui::EndDragDropTarget(); return; }
            if (const ImGuiPayload *p = ImGui::AcceptDragDropPayload("ITEM", ImGuiDragDropFlags_AcceptBeforeDelivery | (at >= 0 ? ImGuiDragDropFlags_AcceptNoDrawDefaultRect : 0))) {
                if (at >= 0) {
                    int to = section_spot(g_mods, at, below, folder); RowY r; float y = a.y; if (to != at) { int s = at; while (s > 0 && !is_title(*g_mods[s], folder) && in_folder(g_mods[s - 1]->folder, folder)) s--; y = last_row(s, to, folder, &r) ? r.bottom : b.y; }
                    ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.5f * s_scale);
                }
                if (p->IsDelivery()) { ModP n = at >= 0 ? g_mods[at] : nullptr; later.push_back([m, n, below, folder]() { move_item(m, n, below, folder); }); }
            }
            ImGui::EndDragDropTarget(); return;
        }
    }
    if (const ImGuiPayload *p = ImGui::AcceptDragDropPayload("ITEM", at >= 0 ? ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect : 0)) {
        if (at >= 0) { float y = below ? b.y : a.y; ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x, y), ImVec2(b.x, y), ImGui::GetColorU32(ImGuiCol_DragDropTarget), 2.5f * s_scale); }
        int src = *(const int *)p->Data, to = at >= 0 ? at : first;
        if (p->IsDelivery() && src >= 0 && src < (int)g_mods.size()) { ModP m = g_mods[src], n = to >= 0 ? g_mods[to] : nullptr; ModList all = held_mods(m); later.push_back([all, n, below, folder]() { move_mods(g_mods, all, n, below, folder); }); }
    }
    if (const ImGuiPayload *p = ImGui::AcceptDragDropPayload("FOLDER")) {
        std::string src = (const char *)p->Data, leaf = src.substr(src.rfind('/') + 1);
        if (!src.empty() && (folder.empty() || !in_folder(folder, src))) later.push_back([src, leaf, folder]() { rename_folder(src, folder.empty() ? leaf : folder + "/" + leaf); });
    }
    ImGui::EndDragDropTarget();
}
static bool name_field(const char *id, float w, const std::string *start) // true when Enter is pressed
{
    if (ImGui::IsWindowAppearing()) { if (start) snprintf(s_name_buf, sizeof s_name_buf, "%s", start->c_str()); ImGui::SetKeyboardFocusHere(); }
    ImGui::SetNextItemWidth(w * s_scale); if (!ImGui::InputText(id, s_name_buf, sizeof s_name_buf, ImGuiInputTextFlags_EnterReturnsTrue)) return false;
    ImGui::CloseCurrentPopup(); return true;
}
static ModP s_delete; // asked for in the menu below, see delete_question
static void item_menu(int i, Later &later)
{
    if (!ImGui::BeginPopupContextItem("ctx")) return;
    ModP p = g_mods[i]; Mod &m = *p; ImGui::TextDisabled(m.sep ? "Title (Enter to apply):" : "Name (Enter to apply):");
    if (name_field("##rename", 260, &m.shown())) { std::string t = trim(s_name_buf); if (!t.empty()) later.push_back([p, t]() { if (p->sep) p->name = t; else p->alias = t == p->name ? "" : t; }); }
    if (!m.alias.empty()) { if (ImGui::MenuItem("Reset name")) later.push_back([p]() { p->alias.clear(); }); ImGui::TextDisabled("Its own name: %s", m.name.c_str()); }
    ImGui::Separator();
    if (m.sep) { if (ImGui::MenuItem("Centered", 0, m.sep_center)) later.push_back([p]() { p->sep_center = !p->sep_center; }); if (ImGui::MenuItem("Bold", 0, m.sep_bold)) later.push_back([p]() { p->sep_bold = !p->sep_bold; }); ImGui::Separator(); }
    int up = -1, down = -1; for (int k = 0; k < (int)g_mods.size(); k++) if (g_mods[k]->folder == m.folder && !placeholder(*g_mods[k]) && (!m.sep || g_mods[k]->sep)) { if (k < i) up = k; else if (k > i && down < 0) down = k; }
    if (ImGui::MenuItem("Move up", 0, false, up >= 0)) { ModP n = g_mods[up]; later.push_back([p, n]() { move_item(p, n, false, p->folder); }); }
    if (ImGui::MenuItem("Move down", 0, false, down >= 0)) { ModP n = g_mods[down]; later.push_back([p, n]() { move_item(p, n, true, p->folder); }); }
    if (!m.sep) { if (ImGui::MenuItem("Always win", 0, m.wins)) later.push_back([p]() { p->wins = !p->wins; feed(p->wins ? "%s now always wins" : "%s goes by its place in the list again", p->shown().c_str()); }); tip("When other mods change the same files, this one is used,\nwherever it is in the list."); }
    if (ImGui::BeginMenu("Move to folder")) {
        std::set<std::string> all; for (auto &o : g_mods) for (std::string f = o->folder; !f.empty(); f = parent_of(f)) all.insert(f);
        if (ImGui::MenuItem("(top level)", 0, m.folder.empty())) later.push_back([p]() { if (p->sep) move_item(p, nullptr, true, ""); else p->folder.clear(); });
        for (auto &f : all) if (ImGui::MenuItem(f.c_str(), 0, m.folder == f, !m.sep || !folder_in_section(g_mods, p, f))) later.push_back([p, f]() { if (p->folder == f) return; if (p->sep) move_item(p, nullptr, true, f); else p->folder = f; });
        ImGui::Separator(); ImGui::TextDisabled("New folder (use / for subfolders):"); static char nf[200]; ImGui::SetNextItemWidth(240 * s_scale);
        if (ImGui::InputText("##newf", nf, sizeof nf, ImGuiInputTextFlags_EnterReturnsTrue)) { std::string f = clean_folder(nf); nf[0] = 0; if (!f.empty()) later.push_back([p, f]() { if (p->sep) move_item(p, nullptr, true, f); else p->folder = f; }); ImGui::CloseCurrentPopup(); }
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Add separator above")) later.push_back([p]() { move_item(new_sep("Separator", ""), p, false, p->folder); });
    if (ImGui::MenuItem("Add separator below")) later.push_back([p]() { ModP n = new_sep("Separator", p->folder); if (!p->sep) { move_item(n, p, true, p->folder); return; } int i = index_of(g_mods, p); if (i >= 0) g_mods.insert(g_mods.begin() + section_end(g_mods, i, p->folder), n); });
    if (!m.sep) { ImGui::Separator(); if (ImGui::MenuItem("Delete mod...", 0, false, !g_scanning)) s_delete = p; }
    if (m.sep && ImGui::MenuItem("Delete separator")) later.push_back([p]() { g_mods.erase(std::remove(g_mods.begin(), g_mods.end(), p), g_mods.end()); });
    ImGui::EndPopup();
}
static bool finds(const Mod &m)
{
    auto low = [](std::string s) { for (auto &c : s) c = (char)tolower((unsigned char)c); return s; }; const std::string w = low(s_find); if (m.sep) return false;
    for (auto *s : { &m.name, &m.alias, &m.id, &m.author }) if (low(*s).find(w) != std::string::npos) return true; return false;
}
static bool folder_row(const std::string &path, const std::string &leaf, int first, Later &later, bool &changed) // is it open?
{
    int on = 0; for (auto &m : g_mods) on += !m->sep && m->enabled && in_folder(m->folder, path);
    bool only_one = g_exclusive.count(path) != 0; ImGui::TableNextRow(); ImGui::TableNextColumn();
    Unseen unseen; std::string key = "folder:" + path; auto it = g_set.open.find(key); bool was = it == g_set.open.end() || it->second; // remembered; new folders start open
    ImGui::SetNextItemOpen(was || s_find[0], s_find[0] || s_found ? ImGuiCond_Always : ImGuiCond_Once); bool open = node(("f:" + path).c_str(), ImGuiTreeNodeFlags_SpanAllColumns | ImGuiTreeNodeFlags_AllowOverlap | ImGuiTreeNodeFlags_FramePadding, "%s", leaf.c_str()); if (!s_find[0]) row_pad(nullptr, path);
    if (open != was && !s_find[0]) { g_set.open[key] = open; settings_save(); }
    if (!s_find[0] && ImGui::BeginDragDropSource()) { ImGui::SetDragDropPayload("FOLDER", path.c_str(), path.size() + 1); ImGui::Text("%s/", leaf.c_str()); ImGui::EndDragDropSource(); }
    { ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); s_folder_row_new[path] = { a.x, b.x, a.y, b.y }; }
    drop_target(-1, path, later, first); ImGui::PushID(("m:" + path).c_str());
    if (ImGui::BeginPopupContextItem("ctx")) {
        ImGui::TextDisabled("Rename or move (use / for subfolders):"); if (name_field("##fname", 260, &path)) { std::string to = clean_folder(s_name_buf); if (!to.empty() && !in_folder(to, path)) later.push_back([path, to]() { rename_folder(path, to); }); }
        ImGui::Separator();
        if (ImGui::MenuItem("Only one mod at a time", 0, only_one)) later.push_back([path]() { if (!g_exclusive.erase(path)) g_exclusive.insert(path); });
        tip("Turning on a mod in this folder turns the others in it off.\nGood for different versions of the same thing.");
        if (ImGui::MenuItem("Enable all", 0, false, !only_one)) { for (auto &m : g_mods) if (!m->sep && !m->broken && in_folder(m->folder, path)) mods_enable(*m, true); changed = true; }
        if (ImGui::MenuItem("Disable all")) { for (auto &m : g_mods) if (!m->sep && in_folder(m->folder, path)) mods_enable(*m, false); changed = true; }
        if (ImGui::MenuItem("Add separator inside")) { ModP n = g_mods[first]; later.push_back([path, n]() { move_item(new_sep("Separator", ""), n, false, path); }); }
        if (ImGui::MenuItem("Remove folder (keep its mods)")) later.push_back([path]() {
            std::string to = parent_of(path); g_mods.erase(std::remove_if(g_mods.begin(), g_mods.end(), [&](const ModP &m) { return placeholder(*m) && m->folder == path; }), g_mods.end());
            for (auto &m : g_mods) if (in_folder(m->folder, path)) { std::string rest = m->folder.size() > path.size() ? m->folder.substr(path.size() + 1) : ""; m->folder = to.empty() ? rest : rest.empty() ? to : to + "/" + rest; }
            g_exclusive.erase(path);
        });
        ImGui::EndPopup();
    }
    ImGui::PopID(); ImGui::SameLine(); ImGui::TextDisabled(only_one ? "%d on, one at a time" : "%d on", on); ImGui::TableNextColumn(); return open;
}
static void sep_row(Mod &m, bool &save) // a title between two lines. A click hides or shows what is under it
{
    float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    if (ImGui::Selectable("##sep", false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0, ImGui::GetFrameHeight()))) { m.sep_closed = !m.sep_closed; save = true; }
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), ts = ImGui::CalcTextSize(m.name.c_str()); ImDrawList *dl = ImGui::GetWindowDrawList(); bool hot = ImGui::IsItemHovered(); ImU32 tc = ImGui::GetColorU32(hot ? ImGuiCol_Text : ImGuiCol_CheckMark), lc = ImGui::GetColorU32(hot ? ImGuiCol_TextDisabled : ImGuiCol_Separator);
    float pad = 8 * s_scale, y = (a.y + b.y) * .5f, r = ImGui::GetFontSize() * .25f, cx = a.x + r + 3 * s_scale; b.x = right;
    if (m.sep_closed) dl->AddTriangleFilled(ImVec2(cx - r * .6f, y - r), ImVec2(cx - r * .6f, y + r), ImVec2(cx + r * .9f, y), tc); else dl->AddTriangleFilled(ImVec2(cx - r, y - r * .6f), ImVec2(cx + r, y - r * .6f), ImVec2(cx, y + r * .9f), tc);
    float lx = cx + r + 6 * s_scale, x = m.sep_center ? (a.x + b.x - ts.x) * .5f : lx + 24 * s_scale, ty = y - ts.y * .5f;
    dl->AddLine(ImVec2(lx, y), ImVec2(x - pad, y), lc); dl->AddLine(ImVec2(x + ts.x + pad + m.sep_bold, y), ImVec2(b.x, y), lc); dl->AddText(ImVec2(x, ty), tc, m.name.c_str()); if (m.sep_bold) dl->AddText(ImVec2(x + 1, ty), tc, m.name.c_str());
}
static std::string size_text(uint64_t n) { char t[32]; if (n >= 1073741824ull) snprintf(t, sizeof t, "%.1f GB", n / 1073741824.); else if (n >= 1048576) snprintf(t, sizeof t, "%.0f MB", n / 1048576.); else snprintf(t, sizeof t, "%d KB", (int)((n + 1023) / 1024)); return t; }
static ImVec2 s_win_pos, s_win_size; static bool s_reset_size;
static void backups_popup()
{
    static bool s_ih = true, s_own, s_only_on; static char name[80]; static std::string pick; static int ask; const BackupState st = backup_state(); // ask: 1 what to put back, 2 delete, 3 replace a list, 4 replace a full one
    if (!st.added.empty() && !ImGui::IsPopupOpen("backups")) ImGui::OpenPopup("backups");
    ImGui::SetNextWindowPos(ImVec2(s_win_pos.x + s_win_size.x * .5f, s_win_pos.y + s_win_size.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(520 * s_scale, 0), ImVec2(640 * s_scale, 460 * s_scale)); if (!ImGui::BeginPopup("backups")) return;
    if (ImGui::IsWindowAppearing()) { time_t t = time(nullptr); tm l = *localtime(&t); strftime(name, sizeof name, "%Y-%m-%d %H.%M", &l); ask = 0; backup_refresh(); }
    if (!st.added.empty()) { pick = st.added; ask = 1; backup_seen(); }
    const std::string clean = [&] { std::string s = trim(name); for (char &c : s) if (strchr("\\/:*?\"<>|", c) || (unsigned char)c < 32) c = '_'; while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back(); return s; }();
    auto save = [&](bool full) { if (clean.empty()) return; for (auto &b : st.list) if (b.full == full && !_stricmp(b.name.c_str(), clean.c_str())) { ask = full ? 4 : 3; pick = b.file; return; } ask = 0; backup_save(clean, full, s_only_on); };
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Save the mod list"); ImGui::SameLine(0, 8 * s_scale); ImGui::PushID("bh"); help_circle(nullptr); help_text("List only: the order, folders, separators, given names, which mods are on and off, and Infinite Heaven's settings. It is tiny.\n\nWith mods: the same, and all mod files with it, in one .zip. Good for moving to another computer or installing the game again.\n\nTo bring in a backup from somewhere else, drop it onto the game window or use Add mods."); ImGui::PopID();
    ImGui::BeginDisabled(st.busy); ImGui::SetNextItemWidth(210 * s_scale); ImGui::InputText("##bn", name, sizeof name); ImGui::BeginDisabled(clean.empty()); ImGui::SameLine(); if (ImGui::Button("List only")) save(false); ImGui::SameLine(); if (ImGui::Button(st.mods_size ? ("With mods (" + size_text(s_only_on ? st.on_size : st.mods_size) + ")###full").c_str() : "With mods###full")) save(true); ImGui::EndDisabled(); ImGui::Checkbox("Only the mods that are on", &s_only_on); tip("Leaves out the mods that are turned off, in the list and among the files."); ImGui::EndDisabled();
    if (st.busy) { ImGui::Spacing(); char t[48]; snprintf(t, sizeof t, st.busy == 1 ? "Saving... %d%%" : st.busy == 3 ? "Infinite Heaven's settings..." : "Putting mods back... %d%%", st.percent); ImGui::ProgressBar(st.percent / 100.f, ImVec2(300 * s_scale, 0), t); ImGui::SameLine(); if (ImGui::Button("Cancel##busy")) backup_cancel(); }
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (st.list.empty()) note("No backups yet."); ImGui::BeginDisabled(st.busy);
    for (auto &b : st.list) {
        ImGui::PushID(b.file.c_str()); const float right = ImGui::GetContentRegionAvail().x, edge = ImGui::GetCursorPosX() + right; ImGui::BeginGroup(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(b.name.c_str()); time_t t = (time_t)b.at; tm l = *localtime(&t); char d[32]; strftime(d, sizeof d, "%Y-%m-%d %H:%M", &l); tip(d); const bool mine = ask && pick == b.file;
        const float w = ImGui::CalcTextSize("Restore").x + ImGui::CalcTextSize("Delete").x + ImGui::GetStyle().FramePadding.x * 4 + ImGui::GetStyle().ItemSpacing.x; ImGui::SameLine(std::max(250 * s_scale, right - w - 150 * s_scale)); ImGui::TextDisabled("%s", b.full ? ("With mods, " + size_text(b.size)).c_str() : "List only");
        ImGui::SameLine(right - w); if (ImGui::Button("Restore")) { ask = mine && ask == 1 ? 0 : 1; pick = b.file; } ImGui::SameLine(); if (ImGui::Button("Delete")) { ask = mine && ask == 2 ? 0 : 2; pick = b.file; }
        if (mine) {
            ImGui::Spacing(); ImGui::Indent(16 * s_scale); ImGui::PushTextWrapPos(edge);
            if (ask == 1) {
                if (b.ih) ImGui::Checkbox("Infinite Heaven's settings too", &s_ih); if (b.own) { ImGui::Checkbox("Cipher's settings too", &s_own); tip("With your avatar, its presets, your gestures and radio lines, and how Cipher looks.\nThey come back the next time the game starts. Those of now are kept in cipher\\settings_before_reset.ini."); } if (b.ih || b.own) ImGui::Spacing();
                if (ImGui::Button("Everything")) { backup_restore(b.file, false, s_ih, b.own && s_own); ask = 0; } tip(b.full ? "The list as it was, and the mods that are missing." : "The list as it was: order, folders, separators, names, and what is on."); ImGui::SameLine(); if (ImGui::Button("Only turn mods on and off")) { backup_restore(b.file, true, s_ih, b.own && s_own); ask = 0; } tip("Your list keeps its order and folders."); ImGui::SameLine(); if (ImGui::Button("Cancel")) ask = 0;
                ImGui::TextDisabled("%s", "Mods that are not in it are turned off, never deleted. Your list of now is kept as \"Before the last restore\".");
            } else { const char *yes = ask == 2 ? "Delete it" : "Replace it"; ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(ask == 2 ? "Delete this backup for good?" : "There is one with this name."); ImGui::SameLine(0, 14 * s_scale); if (ImGui::Button(yes)) { if (ask == 2) backup_delete(b.file); else backup_save(b.name, ask == 4, s_only_on); ask = 0; } ImGui::SameLine(); if (ImGui::Button("Cancel")) ask = 0; }
            ImGui::PopTextWrapPos(); ImGui::Unindent(16 * s_scale); ImGui::Spacing();
        }
        ImGui::EndGroup(); ImGui::PopID();
    }
    ImGui::EndDisabled(); if (!st.list.empty()) { ImGui::Spacing(); if (ImGui::Button("Open folder##b")) ShellExecuteW(NULL, L"open", backup_dir().c_str(), NULL, NULL, SW_SHOWNORMAL); } ImGui::EndPopup();
}
static void draw_list()
{
    static UpdateState up; static DWORD up_at; if (GetTickCount() - up_at > 500) { up_at = GetTickCount(); up = updates_state(); }
    std::map<std::string, const UpdateItem *> newer; auto vs = versions(); { std::vector<const UpdateItem *> l; new_mods(up, vs, &l); for (auto i : l) newer[i->id] = i; }
    std::lock_guard<std::mutex> lk(g_mods_mtx); auto x = mods_index(); count_files(*x); bool changed = false, save = false; Later later;
    auto gd = gamedir_get(); bool ih = false; for (auto &m : g_mods) ih |= m->is_ih && m->enabled;
    float gap = 6 * s_scale, bar = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y * 3 + gap + 1 + (button_rows(ImGui::GetFrameHeight(), { "Add mods", "New folder", "New separator", "Rescan", "Open folder", "Backups" }) - 1) * ImGui::GetFrameHeightWithSpacing();
    if (!g_mods.empty()) { const float w = ImGui::CalcTextSize("Clear").x + ImGui::GetStyle().FramePadding.x * 2 + ImGui::GetStyle().ItemSpacing.x; ImGui::SetNextItemWidth(s_find[0] ? -w : -1); ImGui::InputTextWithHint("##find", "Search mods", s_find, sizeof s_find); if (s_find[0]) { ImGui::SameLine(); if (ImGui::Button("Clear")) s_find[0] = 0; } ImGui::Spacing(); } else s_find[0] = 0;
    int found = 0; if (s_find[0]) for (auto &m : g_mods) found += finds(*m);
    ImGui::BeginChild("rows", ImVec2(0, -bar), ImGuiChildFlags_NavFlattened);
    if (g_mods.empty()) { ImGui::Spacing(); note("No mods yet. Use Add mods, drop .mgsv or .zip files onto the game window, or put them in cipher\\mods and press Rescan."); }
    else if (s_find[0] && !found) { ImGui::Spacing(); note("No mod with that in its name, file name or author."); }
    else if (ImGui::BeginTable("t", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_PadOuterX)) {
        ImGui::TableSetupColumn(g_set.last_wins ? "Mod (top = lowest priority, right-click for options)" : "Mod (top = highest priority, right-click for options)"); ImGui::TableSetupColumn("Files", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Files").x + 30 * s_scale); ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true); ImGui::TableHeadersRow(); ImGui::PopItemFlag();
        std::vector<std::string> path; std::vector<bool> open; bool hiding = false; std::string hide_in; // hiding: under a closed separator, up to the next one or the end of its folder
        auto visible = [&]() { for (bool o : open) if (!o) return false; return true; };
        for (int i = 0; i < (int)g_mods.size(); i++) {
            Mod &m = *g_mods[i]; if (s_find[0] && !finds(m)) continue; if (hiding && (!in_folder(m.folder, hide_in) || (m.sep && !placeholder(m) && m.folder == hide_in))) hiding = false;
            auto parts = split_folder(m.folder); size_t same = 0; while (same < path.size() && same < parts.size() && path[same] == parts[same]) same++;
            while (path.size() > same) { if (visible()) ImGui::TreePop(); path.pop_back(); open.pop_back(); }
            for (size_t d = same; d < parts.size(); d++) { std::string full; for (size_t k = 0; k <= d; k++) full += (k ? "/" : "") + parts[k]; bool o = visible() && !hiding && folder_row(full, parts[d], i, later, changed); path.push_back(parts[d]); open.push_back(o); }
            if (!visible() || hiding || placeholder(m)) continue;
            ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); Unseen unseen;
            if (m.sep) { sep_row(m, save); row_pad(g_mods[i], ""); { ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); s_row_new[&m] = { a.x, b.x, a.y, b.y }; } drag_source(i); drop_target(i, m.folder, later); item_menu(i, later); if (m.sep_closed) { hiding = true; hide_in = m.folder; } ImGui::TableNextColumn(); ImGui::PopID(); continue; }
            const Count &c = s_counts[&m];
            struct Tag { ImVec4 col; std::string text, why; };  std::vector<Tag> tags; char b[80]; auto tag = [&](const ImVec4 &col, const char *t, const char *why) { tags.push_back({ col, t, why }); };
            if (m.broken) tag(C_BAD, "(not readable)", "This file is damaged, or not a .mgsv mod.");
            if (m.fresh) tag(C_OK, "(new)", "Found since the last time.");
            auto nw = newer.find(m.id); if (nw != newer.end()) tag(C_OK, "(update)", ("Nexus Mods has version " + nw->second->next + ", this one is " + m.version + ".\nSettings, Updates has a button for its page.").c_str());
            if (m.wins) tag(C_OK, "(always wins)", "This mod is used when others change the same files,\nwherever it is in the list. Right-click it to change this.");
            if (m.enabled && c.loaded) { snprintf(b, sizeof b, "(%d loaded)", c.loaded); tag(C_INFO, b, "Files of this mod the game has opened so far.\nIt opens the others when it needs them."); }
            if (c.lost) { snprintf(b, sizeof b, "(%d overridden)", c.lost); tag(C_WARN, b, "Another mod changes these files too, and wins.\nSelect this mod to see which ones."); }
            if (c.applying) tag(C_INFO, "(applying...)", "These files are being swapped right now. If it takes long,\ngo back to the game: it may be waiting for you to leave a menu.");
            if (gd->through.count(m.id)) tag(C_OK, "(through Infinite Heaven)", "This mod and Infinite Heaven both replace the game's Tpp.lua and TppMain.lua.\nInfinite Heaven keeps its own, and runs the script that this mod adds.");
            if (gd->acc.count(m.id) && c.soon) tag(C_INFO, "(changes in the ACC)", "Side ops are added and taken out while you are in the Aerial Command Center, with the iDroid closed.\nUntil then they stay as they are.");
            else if (c.soon) tag(C_INFO, "(applying...)", "Infinite Heaven takes this over within a few seconds, without a restart.\nAt the title screen or while loading, it waits until you are playing.");
            if (c.waiting) tag(C_WARN, "(restart to apply)", "The game reads some of these files only when it starts, so it still\nhas the previous version of them.");
            else if (c.later) tag(C_INFO, "(next area)", "These files change the next time the game loads them: when you go\nto another area or back to the ACC. No restart needed.");
            if (c.dll_bad) tag(C_BAD, "(not running)", c.dll.c_str());
            if (m.enabled && m.needs_ih && !ih) tag(C_WARN, "(needs Infinite Heaven)", "This mod is an add-on for Infinite Heaven, which is not in the list or turned off.");
            if (m.enabled && gd->breaks_ih.count(m.id)) tag(C_BAD, "(breaks Infinite Heaven)", "This mod replaces some of Infinite Heaven's scripts, which may stop it from working.\nGive Infinite Heaven the higher place, or turn one of them off.");
            if (c.failed) { snprintf(b, sizeof b, "(%d failed)", c.failed); tag(C_BAD, b, "These files could not be used, so the game has its own.\nThe reason is in recent activity and in cipher.log."); }
            if (m.refused) tag(C_WARN, "(incomplete)", "This mod wants to replace some of the game's own files.\nCipher doesn't allow that, so it may not work.");
            const std::string &name = g_set.file_names ? m.id : m.shown();
            float x0 = ImGui::GetCursorScreenPos().x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.x, sp = ImGui::GetStyle().ItemSpacing.x, need = ImGui::GetFrameHeight() + sp + ImGui::CalcTextSize(name.c_str()).x; for (auto &t : tags) need += sp + ImGui::CalcTextSize(t.text.c_str()).x;
            bool two = !tags.empty() && need > ImGui::GetContentRegionAvail().x; float row = ImGui::GetFrameHeight() + (two ? ImGui::GetTextLineHeight() + 4 * s_scale : 0); // the tags go below the name when they don't fit beside it
            if (m.broken) ImGui::BeginDisabled();
            bool on = m.enabled && !m.broken; if (check("##on", &on)) { mods_enable(m, on); changed = true; } ImGuiID box = ImGui::GetItemID();
            if (m.broken) ImGui::EndDisabled();
            ImGui::SameLine(); ImGui::AlignTextToFramePadding();
            if (ImGui::Selectable((name + "##" + m.id).c_str(), s_sel == m.id || (s_picked.size() > 1 && s_picked.count(m.id)), ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0, row))) pick(m.id);
            if (s_sel == m.id) go_row();
            if (!s_find[0]) row_pad(g_mods[i], "", box);
            s_rows_new.push_back(m.id);
            { ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(); s_row_new[&m] = { a.x, b.x, a.y, b.y }; }
            drag_source(i); drop_target(i, m.folder, later); ImVec2 at = ImGui::GetItemRectMin(); item_menu(i, later);
            if (two) ImGui::SetCursorScreenPos(ImVec2(x0, at.y + ImGui::GetFrameHeight()));
            for (size_t k = 0; k < tags.size(); k++) { if (k || !two) ImGui::SameLine(); ImGui::TextColored(tags[k].col, "%s", tags[k].text.c_str()); tip(tags[k].why.c_str()); }
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", (int)(m.files.size() + m.game.size())); ImGui::PopID();
        }
        while (!path.empty()) { if (visible()) ImGui::TreePop(); path.pop_back(); open.pop_back(); }
        ImGui::EndTable();
    }
    s_found = s_find[0]; ImGui::EndChild(); ImGui::Separator(); ImGui::Dummy(ImVec2(0, gap * .5f));
    const ImGuiPayload *dp = ImGui::GetDragDropPayload();
    if (dp && (dp->IsDataType("ITEM") || dp->IsDataType("FOLDER"))) { ImGui::Button("Drop here to move to the top level", ImVec2(-1, 0)); drop_target(-1, "", later); }
    else if (s_held.any()) { ImGui::AlignTextToFramePadding(); ImGui::TextColored(C_INFO, "Up / down: move.  Let go of A: done.  B: put back."); }
    else {
        help_circle("Drag a mod onto another row to move it. A line shows where it will go.\nHold Ctrl or Shift and click to select several, then drag one to move them all.\nDrop it on a folder to put it inside, or on this bar to take it out.\nWhen two of them change the same file, the higher one wins, or the\nlower one if Settings, Behaviour says so.\nRight-click one and choose Always win to put it before all others.\nPacks changed by several mods are merged.\n\nClick a separator to hide or show what is under it.\nDrag it to move it with everything under it.\n\nOn a controller, hold A (Cross) on a row and press up or down to move it.\nRight-click a mod, folder or separator for more options.\n\nYou can also drop .mgsv or .zip files, or mod folders, onto the game window.\nA newer version of a mod takes the old one's place.");
        next_button("Add mods"); if (ImGui::Button("Add mods")) mods_add_dialog();
        next_button("New folder"); if (ImGui::Button("New folder")) { s_name_buf[0] = 0; ImGui::OpenPopup("newfolder"); }
        next_button("New separator"); if (ImGui::Button("New separator")) { s_name_buf[0] = 0; ImGui::OpenPopup("newsep"); }
        next_button("Rescan"); bool busy = g_scanning; if (busy) ImGui::BeginDisabled(); if (ImGui::Button("Rescan")) mods_rescan(); if (busy) ImGui::EndDisabled();
        next_button("Open folder"); if (ImGui::Button("Open folder")) ShellExecuteW(NULL, L"open", mods_dir().c_str(), NULL, NULL, SW_SHOWNORMAL); tip("Opens cipher\\mods.");
        next_button("Backups"); if (ImGui::Button("Backups")) ImGui::OpenPopup("backups"); tip("Saves the mod list, with or without the mods, and brings it back."); backups_popup();
        if (ImGui::BeginPopup("newfolder")) { ImGui::TextDisabled("Folder name (use / for subfolders), Enter to create:"); if (name_field("##nf", 280, nullptr)) { std::string f = clean_folder(s_name_buf); if (!f.empty()) later.push_back([f]() { g_mods.insert(g_mods.begin(), new_sep("", f)); }); } ImGui::TextDisabled("Then drag mods onto it."); ImGui::EndPopup(); }
        if (ImGui::BeginPopup("newsep")) { ImGui::TextDisabled("Separator title, Enter to create:"); if (name_field("##ns", 280, nullptr)) { std::string t = trim(s_name_buf); if (!t.empty()) later.push_back([t]() { g_mods.insert(g_mods.begin(), new_sep(t, "")); }); } ImGui::EndPopup(); }
    }
    s_row.swap(s_row_new); s_row_new.clear(); s_folder_row.swap(s_folder_row_new); s_folder_row_new.clear(); s_rows.swap(s_rows_new); s_rows_new.clear();
    for (auto &f : later) f();
    if (!later.empty()) { mods_normalize(g_mods); changed = true; }
    if (changed || save) mods_changed();
}
static void draw_clashes(const Mod &m, const GameDir &g) // g_mods_mtx held
{
    std::map<std::string, std::vector<const Clash *>> win, lose; if (!m.enabled) return;
    for (auto &c : g.clash) { if (c.win == m.id) win[c.lose].push_back(&c); if (c.lose == m.id) lose[c.win].push_back(&c); }
    if ((win.empty() && lose.empty()) || !header("Conflicts", ImGuiTreeNodeFlags_DefaultOpen)) return;
    auto show = [&](std::map<std::string, std::vector<const Clash *>> &l, bool won) {
        for (auto &o : l) {
            std::string nm = o.first; for (auto &k : g_mods) if (k->id == o.first) nm = k->shown();
            ImGui::PushStyleColor(ImGuiCol_Text, won ? C_OK : C_WARN); const std::string line = std::string(won ? "Wins over " : "Loses to ") + nm + " (" + std::to_string(o.second.size()) + (o.second.size() == 1 ? " file)" : " files)"); bool open = node((o.first + (won ? "w" : "l")).c_str(), 0, "%s", wrapped(line, ImGui::GetContentRegionAvail().x - ImGui::GetTreeNodeToLabelSpacing()).c_str()); ImGui::PopStyleColor(); if (!open) continue;
            int n = 0; for (auto c : o.second) {
                if (n++ == 100) { ImGui::TextDisabled("and %d more", (int)o.second.size() - 100); break; }
                const std::string &p = c->inner.empty() ? c->path : c->inner; size_t cut = p.find_last_of("/\\"); ImGui::TextUnformatted(wrapped(p.substr(cut == std::string::npos ? 0 : cut + 1), ImGui::GetContentRegionAvail().x).c_str()); tip(c->inner.empty() ? c->path.c_str() : (c->inner + "\nin " + c->path).c_str());
            }
            ImGui::TreePop();
        }
    };
    show(lose, false); show(win, true); note("To let a mod win, move it up in the list, or right-click it and choose Always win."); ImGui::Spacing();
}
static void draw_details()
{
    std::lock_guard<std::mutex> lk(g_mods_mtx); auto x = mods_index(); ModP sel; for (auto &m : g_mods) if (!m->sep && m->id == s_sel) sel = m;
    if (!sel) { note("Select a mod to see its details."); return; }
    Mod &m = *sel; ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(m.shown().c_str()); ImGui::PopTextWrapPos();
    std::string by = m.version.empty() ? "" : "Version " + m.version; if (!m.author.empty()) by += (by.empty() ? "By " : ", by ") + m.author; if (!by.empty()) note("%s", by.c_str());
    if (m.name != m.id) note("%s", m.id.c_str());
    const Count &cn = s_counts[&m]; auto gd = gamedir_get();
    if (!cn.dll.empty()) {
        ImGui::Spacing(); ImGui::PushStyleColor(ImGuiCol_Text, cn.dll_bad ? C_BAD : C_INFO); ImGui::TextWrapped("%s", cn.dll.c_str()); ImGui::PopStyleColor(); size_t nl = cn.dll.find('\n');
        if (nl != std::string::npos && ImGui::Button("Copy launch options")) ImGui::SetClipboardText(cn.dll.c_str() + nl + 1);
        ImGui::Spacing();
    }
    draw_clashes(m, *gd);
    if (int pg = mod_page(m)) { if (ImGui::Button("Nexus Mods page")) open_page(pg); tip(nexus_url(pg).c_str()); next_button("Change"); }
    int np; if (page_button(mod_page(m) ? "Change" : "Set Nexus Mods page", m, &np)) page_set(m, np);
    ImGui::Spacing();
    if (!m.about.empty() && header("Description", ImGuiTreeNodeFlags_DefaultOpen)) { ImGui::Spacing(); text_links(m.about); if (!m.website.empty() && !nexus_page(m.website)) { ImGui::Spacing(); text_links(m.website); } ImGui::Spacing(); }
    int nf = (int)m.files.size(), all = nf + (int)m.game.size();
    if (!all || !header(("Files (" + std::to_string(all) + ")###files").c_str(), ImGuiTreeNodeFlags_DefaultOpen)) return;
    ImGui::BeginChild("files", ImVec2(0, std::max(120 * s_scale, ImGui::GetContentRegionAvail().y)), 0, ImGuiWindowFlags_HorizontalScrollbar);
    ImGuiListClipper clip; clip.Begin(all);
    while (clip.Step()) for (int i = clip.DisplayStart; i < clip.DisplayEnd; i++) {
        if (i >= nf) { // in the game folder
            const ModFile &f = m.game[i - nf]; auto w = gd->want.find(gamedir_key(f.rel));
            if (!m.enabled) ImGui::TextDisabled("[off]");
            else if (w == gd->want.end()) ImGui::TextDisabled("[waiting]");
            else if (w->second != m.id) { ImGui::TextColored(C_WARN, "[overridden]"); tip(("Uses the one from " + w->second).c_str()); }
            else { ImGui::TextColored(C_OK, "[game folder]"); tip("Copied into the game folder while this mod is on."); }
            ImGui::SameLine(); size_t cut = f.rel.rfind('/'); ImGui::TextUnformatted(f.rel.c_str() + (cut == std::string::npos ? 0 : cut + 1)); tip(f.rel.c_str()); continue;
        }
        const ModFile &f = m.files[i]; int r = x->find(f.hash), pack = mods_is_pack(f.hash); std::string was; bool seen = loaded_get(f.hash, was);
        if (!m.enabled) ImGui::TextDisabled("[off]");
        else if (r >= 0 && !pack && x->refs[r].mod != &m) { ImGui::TextColored(C_WARN, "[overridden]"); tip(("Uses " + x->refs[r].mod->name).c_str()); }
        else if (!seen) { ImGui::TextDisabled("[not needed yet]"); tip("The game has not asked for this file so far. It gets the mod's one when it does,\nfor example when you reach the place where it is used."); }
        else if (loaded_same(f.hash, was, x->source(f.hash), m.id)) ImGui::TextColored(C_OK, "[loaded]");
        else if (was == "!" + x->source(f.hash)) ImGui::TextColored(C_BAD, "[failed]");
        else if (f.hash == gd->live_file) { ImGui::TextColored(C_INFO, "[applying...]"); tip("Infinite Heaven takes this over within a few seconds, without a restart.\nAt the title screen or while loading, it waits until you are playing."); }
        else if (!read_once(f.rel)) { ImGui::TextColored(C_INFO, "[next area]"); tip("The game reads this again when you go to another area or back to the ACC."); }
        else ImGui::TextColored(C_WARN, "[restart to apply]");
        ImGui::SameLine(); size_t cut = f.rel.rfind('/'); ImGui::TextUnformatted(f.rel.c_str() + (cut == std::string::npos ? 0 : cut + 1)); tip(f.rel.c_str());
    }
    ImGui::EndChild();
}
// A question in the middle of Cipher's window, which gets darker behind it. True when the answer is yes.
static bool confirm(const char *title, const std::string &text, const std::string &more, const char *yes)
{
    ImGui::SetNextWindowPos(ImVec2(s_win_pos.x + s_win_size.x * .5f, s_win_pos.y + s_win_size.y * .5f), ImGuiCond_Always, ImVec2(.5f, .5f)); ImGui::SetNextWindowBgAlpha(0);
    if (!ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) return false;
    ImDrawList *dl = ImGui::GetWindowDrawList(); ImGuiStyle &st = ImGui::GetStyle(); ImVec2 b(s_win_pos.x + s_win_size.x, s_win_pos.y + s_win_size.y), p = ImGui::GetWindowPos(), z = ImGui::GetWindowSize(), q(p.x + z.x, p.y + z.y); // dims Cipher's window, not the game
    dl->PushClipRect(s_win_pos, b, false); dl->AddRectFilled(s_win_pos, b, ImGui::GetColorU32(ImVec4(0, 0, 0, .45f)), st.WindowRounding); dl->PopClipRect();
    dl->PushClipRect(p, q, false); dl->AddRectFilled(ImVec2(p.x, p.y + ImGui::GetFrameHeight()), q, ImGui::GetColorU32(ImGuiCol_PopupBg), st.PopupRounding, ImDrawFlags_RoundCornersBottom); dl->PopClipRect();
    ImGui::PushTextWrapPos(420 * s_scale); ImGui::TextUnformatted(text.c_str()); ImGui::PushStyleColor(ImGuiCol_Text, st.Colors[ImGuiCol_TextDisabled]); ImGui::TextUnformatted(more.c_str()); ImGui::PopStyleColor(); ImGui::PopTextWrapPos(); ImGui::Spacing();
    float w = ImGui::CalcTextSize(yes).x + ImGui::CalcTextSize("Cancel").x + st.FramePadding.x * 4 + st.ItemSpacing.x; ImGui::SetCursorPosX((z.x - w) * .5f);
    bool r = ImGui::Button(yes); if (r) ImGui::CloseCurrentPopup();
    ImGui::SameLine(); if (ImGui::Button("Cancel")) ImGui::CloseCurrentPopup();
    ImGui::EndPopup(); return r;
}
static void restart_button(const char *where) // two of them can be on the same tab
{
    ImGui::PushID(where);
    if (ImGui::Button("Restart game")) ImGui::OpenPopup("Restart the game?###restart");
    tip("Closes the game and starts it again, with Cipher.\nProgress since your last save is lost.");
    if (confirm("Restart the game?###restart", "The game closes and starts again.", "Progress since your last save is lost.", "Restart")) { settings_save(); game_restart(); }
    ImGui::PopID();
}
static void delete_question()
{
    const char *T = "Delete this mod?###delete"; if (!s_delete) return;
    if (!ImGui::IsPopupOpen(T)) ImGui::OpenPopup(T);
    std::string name; bool folder = s_delete->is_folder; { std::lock_guard<std::mutex> lk(g_mods_mtx); name = s_delete->shown(); }
    bool yes = confirm(T, name, folder ? "It leaves the list, and its folder is moved to cipher\\deleted." : "Its file is deleted from cipher\\mods. This can't be undone.", "Delete");
    if (yes) { std::lock_guard<std::mutex> lk(g_mods_mtx); if (mods_delete(s_delete)) { s_picked.erase(s_delete->id); if (s_sel == s_delete->id) s_sel.clear(); } }
    if (yes || !ImGui::IsPopupOpen(T)) s_delete.reset();
}
static bool split(const char *id, bool vertical, float *v, float lo, float hi) // a line that can be dragged; *v is the size of what comes after it
{
    float w = ImGui::GetStyle().ItemSpacing.x; ImGui::InvisibleButton(id, vertical ? ImVec2(w, ImGui::GetItemRectSize().y) : ImVec2(-1, w)); bool hot = ImGui::IsItemHovered() || ImGui::IsItemActive();
    if (ImGui::IsItemActive()) *v = std::max(lo, std::min(hi, *v - (vertical ? ImGui::GetIO().MouseDelta.x : ImGui::GetIO().MouseDelta.y) / s_scale));
    if (hot) ImGui::SetMouseCursor(vertical ? ImGuiMouseCursor_ResizeEW : ImGuiMouseCursor_ResizeNS);
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), m((a.x + b.x) * .5f, (a.y + b.y) * .5f);
    ImGui::GetWindowDrawList()->AddLine(vertical ? ImVec2(m.x, a.y) : ImVec2(a.x, m.y), vertical ? ImVec2(m.x, b.y) : ImVec2(b.x, m.y), ImGui::GetColorU32(hot ? ImGuiCol_SeparatorActive : ImGuiCol_Separator), hot ? 2 * s_scale : 1);
    return ImGui::IsItemDeactivated();
}
static void draw_mods()
{
    ImVec2 av = ImGui::GetContentRegionAvail(); float sp = ImGui::GetStyle().ItemSpacing.x, line = ImGui::GetTextLineHeightWithSpacing();
    float fh = std::min(g_set.feed_height * s_scale, av.y * .5f), dw = std::min(g_set.detail_width * s_scale, av.x * .6f), h = g_set.show_activity ? av.y - fh - line - sp * 2 - ImGui::GetStyle().ItemSpacing.y * 2 : 0;
    ImGui::BeginChild("list", ImVec2(av.x - dw - sp, h), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened); draw_list(); ImGuiWindow *left = ImGui::GetCurrentWindow(); ImGui::EndChild();
    ImGui::SameLine(0, 0); bool save = split("##v", true, &g_set.detail_width, 200, av.x / s_scale * .6f); ImGui::SameLine(0, 0);
    ImGui::BeginChild("details", ImVec2(0, h), ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened); go_details(); draw_details(); ImGuiWindow *right = ImGui::GetCurrentWindow(); ImGui::EndChild(); sideways(left, right, !s_sel.empty()); boxes_first();
    delete_question();
    if (g_set.show_activity) {
        save |= split("##h", false, &g_set.feed_height, 60, av.y / s_scale * .5f); ImGui::TextDisabled("Recent activity");
        ImGui::BeginChild("feed", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar); auto l = feed_lines(); ImGuiListClipper c; c.Begin((int)l.size());
        while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) { if (l[i][0] == '!') ImGui::TextColored(C_WARN, "%s", l[i].c_str()); else ImGui::TextUnformatted(l[i].c_str()); }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
    }
    if (save) settings_save();
}
static void help_at(const char *name, bool framed, const std::string &help, void (*own)()) // the "?" right next to the name of a header
{
    if (help.empty() && !own) return; const ImVec2 p = ImGui::GetItemRectMin(); const ImGuiStyle &st = ImGui::GetStyle(); ImGuiContext &g = *ImGui::GetCurrentContext(); ImGuiWindow *w = g.CurrentWindow; const ImGuiID bar = g.LastItemData.ID; const ImRect at = g.LastItemData.NavRect;
    // The header is as wide as the window, so for ImGui the "?" is to the left of its middle. So on the controller, right goes there and left goes back, and nothing else gets there.
    const bool move = g.NavMoveScoringItems && !(g.NavMoveFlags & ImGuiNavMoveFlags_IsTabbing) && (g.NavMoveDir == ImGuiDir_Left || g.NavMoveDir == ImGuiDir_Right), right = g.NavMoveDir == ImGuiDir_Right; const bool on_bar = g.NavId == bar;
    ImGui::SameLine(); ImGui::SetCursorScreenPos(ImVec2(p.x + ImGui::GetFontSize() + st.FramePadding.x * (framed ? 3 : 2) + ImGui::CalcTextSize(name).x + 8 * s_scale, p.y)); ImGui::PushID(name); const bool on_it = g.NavId == ImGui::GetID("##help");
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, !on_it); help_circle(nullptr); ImGui::PopItemFlag();
    if (move && (on_bar || on_it)) { ImGui::NavMoveRequestCancel(); if (on_bar && right) nav_here(); else if (on_it && !right) { ImGui::SetNavID(bar, w->DC.NavLayerCurrent, g.CurrentFocusScopeId, ImGui::WindowRectAbsToRel(w, at)); ImGui::SetNavCursorVisible(true); } }
    if (own) own(); else help_text(help); ImGui::PopID();
}
static bool was_open(const char *name, bool first = true) { auto it = g_set.open.find(std::string("set:") + name); return it == g_set.open.end() ? first : it->second; }
static void now_open(const char *name, bool open, bool first = true) { if (open != was_open(name, first)) { g_set.open[std::string("set:") + name] = open; settings_save(); } }
static bool section(const char *name, const std::string &help = "") // collapsible, open by default, remembered
{
    ImGui::Spacing(); ImGui::SetNextItemOpen(was_open(name), ImGuiCond_Always); bool open = header(name, help.empty() ? 0 : ImGuiTreeNodeFlags_AllowOverlap); now_open(name, open); help_at(name, true, help, nullptr);
    if (open) ImGui::Spacing();
    return open;
}
static bool part(const char *name, const std::string &help = "", void (*own)() = nullptr, bool first = true) // the same inside of a section, a bit to the right, up to part_end. first: open if it was never touched
{
    const float in = 16 * s_scale; ImGui::Indent(in); ImGui::SetNextItemOpen(was_open(name, first), ImGuiCond_Always); bool open = header(name, help.empty() && !own ? 0 : ImGuiTreeNodeFlags_AllowOverlap); now_open(name, open, first); help_at(name, true, help, own);
    if (open) { ImGui::BeginGroup(); ImGui::Spacing(); } else ImGui::Unindent(in);
    return open;
}
static void part_end() { ImGui::Spacing(); ImGui::EndGroup(); ImGui::Unindent(16 * s_scale); ImGui::Spacing(); }
static float part_x() { return ImGui::GetCurrentWindow()->DC.GroupOffset.x; } // where a part starts. SameLine counts from there
static bool draw_updates()
{
    const float gap = 14 * s_scale; bool save = check("Check for updates when the game starts", &g_set.update_check);
    tip("Looks for a new version of Cipher on GitHub, and of your mods on Nexus Mods.\nOnly the numbers of the mods' pages are sent, no account is needed.\nNothing is downloaded until you choose to update.");
    UpdateState u = updates_state(); auto have = versions(); bool busy = u.state == UP_BUSY; const UpdateItem &c = u.cipher; if (u.state == UP_DONE && c.st != IT_NEWER && c.st != IT_INSTALLED && !new_mods(u, have, nullptr)) u.msg = "Up to date."; // the rest is ignored
    ImGui::BeginDisabled(busy);
    if (ImGui::Button("Check now")) updates_check();
    if (u.checked && c.st == IT_NEWER) { ImGui::SameLine(); if (ImGui::Button("Update Cipher")) updates_apply(); tip("Downloads the new version, checks it against the release's checksum and puts it in place.\nIt is used from the next start."); }
    ImGui::EndDisabled(); if (c.st == IT_INSTALLED) { ImGui::SameLine(); restart_button("updated"); }
    if (!u.msg.empty()) { ImGui::SameLine(0, gap); ImGui::PushStyleColor(ImGuiCol_Text, u.state == UP_ERROR ? C_BAD : busy ? C_WARN : C_OK); ImGui::TextWrapped("%s", u.msg.c_str()); ImGui::PopStyleColor(); }
    if (!u.checked) return save;
    ImGui::Spacing(); ImGui::TextDisabled("Cipher"); ImGui::Bullet(); ImGui::Text("Cipher " CIPHER_VERSION); ImGui::SameLine(0, gap);
    if (c.st == IT_NEWER) ImGui::TextColored(C_OK, "%s available", c.next.c_str()); else if (c.st == IT_INSTALLED) ImGui::TextColored(C_OK, "Updated to %s, restart to use it", c.next.c_str()); else if (c.st == IT_FAILED) { ImGui::TextColored(C_BAD, "Update failed"); tip(c.why.c_str()); }
    else ImGui::TextDisabled("%s", c.st == IT_UNREACHABLE ? "GitHub didn't answer" : c.st == IT_NONE ? "No release found" : "Up to date");
    auto change = [](const char *label, const std::string &id) { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) if (!m->sep && m->id == id) { int p; if (page_button(label, *m, &p)) page_set(*m, p); return; } };
    ImGui::Spacing(); ImGui::TextDisabled("Mods on Nexus Mods"); std::vector<const UpdateItem *> l; new_mods(u, have, &l);
    if (!l.empty() && ImGui::BeginTable("mods", 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_RowBg)) {
        ImGui::TableSetupColumn("m", 0, 1); ImGui::TableSetupColumn("v", ImGuiTableColumnFlags_WidthFixed); ImGui::TableSetupColumn("b", ImGuiTableColumnFlags_WidthFixed);
        for (auto it : l) {
            ImGui::PushID(it->id.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(it->what.c_str()); tip((it->what + "\nIts page: " + it->title + ", " + nexus_url(it->page)).c_str());
            ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", it->now.c_str()); ImGui::SameLine(0, gap); ImGui::TextColored(C_OK, "%s available", it->next.c_str());
            ImGui::TableNextColumn(); if (ImGui::Button("Open page")) open_page(it->page); tip((nexus_url(it->page) + "\nDownload it there, then use Add mods or drop the .zip onto the game. It takes the old one's place.").c_str());
            ImGui::SameLine(); if (ImGui::Button("Copy link")) ImGui::SetClipboardText(nexus_url(it->page).c_str());
            ImGui::SameLine(); if (ImGui::Button("Ignore")) { g_set.ignored[it->id] = it->next; save = true; } tip("Not shown again until there is a version after this one.\nSome mods keep an old version number in their file. If you download the .zip again\nand add it, Cipher knows that you have the latest.");
            ImGui::SameLine(); change("Change page", it->id); ImGui::PopID();
        }
        ImGui::EndTable();
    }
    int same = 0, hid = 0, down = 0; std::string gone, unknown, none; for (auto &it : u.mods) {
        auto h = have.find(it.id); if (h == have.end() || h->second != ver_key(it.now, it.page)) continue;
        auto add = [&](std::string &s) { s += (s.empty() ? "" : "\n") + it.what; };
        if (it.st == IT_CURRENT) same++; else if (it.st == IT_NEWER) hid += ignored(it); else if (it.st == IT_UNREACHABLE) down++; else if (it.st == IT_GONE) add(gone); else if (it.st == IT_UNKNOWN) add(unknown); else add(none);
    }
    auto line = [&](int n, const char *what, const std::string *names) { if (!n) return; ImGui::Bullet(); ImGui::TextDisabled("%d %s", n, what); if (names) tip(names->c_str()); };
    auto count = [](const std::string &s) { return s.empty() ? 0 : 1 + (int)std::count(s.begin(), s.end(), '\n'); };
    line(same, "up to date", nullptr); line(down, "not checked", nullptr); line(count(gone), "no longer available there", &gone); line(count(unknown), "without a version number to compare", &unknown); line(hid, "ignored", nullptr);
    if (hid) { ImGui::SameLine(0, gap); if (ImGui::SmallButton("Show")) { for (auto &it : u.mods) if (ignored(it)) g_set.ignored.erase(it.id); save = true; } }
    if (int n = count(none)) if (node("none", 0, "%d that don't say where they come from", n)) {
        for (auto &it : u.mods) { auto h = have.find(it.id); if (it.st != IT_NOSOURCE || h == have.end() || h->second != ver_key(it.now, 0)) continue; ImGui::PushID(it.id.c_str()); change("Set page", it.id); ImGui::SameLine(0, gap); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(it.what.c_str()); ImGui::PopID(); }
        ImGui::TreePop();
    }
    return save;
}
// ---- tweaks tab ----
// ---- Infinite Heaven ----
static std::vector<std::string> s_ih_open; static std::string s_ih_reset; // the menus that are open, and one to put back to its defaults
static void long_tip(const std::string &t)
{
    if (t.empty() || !ImGui::BeginItemTooltip()) return;
    ImGui::PushTextWrapPos(440 * s_scale); ImGui::TextUnformatted(t.c_str()); ImGui::PopTextWrapPos(); ImGui::EndTooltip();
}
static std::string ih_title(std::string s) { if (s.size() > 5 && !_stricmp(s.c_str() + s.size() - 5, " menu")) s.resize(s.size() - 5); while (!s.empty() && (s.back() == ' ' || s.back() == '-')) s.pop_back(); if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32; return s; }
static std::string ih_label(const std::string &s) // some options have no name, only what they are called in the scripts: positionXFreeCam
{
    if (s.size() < 4 || !(s[0] >= 'a' && s[0] <= 'z') || s.find_first_of(" _-.:") != std::string::npos) return s;
    std::string o; for (size_t i = 0; i < s.size(); i++) { bool up = s[i] >= 'A' && s[i] <= 'Z', before = i && s[i - 1] >= 'A' && s[i - 1] <= 'Z', after = i + 1 < s.size() && s[i + 1] >= 'a' && s[i + 1] <= 'z'; if (up && i && (!before || after)) o += ' '; o += i ? s[i] : (char)(s[i] - 32); } return o;
}
static bool ih_tick(const IhOption &o) { return o.names.size() == 2 && o.min == 0 && o.max == 1 && !_stricmp(o.names[0].c_str(), "off") && !_stricmp(o.names[1].c_str(), "on"); }
static std::string ih_number(const IhOption &o, double v) // no more digits than it needs
{
    char b[48]; snprintf(b, sizeof b, o.has('f') ? "%.3f" : "%.0f", v); std::string s = b; if (s.find('.') != std::string::npos) { while (s.back() == '0') s.pop_back(); if (s.back() == '.') s.pop_back(); }
    return s + (o.has('p') ? "%" : "");
}
static std::string ih_value(const IhOption &o, double v) { size_t i = (size_t)(v - o.min + .5); return v >= o.min && i < o.names.size() ? o.names[i] : v == o.v && !o.text.empty() ? o.text : ih_number(o, v); }
static void ih_option(const IhOption &o, float col)
{
    static std::string editing; static double typed; // while a slider or field is being used, it shows this
    ImGui::PushID(o.ref.c_str());
    if (o.kind == 'C') {
        if (ImGui::Button(o.name.c_str())) { if (o.ref == "InfMenuCommands.ResetAllSettingsItem") s_ih_reset = "*"; else ih_do("run", o.ref); }
        long_tip(o.help); ImGui::PopID(); return;
    }
    double v = o.v; ih_pending(o.ref, &v); bool changed = o.has('s') && fabs(v - o.def) > 1e-6; const float w = 250 * s_scale; std::string about = o.help; if (o.has('s')) about += (about.empty() ? "" : "\n\n") + std::string("Default: ") + ih_value(o, o.def);
    ImGui::AlignTextToFramePadding(); ImGui::PushTextWrapPos(col - 14 * s_scale); if (changed) ImGui::PushStyleColor(ImGuiCol_Text, C_INFO); ImGui::TextUnformatted(ih_label(o.name).c_str()); if (changed) ImGui::PopStyleColor(); ImGui::PopTextWrapPos(); long_tip(about);
    ImGui::SameLine(col); ImGui::SetNextItemWidth(w); double set = v; bool go = false;
    if (ih_tick(o)) { bool on = v > .5; if (check("##v", &on)) { set = on; go = true; } }
    else if (!o.names.empty()) {
        if (begin_combo("##v", ih_value(o, v).c_str(), ImGuiComboFlags_HeightLarge)) {
            for (size_t i = 0; i < o.names.size(); i++) { ImGui::PushID((int)i); bool now = fabs(o.min + i - v) < .5; if (ImGui::Selectable(o.names[i].empty() ? " " : o.names[i].c_str(), now)) { set = o.min + i; go = true; } if (now && ImGui::IsWindowAppearing()) ImGui::SetScrollHereY(); ImGui::PopID(); }
            ImGui::EndCombo();
        }
    } else if (!o.text.empty() || o.max <= o.min) { // its settings only have a name once they are chosen
        ImGui::BeginDisabled(o.max <= o.min); if (ImGui::ArrowButton("##less", ImGuiDir_Left)) { set = v - o.step < o.min ? o.max : v - o.step; go = true; } ImGui::SameLine(0, 4 * s_scale); if (ImGui::ArrowButton("##more", ImGuiDir_Right)) { set = v + o.step > o.max ? o.min : v + o.step; go = true; } ImGui::EndDisabled();
        ImGui::SameLine(); ImGui::TextUnformatted(ih_value(o, v).c_str());
    } else {
        double shown = editing == o.ref ? typed : v; bool few = !o.has('n') && (o.max - o.min) / o.step <= 1000; std::string f = few ? ih_number(o, shown) : ""; for (size_t p = 0; (p = f.find('%', p)) != std::string::npos; p += 2) f.insert(p, "%");
        if (few) { Tint t(1); ImGui::SliderScalar("##v", ImGuiDataType_Double, &shown, &o.min, &o.max, f.c_str(), ImGuiSliderFlags_AlwaysClamp); } // Ctrl and click to type
        else { double big = o.step * 10; ImGui::InputScalar("##v", ImGuiDataType_Double, &shown, &o.step, &big, o.has('f') ? "%.3f" : "%.0f"); }
        if (ImGui::IsItemActive() || ImGui::IsItemEdited()) { typed = few ? std::min(o.max, o.min + floor((shown - o.min) / o.step + .5) * o.step) : shown; editing = o.ref; }
        if (ImGui::IsItemDeactivated() && editing == o.ref) { editing.clear(); if (ImGui::IsItemDeactivatedAfterEdit() && fabs(typed - v) > 1e-9) { set = o.has('n') ? typed : std::min(o.max, std::max(o.min, typed)); go = true; } }
    }
    long_tip(about);
    if (o.has('a')) { ImGui::SameLine(); if (ImGui::Button("Use")) ih_do("act", o.ref); ImGui::SetItemTooltip("Does it with the setting shown here."); }
    if (changed) { ImGui::SameLine(); if (ImGui::Button("Default")) ih_do("reset", o.ref); ImGui::SetItemTooltip("%s", ih_value(o, o.def).c_str()); }
    if (go) ih_do("set", o.ref, set);
    ImGui::PopID();
}
static void ih_menu(const IhState &st, const std::string &ref, float col, int depth)
{
    auto m = st.menus.find(ref); if (m == st.menus.end() || depth > 8) return;
    s_ih_open.push_back(ref); bool any = false;
    for (int menus = 0; menus < 2; menus++) for (auto &o : m->second.items) if ((o.kind == 'M') == (menus == 1)) { // its own options first, then the menus in it
        if (o.kind != 'M') { ih_option(o, col); any = true; continue; }
        if (menus && any) { ImGui::Spacing(); any = false; }
        ImGui::PushID(o.ref.c_str()); std::string t = ih_title(o.name) + "###menu"; bool open = depth ? node("###menu", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth, "%s", ih_title(o.name).c_str()) : header(t.c_str());
        if (ImGui::BeginPopupContextItem("ctx")) { if (ImGui::MenuItem("Put these options back to their defaults...")) s_ih_reset = o.ref; ImGui::EndPopup(); } else long_tip(o.help);
        if (open) { if (!depth) ImGui::Indent(10 * s_scale); ImGui::Spacing(); ih_menu(st, o.ref, col, depth + 1); ImGui::Spacing(); if (depth) ImGui::TreePop(); else ImGui::Unindent(10 * s_scale); }
        ImGui::PopID();
    }
}
static bool contains(const std::string &s, const std::string &low) { std::string l = s; for (char &c : l) c = (char)tolower((unsigned char)c); return l.find(low) != std::string::npos; }
static void ih_search(const IhState &st, const std::string &words, float col)
{
    std::string low = words; for (char &c : low) c = (char)tolower((unsigned char)c);
    std::vector<std::pair<std::string, std::string>> todo = { { st.top, "" } }; std::set<std::string> seen; int n = 0; // a menu, and the way to it
    for (size_t i = 0; i < todo.size(); i++) {
        auto at = todo[i]; if (!seen.insert(at.first).second) continue; auto m = st.menus.find(at.first); if (m == st.menus.end()) continue; bool said = false;
        for (auto &o : m->second.items) {
            if (o.kind == 'M') { todo.push_back({ o.ref, at.second + (at.second.empty() ? "" : " > ") + ih_title(o.name) }); continue; }
            if (n >= 150 || !(contains(o.name, low) || contains(ih_label(o.name), low) || contains(o.help, low) || contains(at.second, low))) continue;
            if (!said) { said = true; if (n) ImGui::Spacing(); ImGui::SeparatorText(at.second.empty() ? "Main menu" : at.second.c_str()); if (s_ih_open.size() < 15) s_ih_open.push_back(at.first); ImGui::PushID(at.first.c_str()); }
            ih_option(o, col); n++;
        }
        if (said) ImGui::PopID();
    }
    if (!n) ImGui::TextDisabled("Nothing found."); else if (n >= 150) note("Only the first ones are shown.");
}
static void draw_side_ops() // completed side ops, to do them again as new. Cipher's own, but it goes through its add-on for Infinite Heaven
{
    if (!gamedir_bridge()) { note("Resets completed side ops. This needs Infinite Heaven to be on, because Cipher gets to them through it."); return; }
    s_ih_open.clear(); auto now = ih_state(); const IhState &st = *now; if (!st.all) { note(st.why == "online" ? "Not available online." : st.top.empty() && (st.why == "wait" || st.why == "quiet") ? "Your completed side ops show up here when you are in the game." : "Looking for your completed side ops..."); ih_look(s_ih_open); return; }
    static std::string all; s_ih_open.push_back("@ops"); const bool can = st.ops_now == 'y'; const float gap = 14 * s_scale;
    ih_look(s_ih_open); if (!st.ops_now) { ImGui::TextDisabled("Looking for your completed side ops..."); return; }
        if (!can) { ImGui::TextColored(C_INFO, st.ops_now == 'i' ? "Close the iDroid first." : "Go to the Aerial Command Center to reset them."); ImGui::Spacing(); }
    for (int mod = 1; mod >= 0; mod--) {
        int n = 0; for (auto &o : st.ops) n += o.mod == (mod != 0); if (!n) continue;
        const char *T = mod ? "From mods" : "The game's own"; ImGui::PushID(mod); if (!node("###group", ImGuiTreeNodeFlags_Framed | ImGuiTreeNodeFlags_SpanAvailWidth, "%s (%d)", T, n)) { ImGui::PopID(); continue; }
        ImGui::Spacing(); ImGui::BeginDisabled(!can); if (ImGui::Button("Reset all of these")) all = mod ? "m" : "g"; ImGui::EndDisabled(); ImGui::Spacing();
        if (ImGui::BeginTable("ops", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("n"); ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch); ImGui::TableSetupColumn("place"); ImGui::TableSetupColumn("b");
            for (auto &o : st.ops) if (o.mod == (mod != 0)) {
                ImGui::PushID(o.id.c_str()); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%d", o.number); ImGui::SameLine(0, gap); ImGui::Dummy(ImVec2(0, 0));
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(o.name.c_str()); tip(o.id.c_str());
                ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", o.place == 10 ? "Afghanistan" : o.place == 20 ? "Africa" : o.place == 50 ? "Mother Base" : ""); ImGui::SameLine(0, gap); ImGui::Dummy(ImVec2(0, 0));
                ImGui::TableNextColumn(); ImGui::BeginDisabled(!can); if (ImGui::Button("Reset")) ih_do("forget", o.id); ImGui::EndDisabled(); ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing(); ImGui::TreePop(); ImGui::PopID();
    }
    if (st.ops.empty()) ImGui::TextDisabled("None yet.");
    ImGui::Spacing(); note("The game's one-time side ops are not here, because its story depends on them. A change is saved the next time the game saves.");
    if (!all.empty()) {
        const char *T = "Reset side ops?###opsreset"; if (!ImGui::IsPopupOpen(T)) ImGui::OpenPopup(T); int n = 0; for (auto &o : st.ops) n += o.mod == (all == "m");
        if (confirm(T, std::to_string(n) + (all == "m" ? " completed side ops from mods" : " completed side ops of the game") + " count as not completed again.", "This can't be undone.", "Reset")) for (auto &o : st.ops) if (o.mod == (all == "m")) ih_do("forget", o.id);
        if (!ImGui::IsPopupOpen(T)) all.clear();
    }
}
static void draw_ih()
{
    static char words[100]; auto st = ih_state(); s_ih_open.clear();
    if (!st->all) {
        note(st->why == "online" ? "Infinite Heaven's options are not available online." : st->top.empty() && (st->why == "wait" || st->why == "quiet") ? "Infinite Heaven's options show up here when you are in the game. While it loads, or is paused, there is nothing to show." : "Asking Infinite Heaven...");
        ih_look(s_ih_open); return;
    }
    static const struct { const char *ref, *name; } TOP[] = { { "InfMenuDefs.safeSpaceMenu", "Options in the Aerial Command Center" }, { "InfMenuDefs.inMissionMenu", "Options during missions" }, { "InfMenuDefs.inDemoMenu", "Options during cutscenes" }, { "InfMenuDefs.titleMenu", "Options on the title screen" } };
    ImGui::SetNextItemWidth(300 * s_scale); ImGui::InputTextWithHint("##find", "Search options", words, sizeof words); if (words[0]) { ImGui::SameLine(); if (ImGui::Button("Clear")) words[0] = 0; }
    const char *name = "Options"; for (auto &t : TOP) if (st->top == t.ref) name = t.name;
    ImGui::SameLine(0, 14 * s_scale); if (st->why == "slow") ImGui::TextColored(C_WARN, "Waiting for the game..."); else ImGui::TextDisabled("%s", name);
    ImGui::SetItemTooltip("Infinite Heaven has other options during missions than in the Aerial Command Center (ACC).\nThey change by themselves when you go from one to the other.");
    ImGui::Spacing(); ImGui::BeginChild("ih", ImVec2(0, 0), ImGuiChildFlags_NavFlattened); const float col = std::max(230 * s_scale, ImGui::GetContentRegionAvail().x * .42f);
    if (words[0]) ih_search(*st, words, col); else ih_menu(*st, st->top, col, 0);
    if (!s_ih_reset.empty()) { const char *T = "Put back to defaults?###ihreset"; if (!ImGui::IsPopupOpen(T)) ImGui::OpenPopup(T);
        bool all = s_ih_reset == "*"; auto m = st->menus.find(s_ih_reset); std::string what = all ? "All of Infinite Heaven's options go back to their defaults." : "The options directly in \"" + (m == st->menus.end() ? s_ih_reset : ih_title(m->second.name)) + "\" go back to their defaults.";
        if (confirm(T, what, all ? "This includes the ones that are not shown right now. This can't be undone." : "Menus inside it stay as they are. This can't be undone.", "Put back")) { if (all) ih_do("run", "InfMenuCommands.ResetAllSettingsItem"); else ih_do("resetmenu", s_ih_reset); }
        if (!ImGui::IsPopupOpen(T)) s_ih_reset.clear(); }
    ImGui::EndChild(); ih_look(s_ih_open);
}
static bool tweak_row(const char *name, const char *why) // a line of the table below: the name, then what changes it
{
    ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(name); if (why) tip(why); ImGui::SameLine(0, 14 * s_scale); ImGui::Dummy(ImVec2(0, 0)); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); return true;
}
static bool tweak_reset(bool changed, const char *label) { ImGui::TableNextColumn(); ImGui::BeginDisabled(!changed); bool r = ImGui::Button(label); ImGui::EndDisabled(); return r; }
static bool tweak_table(const char *id)
{
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) return false;
    float w = 0; for (auto s : { "Distance, walking around" }) w = std::max(w, ImGui::CalcTextSize(s).x); // the tables line up
    ImGui::TableSetupColumn("n", 0, w + 20 * s_scale); ImGui::TableSetupColumn("v", 0, std::min(330 * s_scale, std::max(120 * s_scale, ImGui::GetContentRegionAvail().x - w - 110 * s_scale))); ImGui::TableSetupColumn("r"); return true;
}
static void pad_shortcut(int which, int standard, float button, const char *about, bool &save);
static void draw_camera(bool &save)
{
    if (!section("Camera")) return;
    if (part("FOV and distance", "A higher FOV makes you look smaller. Lower the distance to make up for it, or raise it to move the camera away.")) {
        if (tweak_table("cam")) {
            static const char *const N[] = { "FOV, walking around", "FOV, aiming", "Distance, walking around", "Distance, aiming" }, *const WHY[] = { "How much the camera sees: higher shows more around you.\nAlso behind cover and in close combat.", "The same, over the shoulder. Scopes keep their own zoom.",
                "How far the camera is from you. The field of view stays the same.\nAlso behind cover and in close combat.", "The same, over the shoulder." };
            for (int i = 0; i < 4; i++) {
                ImGui::PushID(i); tweak_row(N[i], WHY[i]); ImGui::BeginDisabled(i < 2 ? !g_fov_ok : !g_far_ok); bool changed;
                if (i < 2) { float own = roundf(fov_default(i)), v = g_set.fov[i] > 0 ? g_set.fov[i] : own; if (slider("##v", &v, 50, 120, "%.0f\xc2\xb0")) { v = roundf(v); g_set.fov[i] = v == own ? 0 : v; } changed = g_set.fov[i] > 0; }
                else { float v = g_set.cam_far[i - 2] * 100; if (slider("##v", &v, 50, 300, "%.0f%%")) g_set.cam_far[i - 2] = roundf(v) / 100; changed = g_set.cam_far[i - 2] != 1; }
                save |= ImGui::IsItemDeactivatedAfterEdit(); if (tweak_reset(changed, "Default")) { if (i < 2) g_set.fov[i] = 0; else g_set.cam_far[i - 2] = 1; save = true; }
                ImGui::EndDisabled(); ImGui::PopID();
            }
            ImGui::EndTable();
        }
        if (!g_fov_ok || !g_far_ok) ImGui::Spacing(), note(g_fov_ok ? "The distance can't be changed with this version of the game." : "Not available with this version of the game.");
        part_end();
    }
    if (part("No-clip camera", "Leaves your character and flies anywhere, through walls too.\n\nYour character stays where it is and can still be seen and shot. Places far away from it are less detailed.\n\nOff in online missions.")) {
        const bool ok = g_fov_ok && g_world_ok; ImGui::BeginDisabled(!ok); if (check("Turn on##fly", &g_set.cam_fly)) { save = true; if (!g_set.cam_fly && g_cam_on) cam_toggle(g_cam_keys); } ImGui::EndDisabled(); tip("Lets the shortcuts below start it.");
        if (g_set.cam_fly && ok) {
            ImGui::Spacing(); const float in = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x, col = 110 * s_scale; ImGui::Indent(in);
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Speed"); ImGui::SameLine(col); ImGui::SetNextItemWidth(220 * s_scale); slider("##camspeed", &g_set.cam_speed, .5f, 100, "%.3g m/s"); save |= ImGui::IsItemDeactivatedAfterEdit(); tip("Also with the D-pad or the mouse wheel while you fly."); if (g_set.cam_speed != 6) { ImGui::SameLine(); if (ImGui::Button("Default##camspeed")) { g_set.cam_speed = 6; save = true; } }
            const char *about = "Starts and stops the no-clip camera, while you are in the game."; ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Buttons"); ImGui::SameLine(col); pad_shortcut(3, 0x8080, col + ImGui::CalcTextSize(pad_combo_name(g_set.pad_cam).c_str()).x + 16 * s_scale, about, save);
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Key"); ImGui::SameLine(col); if (ImGui::Button(s_capture_key == 2 ? "Press a key... (Esc cancels)###camkey" : (key_name(g_set.cam_key) + "###camkey").c_str())) s_capture_key = 2; tip(about);
            save |= check("Hide the HUD", &g_set.cam_clean); tip("While it flies: no weapons, markers, notifications or other information on screen.\nThey come back with your character.");
            save |= check("Invert up and down", &g_set.cam_invert); ImGui::Unindent(in);
        }
        if (!ok) ImGui::Spacing(), note("Not available with this version of the game."); part_end();
    }
}
static void draw_world(bool &save)
{
    if (!section("World")) return;
    WorldState w = world_state(); const bool in = w.how == WORLD_OK, any = in || w.how == WORLD_ACC; static const char *const SKY[] = { "Sunny", "Cloudy", "Rainy", "Sandstorm", "Foggy" };
    auto why = [&](bool acc_too) { if (g_world_ok && (any || (w.how != WORLD_ONLINE && w.how != WORLD_WAIT)) && (w.how != WORLD_ACC || acc_too)) return false; ImGui::Spacing(); if (!g_world_ok) note("Not available with this version of the game."); else if (w.how == WORLD_ONLINE) note("Not in online missions."); else if (w.how == WORLD_WAIT) note("Not while the game is loading or in a cutscene."); else if (w.how == WORLD_ACC && !acc_too) note("Only in missions, not in the Aerial Command Center."); else return false; return true; };
    if (part("Time and weather", "What you change here lasts until you close the game.")) {
        if (tweak_table("world")) {
            tweak_row("Time", "The time of day. Guards change shifts and the light changes with it."); ImGui::BeginDisabled(!any); static float at = -1; float h = at >= 0 ? at : std::max(0, w.clock) / 60.f; char t[16]; snprintf(t, sizeof t, "%02d:%02d", (int)h / 60 % 24, (int)h % 60);
            if (slider("##time", &h, 0, 1439, t)) { at = h; world_time((int)h * 60); }
            if (!ImGui::IsItemActive()) at = -1;
            ImGui::EndDisabled(); ImGui::TableNextColumn();
            tweak_row("Speed of time", "How fast the day goes by. Nothing else gets faster or slower."); ImGui::BeginDisabled(!in); float s = w.speed < 0 ? 1 : w.speed; char f[16]; snprintf(f, sizeof f, s <= 0 ? "Stopped" : s == 1 ? "Normal" : "%%.%dfx", s < 10 ? 1 : 0);
            if (slider("##speed", &s, 0, 20, f)) { s = roundf(s * 10) / 10; world_speed(s == 1 ? -1 : s); }
            if (tweak_reset(w.speed >= 0, "Default##s")) world_speed(-1);
            ImGui::EndDisabled();
            tweak_row("Weather", "Automatic leaves it to the game."); ImGui::BeginDisabled(!any); char now[48]; if (w.weather >= 0 && w.weather < 5) snprintf(now, sizeof now, "Automatic (now: %s)", SKY[w.weather]); else snprintf(now, sizeof now, "Automatic");
            if (begin_combo("##weather", w.want_weather < 0 ? now : SKY[w.want_weather])) {
                if (ImGui::Selectable("Automatic", w.want_weather < 0)) world_weather(-2, w.fog, w.fog_kind);
                for (int i = 0; i < 5; i++) if (ImGui::Selectable(SKY[i], w.want_weather == i)) world_weather(i, w.fog, w.fog_kind);
                ImGui::EndCombo();
            }
            if (tweak_reset(w.want_weather >= 0, "Default##w")) world_weather(-2, w.fog, w.fog_kind);
            if (w.want_weather == 4) {
                static const char *const KIND[] = { "Normal", "Skulls", "Eerie" };
                tweak_row("Fog density", nullptr); float d = w.fog * 100; if (slider("##fog", &d, 0, 100, "%.0f%%")) world_weather(4, d / 100, w.fog_kind);
                if (tweak_reset(w.fog != .1f, "Default##f")) world_weather(4, .1f, w.fog_kind);
                tweak_row("Fog type", nullptr); int k = w.fog_kind; if (combo("##kind", &k, KIND, 3)) world_weather(4, w.fog, k);
                ImGui::TableNextColumn();
            }
            ImGui::EndDisabled(); ImGui::EndTable();
        }
        why(true); part_end();
    }
    if (part("Completed side ops", "Reset a side op to do it again as if you had never completed it. The game keeps what you got for it.")) { draw_side_ops(); part_end(); }
    if (part("Gadgets", "Gadgets of Metal Gear Online. You already have them: choose them as support weapons before a mission, or have them dropped with supplies. These buttons drop some in front of you.")) {
        const bool can = gadget_ok() && world_state().how == WORLD_OK; ImGui::BeginDisabled(!can);
        if (ImGui::Button("E. Locator")) gadget_give(0); tip("Throw it. For 8 seconds it marks every enemy that stays within 10 meters of it.");
        ImGui::SameLine(0, 12 * s_scale); if (ImGui::Button("Fulton trap")) gadget_give(1); tip("Place it. The first enemy who comes within 3.5 meters is taken by Fulton. One who sleeps is taken once he wakes up.");
        ImGui::SameLine(0, 12 * s_scale); if (ImGui::Button("Plushie")) gadget_give(2); tip("Place it. Enemies who see it walk up to it and can't take their eyes off it for 20 to 30 seconds. Then they shoot it.");
        ImGui::EndDisabled(); if (!can) ImGui::Spacing(), note(gadget_ok() ? "They can be dropped while you play a mission." : "Not available with this version of the game."); part_end();
    }
    (void)save;
}
static void draw_weapons(bool &save)
{
    if (part("Weapons you carry", "Hides the weapons on you. You still carry them, and they show while you aim, shoot or reload with them.")) {
        ImGui::BeginDisabled(!g_world_ok || !g_hide_ok); save |= check("Hide the weapon on your back", &g_set.hide_back); save |= check("Hide the weapon on your hip", &g_set.hide_hip);
        ImGui::BeginDisabled(!g_set.hide_back && !g_set.hide_hip); save |= check("Hide them the moment you stop aiming", &g_set.hide_quick); tip("On: they disappear out of your hands as soon as you let go.\nOff: they stay until they are put away."); ImGui::EndDisabled(); ImGui::EndDisabled();
        if (!g_world_ok || !g_hide_ok) ImGui::Spacing(), note("Not available with this version of the game."); part_end();
    }
}
static void pad_shortcut(int which, int standard, float button, const char *about, bool &save) // its name, and at button what changes it
{
    const float gap = 12 * s_scale; int &combo = pad_of(which); static int was = -1; // the one that was being set
    ImGui::PushID(which);
    if (s_pad_capture && s_pad_which == which) {
        was = which; if (s_pad_capture == 2) ImGui::TextColored(C_INFO, "%s (let go to save)", pad_combo_name(s_pad_held).c_str()); else ImGui::TextColored(C_INFO, "Hold the buttons you want, then let go");
        ImGui::SameLine(0, gap); if (ImGui::Button("Cancel")) { s_pad_capture = 0; s_pad_held = 0; }
    } else {
        ImGui::TextDisabled("%s", pad_combo_name(combo).c_str()); tip(about); ImGui::SameLine(button);
        if (ImGui::Button("Change")) { s_pad_held = 0; s_pad_msg.clear(); s_pad_which = which; s_pad_capture = 3; }
        if (was == which) { was = -1; ImGui::FocusItem(); ImGui::SetNavCursorVisible(true); } // back to where it was, the button was gone meanwhile
        tip(which == 2 ? "Then hold the button or buttons you want on the controller and let go." : "Then hold two or more buttons on the controller together and let go.");
        if (combo != standard) {
            ImGui::SameLine(); if (ImGui::Button("Default")) { if (pad_clash(which, standard)) { s_pad_which = which; s_pad_msg = "Too close to the other shortcut."; } else { combo = standard; save = true; s_pad_msg.clear(); } }
            tip(pad_combo_name(standard).c_str());
        }
        if (!s_pad_msg.empty() && s_pad_which == which) { ImGui::SameLine(0, gap); ImGui::TextDisabled("%s", s_pad_msg.c_str()); }
    }
    ImGui::PopID();
}
static void draw_gestures(bool &save)
{
    const bool shown = g_set.wheel_shown, two = g_set.pad_wheel & (g_set.pad_wheel - 1); const std::string pad = pad_combo_name(g_set.pad_wheel), key = key_name(g_set.gesture_key); std::string how = "The gestures of Metal Gear Online, for you.\n\n";
    if (shown) how += "Controller: " + std::string(two ? "press " + pad + ", keep one of them held" : "hold " + pad) + ", choose with the right stick and let go.\nKeyboard: hold " + key + ", choose with the mouse and let go."; else how += "Press " + pad + ", or " + key + " on the keyboard, to start with Neutral. The same again ends it.";
    how += "\n\nWhile you hold a gesture, the left stick or W A S D changes it. B or the right mouse button ends it.";
    if (!part("Gestures", how)) return;
    static const char *const AT[] = { "Up", "Up right", "Right", "Down right", "Down", "Down left", "Left", "Up left" }; int from = gesture_state(); bool ok = g_world_ok && (from == GESTURES_IH || from == GESTURES_MGO);
    ImGui::BeginDisabled(!ok && !g_set.gestures); save |= check("Turn on##gestures", &g_set.gestures); ImGui::EndDisabled();
    if (g_set.gestures && ok) {
        ImGui::Spacing(); const float in = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x; ImGui::Indent(in);
        if (ImGui::BeginTable("wheel", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
            for (int c = 0; c < 2; c++) { ImGui::TableSetupColumn(c ? "b" : "a"); ImGui::TableSetupColumn(c ? "d" : "c", 0, 200 * s_scale); }
            auto cell = [&](int id, const char *name, std::string &is, bool second, const char *about) {
                const int g = gesture_find(is); if (!second) ImGui::TableNextRow();
                ImGui::PushID(id); ImGui::TableNextColumn(); if (second) { ImGui::Dummy(ImVec2(8 * s_scale, 0)); ImGui::SameLine(); } ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(name); ImGui::SameLine(0, 10 * s_scale); ImGui::Dummy(ImVec2(0, 0));
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1);
                if (begin_combo("##g", g < 0 ? "(empty)" : gesture_name(g), ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::Selectable("(empty)", g < 0)) { is = "-"; save = true; }
                    for (int n = 0; n < gesture_count(); n++) if (gesture_there(n) && ImGui::Selectable(gesture_name(n), n == g)) { is = gesture_id(n); save = true; }
                    ImGui::EndCombo();
                } else if (about) tip(about);
                ImGui::PopID();
            };
            cell(8, "Neutral", g_set.neutral, false, "The one in the middle, which a gesture starts with.\nThe left stick or W A S D mixes it with the others, and letting go comes back to it.\nEmpty: it starts with the first of the others.");
            for (int k = 0; k < 8; k++) { const int i = k / 2 + (k & 1) * 4; cell(i, AT[i], g_set.wheel[i], k & 1, nullptr); }
            ImGui::EndTable();
        }
        ImGui::Spacing(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Buttons"); ImGui::SameLine(110 * s_scale); const char *about = "Starts a gesture, or opens the wheel. One of them is enough to keep it open.";
        pad_shortcut(2, 0x8040, 110 * s_scale + ImGui::CalcTextSize(pad_combo_name(g_set.pad_wheel).c_str()).x + 16 * s_scale, about, save);
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Key"); ImGui::SameLine(110 * s_scale); if (ImGui::Button(s_capture_key == 4 ? "Press a key... (Esc cancels)###gesturekey" : (key_name(g_set.gesture_key) + "###gesturekey").c_str())) s_capture_key = 4; tip("The same on the keyboard. The game doesn't use Alt.\nTake one that the game doesn't use, because it gets it too.");
        ImGui::Spacing(); if (check("Show the wheel", &g_set.wheel_shown)) save = true; tip("Choose from a wheel on the screen. Without it, a gesture starts with Neutral, as in Metal Gear Online.");
        if (g_pose_ok) {
            ImGui::Spacing(); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Sound"); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(130 * s_scale);
            if (begin_combo("##tone", TONES[g_set.tone])) { for (int i = 0; i < 5; i++) if (ImGui::Selectable(TONES[i], i == g_set.tone)) { g_set.tone = i; save = true; } ImGui::EndCombo(); } tip("While you hold a gesture, RT plays a note and the left stick chooses it. LT is for the higher ones. X, or E on the keyboard, changes the sound. Only you hear it.");
            if (g_set.tone) { ImGui::SameLine(0, 12 * s_scale); ImGui::SetNextItemWidth(130 * s_scale); float v = g_set.tone_volume * 100; if (slider("##tonevol", &v, 0, 100, "Volume %.0f%%")) g_set.tone_volume = v / 100; save |= ImGui::IsItemDeactivatedAfterEdit(); }
        }
        ImGui::Unindent(in);
    }
    ImGui::Spacing();
    if (!g_world_ok) note("Not available with this version of the game."); else if (from == GESTURES_READING) note("Reading Metal Gear Online's files..."); else if (from == GESTURES_NO_MGO) note("These come from Metal Gear Online, which isn't installed. Infinite Heaven has them too: with it in your list, even turned off, they work after a restart."); else if (from == GESTURES_UNKNOWN) note("They were not found in your copy of Metal Gear Online. Infinite Heaven has them too: with it in your list, even turned off, they work after a restart.");
    else if (g_set.gestures) { WorldState w = world_state(); if (!w.gestures && w.how != WORLD_ONLINE) ImGui::TextColored(C_INFO, "Not loaded yet, they come with the next mission or area you go to."); }
    part_end();
}
static std::string radio_shown(int line) // in the game's language, if the letters are in the font of this window
{
    std::string t = radio_text(line, g_set.radio_loud, true); for (const char *p = t.c_str(); *p;) { unsigned c; p += std::max(1, ImTextCharFromUtf8(&c, p, nullptr)); if (!ImGui::GetFont()->FindGlyphNoFallback((ImWchar)c)) return radio_text(line, g_set.radio_loud); } return t;
}
static void draw_chat(bool &save)
{
    ImGui::Spacing(); if (check("Preset texts", &g_set.chat)) save = true; tip("The text messages of Metal Gear Online. They are shown on your screen, nobody else gets them.\nWith the radio lines open, press X. D-pad and A to choose and send, B to go back, X to close.\nY is for team or all, R3 for the older messages.");
    if (g_set.chat && !chat_found()) note("Not ready. They are read from Metal Gear Online, which has to be installed.");
}
static void draw_radio(bool &save)
{
    if (!part("Radio", "The radio lines of Metal Gear Online, for your avatar, Snake and Ocelot. Quiet and the soldiers don't have them.\n\nHold LB and press RB: the game's menu then has these lines instead of the commands. Choose with the right stick and let go of LB. Y is for calm or loud.\n\nThey come with the next mission or area you go to.")) return;
    ImGui::BeginDisabled(!g_world_ok && !g_set.radio); if (check("Radio of Metal Gear Online", &g_set.radio)) { save = true; if (g_set.radio) radio_read(); } ImGui::EndDisabled();
    if (g_set.radio && radio_ready()) {
        static const char *const WHO[] = { "Male A", "Male B", "Male C", "Male D", "Female A", "Female B", "Female C", "Female D" }; static const char *const AT[] = { "Left 1", "Left 2", "Left 3", "Left 4", "Right 1", "Right 2", "Right 3", "Right 4" };
        ImGui::Spacing(); const float in = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x; ImGui::Indent(in);
        if (ImGui::BeginTable("radio", 4, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX)) {
            for (int c = 0; c < 2; c++) { ImGui::TableSetupColumn(c ? "b" : "a"); ImGui::TableSetupColumn(c ? "d" : "c", 0, 200 * s_scale); }
            auto name = [](const char *t, bool second) { ImGui::TableNextColumn(); if (second) { ImGui::Dummy(ImVec2(8 * s_scale, 0)); ImGui::SameLine(); } ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(t); ImGui::SameLine(0, 10 * s_scale); ImGui::Dummy(ImVec2(0, 0)); ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1); };
            ImGui::TableNextRow(); name("Voice", false); if (begin_combo("##voice", WHO[g_set.radio_voice])) { for (int i = 0; i < 8; i++) if (ImGui::Selectable(WHO[i], i == g_set.radio_voice)) { g_set.radio_voice = i; if (g_set.avatar_voice >= 0) g_set.avatar_voice = i; save = true; } ImGui::EndCombo(); } else tip("The voice of your avatar. Snake and Ocelot have their own.");
            for (int k = 0; k < 8; k++) {
                const int i = k / 2 + (k & 1) * 4; int &l = g_set.radio_line[i]; ImGui::PushID(i); if (!(k & 1)) ImGui::TableNextRow(); name(AT[i], k & 1);
                if (begin_combo("##l", l < 0 ? "(empty)" : radio_shown(l).c_str(), ImGuiComboFlags_HeightLarge)) { if (ImGui::Selectable("(empty)", l < 0)) { l = -1; save = true; } for (int n = 0; n < 32; n++) { ImGui::PushID(n); if (ImGui::Selectable(radio_shown(n).c_str(), n == l)) { l = n; save = true; } ImGui::PopID(); } ImGui::EndCombo(); }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing(); if (ping_ok()) { save |= check("Say a line for markers", &g_set.ping); tip("When you place a marker with the Int-Scope, as in Metal Gear Online.\nIn the Int-Scope, X (Square) or the key below changes between enemy, attack, defend and no line.");
            if (g_set.ping) { ImGui::Indent(in); save |= check("Markers in their color", &g_set.ping_look); tip("Orange, red or green, with the sign of its kind in the middle instead of the letter,\nas in Metal Gear Online, and on the iDroid's map too."); for (int i = 0; i < 3; i++) { int &l = g_set.ping_line[i]; ImGui::PushID(900 + i); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(PING[i]); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(200 * s_scale);
                if (begin_combo("##p", l < 0 ? "(nothing)" : radio_shown(l).c_str(), ImGuiComboFlags_HeightLarge)) { if (ImGui::Selectable("(nothing)", l < 0)) { l = -1; save = true; } for (int n = 0; n < 32; n++) { ImGui::PushID(n); if (ImGui::Selectable(radio_shown(n).c_str(), n == l)) { l = n; save = true; } ImGui::PopID(); } ImGui::EndCombo(); } ImGui::PopID(); }
                ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Key"); ImGui::SameLine(110 * s_scale); if (ImGui::Button(s_capture_key == 3 ? "Press a key... (Esc cancels)###pingkey" : (key_name(g_set.ping_key) + "###pingkey").c_str())) s_capture_key = 3; tip("Changes what a marker says, while you look through the Int-Scope.\nTake one that the game doesn't use there, because it gets it too.");
                static const char *const ICONS[] = { "As the controller", "PlayStation", "Xbox" }; ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Buttons"); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(200 * s_scale); if (begin_combo("##icons", ICONS[g_set.pad_icons], 0)) { for (int i = 0; i < 3; i++) if (ImGui::Selectable(ICONS[i], g_set.pad_icons == i)) { g_set.pad_icons = i; save = true; } ImGui::EndCombo(); } tip("The buttons in Cipher's hints at the bottom of the screen.");
                ImGui::Unindent(in); } }
        draw_chat(save); ImGui::Unindent(in);
    }
    ImGui::Spacing(); if (g_set.radio && !menu_ok()) note("Not available with this version of the game."); else if (g_set.radio && !radio_ready()) note("Not ready. The lines are read from Metal Gear Online, which has to be installed."); if (g_set.radio && radio_ready() && menu_ok() && !head_there()) note("The title and the buttons in that menu come after a restart.");
    part_end();
}
static bool colour_button(const char *id, const char *c, float size, bool on) // the picture of a colour, or its number
{
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3 * s_scale, 3 * s_scale)); if (on) { ImGui::PushStyleColor(ImGuiCol_Button, C_OK); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, C_OK); }
    void *v = swatch(s_dev, c); const char *n = strrchr(c, '_'); const bool hit = v ? ImGui::ImageButton(id, (ImTextureID)(uintptr_t)v, ImVec2(size, size)) : ImGui::Button((std::string(n ? n + 1 : c) + "##" + id).c_str(), ImVec2(size + 6 * s_scale, size + 6 * s_scale));
    if (on) ImGui::PopStyleColor(2); ImGui::PopStyleVar(); return hit;
}
static const struct { const char *sign, *name; } CLASSES[] = { { "cls_inf", "Infiltrator" }, { "cls_rec", "Scout" }, { "cls_tec", "Enforcer" } };
static float sign_size() { return ImGui::GetTextLineHeight() + 4 * s_scale; }
static void draw_sign(int i, bool dim, bool row = false) // row: next to a field, which is higher than text. of a class of Metal Gear Online, or its first letter
{
    const float z = sign_size(), up = row ? (z - ImGui::GetFrameHeight()) / 2 : 2 * s_scale; ImVec2 at = ImGui::GetCursorScreenPos(); at.y -= up; const ImVec4 c(1, 1, 1, dim ? .4f : 1); ImGui::Dummy(ImVec2(z, row ? ImGui::GetFrameHeight() : ImGui::GetTextLineHeight())); ImDrawList *d = ImGui::GetWindowDrawList();
    if (void *v = swatch(s_dev, CLASSES[i].sign)) d->AddImage((ImTextureID)(uintptr_t)v, at, ImVec2(at.x + z, at.y + z), ImVec2(0, 0), ImVec2(1, 1), ImGui::GetColorU32(c));
    else { const char t[2] = { CLASSES[i].name[0], 0 }; const ImVec2 w = ImGui::CalcTextSize(t); d->AddRect(at, ImVec2(at.x + z, at.y + z), ImGui::GetColorU32(c), 4 * s_scale); d->AddText(ImVec2(at.x + (z - w.x) / 2, at.y + (z - w.y) / 2), ImGui::GetColorU32(c), t); }
}
static float signs_width(int which) { int n = 0; for (int i = 0; i < 3; i++) n += which >> i & 1; return n ? n * sign_size() + (n - 1) * 6 * s_scale : 0; }
static void draw_signs(int which, bool dim, bool row = false) { const float y = ImGui::GetCursorPosY(); bool first = true; for (int i = 0; i < 3; i++) if (which >> i & 1) { if (!first) ImGui::SameLine(0, 6 * s_scale); first = false; ImGui::SetCursorPosY(y); draw_sign(i, dim, row); } }
static void gear_help() // what the "?" next to Gear says
{
    if (!ImGui::IsItemHovered()) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * s_scale, 14 * s_scale)); if (ImGui::BeginTooltip()) {
        auto space = [] { ImGui::Dummy(ImVec2(1, 4 * s_scale)); }; ImGui::PushTextWrapPos(430 * s_scale); ImGui::TextUnformatted("What goes together"); space();
        for (int i = 0; i < 3; i++) { draw_sign(i, false); ImGui::SameLine(0, 10 * s_scale); ImGui::TextUnformatted(CLASSES[i].name); if (i < 2) ImGui::SameLine(0, 24 * s_scale); } space();
        ImGui::TextUnformatted(g_set.free_gear ? "Bypass limitations is on, so everything can be worn with everything. The icon next to a vest is the class it was made for." : "As in Metal Gear Online, many pieces belong to one of these three classes. An outfit, a vest and headgear go together if they share an icon. Pieces without one go with all classes, but some outfits only take some of the headgear."); space();
        if (!g_set.free_gear) { ImGui::TextUnformatted("Outfits with \"no vests\" are complete, nothing goes over the chest."); space(); }
        if (!g_set.free_gear) { ImGui::TextUnformatted("Grey pieces don't go with what you have picked now. You can still pick one, it shows as soon as it fits."); space(); }
        ImGui::TextUnformatted(g_set.free_gear ? "Pieces that were not made for each other can clip." : "Masks that belong to a suit are only worn with that suit. Eyewear only goes with hats that leave room for it."); space();
        ImGui::TextUnformatted("The outfits have their own left arm, so the bionic arm's gadgets are off while you wear one."); ImGui::PopTextWrapPos(); ImGui::EndTooltip(); }
    ImGui::PopStyleVar();
}
static bool gear_item(int slot, const GearPiece &a, bool on) // one line of a list, with the signs on its right
{
    const bool dim = slot != 3 && !gear_fits(slot, a.id); const int c = gear_classes(slot, a.id); if (dim) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 6 * s_scale; const bool hit = ImGui::Selectable(a.name, on, ImGuiSelectableFlags_AllowOverlap); if (dim) ImGui::PopStyleColor();
    if (c) { ImGui::SameLine(right - signs_width(c)); draw_signs(c, dim); } else if (slot == 3) { ImGui::SameLine(right - ImGui::CalcTextSize("no vests").x); ImGui::TextDisabled("no vests"); } return hit;
}
static void draw_face(bool &save) // what is on the avatar's face. Each body has its own
{
    if (!part("Details of the face", "", nullptr, false)) return; int *p = g_set.avatar_pick[g_set.woman]; const float x = ImGui::GetCursorPosX() - part_x() + 110 * s_scale;
    const char *const as = !g_set.woman && !g_set.man_face ? "Your own" : "The one of this face"; char t[40];
    auto one = [&](const char *what, int i, int n, auto name) {
        ImGui::PushID(i); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(what); ImGui::SameLine(x); ImGui::SetNextItemWidth(266 * s_scale); std::string now = p[i] < 0 ? as : name(p[i]);
        if (begin_combo("##d", now.c_str(), ImGuiComboFlags_HeightLarge)) { for (int k = -1; k < n; k++) { ImGui::PushID(k); if (ImGui::Selectable(k < 0 ? as : name(k), k == p[i]) && k != p[i]) { p[i] = k; save = true; } ImGui::PopID(); } ImGui::EndCombo(); }
        ImGui::Spacing(); ImGui::PopID(); };
    auto num = [&](const char *w) { return [&t, w](int k) -> const char * { snprintf(t, sizeof t, "%s %d", w, k + 1); return t; }; };
    auto eye = [&](int k) -> const char * { snprintf(t, sizeof t, "Color %d%c", k / 2 + 1, 'a' + k % 2); return t; };
    if (!g_set.woman) one("Hair", PICK_CUT, 4, [&](int k) -> const char * { if (k > 2) return "None"; snprintf(t, sizeof t, "Haircut %d", k + 1); return t; });
    one("Hair color", PICK_HAIR, 5, num("Color")); one("Skin", PICK_SKIN, 5, num("Tone")); one("Eyes", PICK_EYES, 16, eye); one("Second eye", PICK_EYE2, 16, eye); one("Eyebrows", PICK_BROWS, 11, num("Style"));
    if (!g_set.woman) { one("Beard", PICK_BEARD, 6, [&](int k) -> const char * { if (k > 4) return "None"; snprintf(t, sizeof t, "Style %d", k + 1); return t; }); one("Beard length", PICK_LENGTH, 3, num("Length")); }
    one("Scars, paint", PICK_MARK, 31, [&](int k) -> const char * { if (!k) return "None"; if (k < 6) snprintf(t, sizeof t, "Scar %d", k); else if (k < 26) snprintf(t, sizeof t, "Paint %d%c", (k - 6) / 2 + 1, 'a' + k % 2); else snprintf(t, sizeof t, "Mark %d", k - 25); return t; });
    bool any = false; for (int i = 0; i < AVATAR_PICKS; i++) any |= p[i] >= 0; ImGui::BeginDisabled(!any); if (ImGui::Button("Undo these")) { for (int i = 0; i < AVATAR_PICKS; i++) p[i] = -1; save = true; } ImGui::EndDisabled(); part_end();
}
static void draw_shape(bool &save) // the sliders for its shape, as in the game's own editor. A change is shown when the slider is let go: the character is loaded again for it
{
    if (!part("Shape of the face", "", nullptr, false)) return; static int part, held = -1; static float at; const float left = ImGui::GetCursorPosX() - part_x(); int8_t *v = g_set.avatar_slide[g_set.woman].v;
    ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Part"); ImGui::SameLine(left + 110 * s_scale); ImGui::SetNextItemWidth(266 * s_scale); if (begin_combo("##part", FACE_PARTS[part].name)) { for (int k = 0; k < 6; k++) if (ImGui::Selectable(FACE_PARTS[k].name, k == part)) part = k; ImGui::EndCombo(); } ImGui::Spacing(); ImGui::Spacing();
    const FacePart &p = FACE_PARTS[part]; std::string names[12]; float wide = 96 * s_scale; for (int i = 0; i < p.n; i++) { std::string &t = names[i]; t = p.s[i].name; wide = std::max(wide, ImGui::CalcTextSize(t.c_str()).x); } wide += 14 * s_scale;
    for (int i = 0; i < p.n; i++) {
        const int k = g_set.woman ? p.s[i].her : p.s[i].at, id = g_set.woman * 60 + k; float x = held == id ? at : v[k] >= 0 ? v[k] : gear_slider(k); ImGui::PushID(id);
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(names[i].c_str()); ImGui::SameLine(left + wide); ImGui::SetNextItemWidth(220 * s_scale); const bool moved = slider("##s", &x, 0, 10, "%.0f"); x = roundf(x); if (moved) held = id, at = x;
        if (ImGui::IsItemDeactivated() && held == id) { held = -1; if ((int)x != (v[k] >= 0 ? v[k] : gear_slider(k))) { v[k] = (int)x == gear_slider(k) ? -1 : (int8_t)x; save = true; } }
        ImGui::SameLine(0, 10 * s_scale); ImGui::BeginDisabled(v[k] < 0); if (ImGui::Button("Default")) { v[k] = -1; save = true; } ImGui::EndDisabled(); ImGui::Spacing(); ImGui::PopID();
    }
    bool any = false; for (int i = 0; i < 60; i++) any |= v[i] >= 0; ImGui::Spacing(); ImGui::BeginDisabled(!any); if (ImGui::Button("Undo all of them")) { memset(v, -1, 60); save = true; } ImGui::EndDisabled(); part_end();
}
static bool draw_colours(const GearPiece &g) // below the piece that they belong to
{
    bool save = false; const float x = 110 * s_scale;
    for (int w = 0; w < 2; w++) {
        const char *now = nullptr; const auto all = gear_colours(g, w, &now); if (all.empty() || !now) continue; ImGui::PushID(w);
        static float top; if (!w) { ImGui::Spacing(); top = ImGui::GetCursorPosY(); } else ImGui::SameLine(0, 24 * s_scale); ImGui::SetCursorPosY(top + (32 * s_scale - ImGui::GetTextLineHeight()) / 2); ImGui::TextUnformatted(w ? all.size() > 3 ? "Shirt color" : "Second color" : "Color"); // in the middle of the picture next to it
        if (w) ImGui::SameLine(0, 12 * s_scale); else ImGui::SameLine(x); ImGui::SetCursorPosY(top);
        if (colour_button("now", now, 26 * s_scale, false)) ImGui::OpenPopup("colors"); tip("Change the color");
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16 * s_scale, 14 * s_scale)); if (ImGui::BeginPopup("colors")) {
            auto put_on = [&](const char *c) { const char *own = w ? g.second : g.colour; if (!strcmp(c, own)) g_set.gear_colour[w].erase(g.id); else g_set.gear_colour[w][g.id] = c; save = true; };
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8 * s_scale, 8 * s_scale)); static const struct { int from; const char *name; } PART[] = { { 0, "Colors" }, { 35, "Metals" }, { 49, "Patterns" } };
            for (int i = 0, in = 0; i < (int)all.size(); i++, in++) { if (all.size() > 3) for (auto &p : PART) if (p.from == i) { if (i) ImGui::Dummy(ImVec2(1, 6 * s_scale)); ImGui::TextDisabled("%s", p.name); in = 0; } if (in % 12) ImGui::SameLine(); if (colour_button(all[i], all[i], 32 * s_scale, !strcmp(all[i], now))) put_on(all[i]); }
            ImGui::PopStyleVar(); ImGui::Dummy(ImVec2(1, 6 * s_scale)); if (ImGui::Button("Default")) put_on(w ? g.second : g.colour); ImGui::EndPopup(); }
        ImGui::PopStyleVar(); ImGui::PopID();
    }
    return save;
}
static void draw_tweaks()
{
    bool save = false; ImGui::BeginChild("tweaks", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
    std::string about = "Shows another outfit on your character. The one you selected in the game stays selected, "; about += g_set.look_fx && g_effect_ok ? "but the effects are those of the outfit you pick here. Mods for it show up too." : "with its effects. Mods for the outfit you pick here show up too.";
    if (section("Look", about + "\n\nWith your own avatar, a look that has its own head can take a moment longer after loading: the game prepares your face first.")) {
        static const char *const WHO[] = { "Snake", "Male soldiers", "Female soldiers", "Quiet" }; int me = look_who(); WorldState w = world_state();
        static const struct { int id, type; const char *name; } PLAY[] = { { 0, -1, "The one you selected" }, { 4, 0, "Snake" }, { 1, 3, "Your avatar" }, { 2, 5, "Ocelot" }, { 3, 6, "Quiet" } }; const int who = std::max(0, g_set.avatar); int at = 0; for (int i = 0; i < 5; i++) if (PLAY[i].id == who) at = i;
        ImGui::BeginDisabled(!g_world_ok || !g_player_ok); ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Play as"); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(290 * s_scale);
        if (begin_combo("##who", PLAY[at].name)) {
            for (auto &x : PLAY) {
                const int i = x.id; const bool can = i == 1 ? w.has_avatar != 0 : i == 0 || i == 4 || g_play_ok; ImGui::BeginDisabled(!can && i != who);
                if (ImGui::Selectable(x.name, i == who) && i != who) { g_set.avatar = i ? i : -1; g_set.acc_direct = true; save = true; g_look_note = nullptr; }
                if (i == 1 && !w.has_avatar) tip("You haven't made an avatar yet."); ImGui::EndDisabled();
            }
            ImGui::EndCombo();
        } ImGui::SameLine(0, 10 * s_scale); ImGui::PushID("play as"); help_circle(nullptr); help_text("The one you selected: who you pick when you prepare a mission. Choose this to play as one of your soldiers.\n\nThe others are who you are in every mission, whoever you pick there.\n\nOcelot and Quiet are the real ones from FOBs, with their own voice and abilities, not just a look."); ImGui::PopID();
        ImGui::EndDisabled(); ImGui::Spacing(); ImGui::Spacing();
        ImGui::BeginDisabled(!g_look_ok);
        if (ImGui::BeginTable("look", 3, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoHostExtendX, ImVec2(0, 0))) {
            ImGui::TableSetupColumn("w"); ImGui::TableSetupColumn("o", 0, 290 * s_scale); ImGui::TableSetupColumn("c", 0, 250 * s_scale);
            for (int i = 0; i < 4; i++) {
                if (i == 3 && who != 3 && me != 3) continue; // only if you play as her
                int &o = g_set.look[i], &c = g_set.look_camo[i]; auto all = look_outfits(i); const char *now = "Same as selected"; for (auto &a : all) if (a.id == o) now = a.name;
                ImGui::PushID(i); ImGui::TableNextRow(); ImGui::TableNextColumn(); ImGui::AlignTextToFramePadding(); if (i == me) ImGui::TextColored(C_OK, "%s", WHO[i]); else ImGui::TextUnformatted(WHO[i]);
                tip(i == me ? "You are playing as this one now." : "Used when you play as this one."); ImGui::SameLine(0, 14 * s_scale); ImGui::Dummy(ImVec2(0, 0));
                ImGui::TableNextColumn(); ImGui::SetNextItemWidth(-1);
                if (begin_combo("##outfit", now, ImGuiComboFlags_HeightLarge)) {
                    if (ImGui::Selectable("Same as selected", o < 0)) { o = c = -1; save = true; g_look_note = nullptr; }
                    for (auto &a : all) if ((a.id == 3 ? (ImGui::Spacing(), ImGui::SeparatorText("Experimental")) : (void)0), ImGui::Selectable(a.name, a.id == o)) { o = a.id; look_check(i, &o, &c); save = true; g_look_note = nullptr; }
                    ImGui::EndCombo();
                }
                ImGui::TableNextColumn(); if (o == LOOK_SKULL) { if (check("Hat", &g_set.hat)) { save = true; g_look_note = nullptr; } tip("With his hat or without."); }
                auto camos = look_camos(o); if (!camos.empty()) {
                    const char *cn = "Camo: automatic"; for (auto &k : camos) if (k.first == c) cn = k.second;
                    ImGui::SetNextItemWidth(-1); bool open = begin_combo("##camo", cn, ImGuiComboFlags_HeightLarge); if (!open) tip("Hiding goes by this camo if Effects of the outfit is on.\nAutomatic: the one you wear if this outfit comes in it, otherwise Olive Drab.");
                    if (open) { if (ImGui::Selectable("Automatic", c < 0)) { c = -1; save = true; } for (auto &k : camos) if (ImGui::Selectable(k.second, k.first == c)) { c = k.first; save = true; } ImGui::EndCombo(); }
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing(); ImGui::BeginDisabled(!g_effect_ok); if (check("Effects of the outfit", &g_set.look_fx)) save = true; ImGui::EndDisabled();
        tip("On: a look counts as worn. Raiden is faster, the Battle Dress protects you, and hiding goes by the camo you see.\nOff: only for show, everything goes by the outfit you selected in the game.\nSkull Face has none of his own. Always off in online missions.");
        if (check("Keep the horn small", &g_set.horn_small)) save = true; tip("For Snake and your avatar. The game makes the shrapnel in the forehead grow with your demon points.\nThe points still count, this only changes how it looks.");
        ImGui::EndDisabled(); ImGui::Spacing();
        if (!g_look_ok) note("Not available with this version of the game.");
        else if (const char *why = g_look_note) ImGui::TextColored(C_WARN, "%s", why);
        else if (g_set.avatar && w.type >= 0 && w.type != PLAY[at].type) { if (player_state() == 3) ImGui::TextColored(C_WARN, "Put the bionic arm away in the game, then the character changes."); else ImGui::TextColored(C_INFO, w.how == WORLD_ONLINE ? "Not in online missions." : w.how == WORLD_OK || w.how == WORLD_ACC ? "Changing... go back to the game if it takes long" : "This changes once you are in a mission."); }
        else if (who == 2) note("The looks are for Snake and your soldiers, so they don't show on %s.", PLAY[at].name);
        else if (g_look_arm) ImGui::TextColored(C_WARN, "Put the bionic arm away in the game, then the look changes.");
        else if (me >= 0 && look_paused(me)) { ImGui::PushTextWrapPos(0); ImGui::TextColored(C_INFO, "This look comes back in the next mission. It did not load next to your avatar, who is in the Aerial Command Center too."); ImGui::PopTextWrapPos(); }
        else if (look_waiting() && me >= 0) ImGui::TextColored(C_INFO, "Changing... go back to the game if it takes long");
        else if (me >= 0 && me < 3 && look_armless(g_set.look[me])) note("This look has its own left arm, so the bionic arm's gadgets are off while you wear it.");
        ImGui::Spacing(); ImGui::Spacing(); draw_weapons(save);
    }
    const bool custom = section("Customization");
    if (custom && part("Avatar", "For your own avatar, Snake never wears any of it. Everything is read from your copy of Metal Gear Online.")) {
        static const char *const SLOT[GEAR_SLOTS] = { "Headgear", "Eyes", "Chest", "Outfit" };
        ImGui::BeginDisabled(g_edit_here); save |= check("Customize your avatar", &g_set.customize); ImGui::EndDisabled(); tip("Off: your avatar looks and sounds the way the game has him, and the game's own avatar editor is unchanged.\nWhat you picked is kept for when you turn it on again.");
        if (g_edit_here) note("Close the avatar editor to change this."); if (g_set.customize) { bool on = !g_set.no_gear; if (check("Wear the gear", &on)) g_set.no_gear = !on, save = true; tip("Off: your avatar keeps its body, face and voice, and wears the uniform and headgear that you select in Sortie Prep.\nThe same as \"Disable Customization\" there."); } ImGui::Spacing(); if (g_set.customize) {
        auto voice = [&] {
        if (g_voice_ok) {
            static const char *const VOICE[] = { "Male A", "Male B", "Male C", "Male D", "Female A", "Female B", "Female C", "Female D" }; const int v = g_set.avatar_voice;
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Voice"); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(290 * s_scale);
            if (begin_combo("##avatar voice", v < 0 ? "Not picked yet" : VOICE[v])) { for (int k = 0; k < 8; k++) if (ImGui::Selectable(VOICE[k], k == v) && k != v) { g_set.avatar_voice = g_set.radio_voice = k; save = true; } ImGui::EndCombo(); } else tip("Who your avatar sounds like in close combat, when hurt and so on.\nThe radio lines use the same voice."); ImGui::Spacing();
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Pitch"); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(290 * s_scale); ImGui::BeginDisabled(v < 0); static int pitch = 99; if (pitch == 99) pitch = g_set.voice_pitch; { Tint t(1); ImGui::SliderInt("##pitch", &pitch, -4, 4); } if (ImGui::IsItemDeactivatedAfterEdit()) g_set.voice_pitch = std::max(-4, std::min(4, pitch)), save = true; else if (!ImGui::IsItemActive()) pitch = g_set.voice_pitch; ImGui::EndDisabled(); tip("Makes the radio lines higher or lower, by up to two semitones, as in Metal Gear Online."); ImGui::Spacing();
        }
        };
        if (gear_can_woman()) {
            const float x = 110 * s_scale; auto choose = [&](const char *what, const char *id, const char *const *names, int n, int &v) { ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(what); ImGui::SameLine(x); ImGui::SetNextItemWidth(290 * s_scale); bool hit = false; if (begin_combo(id, names[v])) { for (int k = 0; k < n; k++) if (ImGui::Selectable(names[k], k == v)) hit |= k != v, v = k; ImGui::EndCombo(); } ImGui::Spacing(); save |= hit; return hit; };
            static const char *const BODY[] = { "Male", "Female" }, *const CUT[] = { "The one of this face", "Haircut 1", "Haircut 2", "Haircut 3", "Haircut 4" }; static char face[HER_FACES][12]; static const char *FACE[HER_FACES]; for (int k = 0; k < HER_FACES; k++) { snprintf(face[k], 12, "Face %d", k + 1); FACE[k] = face[k]; } int b = g_set.woman;
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted("Presets"); tip("Keeps the whole avatar: face, shape, hair, voice, clothes and their colours.\nFour for each body."); static int over = -1, over_b; if (over_b != b) over = -1, over_b = b; // the one that asks before it is replaced
            for (int i = 0; i < 4; i++) {
                const bool there = g_set.preset[g_set.woman][i].used; ImGui::PushID(i + 700); if (i) ImGui::SetCursorPosX(part_x() + x); else ImGui::SameLine(x); ImGui::AlignTextToFramePadding(); ImGui::Text("%d", i + 1); ImGui::SameLine(x + 24 * s_scale);
                if (over == i) { ImGui::TextUnformatted("Replace this one?"); ImGui::SameLine(0, 14 * s_scale); if (ImGui::Button("Replace")) { preset_take(i); over = -1; save = true; } ImGui::SameLine(0, 8 * s_scale); if (ImGui::Button("Cancel")) over = -1; }
                else { ImGui::BeginDisabled(!there); if (ImGui::Button("Wear", ImVec2(80 * s_scale, 0))) { preset_wear(i); save = true; } ImGui::EndDisabled(); ImGui::SameLine(0, 8 * s_scale); if (ImGui::Button("Save current", ImVec2(120 * s_scale, 0))) { if (there) over = i; else preset_take(i), save = true; } if (const std::string &l = g_set.preset[g_set.woman][i].label; !there || !l.empty()) { ImGui::SameLine(0, 14 * s_scale); ImGui::TextDisabled("%s", there ? l.c_str() : "Empty"); } }
                ImGui::PopID();
            } ImGui::Spacing(); ImGui::Spacing();
            if (choose("Body", "##body", BODY, 2, b)) { set_body(b != 0); }
            voice();
            static const char *OWN_FACE[HER_FACES + 2] = { "Your own" }; static const char *HER_FACE[HER_FACES + 1]; for (int k = 0; k < HER_FACES; k++) OWN_FACE[k + 1] = HER_FACE[k] = FACE[k]; HER_FACE[HER_FACES] = OWN_FACE[HER_FACES + 1] = "Made in the editor";
            if (g_set.woman) { choose("Face", "##face", HER_FACE, HER_FACES + g_set.her_own.there, g_set.her_face); choose("Hair", "##hair", CUT, 5, g_set.her_hair); } else if (look_can_face()) choose("Face", "##face", OWN_FACE, HER_FACES + 1 + g_set.man_own.there, g_set.man_face);
            if (gear_can_edit()) note("Make your own in the game: iDroid > Mother Base > Customize > Avatar. It starts with the face that you have on.");
            if (look_can_face()) draw_face(save), draw_shape(save);
            ImGui::Spacing(); ImGui::Spacing();
        } else voice();
        if (part("Gear", "", gear_help)) {
        for (int i : { 3, 0, 1, 2 }) {
            ImGui::PushID(i); auto all = gear_list(i); const char *now = "None"; for (auto &a : all) if (g_set.gear[i] == a.id) now = a.name; const float line = ImGui::GetCursorPosY();
            ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(SLOT[i]); ImGui::SameLine(110 * s_scale); ImGui::SetNextItemWidth(290 * s_scale);
            if (begin_combo("##gear", now, ImGuiComboFlags_HeightLarge)) { if (!(i == 3 && g_set.woman) && ImGui::Selectable("None", g_set.gear[i].empty())) { g_set.gear[i].clear(); gear_tidy(); save = true; } for (auto &a : all) if (gear_item(i, a, g_set.gear[i] == a.id)) { g_set.gear[i] = a.id; gear_tidy(); save = true; } ImGui::EndCombo(); }
            if (const int c = gear_classes(i, g_set.gear[i])) { ImGui::SameLine(0, 14 * s_scale); draw_signs(c, i != 3 && !gear_fits(i), true); } else if (i == 3 && !g_set.gear[3].empty()) { ImGui::SameLine(0, 14 * s_scale); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("no vests"); }
            if (i == 1 && !g_set.gear[1].empty() && !gear_fits(1)) { ImGui::SameLine(0, 14 * s_scale); ImGui::TextDisabled("%s", gear_why(1)); } else if (i != 1 && !g_set.gear[i].empty() && !gear_fits(i)) { ImGui::SameLine(0, 14 * s_scale); ImGui::SetCursorPosY(line); ImGui::AlignTextToFramePadding(); ImGui::TextDisabled("%s", gear_why(i)); } else for (auto &a : all) if (g_set.gear[i] == a.id) save |= draw_colours(a);
            ImGui::PopID(); ImGui::Spacing();
        }
        if (g_set.woman && g_set.gear[3] == "cms_m01" && gear_can_woman()) { ImGui::Spacing(); save |= check("Chest physics for this outfit", &g_set.more_physics); tip("Metal Gear Online made it ready for them, but never turned them on.\nCipher uses the ones of the suits."); ImGui::Spacing(); }
        save |= check("Bypass limitations (experimental)", &g_set.free_gear); ImGui::SameLine(0, 8 * s_scale); ImGui::PushID("free"); help_circle(nullptr); help_text("Off: gear goes together as in Metal Gear Online.\n\nOn: everything can be worn with everything.\n\nPieces can clip into each other or look wrong with it, above all while you move. Turning it off again takes off what doesn't go together. It stays picked."); ImGui::PopID();
        bool bad = false; const char *st = gear_state(&bad); ImGui::Spacing(); if (bad) ImGui::TextColored(C_WARN, "%s", st); else note("%s", st); part_end();
        }
        }
        part_end();
    }
    if (custom) draw_gestures(save), draw_radio(save);
    draw_camera(save); draw_world(save); ImGui::EndChild(); if (save) settings_save();
}
static void draw_settings()
{
    bool save = false, look = false; const float gap = 12 * s_scale; ImGui::BeginChild("settings", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
    if (section("Updates")) save |= draw_updates();
    if (section("Appearance")) {
        ImGui::PushItemWidth(260 * s_scale);
        static const char *themes[] = { "Dark", "Light", "Classic" }, *fonts[] = { "System (Segoe UI / Arial)", "Roboto", "Pixel (ImGui default)" };
        if (combo("Theme", &g_set.theme, themes, 3)) look = save = true;
        if (begin_combo("Font", g_set.font == 3 ? g_set.font_file.c_str() : fonts[g_set.font])) {
            if (ImGui::IsWindowAppearing()) fonts_look(); for (int i = 0; i < 3; i++) if (ImGui::Selectable(fonts[i], g_set.font == i)) { g_set.font = i; look = save = true; }
            for (auto &n : s_fonts) if (ImGui::Selectable(n.c_str(), g_set.font == 3 && g_set.font_file == n)) { g_set.font = 3; g_set.font_file = n; look = save = true; } ImGui::EndCombo();
        }
        if (s_font_new) { std::lock_guard<std::mutex> lk(s_font_mtx); s_font_new = false; g_set.font = 3; g_set.font_file = s_font_picked; look = save = true; }
        if (ImGui::Button("Add a font") && !InterlockedExchange(&s_font_asking, 1)) { if (HANDLE h = CreateThread(0, 0, font_ask, 0, 0, 0)) CloseHandle(h); else InterlockedExchange(&s_font_asking, 0); } tip("A .ttf or .otf file. It is copied to cipher\\fonts, where you can also put fonts yourself.");
        slider("Size", &g_set.ui_scale, .6f, 2, "%.2fx"); if (ImGui::IsItemDeactivatedAfterEdit()) look = save = true;
        if (slider("Background opacity", &g_set.opacity, .3f, 1, "%.2f")) look = true;
        save |= ImGui::IsItemDeactivatedAfterEdit();
        if (slider("Corner rounding", &g_set.rounding, 0, 12, "%.0f")) look = true;
        save |= ImGui::IsItemDeactivatedAfterEdit();
        if (check("Custom accent colour", &g_set.custom_accent)) look = save = true;
        if (g_set.custom_accent) {
            if (ImGui::ColorEdit4("Accent", g_set.accent, ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf | ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_Uint8)) look = true;
            save |= ImGui::IsItemDeactivatedAfterEdit(); ImGui::TextDisabled("Right-click the fields for HSV or hex.");
        }
        static const struct { const char *name, *about; } PARTS[] = { { "Custom tick box colour", "Goes before the accent colour." }, { "Custom slider colour", "Goes before the accent colour." },
            { "Custom background colour", "How see-through it is stays with Background opacity.\nThe text goes by the theme: for a light background, choose the Light theme." },
            { "Custom field colour", "Text boxes, dropdowns and the colour fields here.\nGoes before the accent colour." } };
        for (int i : { 0, 1, 3, 2 }) {
            ImGui::PushID(i); if (check(PARTS[i].name, &g_set.custom_part[i])) look = save = true;
            tip(PARTS[i].about);
            if (g_set.custom_part[i]) {
                ImGui::SameLine(250 * s_scale); if (ImGui::ColorEdit3("##colour", g_set.part[i], ImGuiColorEditFlags_DisplayRGB | ImGuiColorEditFlags_Uint8)) look = true;
                save |= ImGui::IsItemDeactivatedAfterEdit();
            }
            ImGui::PopID();
        }
        ImGui::PopItemWidth();
    }
    if (section("Controls")) {
        ImGui::AlignTextToFramePadding(); ImGui::Text("Open/close key"); ImGui::SameLine();
        if (ImGui::Button(s_capture_key == 1 ? "Press a key... (Esc cancels)###key" : (key_name(g_set.toggle_key) + "###key").c_str())) s_capture_key = 1;
        tip("Opens and closes Cipher. Click in the game to go back to it while this window stays open,\nthen press the key to use this window again.");
        save |= check("Controller shortcut", &g_set.pad_toggle); tip("Press these controller buttons together to open or close Cipher.\nWhile it's open: D-pad or left stick to move, A to press, B to go back,\nL1 and R1 to change tabs.");
        const float col = 210 * s_scale, wide = std::max(ImGui::CalcTextSize(pad_combo_name(g_set.pad_combo).c_str()).x, ImGui::CalcTextSize(pad_combo_name(g_set.pad_back).c_str()).x); ImGui::SameLine(col); // both rows in the same columns
        pad_shortcut(0, 0x30, col + wide + gap, "Opens and closes Cipher.", save);
        if (g_set.pad_toggle) {
            const char *about = "While Cipher is open: goes back to the game without closing this window,\nand from the game back to this window.";
            const float in = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x; ImGui::Indent(in); ImGui::AlignTextToFramePadding(); ImGui::Text("Switch to game and back"); tip(about); ImGui::SameLine(col); pad_shortcut(1, 0xc0, col + wide + gap, about, save); ImGui::Unindent(in);
        }
        save |= check("Block game input while using Cipher", &g_set.block_input); tip("While this window is highlighted, keyboard, mouse and controller\nreach only Cipher, not the game.");
    }
    if (section("Behaviour")) {
        save |= check("Enable new mods automatically", &g_set.new_mods_enabled);
        save |= check("Show startup popup", &g_set.toast);
        if (g_set.toast) { ImGui::SameLine(0, gap); ImGui::SetNextItemWidth(160 * s_scale); slider("##toastsec", &g_set.toast_seconds, 2, 20, "%.0f s"); save |= ImGui::IsItemDeactivatedAfterEdit(); }
        if (check("The bottom of the list wins", &g_set.last_wins)) { save = true; std::lock_guard<std::mutex> lk(g_mods_mtx); mods_changed(); } tip("Top = lowest priority, as in other mod managers with a load order.\nWhen two mods change the same file, the lower one is used, and new mods go to the bottom.\nYour list stays in the order it is in, so other mods may win after this.");
        save |= check("Show file names in the list", &g_set.file_names); tip("The list of mods shows the names of the files instead of the names of the mods.");
        save |= check("Lock the window", &g_set.lock_window); tip("Cipher's window can't be moved or resized.\nOtherwise it moves by its title bar and resizes by its edges.");
        save |= check("Show recent activity", &g_set.show_activity); tip("Panel at the bottom of the Mods tab listing what Cipher just did.");
        save |= check("Detailed file logging (for troubleshooting)", &g_set.trace_log); tip("Writes every file the game asks for to cipher.log. Makes the log much bigger.");
    }
    if (section("Advanced")) {
        save |= check("Change your character's model right away (experimental)", &g_set.live_models); tip("Turning a mod for your outfit on or off loads your character again, as changing clothes does.\nIt disappears for a moment meanwhile. Off: it changes the next time you change outfit.");
        if (!g_player_ok) note("Not available with this version of the game.");
        save |= check("Swap loaded textures right away (experimental)", &g_set.live_textures); tip("Off: textures change the next time the game loads them.\nTurn this off if the game crashes when you change mods.");
        if (g_set.live_textures) { ImGui::Indent(); save |= check("Hold the picture still while they load", &g_set.hide_swaps); tip("Most textures are swapped at once. Some have to be loaded again by the game, which takes\nabout half a second, and it would show boxes meanwhile. The game itself keeps running."); ImGui::Unindent(); }
        if (!g_live_ok) note("Not available with this version of the game, or another mod got there first.");
    }
    ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
    if (ImGui::Button("Open Cipher folder")) ShellExecuteW(NULL, L"open", g_home.c_str(), NULL, NULL, SW_SHOWNORMAL);
    next_button("Reset this tab..."); if (ImGui::Button("Reset this tab...")) ImGui::OpenPopup("Reset this tab?###tabreset");
    tip("The options on this tab only. Your mods and what you chose in Tweaks stay as they are.");
    if (confirm("Reset this tab?###tabreset", "Updates, appearance, controls, behaviour and advanced go back to their defaults.", "Your mods, Tweaks, Infinite Heaven's options and the open/close key stay as they are.", "Reset")) {
        settings_keep(); const Settings d; Settings &g = g_set; g.update_check = d.update_check; g.theme = d.theme; g.font = d.font; g.ui_scale = d.ui_scale; g.opacity = d.opacity; g.rounding = d.rounding; g.custom_accent = d.custom_accent;
        memcpy(g.accent, d.accent, sizeof g.accent); memcpy(g.custom_part, d.custom_part, sizeof g.custom_part); memcpy(g.part, d.part, sizeof g.part); g.pad_toggle = d.pad_toggle; g.pad_combo = d.pad_combo; g.pad_back = d.pad_back; g.block_input = d.block_input;
        g.new_mods_enabled = d.new_mods_enabled; g.toast = d.toast; g.toast_seconds = d.toast_seconds; g.show_activity = d.show_activity; g.file_names = d.file_names; if (g.last_wins != d.last_wins) { g.last_wins = d.last_wins; std::lock_guard<std::mutex> lk(g_mods_mtx); mods_changed(); } g.lock_window = d.lock_window; g.trace_log = d.trace_log; g.live_models = d.live_models; g.live_textures = d.live_textures; g.hide_swaps = d.hide_swaps;
        s_pad_msg.clear(); look = save = true;
    }
    next_button("Restart game"); restart_button("settings"); next_button("Reset window size"); if (ImGui::Button("Reset window size")) s_reset_size = true;
    ImGui::EndChild(); if (look) s_restyle = true;
    if (save) settings_save();
}
static void draw_ui()
{
    ImGuiIO &io = ImGui::GetIO(); s_nav_row = {};
    if (!s_visible) {
        if (GetTickCount() >= s_toast_until) return; // only the gesture wheel is shown
        ImGui::SetNextWindowPos(ImVec2(16 * s_scale, 16 * s_scale)); ImGui::SetNextWindowBgAlpha(.6f);
        ImGui::Begin("##toast", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoSavedSettings);
        int on = 0; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) on += m->enabled && !m->broken; }
        ImGui::Text("Cipher " CIPHER_VERSION ": %d mod%s active. %s to open.", on, on == 1 ? "" : "s", key_name(g_set.toggle_key).c_str());
        auto g = gamedir_get(); std::string again; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) if (g->restart.count(m->id) && !g->soon.count(m->id)) again += (again.empty() ? "" : ", ") + m->shown(); }
        UpdateState up = updates_state(); if (up.checked) { int n = new_mods(up, versions(), nullptr); std::string t = up.cipher.st == IT_NEWER ? "Cipher " + up.cipher.next : ""; if (n) t += (t.empty() ? "" : " and ") + std::to_string(n) + (n == 1 ? " mod" : " mods"); if (!t.empty()) ImGui::TextColored(C_OK, "Update available: %s", t.c_str()); }
        if (!again.empty()) ImGui::TextColored(C_WARN, "Restart the game to finish setting up %s.", again.c_str());
        ImGui::End(); return;
    }
    ImGuiCond when = s_reset_size ? ImGuiCond_Always : ImGuiCond_FirstUseEver; s_reset_size = false;
    ImGui::SetNextWindowSize(ImVec2(900 * s_scale, 600 * s_scale), when); ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * .5f, io.DisplaySize.y * .5f), when, ImVec2(.5f, .5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(520 * s_scale, 380 * s_scale), ImVec2(FLT_MAX, FLT_MAX));
    if (ImGui::Begin("Cipher " CIPHER_VERSION "###cipher", &s_visible, ImGuiWindowFlags_NoCollapse | (g_set.lock_window ? ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize : 0))) { s_win_pos = ImGui::GetWindowPos(); s_win_size = ImGui::GetWindowSize(); }
    if (ImGui::BeginTabBar("tabs")) {
        std::string open = key_name(g_set.toggle_key), t; if (g_set.pad_toggle && s_pads) open += " or " + pad_combo_name(g_set.pad_back); // how to change between the game and this window, at the end of the row of tabs
        if (s_away) t = open + ": use this window"; else if (g_set.pad_toggle && s_pads) t = pad_combo_name(g_set.pad_back) + ": back to the game";
        ImRect r = ImGui::GetCurrentTabBar()->BarRect; float w = ImGui::CalcTextSize(t.c_str()).x;
        if (r.GetWidth() > w + 260 * s_scale) ImGui::GetWindowDrawList()->AddText(ImVec2(r.Max.x - w - 6 * s_scale, r.Min.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(s_away ? C_INFO : ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)), t.c_str());
        static const struct { const char *name; void (*draw)(); } ALL[] = { { "Mods", draw_mods }, { "Tweaks", draw_tweaks }, { "Infinite Heaven", draw_ih }, { "Settings", draw_settings } };
        static decltype(+ALL) TABS[4]; int n = 0; for (auto &t : ALL) if (t.draw != draw_ih || gamedir_bridge()) TABS[n++] = &t;
        static int at, go = -1; ImGuiContext &g = *ImGui::GetCurrentContext(); // L1 and R1 on the controller go to the next one
        if ((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_NavEnableGamepad) && !g.NavWindowingTarget && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && !g.ActiveId) {
            int d = ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) - ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false); if (d) go = (at + d + n) % n;
        }
        for (int i = 0; i < n; i++) if (ImGui::BeginTabItem(TABS[i]->name, nullptr, i == go ? ImGuiTabItemFlags_SetSelected : 0)) {
            if (i == go) { go = -1; if (at != i) { ImGuiTabBar *b = ImGui::GetCurrentTabBar(); ImGuiTabItem *t = ImGui::TabBarGetCurrentTab(b); ImGui::FocusWindow(g.CurrentWindow); ImGui::SetNavID(t->ID, ImGuiNavLayer_Main, g.CurrentFocusScopeId, ImGui::WindowRectAbsToRel(g.CurrentWindow, ImRect(b->BarRect.Min.x + t->Offset, b->BarRect.Min.y, b->BarRect.Min.x + t->Offset + t->Width, b->BarRect.Max.y))); ImGui::SetNavCursorVisible(true); } }
            at = i; ImGui::Spacing(); TABS[i]->draw(); ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

// ---- drawing ----
static bool init(IDXGISwapChain *sc)
{
    DXGI_SWAP_CHAIN_DESC d; if (FAILED(sc->GetDesc(&d)) || !d.OutputWindow || !IsWindowVisible(d.OutputWindow)) return false;
    if (FAILED(sc->GetDevice(__uuidof(ID3D11Device), (void **)&s_dev)) || !s_dev) { s_failed = true; put("! overlay: this is not a Direct3D 11 swap chain"); return false; }
    s_dev->GetImmediateContext(&s_ctx); g_game_hwnd = d.OutputWindow; s_bh = d.BufferDesc.Height ? d.BufferDesc.Height : 1080;
    IMGUI_CHECKVERSION(); ImGui::CreateContext(); ImGuiIO &io = ImGui::GetIO(); s_ini = narrow(g_home + L"\\imgui.ini"); io.IniFilename = s_ini.c_str(); io.ConfigWindowsMoveFromTitleBarOnly = true; io.ConfigDebugHighlightIdConflicts = false; /* a message for programmers */ io.ConfigFlags |= ImGuiConfigFlags_NoMouseCursorChange | ImGuiConfigFlags_NavEnableGamepad;
    apply_look(); ImGui_ImplWin32_Init(g_game_hwnd); ImGui_ImplDX11_Init(s_dev, s_ctx); DragAcceptFiles(g_game_hwnd, TRUE);
    s_oldproc = (WNDPROC)SetWindowLongPtrW(g_game_hwnd, GWLP_WNDPROC, (LONG_PTR)wndproc); s_toast_until = g_set.toast ? GetTickCount() + (DWORD)(g_set.toast_seconds * 1000) : 0;
    put("threads: %d stops skipped while starting", freeze_skipped()); put("overlay ready: %ux%u, format %d, %u buffer(s), scale %.2f", d.BufferDesc.Width, d.BufferDesc.Height, (int)d.BufferDesc.Format, d.BufferCount, s_scale); return s_init = true;
}
// The game's screen is sRGB: it would brighten ImGui's colours a second time and wash them out.
// Drawn through a plain view of the same buffer where possible, otherwise the colours are converted first.
static bool make_target(ID3D11Texture2D *bb, ID3D11RenderTargetView **rt)
{
    static int way; D3D11_TEXTURE2D_DESC t; bb->GetDesc(&t); DXGI_FORMAT plain = t.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_UNORM : t.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM : DXGI_FORMAT_UNKNOWN;
    if (plain && way != 2) {
        D3D11_RENDER_TARGET_VIEW_DESC d = {}; d.Format = plain; d.ViewDimension = t.SampleDesc.Count > 1 ? D3D11_RTV_DIMENSION_TEXTURE2DMS : D3D11_RTV_DIMENSION_TEXTURE2D; bool ok = SUCCEEDED(s_dev->CreateRenderTargetView(bb, &d, rt)) && *rt;
        if (!way) put("overlay: sRGB screen, %s", ok ? "drawn through a plain view" : "colours converted");
        way = ok ? 1 : 2; if (ok) return true;
    }
    if (plain) {
        static BYTE lin[256]; if (!lin[255]) for (int i = 0; i < 256; i++) { float c = i / 255.0f; lin[i] = (BYTE)((c <= .04045f ? c / 12.92f : powf((c + .055f) / 1.055f, 2.4f)) * 255 + .5f); }
        for (ImDrawList *l : ImGui::GetDrawData()->CmdLists) for (ImDrawVert &v : l->VtxBuffer) { BYTE *c = (BYTE *)&v.col; for (int k = 0; k < 3; k++) c[k] = lin[c[k]]; }
    }
    return SUCCEEDED(s_dev->CreateRenderTargetView(bb, NULL, rt)) && *rt;
}
// While textures swap, the game shows boxes where they go. The last picture from before is kept and
// put over the game's until live.cpp says they are in. Cipher's window is drawn on top as usual.
static void hold_picture(IDXGISwapChain *sc)
{
    static ID3D11Texture2D *kept; static DWORD since; LONG h = g_hold;
    if (h == HOLD_NO) { if (kept) { kept->Release(); kept = nullptr; } return; }
    ID3D11Texture2D *bb = nullptr; if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb))) return;
    D3D11_TEXTURE2D_DESC d, k; bb->GetDesc(&d);
    if (h == HOLD_ASKED) {
        if (kept) { kept->Release(); kept = nullptr; }
        d.BindFlags = d.CPUAccessFlags = d.MiscFlags = 0; d.Usage = D3D11_USAGE_DEFAULT;
        if (SUCCEEDED(s_dev->CreateTexture2D(&d, NULL, &kept)) && kept) { s_ctx->CopyResource(kept, bb); since = GetTickCount(); InterlockedCompareExchange(&g_hold, HOLD_ON, HOLD_ASKED); }
    } else if (kept) {
        kept->GetDesc(&k); if (k.Width != d.Width || k.Height != d.Height || GetTickCount() - since > 5000) g_hold = HOLD_NO; else s_ctx->CopyResource(bb, kept);
    }
    bb->Release();
}
// In Metal Gear Online's editor the avatar doesn't pop up, it appears softly. Here the last picture without it, which is the same in every other way, is
// kept and laid over the part of the screen where it stands, and fades away
static ID3D11Texture2D *s_soft; static ID3D11ShaderResourceView *s_soft_view; static ID3D11BlendState *s_soft_mix; static float s_soft_now; static bool s_soft_all; // all of the screen, when it doesn't change otherwise
static void soft_mix(const ImDrawList *, const ImDrawCmd *c) { const float k = s_soft_now * (float)(intptr_t)c->UserCallbackData / 32, f[4] = { k, k, k, k }; s_ctx->OMSetBlendState(s_soft_mix, f, 0xffffffff); }
static void soft_drop() { if (s_soft_view) s_soft_view->Release(); if (s_soft) s_soft->Release(); s_soft_view = nullptr; s_soft = nullptr; }
static bool soft_keep(IDXGISwapChain *sc) // whether there is something to draw
{
    static int STILL = 120, FADE = 450; static DWORD since; static bool kept; static int said; const int seen = gear_seen(); s_soft_now = 0; if (seen < 0) { if (s_soft) soft_drop(); kept = false; since = 0; return false; }
    if (seen) { if (!kept) return false; const DWORD now = GetTickCount(); if (!since) { since = now | 1; STILL = seen >= 2 ? 20 : 120; FADE = seen >= 2 ? 330 : 450; s_soft_all = seen == 3; if (said++ < 10) put("editor: the avatar appears"); } const int t = (int)(now - since); if (t > STILL + FADE) { kept = false; since = 0; return false; } s_soft_now = t < STILL ? 1 : 1 - (t - STILL) / (float)FADE; s_soft_now = s_soft_now * s_soft_now * (3 - 2 * s_soft_now); return true; }
    since = 0; ID3D11Texture2D *bb = nullptr; if (FAILED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb))) return false; D3D11_TEXTURE2D_DESC d, k = {}; bb->GetDesc(&d); if (s_soft) s_soft->GetDesc(&k);
    if (d.SampleDesc.Count == 1 && (!s_soft || k.Width != d.Width || k.Height != d.Height)) {
        soft_drop(); const DXGI_FORMAT f = d.Format; const bool r = f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, b = f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; d.CPUAccessFlags = d.MiscFlags = 0; d.Usage = D3D11_USAGE_DEFAULT; d.MipLevels = 1; if (r) d.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS; if (b) d.Format = DXGI_FORMAT_B8G8R8A8_TYPELESS;
        D3D11_SHADER_RESOURCE_VIEW_DESC v = {}; v.Format = r ? DXGI_FORMAT_R8G8B8A8_UNORM : b ? DXGI_FORMAT_B8G8R8A8_UNORM : f; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
        if (!s_soft_mix) { D3D11_BLEND_DESC m = {}; auto &t = m.RenderTarget[0]; t.BlendEnable = TRUE; t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_BLEND_FACTOR; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_BLEND_FACTOR; t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = 7; if (FAILED(s_dev->CreateBlendState(&m, &s_soft_mix))) s_soft_mix = nullptr; }
        if (!s_soft_mix || FAILED(s_dev->CreateTexture2D(&d, NULL, &s_soft)) || FAILED(s_dev->CreateShaderResourceView(s_soft, &v, &s_soft_view))) { soft_drop(); if (said++ < 3) put("! editor: the avatar can't appear softly (format %d)", (int)f); } }
    kept = s_soft && s_soft_view; if (kept) s_ctx->CopyResource(s_soft, bb); bb->Release(); return false;
}
static void soft_draw()
{
    const ImVec2 s = ImGui::GetIO().DisplaySize; ImDrawList *l = ImGui::GetBackgroundDrawList(); auto part = [&](float from, float to, int k) { l->AddCallback(soft_mix, (void *)(intptr_t)k); l->AddImage((ImTextureID)(intptr_t)s_soft_view, ImVec2(floorf(s.x * from), 0), ImVec2(floorf(s.x * to), s.y), ImVec2(floorf(s.x * from) / s.x, 0), ImVec2(floorf(s.x * to) / s.x, 1)); };
    if (s_soft_all) part(0, 1, 32); else { enum { N = 31 }; const float a = .24f, b = .40f; for (int i = 0; i < N; i++) part(a + (b - a) * i / N, a + (b - a) * (i + 1) / N, i + 1); part(b, 1, 32); } l->AddCallback(ImDrawCallback_ResetRenderState, nullptr); // the lists on the left aren't touched, and there is no edge
}
static void render(IDXGISwapChain *sc)
{
    static thread_local bool inside; if (inside || s_failed) return;
    if (!s_init && !init(sc)) return;
    DXGI_SWAP_CHAIN_DESC d; if (FAILED(sc->GetDesc(&d)) || d.OutputWindow != g_game_hwnd) return;
    { static DWORD at, n; DWORD now = GetTickCount(); n++; if (now - at >= 1000) { s_fps = at ? n * 1000 / (now - at) : 0; at = now; n = 0; } }
    inside = true; pad_poll(); pad_hold(); live_frame(s_dev, s_ctx); hold_picture(sc); const bool soft = soft_keep(sc);
    if (soft || s_visible || GetTickCount() < s_toast_until || s_wheel == 2 || cam_hinted() || pose_hinted() || ping_hinted() || edit_hinted() || sortie_hinted()) {
        if (d.BufferDesc.Height && d.BufferDesc.Height != s_bh) { s_bh = d.BufferDesc.Height; s_restyle = true; }
        if (s_restyle) { s_restyle = false; ImGui_ImplDX11_InvalidateDeviceObjects(); apply_look(); }
        { int &f = ImGui::GetIO().ConfigFlags; if (s_pad_capture || s_away) f &= ~ImGuiConfigFlags_NavEnableGamepad; else f |= ImGuiConfigFlags_NavEnableGamepad; if (s_away) f |= ImGuiConfigFlags_NoMouse; else f &= ~ImGuiConfigFlags_NoMouse; }
        ImGui_ImplDX11_NewFrame();
        {
            std::lock_guard<std::recursive_mutex> lk(s_in); ImGuiIO &io = ImGui::GetIO(); ImGuiContext &g = *ImGui::GetCurrentContext(); bool opened = s_opened; s_opened = false;
            if (opened) { // nothing from the last time is left
                io.ClearEventsQueue(); io.ClearInputKeys(); io.ClearInputMouse();
                put("overlay: opened, %lu frames per second, %d controller(s), window %s, messages go to %s first", s_fps, s_pads, GetForegroundWindow() == g_game_hwnd ? "in front" : "not in front", (WNDPROC)GetWindowLongPtrW(g_game_hwnd, GWLP_WNDPROC) == wndproc ? "Cipher" : "another mod");
            }
            ImGui_ImplWin32_NewFrame(); io.DeltaTime = !(io.DeltaTime > .00001f) ? .00001f : std::min(io.DeltaTime, .5f); // the clock can jump, and must not take the window with it
            pad_feed(); if (s_visible && !s_away) mouse_check(opened);
            bool late = g.InputEventsQueue.Size > 60; if (late) { static bool said; if (!said) { said = true; put("overlay: input came in faster than it was used, catching up"); } }
            io.ConfigInputTrickleEventQueue = !late; ImGui::NewFrame(); if (s_visible && !s_away && (opened || !g.NavWindow)) ImGui::SetNextWindowFocus();
            if (s_leaving) { s_leaving = false; if (s_away) { ImGui::ClosePopupsExceptModals(); ImGui::ClearActiveID(); ImGui::FocusWindow(nullptr); } }
        }
        if (soft) soft_draw(); draw_ui(); if (s_wheel == 2) wheel_draw(); if (cam_hinted()) cam_draw(); else if (pose_hinted()) pose_draw(); else if (ping_hinted()) ping_draw(); if (edit_hinted()) edit_draw(); else if (sortie_hinted()) sortie_draw();
        if (s_visible && !s_away && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) && !ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_AllowWhenBlockedByPopup)) leave();
        if (!s_visible && g_ui_open) { g_ui_open = s_away = false; ImGui::GetIO().MouseDrawCursor = false; } // closed with X
        ImGui::Render(); ID3D11Texture2D *bb = nullptr; ID3D11RenderTargetView *rt = nullptr;
        if (SUCCEEDED(sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb)) && make_target(bb, &rt)) {
            ID3D11RenderTargetView *old[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT] = {}; ID3D11DepthStencilView *ds = nullptr; s_ctx->OMGetRenderTargets(8, old, &ds);
            s_ctx->OMSetRenderTargets(1, &rt, NULL); ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData()); s_ctx->OMSetRenderTargets(8, old, ds);
            for (auto o : old) if (o) o->Release();
            if (ds) ds->Release();
        }
        if (rt) rt->Release();
        if (bb) bb->Release();
    }
    inside = false;
}
static HRESULT STDMETHODCALLTYPE h_Present(IDXGISwapChain *sc, UINT sync, UINT flags) { g_shown = true; if (!(flags & DXGI_PRESENT_TEST)) { player_pulse(); render(sc); } return o_Present(sc, sync, flags); }

static bool hook_table(IDXGISwapChain *sc)
{
    void **vt = *(void ***)sc; DWORD old; if (vt[8] == (void *)h_Present) return true;
    o_Present = (Present_t)vt[8]; // stored first: the game may call the hook the moment it is in place
    if (!VirtualProtect(&vt[8], sizeof(void *), PAGE_READWRITE, &old)) return false;
    vt[8] = (void *)h_Present; VirtualProtect(&vt[8], sizeof(void *), old, &old); return true;
}
static DWORD WINAPI input_thread(void *) { input_install(); return 0; }
// The game shows each frame with a command object, whose function is in a table. That entry goes through
// here, so the game's own swap chain is there to be used on the first frame. Nothing runs before that:
// while the game starts, other mods are busy with Direct3D too.
typedef uint64_t (*ShowFn)(uint8_t *); static ShowFn o_show;
static uint64_t h_show(uint8_t *cmd)
{
    static bool done; if (!done) {
        uint8_t *a = *(uint8_t **)(cmd + 8), *b = a ? *(uint8_t **)a : nullptr, *c = b ? *(uint8_t **)(b + 0x20) : nullptr; IDXGISwapChain *sc = c ? *(IDXGISwapChain **)(c + 0x18) : nullptr;
        if (sc) { done = true; put(hook_table(sc) ? "overlay: Present hooked, on the game's first frame" : "! overlay: could not hook Present, no window"); if (HANDLE t = CreateThread(NULL, 0, input_thread, NULL, 0, NULL)) CloseHandle(t); }
    }
    return o_show(cmd);
}
static const uint8_t SIG_SHOW[] = { 0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x10,0x8b,0x10,0x48,0x8b,0x41,0x08,0x48,0x8b,0x18,0x48,0x8b,0x4b,0x20,0x48,0x85,0xc9,0x74,0x1b,0xe8 };
static bool hook_show(uint8_t *base)
{
    uint8_t *f = nullptr; if (scan_one(base, SIG_SHOW, sizeof SIG_SHOW, &f) != 1) return false;
    void **at = nullptr; int n = 0; IMAGE_NT_HEADERS64 *nt = (IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew); IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) if (!(s->Characteristics & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_DISCARDABLE)) && s->Characteristics & IMAGE_SCN_MEM_READ)
        for (void **p = (void **)(base + s->VirtualAddress), **e = p + s->Misc.VirtualSize / 8; p < e; p++) if (*p == f) { at = p; n++; }
    DWORD old; if (n != 1) return false;
    o_show = (ShowFn)f; if (!VirtualProtect(at, 8, PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(at, (void *)h_show); VirtualProtect(at, 8, old, &old); return true;
}

// Only if the above is not found: a throwaway swap chain shows where the functions are.
static DWORD WINAPI start_thread(void *)
{
    HMODULE m = LoadLibraryW(L"d3d11.dll"); auto create = m ? (PFN_D3D11_CREATE_DEVICE_AND_SWAP_CHAIN)(void *)GetProcAddress(m, "D3D11CreateDeviceAndSwapChain") : nullptr;
    WNDCLASSEXW wc = {}; wc.cbSize = sizeof wc; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(NULL); wc.lpszClassName = L"CipherDummy"; RegisterClassExW(&wc);
    HWND w = CreateWindowExW(0, wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, wc.hInstance, NULL);
    DXGI_SWAP_CHAIN_DESC d = {}; d.BufferCount = 1; d.BufferDesc.Width = d.BufferDesc.Height = 64; d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; d.OutputWindow = w; d.SampleDesc.Count = 1; d.Windowed = TRUE;
    IDXGISwapChain *sc = nullptr; ID3D11Device *dev = nullptr; HRESULT r = create ? create(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, NULL, 0, D3D11_SDK_VERSION, &d, &sc, &dev, NULL, NULL) : E_FAIL;
    if (SUCCEEDED(r) && sc) {
        put(hook_table(sc) ? "overlay: Present hooked" : "! overlay: could not hook Present, no window");
        sc->Release(); dev->Release();
    } else put("! overlay: test swap chain failed (%08lx), no window", (unsigned long)r);
    DestroyWindow(w); UnregisterClassW(wc.lpszClassName, wc.hInstance); input_install(); return 0;
}
void overlay_start(uint8_t *base) { if (hook_show(base)) { put("overlay: waiting for the first frame"); return; } HANDLE t = CreateThread(NULL, 0, start_thread, NULL, 0, NULL); if (t) CloseHandle(t); }
