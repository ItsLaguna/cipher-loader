// Keeps mouse, keyboard and controller input from the game while the window is open and highlighted (g_ui_open).
//  - The game reads mouse and keyboard as raw input (GetRawInputData) and moves the cursor back to
//    the middle: those entries in its import table are swapped (data only).
//  - Controllers come through XInput (import table) or DirectInput (device vtable).
// The game still hears about keys being let go, so nothing it had held stays stuck.
#include "common.h"
#include <map>
#include <array>
#include <xinput.h>
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>
volatile bool g_ui_open, g_pad_hold, g_pad_wheel, g_key_wheel; volatile WORD g_radio_hide;
static bool keys_off() { return (g_ui_open && g_set.block_input) || g_cam_on || g_typing; }
static bool posing() { return pose_on() || pose_asked(); } // a gesture is held: no weapon in the hands, and the keys are for the gesture. Esc and Tab still work
static bool pad_off() { return keys_off() || g_pad_hold; }
static BOOL (WINAPI *o_SetCursorPos)(int, int);
static BOOL (WINAPI *o_GetCursorPos)(POINT *);
static UINT (WINAPI *o_GetRawInputData)(HRAWINPUT, UINT, void *, UINT *, UINT);
static DWORD (WINAPI *o_XInputGetState)(DWORD, XINPUT_STATE *);
static POINT s_cur; // where the game believes the cursor is while the window is open

static BOOL WINAPI h_SetCursorPos(int x, int y)
{
    if (g_ui_open || g_cam_on) { s_cur.x = x; s_cur.y = y; return TRUE; }
    return o_SetCursorPos(x, y);
}
static BOOL WINAPI h_GetCursorPos(POINT *p)
{
    if ((g_ui_open || g_cam_on) && p) { *p = s_cur; return TRUE; } // no movement, or the camera would keep turning
    return o_GetCursorPos(p);
}
static UINT WINAPI h_GetRawInputData(HRAWINPUT h, UINT cmd, void *data, UINT *size, UINT hdr)
{
    UINT r = o_GetRawInputData(h, cmd, data, size, hdr);
    if (cmd != RID_INPUT || !data || r == (UINT)-1) return r;
    RAWINPUT *i = (RAWINPUT *)data;
    if (!keys_off()) {
        const bool wheel = g_key_wheel, held = posing(); if (!wheel && !held) return r;
        if (i->header.dwType == RIM_TYPEMOUSE) { RAWMOUSE &m = i->data.mouse; if (wheel) { if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) wheel_mouse(m.lLastX, m.lLastY); m.usFlags = 0; m.lLastX = m.lLastY = 0; } m.usButtonData = 0; m.usButtonFlags &= RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP; }
        else if (held && i->header.dwType == RIM_TYPEKEYBOARD && !(i->data.keyboard.Flags & RI_KEY_BREAK) && i->data.keyboard.VKey != VK_ESCAPE && i->data.keyboard.VKey != VK_TAB) { i->data.keyboard.Flags |= RI_KEY_BREAK; i->data.keyboard.Message = WM_KEYUP; }
        return r;
    }
    if (i->header.dwType == RIM_TYPEMOUSE) {
        RAWMOUSE &m = i->data.mouse; if (g_cam_on && !g_ui_open) { bool rel = !(m.usFlags & MOUSE_MOVE_ABSOLUTE); int wheel = m.usButtonFlags & RI_MOUSE_WHEEL ? (SHORT)m.usButtonData : 0; if ((rel && (m.lLastX || m.lLastY)) || wheel) cam_mouse(rel ? m.lLastX : 0, rel ? m.lLastY : 0, wheel); }
        m.usFlags = 0; m.lLastX = m.lLastY = 0; m.usButtonData = 0;
        m.usButtonFlags &= RI_MOUSE_LEFT_BUTTON_UP | RI_MOUSE_RIGHT_BUTTON_UP | RI_MOUSE_MIDDLE_BUTTON_UP | RI_MOUSE_BUTTON_4_UP | RI_MOUSE_BUTTON_5_UP;
    } else if (i->header.dwType == RIM_TYPEKEYBOARD && !(i->data.keyboard.Flags & RI_KEY_BREAK)) {
        i->data.keyboard.Flags |= RI_KEY_BREAK; i->data.keyboard.Message = WM_KEYUP; // a key going down is told as let go
    }
    return r;
}
static void wheel_only(XINPUT_GAMEPAD &g) { const int w = g_set.pad_wheel; g.wButtons &= ~((w & ~(PAD_LT | PAD_RT)) | XINPUT_GAMEPAD_B); if (w & PAD_LT) g.bLeftTrigger = 0; if (w & PAD_RT) g.bRightTrigger = 0; g.sThumbRX = g.sThumbRY = 0; }
static DWORD WINAPI h_XInputGetState(DWORD i, XINPUT_STATE *s)
{
    enum { FACE = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y }; static WORD hidden[4];
    DWORD r = o_XInputGetState(i, s);
    if (pad_off() && !r && s) s->Gamepad = {};
    else if (!r && s && (pose_on() || (g_pad_wheel && pose_asked()))) { hidden[i & 3] = FACE; s->Gamepad.wButtons &= ~FACE; s->Gamepad.bLeftTrigger = s->Gamepad.bRightTrigger = 0; s->Gamepad.wButtons &= ~(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER); if (g_pad_wheel) wheel_only(s->Gamepad); } // no weapon in the hands
    else if (g_pad_wheel && !r && s) wheel_only(s->Gamepad);
    else if (!r && s && hidden[i & 3]) { if (!pose_ending()) hidden[i & 3] &= s->Gamepad.wButtons; s->Gamepad.wButtons &= ~hidden[i & 3]; } // until they are let go: B ends a gesture here, and is for reloading in the game, which would cut its end short
    if (!r && s && !pad_off()) s->Gamepad.wButtons &= ~g_radio_hide;
    return r;
}
void input_ui_opened() { if (o_GetCursorPos) o_GetCursorPos(&s_cur); }

