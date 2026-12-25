// Swaps textures the game has already loaded, in one of two ways. Either Cipher shows a texture of
// its own instead (instant), or the game loads it again (swap_one), which takes half a second. The engine can load a texture again into the same
// place, so whatever uses it shows the new one; the game does this itself in a few spots. It is
// done on the thread that runs the game's scripts, between two of them, never while drawing.
#include "common.h"
#include "scan.h"
#include "ftex.h"
#include <algorithm>
#include <d3d11.h>
#include <string>
volatile bool g_live_ok;
typedef int (*PcallFn)(void *, int, int, int); typedef uint32_t (*ReloadFn)(const uint64_t *); typedef int (*FindTexFn)(void *, uint64_t);
static PcallFn o_pcall; static ReloadFn s_reload; static FindTexFn s_find_tex; static uint8_t **s_manager; // -> texture manager
struct Loading { DWORD start, seen; };
static std::mutex s_mtx; static std::set<uint64_t> s_queue; static std::unordered_map<uint64_t, Loading> s_active; static LONG s_gen = -1; // s_active: being loaded by the game
static std::set<uint64_t> s_slow; // the ones the game has to load again itself
static volatile LONG s_busy, s_any; static volatile DWORD s_thread; static int s_done;
volatile LONG g_hold;
std::set<uint64_t> live_queue() { std::lock_guard<std::mutex> lk(s_mtx); auto q = s_queue; q.insert(s_slow.begin(), s_slow.end()); for (auto &a : s_active) q.insert(a.first); return q; }
void live_saw(uint64_t b) { if (!s_any) return; std::lock_guard<std::mutex> lk(s_mtx); auto i = s_active.find(b); if (i != s_active.end()) i->second.seen = GetTickCount(); }

