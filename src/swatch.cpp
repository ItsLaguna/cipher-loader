// The small pictures of the colours of the avatar's gear, for the window. Metal Gear Online has one for each in its own menu. If it is not to be
// found, the texture of the colour itself does. The signs of its three classes come the same way. All of them are read once, on a thread, when they are first needed.
#include "common.h"
#include "ftex.h"
#include <d3d11.h>
static uint64_t (*s_hash)(const char *); static volatile LONG s_started, s_ready; typedef std::map<uint64_t, std::vector<uint8_t>> Pics;
namespace { struct Swatch { std::string id; std::vector<uint8_t> px; int w = 0, h = 0, format = 0; ID3D11ShaderResourceView *view = nullptr; bool tried = false; }; } static std::vector<Swatch> s_all; // up to s_ready, the thread is done with them
static bool take(Swatch &s, const Pics &got, uint64_t name, int least = 32) // one of its smaller sizes is enough
{
    const uint64_t path = name & 0x7ffffffffffffull; const auto b = got.find(name); FtexInfo t; if (b == got.end() || !ftex_info(b->second.data(), b->second.size(), &t) || t.format > 4 || t.cube || t.depth > 1) return false;
    for (int m = t.mips; m--;) {
        const int w = std::max(1, t.width >> m), h = std::max(1, t.height >> m), p = ftex_part(b->second.data(), m); if (w < least || h < least || p > 6) continue; const auto f = p ? got.find(path | g_tex_type[p] << 51) : b; if (f == got.end()) continue;
        uint32_t n = 0; uint8_t *d = ftex_mip(b->second.data(), b->second.size(), m, f->second.data(), f->second.size(), &n); const uint32_t block = t.format < 2 ? 1 : 4, need = (w + block - 1) / block * (t.format == 0 ? 4 : t.format == 1 ? 1 : t.format == 2 ? 8 : 16) * ((h + block - 1) / block);
        if (d && n >= need && !(w % block) && !(h % block)) { s.px.assign(d, d + need); s.w = w; s.h = h; s.format = t.format; free(d); return true; } free(d);
    }
    return false;
}
static bool is_sign(const std::string &id) { return !id.compare(0, 4, "cls_"); }
static std::vector<uint8_t> plain(const Swatch &s) // its pixels, blue first
{
    std::vector<uint8_t> o((size_t)s.w * s.h * 4); const uint8_t *p = s.px.data(); if (s.format == 0) { memcpy(o.data(), p, o.size()); return o; } if (s.format == 1) { for (size_t i = 0; i < o.size() / 4; i++) memset(&o[i * 4], p[i], 4); return o; }
    for (int y = 0; y < s.h; y += 4) for (int x = 0; x < s.w; x += 4, p += s.format == 2 ? 8 : 16) {
        uint8_t al[16]; memset(al, 255, 16); const uint8_t *c = s.format == 2 ? p : p + 8; if (s.format == 3) for (int i = 0; i < 16; i++) al[i] = (p[i / 2] >> (i & 1) * 4 & 15) * 17;
        if (s.format == 4) { int t[8] = { p[0], p[1] }; for (int i = 2; i < 8; i++) t[i] = p[0] > p[1] ? ((8 - i) * p[0] + (i - 1) * p[1]) / 7 : i < 6 ? ((6 - i) * p[0] + (i - 1) * p[1]) / 5 : i == 6 ? 0 : 255; uint64_t b = 0; memcpy(&b, p + 2, 6); for (int i = 0; i < 16; i++) al[i] = (uint8_t)t[b >> i * 3 & 7]; }
        const int a = c[0] | c[1] << 8, b = c[2] | c[3] << 8; int k[4][3]; for (int j = 0; j < 2; j++) { const int v = j ? b : a; k[j][0] = (v & 31) * 255 / 31; k[j][1] = (v >> 5 & 63) * 255 / 63; k[j][2] = (v >> 11) * 255 / 31; } const bool four = s.format != 2 || a > b;
        for (int j = 0; j < 3; j++) { k[2][j] = four ? (2 * k[0][j] + k[1][j]) / 3 : (k[0][j] + k[1][j]) / 2; k[3][j] = four ? (k[0][j] + 2 * k[1][j]) / 3 : 0; }
        for (int i = 0; i < 16; i++) { const int n = c[4 + i / 4] >> (i & 3) * 2 & 3; uint8_t *q = &o[((size_t)(y + i / 4) * s.w + x + (i & 3)) * 4]; for (int j = 0; j < 3; j++) q[j] = (uint8_t)k[n][j]; q[3] = !four && n == 3 ? 0 : al[i]; }
    }
    return o;
}
static void whiten(Swatch &s) // the signs are light on a dark window. One without see-through parts, or a dark one, only gives its shape
{
    std::vector<uint8_t> o = plain(s); const size_t n = o.size() / 4; size_t clear = 0, seen = 0; uint64_t light = 0; auto grey = [&](size_t i) { return (o[i * 4] + o[i * 4 + 1] + o[i * 4 + 2]) / 3; };
    for (size_t i = 0; i < n; i++) { if (o[i * 4 + 3] < 128) clear++; else { seen++; light += grey(i); } } const bool solid = clear < n / 50, dark = !solid && seen && light / seen < 110;
    put("gear: the sign %s is %d x %d, kind %d, %u%% see-through, light %u", s.id.c_str(), s.w, s.h, s.format, (unsigned)(clear * 100 / n), (unsigned)(seen ? light / seen : 0));
    if (solid || dark) for (size_t i = 0; i < n; i++) { if (solid) o[i * 4 + 3] = (uint8_t)grey(i); o[i * 4] = o[i * 4 + 1] = o[i * 4 + 2] = 255; } if (clear == n) o.clear(); s.px.swap(o); s.format = 0;
}
static DWORD WINAPI read_thread(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); const DWORD t0 = GetTickCount(); int own = 0, other = 0;
    for (auto &s : s_all) {
        if (is_sign(s.id)) { const uint64_t name = s_hash(("/Assets/mgo/ui/texture/icons/hud_loadout" + s.id.substr(4) + "_alp.ftex").c_str()); Pics got; mgo_pictures({ name }, got, 0); if (got.empty()) for (uint64_t t : g_tex_type) { const uint64_t h = (name & 0x7ffffffffffffull) | t << 51; size_t n = 0; if (uint8_t *p = mgo_read(h, &n)) { got[h].assign(p, p + n); free(p); } } if (take(s, got, name, 64) || take(s, got, name)) whiten(s); else put("gear: there is no sign %s", s.id.c_str()); InterlockedIncrement(&s_ready); continue; }
        const bool camo = !s.id.compare(0, 6, "com_m0"); const uint64_t name = s_hash((camo ? "/Assets/tpp/ui/texture/Customize/color/ui_camo4_c" + s.id.substr(6) + "_lym.ftex" : "/Assets/mgo/ui/texture/EquipIcon/color/" + s.id + ".ftex").c_str()); Pics got; mgo_pictures({ name }, got, 0);
        if (!got.count(name)) for (uint64_t t : g_tex_type) { const uint64_t h = (name & 0x7ffffffffffffull) | t << 51; size_t n = 0; if (uint8_t *p = game_read(h, &n)) { got[h].assign(p, p + n); free(p); } else break; }
        if (take(s, got, name)) own++; else { got.clear(); if (const uint64_t w = gear_colour_texture(s.id, got)) other += take(s, got, w); }
        InterlockedIncrement(&s_ready);
    }
    put("gear: pictures of %u colours: %d of the menu, %d of the colour itself, %lu ms", (unsigned)s_all.size() - 3, own, other, GetTickCount() - t0); return 0;
}
void swatch_start(uint64_t (*hash)(const char *)) { s_hash = hash; }
void *swatch(ID3D11Device *dev, const std::string &id) // on the thread that draws. null: there is none, or not yet
{
    if (!s_hash || !dev) return nullptr;
    if (!InterlockedExchange(&s_started, 1)) { for (auto c : { "cls_inf", "cls_rec", "cls_tec" }) { s_all.emplace_back(); s_all.back().id = c; } for (auto &c : gear_all_colours()) { s_all.emplace_back(); s_all.back().id = c; } if (HANDLE t = CreateThread(0, 0, read_thread, 0, 0, 0)) CloseHandle(t); }
    const LONG n = s_ready; for (LONG i = 0; i < n; i++) if (Swatch &s = s_all[i]; s.id == id) {
        if (!s.tried && !s.px.empty()) {
            static const DXGI_FORMAT F[5] = { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC3_UNORM }; const uint32_t block = s.format < 2 ? 1 : 4; ID3D11Texture2D *t = nullptr;
            D3D11_TEXTURE2D_DESC d = {}; d.Width = s.w; d.Height = s.h; d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1; d.Format = F[s.format]; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; D3D11_SUBRESOURCE_DATA p = { s.px.data(), (s.w + block - 1) / block * (s.format == 0 ? 4 : s.format == 1 ? 1 : s.format == 2 ? 8 : 16), 0 };
            if (SUCCEEDED(dev->CreateTexture2D(&d, &p, &t)) && t) { if (FAILED(dev->CreateShaderResourceView(t, nullptr, &s.view))) s.view = nullptr; t->Release(); } s.px.clear();
        }
        s.tried = true; return s.view;
    }
    return nullptr;
}