static void *iat_swap(const char *dll, const char *fn, int ordinal, void *hook)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL); IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    DWORD at = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress; if (!at) return NULL;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + at); d->Name; d++) {
        if (lstrcmpiA((char *)(base + d->Name), dll) || !d->OriginalFirstThunk) continue;
        IMAGE_THUNK_DATA *names = (IMAGE_THUNK_DATA *)(base + d->OriginalFirstThunk), *iat = (IMAGE_THUNK_DATA *)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; names++, iat++) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal) ? (int)IMAGE_ORDINAL(names->u1.Ordinal) != ordinal : !fn || strcmp((char *)((IMAGE_IMPORT_BY_NAME *)(base + names->u1.AddressOfData))->Name, fn)) continue;
            DWORD old; void *orig = (void *)iat->u1.Function; // may already be another mod's hook: we chain to it
            if (!VirtualProtect(&iat->u1.Function, sizeof(void *), PAGE_READWRITE, &old)) return NULL;
            iat->u1.Function = (uintptr_t)hook; VirtualProtect(&iat->u1.Function, sizeof(void *), old, &old); return orig;
        }
    }
    return NULL;
}
// The original is stored first: the game may call the hook the moment it is in place.
#define SWAP(dll, name, ord, var, fn) (var = (decltype(var))GetProcAddress(GetModuleHandleA(dll), name), iat_swap(dll, name, ord, (void *)fn))

// ---- DirectInput --------------------------------------------------------------
typedef HRESULT (WINAPI *GetDeviceState_t)(void *self, DWORD cb, void *data);
typedef HRESULT (WINAPI *GetDeviceData_t)(void *self, DWORD cb, DIDEVICEOBJECTDATA *od, DWORD *inout, DWORD flags);
static GetDeviceState_t o_GDS_A, o_GDS_W;
static GetDeviceData_t o_GDD_A, o_GDD_W;

// Keyboard = 256 bytes, mouse = DIMOUSESTATE(16) / DIMOUSESTATE2(20).
static bool kbd_or_mouse(DWORD cb) { return cb == 256 || cb == 16 || cb == 20; }

// Controllers (DIJOYSTATE = 80 bytes, DIJOYSTATE2 = 272): zeroing would read as
// a stick pushed to one side, so report every axis at the centre of its range.
static bool is_joy(DWORD cb) { return cb == 80 || cb == 272; }
static std::mutex s_joy_mtx;
static std::map<void *, std::array<LONG, 8>> s_center; // device -> X Y Z Rx Ry Rz Slider0 Slider1
typedef HRESULT (WINAPI *GetProperty_t)(void *self, const GUID *prop, DIPROPHEADER *ph);

static const std::array<LONG, 8> &centers(void *self, const LONG *now)
{
    std::lock_guard<std::mutex> lk(s_joy_mtx);
    auto it = s_center.find(self);
    if (it != s_center.end()) return it->second;
    std::array<LONG, 8> c;
    GetProperty_t gp = (GetProperty_t)(*(void ***)self)[5];
    for (int i = 0; i < 8; i++) {
        DIPROPRANGE r = {};
        r.diph.dwSize = sizeof r;
        r.diph.dwHeaderSize = sizeof r.diph;
        r.diph.dwObj = i * 4; // DIJOFS_X .. DIJOFS_SLIDER(1)
        r.diph.dwHow = DIPH_BYOFFSET;
        if (SUCCEEDED(gp(self, (const GUID *)4 /* DIPROP_RANGE */, &r.diph))) c[i] = (LONG)(((long long)r.lMin + r.lMax) / 2);
        else c[i] = now[i]; // axis not present: leave as is
    }
    put("input: controller %p axis centres %ld %ld %ld %ld %ld %ld", self, c[0], c[1], c[2], c[3], c[4], c[5]);
    return s_center.emplace(self, c).first->second;
}