static bool readable(const void *p, void *to, size_t n) { SIZE_T got = 0; return ReadProcessMemory(GetCurrentProcess(), p, to, n, &got) && got == n; }
static void swap_one(uint64_t base)
{
    uint8_t *m = *s_manager, *list = nullptr; int i = m ? s_find_tex(m, base) : -1; uint64_t path = 0;
    if (i < 0) { loaded_forget(base); return; } // not in memory any more: the next load gets the new one
    if (!readable(m + 8, &list, 8) || !readable(list + (size_t)i * 0x50 + 0x20, &path, 8) || (path & ((1ull << 50) - 1)) != base) { put("! live: texture %013llx is not where it should be, left alone", base); return; }
    { std::lock_guard<std::mutex> lk(s_mtx); DWORD now = GetTickCount(); s_active[base] = { now, now }; }
    loaded_forget(base); // what it loads from here on is new
    put("live: loading texture %013llx again (slot %d)", base, i); uint32_t r = s_reload(&path); s_done++;
    if (r == (uint32_t)-1) put("! live: the game could not load it");
}
// The quick way: Cipher makes the new texture itself and has it shown wherever the game shows the old
// one. It is complete from the first moment, so nothing flickers or waits, and it can have any size.
// The game keeps its own texture and never knows. Everything it draws with goes through the three
// functions below, whose slots in the context's table are swapped.
struct Shown { uint64_t base; int slot; ID3D11ShaderResourceView *game, *mine; }; // both held, so their addresses can't be reused
typedef std::vector<Shown> ShownList;
static const ShownList *volatile s_map; static ShownList s_shown; static std::mutex s_shown_mtx; // s_map: a copy of s_shown that never changes, or null
static std::vector<std::pair<DWORD, IUnknown *>> s_old; static std::vector<std::pair<DWORD, const ShownList *>> s_old_maps; // let go a while later, when nothing can be using them
static ID3D11Device *volatile s_dev; static void *volatile s_view_type; // s_view_type: the vtable of a real view, to recognise one
typedef void (STDMETHODCALLTYPE *SetViews)(ID3D11DeviceContext *, UINT, UINT, ID3D11ShaderResourceView *const *);
static SetViews o_set[2][3]; static const int SLOT[3] = { 8, 25, 67 }; // pixel, vertex and compute shaders
template <int C, int S> static void STDMETHODCALLTYPE h_set(ID3D11DeviceContext *c, UINT at, UINT n, ID3D11ShaderResourceView *const *v)
{
    const ShownList *m = s_map; ID3D11ShaderResourceView *w[128];
    if (m && v && n <= 128) for (UINT i = 0; i < n; i++) if (v[i]) for (auto &s : *m) if (s.game == v[i]) {
        memcpy(w, v, n * sizeof *w); for (UINT k = i; k < n; k++) for (auto &t : *m) if (w[k] == t.game) { w[k] = t.mine; break; }
        return o_set[C][S](c, at, n, w);
    }
    o_set[C][S](c, at, n, v);
}
template <int C> static bool hook_context(ID3D11DeviceContext *c)
{
    void **vt = *(void ***)c; void *const to[3] = { (void *)h_set<C, 0>, (void *)h_set<C, 1>, (void *)h_set<C, 2> }; DWORD old, tmp;
    if (C && vt[SLOT[0]] == (void *)h_set<0, 0>) return true; // the same table as the first
    for (int i = 0; i < 3; i++) {
        o_set[C][i] = (SetViews)vt[SLOT[i]]; if (!VirtualProtect(&vt[SLOT[i]], 8, PAGE_READWRITE, &old)) return false;
        InterlockedExchangePointer(&vt[SLOT[i]], to[i]); VirtualProtect(&vt[SLOT[i]], 8, old, &tmp);
    }
    return true;
}
static void publish() // s_shown_mtx held
{
    const ShownList *n = s_shown.empty() ? nullptr : new ShownList(s_shown); auto o = (const ShownList *)InterlockedExchangePointer((void *volatile *)&s_map, (void *)n); if (o) s_old_maps.push_back({ GetTickCount(), o });
}
static void let_go(IUnknown *u) { if (u) s_old.push_back({ GetTickCount(), u }); }
static bool peek(const void *p, void *to, size_t n) { if (IsBadReadPtr(p, n)) return false; memcpy(to, p, n); return true; } // quicker than readable
static const char *const GONE = "not in memory", *const LATER = "still loading", *const NOFILE = "no file for it any more";
static const char *game_view(uint64_t base, int i, uint64_t *path, ID3D11ShaderResourceView **v) // the one the game uses now. Not held. null when found
{
    uint8_t *m = *s_manager, *list = nullptr, *res = nullptr, *view = nullptr; uint32_t id = 0; void *type = nullptr;
    if (!m || i < 0 || !peek(m + 8, &list, 8) || !peek(list + (size_t)i * 0x50 + 0x20, path, 8) || (*path & ((1ull << 50) - 1)) != base) return GONE;
    if (!peek(list + (size_t)i * 0x50 + 0x10, &res, 8) || !res || !peek(res + 0x10, &view, 8) || !view || !peek(view + 4, &id, 4) || id >> 26 != 5 || !peek(view + 8, v, 8) || !*v || !peek(*v, &type, 8) || type != s_view_type) return LATER;
    return nullptr;
}
void live_frame(ID3D11Device *dev, ID3D11DeviceContext *ctx)
{
    static bool tried; static size_t turn; DWORD now = GetTickCount();
    if (!tried) {
        tried = true; if (!g_live_ok) return;
        D3D11_TEXTURE2D_DESC d = {}; d.Width = d.Height = d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; ID3D11Texture2D *t = nullptr; ID3D11ShaderResourceView *v = nullptr; ID3D11DeviceContext *def = nullptr; void *type = nullptr;
        if (SUCCEEDED(dev->CreateTexture2D(&d, nullptr, &t)) && t) { if (SUCCEEDED(dev->CreateShaderResourceView(t, nullptr, &v)) && v) { type = *(void **)v; v->Release(); } t->Release(); }
        bool ok = type && hook_context<0>(ctx); if (ok && SUCCEEDED(dev->CreateDeferredContext(0, &def)) && def) { ok = hook_context<1>(def); def->Release(); }
        put(ok ? "live: instant swapping ready" : "! live: instant swapping is not available"); if (ok) { s_view_type = type; s_dev = dev; }
    }
    std::lock_guard<std::mutex> lk(s_shown_mtx);
    while (!s_old.empty() && now - s_old[0].first > 2000) { s_old[0].second->Release(); s_old.erase(s_old.begin()); }
    while (!s_old_maps.empty() && now - s_old_maps[0].first > 2000) { delete s_old_maps[0].second; s_old_maps.erase(s_old_maps.begin()); }
    bool changed = false; // the game makes a new view when it loads or drops sizes. A few are looked at per frame
    for (int k = 0; k < 8 && !s_shown.empty(); k++) {
        Shown &s = s_shown[turn++ % s_shown.size()]; uint64_t path; ID3D11ShaderResourceView *v = nullptr; const char *why = game_view(s.base, s.slot, &path, &v);
        if (why == GONE || !tex_is_swapped(s.base)) { let_go(s.game); let_go(s.mine); tex_swapped(s.base, false); s = s_shown.back(); s_shown.pop_back(); changed = true; }
        else if (!why && v != s.game) { let_go(s.game); s.game = v; v->AddRef(); changed = true; }
    }
    if (changed) publish();
}
static ID3D11ShaderResourceView *make_view(uint64_t name, DXGI_FORMAT like, std::string *what, std::string *why) // a complete texture from the files the game would get now
{
    static const DXGI_FORMAT F[6][2] = { { DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB }, { DXGI_FORMAT_A8_UNORM, DXGI_FORMAT_A8_UNORM }, { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_BC1_UNORM_SRGB }, { DXGI_FORMAT_BC2_UNORM, DXGI_FORMAT_BC2_UNORM_SRGB }, { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_BC3_UNORM_SRGB }, { DXGI_FORMAT_BC5_UNORM, DXGI_FORMAT_BC5_UNORM } };
    size_t n[8] = {}; uint8_t *file[8] = {}; FtexInfo t; char b[200]; D3D11_SUBRESOURCE_DATA px[15] = {}; int mips = 0; ID3D11Texture2D *tex = nullptr; ID3D11ShaderResourceView *v = nullptr;
    if (!(file[0] = game_read(name | g_tex_type[0] << 51, &n[0]))) *why = NOFILE;
    else if (!ftex_info(file[0], n[0], &t)) *why = "its .ftex is not readable";
    else if (t.format > 5 || t.cube || t.depth > 1) { snprintf(b, sizeof b, "type %d, depth %d, cube %d", t.format, t.depth, t.cube); *why = b; }
    else {
        const uint32_t block = t.format < 2 ? 1 : 4, bytes = t.format == 0 ? 4 : t.format == 1 ? 1 : t.format == 2 ? 8 : 16; DXGI_FORMAT f = F[t.format][like == DXGI_FORMAT_BC1_UNORM_SRGB || like == DXGI_FORMAT_BC2_UNORM_SRGB || like == DXGI_FORMAT_BC3_UNORM_SRGB || like == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || like == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB];
        if (!t.format && (like == DXGI_FORMAT_R8G8B8A8_UNORM || like == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB)) f = like;
        for (; mips < t.mips; mips++) {
            int p = ftex_part(file[0], mips); if (p > 6) { *why = "part number too high"; break; }
            if (!file[p]) file[p] = game_read(name | g_tex_type[p] << 51, &n[p]);
            uint32_t got = 0, w = std::max(1, t.width >> mips), h = std::max(1, t.height >> mips), pitch = (w + block - 1) / block * bytes, need = pitch * ((h + block - 1) / block); uint8_t *d = file[p] ? ftex_mip(file[0], n[0], mips, file[p], n[p], &got) : nullptr;
            if (!d || got < need) { const uint8_t *m = file[0] + 64 + mips * 16; uint32_t q[4]; memcpy(q, m, 16); snprintf(b, sizeof b, "size %d (%ux%u, part %d of %u bytes): %u of %u bytes, entry %x %x %x %x", mips, w, h, p, (unsigned)n[p], got, need, q[0], q[1], q[2], q[3]); *why = b; free(d); break; }
            px[mips].pSysMem = d; px[mips].SysMemPitch = pitch;
        }
        if (mips) { // the smaller sizes are a luxury
            D3D11_TEXTURE2D_DESC d = {}; d.Width = t.width; d.Height = t.height; d.MipLevels = mips; d.ArraySize = d.SampleDesc.Count = 1; d.Format = f; d.Usage = D3D11_USAGE_IMMUTABLE; d.BindFlags = D3D11_BIND_SHADER_RESOURCE; HRESULT r = s_dev->CreateTexture2D(&d, px, &tex);
            if (SUCCEEDED(r) && tex) { r = s_dev->CreateShaderResourceView(tex, nullptr, &v); tex->Release(); }
            if (FAILED(r)) { snprintf(b, sizeof b, "the graphics card refused it (%08lx)", (unsigned long)r); *why = b; v = nullptr; }
            snprintf(b, sizeof b, "%dx%d, format %d, %d of %d sizes", t.width, t.height, (int)f, mips, t.mips); *what = b;
        }
    }
    for (auto &p : px) free((void *)p.pSysMem);
    for (auto f : file) free(f);
    return v;
}
static const char *instant(uint64_t base) // null when it worked, otherwise the reason
{
    static std::string s_why; if (!s_dev) return "not ready"; uint64_t path = 0; ID3D11ShaderResourceView *v = nullptr, *mine = nullptr;
    int slot = *s_manager ? s_find_tex(*s_manager, base) : -1; if (const char *why = game_view(base, slot, &path, &v)) return why;
    std::unique_lock<std::mutex> lk(s_shown_mtx); auto it = std::find_if(s_shown.begin(), s_shown.end(), [&](const Shown &s) { return s.base == base; });
    uint64_t name = path & ((1ull << 51) - 1); loaded_forget(base);
    if (tex_original(base)) { // the game's own is the right one again
        if (it != s_shown.end()) { let_go(it->game); let_go(it->mine); *it = s_shown.back(); s_shown.pop_back(); publish(); }
        tex_swapped(base, false); loaded_set(name | g_tex_type[0] << 51, mods_index()->source(name | g_tex_type[0] << 51)); put("live: texture %013llx: back to the one the game loaded", base); return nullptr;
    }
    v->AddRef(); lk.unlock(); std::string what, why; D3D11_SHADER_RESOURCE_VIEW_DESC d; v->GetDesc(&d); mine = make_view(name, d.Format, &what, &why); // game_read notes where the files come from
    if (why == NOFILE) { v->Release(); return NOFILE; } // a mod that is off now brought it. Whatever still shows it goes away with that mod
    if (!why.empty()) put("! live: texture %013llx: %s", base, why.c_str());
    if (!mine) { v->Release(); s_why = why; return s_why.c_str(); }
    lk.lock(); it = std::find_if(s_shown.begin(), s_shown.end(), [&](const Shown &s) { return s.base == base; });
    if (it != s_shown.end()) { let_go(it->game); let_go(it->mine); *it = { base, slot, v, mine }; } else s_shown.push_back({ base, slot, v, mine });
    tex_swapped(base, true); publish(); put("live: texture %013llx swapped (%s)", base, what.c_str()); return nullptr;
}
static void tick()
{
    static DWORD last, asked; static LONG tried_gen = -1; static std::set<uint64_t> tried; DWORD now = GetTickCount();
    if (s_gen != g_index_gen || now - last > 1000) {
        last = now; s_gen = g_index_gen; if (tried_gen != s_gen) { tried_gen = s_gen; tried.clear(); }
        auto v = loaded_stale(); std::lock_guard<std::mutex> lk(s_mtx); s_queue.clear();
        if (g_set.live_textures) for (uint64_t b : v) if (!tried.count(b) && !s_active.count(b) && !s_slow.count(b)) s_queue.insert(b);
    }
    for (int k = 0; k < 2; k++) { // a couple at a time, so many of them don't freeze the game
        uint64_t b; { std::lock_guard<std::mutex> lk(s_mtx); if (s_queue.empty()) break; b = *s_queue.begin(); }
        tried.insert(b); const char *why = instant(b); if (why == LATER) { std::lock_guard<std::mutex> lk(s_mtx); s_queue.erase(b); tried.erase(b); continue; } // again in a second
        if (why == GONE || why == NOFILE) { loaded_forget(b); std::lock_guard<std::mutex> lk(s_mtx); s_queue.erase(b); continue; } // the next load gets the new one
        if (why) put("live: texture %013llx can't be swapped at once: %s", b, why);
        std::lock_guard<std::mutex> lk(s_mtx); s_queue.erase(b); if (why) s_slow.insert(b); else s_done++;
    }
    bool more, queued, active;
    {
        // Loaded once the game has stopped asking for parts of it: it takes them one by one, about 0.1 s apart.
        std::lock_guard<std::mutex> lk(s_mtx);
        for (auto i = s_active.begin(); i != s_active.end();) if ((now - i->second.start > 350 && now - i->second.seen > 200) || now - i->second.start > 3000) i = s_active.erase(i); else ++i;
        more = !s_queue.empty(); queued = !s_slow.empty(); active = !s_active.empty(); s_any = queued || active;
    }
    if (!queued && !active) { g_hold = HOLD_NO; if (s_done && !more) { feed("%d texture(s) swapped", s_done); s_done = 0; } return; }
    if (queued && !active && !player_queue().empty()) return; // the character is being loaded again: one thing at a time
    if (queued && g_hold == HOLD_NO && !active && g_ui_open && g_set.hide_swaps) { asked = now; g_hold = HOLD_ASKED; } // overlay.cpp keeps the picture first
    if (g_hold == HOLD_ASKED) { if (now - asked < 300) return; g_hold = HOLD_NO; }
    for (int n = 0; n < 2; n++) {
        uint64_t b; { std::lock_guard<std::mutex> lk(s_mtx); if (s_slow.empty()) return; b = *s_slow.begin(); s_slow.erase(s_slow.begin()); }
        swap_one(b);
    }
}
static int h_pcall(void *L, int a, int b, int c)
{
    // the thread that runs scripts the most is the one to use
    static struct { DWORD id; LONG n; } seen[16]; static volatile DWORD since, last; static volatile LONG counting; DWORD me = GetCurrentThreadId(), now = GetTickCount();
    if (!s_thread) {
        static __thread bool inside; if (!inside) { inside = true; world_early(L, o_pcall); inside = false; }
        for (auto &t : seen) { if (!t.id) InterlockedCompareExchange((volatile LONG *)&t.id, me, 0); if (t.id == me) { InterlockedIncrement(&t.n); break; } }
        if (!since) since = now;
        if (now - since > 10000 && !InterlockedExchange(&counting, 1)) { int k = 0; for (int i = 0; i < 16 && seen[i].id; i++) { put("live: thread %lu ran %ld scripts", seen[i].id, seen[i].n); if (seen[i].n > seen[k].n) k = i; } last = now; s_thread = seen[k].id; }
    } else if (me == s_thread) { last = now; if (!s_busy) { s_busy = 1; tick(); world_script(L, o_pcall); s_busy = 0; } }
    else if (now - last > 10000 && InterlockedExchange(&counting, 0)) { memset((void *)seen, 0, sizeof seen); since = now; s_thread = 0; } // it has gone quiet: look again
    return o_pcall(L, a, b, c);
}
void live_start(uint8_t *base)
{
    uint8_t *r = nullptr, *p = nullptr, *t; int a = scan_one(base, SIG_RELOAD, sizeof SIG_RELOAD, &r), b = scan_one(base, SIG_PCALL, sizeof SIG_PCALL, &p); int32_t d; DWORD old, tmp;
    void **relay = nullptr; // IHHook hooks the same function, usually before us: its first 5 bytes are then a jump to a small stub that holds the address of IHHook's own
    if (!b && (b = scan_one(base, SIG_PCALL + 5, sizeof SIG_PCALL - 5, &p)) == 1) {
        uint8_t stub[6]; p -= 5; b = 0; memcpy(&d, p + 1, 4); if (p[0] == 0xe9 && readable(p + 5 + d, stub, 6) && !memcmp(stub, "\xff\x25\0\0\0\0", 6)) { relay = (void **)(p + 11 + d); b = 1; }
    }
    if (a != 1 || b != 1 || memcmp(r + 0x6a, "\x48\x8b\x35", 3) || r[0xb4] != 0xe8 || !(t = (uint8_t *)VirtualAlloc(0, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))) { put("! live texture swapping is not available (%d %d)", a, b); return; }
    memcpy(&d, r + 0x6d, 4); s_manager = (uint8_t **)(r + 0x71 + d); memcpy(&d, r + 0xb5, 4); s_find_tex = (FindTexFn)(r + 0xb9 + d); s_reload = (ReloadFn)r;
    auto jump = [](uint8_t *at, const void *to) { static const uint8_t j[6] = { 0xff, 0x25, 0, 0, 0, 0 }; memcpy(at, j, 6); memcpy(at + 6, &to, 8); };
    if (relay) { // go first, then on to IHHook's
        if (!VirtualProtect(relay, 8, PAGE_EXECUTE_READWRITE, &old)) return;
        o_pcall = (PcallFn)*relay; InterlockedExchangePointer(relay, (void *)h_pcall); VirtualProtect(relay, 8, old, &tmp); g_live_ok = true; put("live texture swapping ready, together with IHHook"); return;
    }
    memcpy(t, p, 16); jump(t + 16, p + 16); o_pcall = (PcallFn)t; // 16 bytes are 5 whole instructions
    if (!VirtualProtect(p, 14, PAGE_EXECUTE_READWRITE, &old)) return;
    jump(p, (void *)h_pcall); VirtualProtect(p, 14, old, &tmp); FlushInstructionCache(GetCurrentProcess(), p, 14); g_live_ok = true; put("live texture swapping ready");
}