static void neutral_joy(void *self, DWORD cb, void *data)
{
    LONG *l = (LONG *)data;
    auto &c = centers(self, l);
    for (int i = 0; i < 8; i++) l[i] = c[i];
    DWORD *pov = (DWORD *)(l + 8);
    for (int i = 0; i < 4; i++) pov[i] = 0xffffffffu;   // POV centred
    BYTE *btn = (BYTE *)(pov + 4);
    memset(btn, 0, cb == 80 ? 32 : 128);
    if (cb == 272) memset(btn + 128, 0, 272 - 176);     // velocity/acceleration/force: 0
}

static HRESULT gds(GetDeviceState_t o, void *self, DWORD cb, void *data)
{
    HRESULT hr = o(self, cb, data);
    if (SUCCEEDED(hr) && data) { if (is_joy(cb) && (pad_off() || g_pad_wheel)) neutral_joy(self, cb, data); else if (kbd_or_mouse(cb) && keys_off()) memset(data, 0, cb); }
    return hr;
}
static HRESULT WINAPI h_GDS_A(void *s, DWORD cb, void *d) { return gds(o_GDS_A, s, cb, d); }
static HRESULT WINAPI h_GDS_W(void *s, DWORD cb, void *d) { return gds(o_GDS_W, s, cb, d); }

static HRESULT gdd(GetDeviceData_t o, void *self, DWORD cb, DIDEVICEOBJECTDATA *od, DWORD *inout, DWORD fl)
{
    HRESULT hr = o(self, cb, od, inout, fl);
    if (SUCCEEDED(hr) && inout && keys_off()) *inout = 0; // drained, but the game sees nothing
    return hr;
}
static HRESULT WINAPI h_GDD_A(void *s, DWORD cb, DIDEVICEOBJECTDATA *od, DWORD *io, DWORD f) { return gdd(o_GDD_A, s, cb, od, io, f); }
static HRESULT WINAPI h_GDD_W(void *s, DWORD cb, DIDEVICEOBJECTDATA *od, DWORD *io, DWORD f) { return gdd(o_GDD_W, s, cb, od, io, f); }

static void vswap(void **vt, int i, void *hook, void **orig)
{
    DWORD old;
    VirtualProtect(&vt[i], sizeof(void *), PAGE_READWRITE, &old);
    *orig = vt[i];
    vt[i] = hook;
    VirtualProtect(&vt[i], sizeof(void *), old, &old);
}

typedef HRESULT (WINAPI *DI8Create_t)(HINSTANCE, DWORD, REFIID, void **, IUnknown *);

static void hook_dinput()
{
    HMODULE m = GetModuleHandleA("dinput8.dll");
    DI8Create_t create = m ? (DI8Create_t)GetProcAddress(m, "DirectInput8Create") : NULL;
    if (!create) { put("input: dinput8 not loaded"); return; }

    IDirectInput8A *dia = NULL;
    if (SUCCEEDED(create(GetModuleHandleA(NULL), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void **)&dia, NULL)) && dia) {
        IDirectInputDevice8A *dev = NULL;
        if (SUCCEEDED(dia->CreateDevice(GUID_SysKeyboard, &dev, NULL)) && dev) {
            void **vt = *(void ***)dev;
            vswap(vt, 9, (void *)h_GDS_A, (void **)&o_GDS_A);
            vswap(vt, 10, (void *)h_GDD_A, (void **)&o_GDD_A);
            dev->Release();
        }
        dia->Release();
    }
    IDirectInput8W *diw = NULL;
    if (SUCCEEDED(create(GetModuleHandleA(NULL), DIRECTINPUT_VERSION, IID_IDirectInput8W, (void **)&diw, NULL)) && diw) {
        IDirectInputDevice8W *dev = NULL;
        if (SUCCEEDED(diw->CreateDevice(GUID_SysKeyboard, &dev, NULL)) && dev) {
            void **vt = *(void ***)dev;
            if (vt[9] != (void *)h_GDS_A) { // same table as A on some builds: don't hook twice
                vswap(vt, 9, (void *)h_GDS_W, (void **)&o_GDS_W);
                vswap(vt, 10, (void *)h_GDD_W, (void **)&o_GDD_W);
            }
            dev->Release();
        }
        diw->Release();
    }
    put("input: DirectInput hooks %s", o_GDS_A ? "installed" : "NOT installed");
}

void input_install()
{
    void *a = SWAP("USER32.dll", "SetCursorPos", -1, o_SetCursorPos, h_SetCursorPos), *b = SWAP("USER32.dll", "GetCursorPos", -1, o_GetCursorPos, h_GetCursorPos),
         *c = SWAP("USER32.dll", "GetRawInputData", -1, o_GetRawInputData, h_GetRawInputData), *x = SWAP("XINPUT1_3.dll", "XInputGetState", 2, o_XInputGetState, h_XInputGetState);
    put("input: cursor %s, raw input %s, XInput %s", a && b ? "ok" : "missing", c ? "ok" : "missing", x ? "ok" : "missing");
    hook_dinput();
}
