// Cipher: a runtime mod loader for Metal Gear Solid V: The Phantom Pain.
// Gives mod files to the game while it runs. The game's archives are never written to.
#include "common.h"
#include "scan.h"
#include "fpk.h"
#include "points.h"
static HMODULE g_self;

// ---- the game's own functions and types ----
typedef uint8_t (*FirstFn)(uint64_t, void *, uint64_t *, uint64_t *, void *, void **);
struct Request { void *vt, *unk; uint32_t type, pad; void *stream; }; // type 2: reads from a stream
typedef int32_t *(*OpenFn)(Request *, int32_t *, void *, void *, uint32_t);
typedef uint64_t (*HashFn)(const char *);
typedef void (*ReleaseFn)(void *);
static FirstFn o_first; static OpenFn o_open; static HashFn s_game_hash; static ReleaseFn s_release; static DWORD s_tls = TLS_OUT_OF_INDEXES;

struct Reader;
struct ReaderVt {
    void *(*destroy)(Reader *, uint32_t);
    int32_t *(*read)(Reader *, int32_t *, void *, uint64_t, uint64_t *);
    int32_t *(*write)(Reader *, int32_t *, const void *, uint64_t, uint64_t *);
    int32_t *(*seek)(Reader *, int32_t *, int64_t, uint32_t, uint64_t *);
    int32_t *(*tell)(Reader *, int32_t *, uint64_t *);
    uint64_t (*size)(Reader *, uint64_t *);      // bytes in this stream
    uint64_t (*full_size)(Reader *, uint64_t *); // bytes after unpacking
};
struct Reader { const ReaderVt *vt; };
struct Stream;
struct StreamVt { void *(*destroy)(Stream *, uint32_t); Reader *(*reader)(Stream *); Reader *(*reader2)(Stream *); void *(*unused[5])(void); };
struct Stream { const StreamVt *vt; void *owner; uint64_t busy, pad; }; // without an owner, the game frees it with destroy(stream, 1)

// ---- our streams, reading from memory ----
struct Mine { Stream s; Reader r; uint8_t *data; uint64_t size, pos; };
#define MINE(p) ((Mine *)((uint8_t *)(p) - offsetof(Mine, r)))
static int32_t *ret(int32_t *r, int32_t v) { *r = v; return r; }
static void *r_destroy(Reader *r, uint32_t f) { (void)f; return r; }
static int32_t *r_read(Reader *r, int32_t *e, void *buf, uint64_t n, uint64_t *got) {
    Mine *m = MINE(r); uint64_t left = m->size - m->pos; if (n > left) n = left;
    memcpy(buf, m->data + m->pos, (size_t)n); m->pos += n; if (got) *got = n;
    return ret(e, 0);
}
static int32_t *r_write(Reader *r, int32_t *e, const void *b, uint64_t n, uint64_t *got) { (void)r; (void)b; (void)n; if (got) *got = 0; return ret(e, (int32_t)0x8b2ffc07); }
static int32_t *r_seek(Reader *r, int32_t *e, int64_t p, uint32_t whence, uint64_t *at) {
    Mine *m = MINE(r); if (whence == 1) p += m->pos; else if (whence == 2) p += m->size; else if (whence) return ret(e, (int32_t)0x8b2ffc11);
    if (p < 0) p = 0;
    if (p > (int64_t)m->size) p = m->size;
    m->pos = p; if (at) *at = p;
    return ret(e, 0);
}
static int32_t *r_tell(Reader *r, int32_t *e, uint64_t *at) { if (at) *at = MINE(r)->pos; return ret(e, 0); }
static uint64_t r_size(Reader *r, uint64_t *o) { uint64_t n = MINE(r)->size; if (o) *o = n; return n; }
static void *s_destroy(Stream *s, uint32_t f) { (void)f; void *r = s; free(((Mine *)s)->data); free(s); return r; }
static Reader *s_reader(Stream *s) { return &((Mine *)s)->r; }
static void *s_unused(void) { put("! the game called a stream function that was not expected"); return 0; }
static const ReaderVt READER = { r_destroy, r_read, r_write, r_seek, r_tell, r_size, r_size };
static const StreamVt STREAM = { s_destroy, s_reader, s_reader, { s_unused, s_unused, s_unused, s_unused, s_unused } };
static Stream *new_stream(uint8_t *data, uint64_t size) {
    Mine *m = (Mine *)calloc(1, sizeof *m); if (!m) { free(data); return 0; }
    m->s.vt = &STREAM; m->r.vt = &READER; m->data = data; m->size = size; return &m->s;
}

// ---- answering the game ----
typedef uint8_t (*FindFn)(uint64_t, void *, uint64_t *, uint64_t *, void *, void **, uint32_t);
static FindFn s_find; static __thread DWORD s_reading; // this thread, while it is in game_read
static INIT_ONCE s_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK setup(PINIT_ONCE, void *, void **) { mods_start(s_game_hash); gesture_start(s_game_hash); voice_start(s_game_hash); radio_start(s_game_hash); head_files(s_game_hash); chat_start(s_game_hash); gadget_files(s_game_hash); extra_start(s_game_hash); surface_start(s_game_hash); swatch_start(s_game_hash); gear_start(s_game_hash); return TRUE; } // at the first file request, when the game's functions can be used
static bool gear_body_size(uint64_t h, size_t *n) { const auto *v = gear_body_pack(h); if (v) *n = v->size(); return v; }
static uint8_t h_first(uint64_t h, void *name, uint64_t *off, uint64_t *size, void *mount, void **st)
{
    InitOnceExecuteOnce(&s_once, setup, 0, 0);
    radio_first(h); if (st) gear_seen(h);
    uint64_t *want = (uint64_t *)TlsGetValue(s_tls); if (want && !*want) *want = h; // tells h_open which file this is
    auto now = mods_index(), x = now; if (st && GetCurrentThreadId() != s_reading) x = tex_index(h, now);
    if (st && g_set.trace_log && GetCurrentThreadId() != s_reading) { int r = x->find(h); put("file %016llx  %s", h, r < 0 ? "" : x->file(r).rel.c_str()); }
    const bool old = x != now; // a part of a texture that Cipher replaced: it has to fit what the game read first, and nobody sees it
    int r = x->find(h);
    if (r >= 0 && !st) { if (off) *off = 0; if (size) *size = x->file(r).size; return 1; } // only asked if it exists
    if (size_t n = 0; r < 0 && !st && (gesture_pack(h, &n) || voice_pack(h, &n) || extra_pack(h, &n) || gear_body_size(h, &n))) { if (off) *off = 0; if (size) *size = n; return 1; }
    if (r < 0 && !st && radio_file(h, nullptr)) { if (off) *off = 0; if (size) *size = radio_size(); return 1; }
    if (r < 0) if (std::vector<uint8_t> own; const auto *v = chat_picture(h) ? chat_picture(h) : gadget_picture(h) ? gadget_picture(h) : gear_picture(h, &own) || (st && s_reading != GetCurrentThreadId() && surface_file(h, &own)) ? &own : nullptr) {
        if (off) *off = 0; if (size) *size = v->size(); if (!st) return 1;
        if (uint8_t *b = (uint8_t *)malloc(v->size())) { memcpy(b, v->data(), v->size()); if (Stream *s = new_stream(b, v->size())) { *st = s; return 1; } free(b); }
    }
    if (mods_is_pack(h)) return o_first(h, name, off, size, mount, st); // packs are merged in h_open, once the original is open
    if (r >= 0) {
        const Mod &m = *x->refs[r].mod; const ModFile &f = x->file(r); size_t n = 0; uint8_t *b = mods_read(m, f, &n); Stream *s = b ? new_stream(b, n) : nullptr;
        if (s) { (GetCurrentThreadId() == s_reading ? put : feed)("%s  <  %s", f.rel.c_str(), m.name.c_str()); if (!old) loaded_set(h, m.id); if (off) *off = 0; if (size) *size = n; *st = s; return 1; }
        feed("! %s in %s could not be read, using the game's own", f.rel.c_str(), m.name.c_str());
    }
    if (st && !old) loaded_set(h, r < 0 ? "" : "!" + x->source(h));
    return o_first(h, name, off, size, mount, st);
}
static uint8_t *read_original(void *st, size_t *size) // reads and unpacks the whole file, then rewinds it
{
    Reader *r = ((Stream *)st)->vt->reader((Stream *)st); uint64_t n = r->vt->size(r, 0), full = r->vt->full_size(r, 0), got = 0; int32_t e = 0;
    uint8_t *raw = n && n < 0x40000000 ? (uint8_t *)malloc((size_t)n) : nullptr, *b = nullptr;
    if (raw) { r->vt->read(r, &e, raw, n, &got); if (e >= 0 && got == n) b = unpack_game(raw, (size_t)n, (size_t)full, size); }
    if (!b) { uint32_t m = 0; if (raw && got >= 4) memcpy(&m, raw, 4); put("! original not readable: %llu bytes, %llu unpacked, read %llu, result %x, starts %08x", n, full, got, e, m); }
    free(raw); r->vt->seek(r, &e, 0, 0, 0); return b;
}
uint8_t *game_read(uint64_t h, size_t *size)
{
    if (!s_find) return nullptr;
    struct { char text[16]; uint64_t len, cap; } name = { {}, 0, 15 }; uint64_t off = 0, n = 0; void *st = nullptr; uint8_t *b = nullptr;
    s_reading = GetCurrentThreadId(); bool ok = s_find(h, &name, &off, &n, nullptr, &st, 1) && st; // 1: with everything OpenRequest asks first, so our own hook too
    s_reading = 0; if (ok) { b = read_original(st, size); s_release(st); }
    return b;
}
static void put_name(void *, const char *name, const uint8_t *, uint32_t size) { put("      %s (%u bytes)", name, size); }
static bool merge(Request *q, int32_t *res, uint64_t h, const Index &x, int first)
{
    const std::string &rel = x.file(first).rel; LARGE_INTEGER t0, t1, fr; QueryPerformanceCounter(&t0); QueryPerformanceFrequency(&fr);
    bool have = *res >= 0; if (have && q->type != 2) { feed("! %s is not in an archive, left alone", rel.c_str()); return false; }
    size_t size = 0; uint8_t *orig = nullptr, *b = nullptr; Blob base = {}; int rep = 0, add = 0; std::vector<Blob> mod; std::vector<int> ids; bool done = false; std::string names;
    if (have && !(orig = read_original(q->stream, &size))) { feed("! %s could not be read, left alone", rel.c_str()); return false; }
    if (orig) { base.data = orig; base.size = size; if (!fpk_check(orig, size)) { feed("! %s is not a pack, left alone", rel.c_str()); free(orig); return false; } }
    for (int r = first; r >= 0; r = x.refs[r].next) ids.push_back(r);
    for (size_t i = ids.size(); i--;) { // lowest priority first
        const Mod &m = *x.refs[ids[i]].mod; size_t s = 0; uint8_t *d = mods_read(m, x.file(ids[i]), &s);
        if (!d || !fpk_check(d, s)) { feed("! %s in %s is damaged, skipped", rel.c_str(), m.name.c_str()); free(d); continue; }
        mod.push_back({ d, s }); if (rel.find("/pack/player/parts/") != std::string::npos) { put("    in %s:", m.name.c_str()); fpk_list({ d, s }, put_name, nullptr); } names = m.name + (names.empty() ? "" : ", " + names);
    }
    const bool text = !rel.compare(0, 24, "Assets/tpp/pack/ui/lang/"); if (text) { mods_texts_note(h, ""); for (int i : ids) { // which of them only add texts?
        size_t s = 0, n = 0; int r = 1, a = 0; uint8_t *d = have ? mods_read(*x.refs[i].mod, x.file(i), &s) : nullptr, *t = nullptr; Blob one = { d, s }; if (d && fpk_check(d, s)) t = fpk_merge(base, &one, 1, mods_is_pack(h) == 2, &n, &r, &a); mods_texts_note(h, x.refs[i].mod->id, t && !r); free(t); free(d); } }
    if (auto t = x.texts.find(h); t != x.texts.end() && have) for (auto &e : t->second) { // only texts that nobody has yet, at the bottom
        size_t s = 0, n = 0; int r = 0, a = 0; Blob one = { mods_read(*e.first, e.first->files[e.second], &s), 0 }; one.size = s; uint8_t *try_it = one.data && fpk_check(one.data, s) ? fpk_merge(base, &one, 1, mods_is_pack(h) == 2, &n, &r, &a) : nullptr; free(try_it);
        if (try_it && !r && a) { mod.insert(mod.begin(), one); mods_texts_note(h, e.first->id, true); put("    with the names of the side ops in %s, which is off", e.first->name.c_str()); } else free((void *)one.data);
    }
    if (!mod.empty() && (b = fpk_merge(base, mod.data(), (int)mod.size(), mods_is_pack(h) == 2, &size, &rep, &add))) {
        if (text) game_texts(b, size);
        if (size_t n = size; uint8_t *more = gesture_more(h, b, &n)) { free(b); b = more; size = n; }
        if (Stream *s = new_stream(b, size)) {
            if (have) s_release(q->stream);
            q->type = 2; q->stream = s; *res = 0; done = true; QueryPerformanceCounter(&t1);
            feed("%s  <  %s  (%d replaced, %d added%s)", rel.c_str(), names.c_str(), rep, add, have ? "" : ", new pack"); put("    %llu -> %llu bytes, %.1f ms", (uint64_t)base.size, (uint64_t)size, (t1.QuadPart - t0.QuadPart) * 1e3 / fr.QuadPart);
        }
    } else feed("! %s could not be merged, using the game's own", rel.c_str());
    for (auto &m : mod) free((void *)m.data);
    free(orig); return done;
}
static void add_points(Request *q, uint64_t h) // see points.cpp
{
    static std::mutex mtx; static std::vector<uint8_t> *fatigues; std::lock_guard<std::mutex> lk(mtx);
    if (!fatigues) { size_t n = 0; uint8_t *d = game_read(PACK_FATIGUES, &n); fatigues = new std::vector<uint8_t>(d ? d : (uint8_t *)"", d ? d + n : (uint8_t *)""); free(d); if (fatigues->empty()) put("! look: the fatigues could not be read"); }
    size_t n = 0, size = 0; int rep = 0, add = 0; uint8_t *orig = read_original(q->stream, &n), *b = nullptr; std::string what; if (!orig) return;
    auto extra = points_fix({ orig, n }, { fatigues->data(), fatigues->size() }, &what); put("look: attachment points of %016llx: %s", h, what.empty() ? "nothing missing" : what.c_str());
    if (!extra.empty()) { Blob e = { extra.data(), extra.size() }; if ((b = fpk_merge({ orig, n }, &e, 1, 0, &size, &rep, &add)) && rep == 1 && !add) if (Stream *s = new_stream(b, size)) { s_release(q->stream); q->stream = s; b = nullptr; } }
    free(b); free(orig);
}
volatile DWORD g_pack_read;
static int32_t *h_open(Request *q, int32_t *res, void *path, void *params, uint32_t flags)
{
    InterlockedIncrement(&g_opens); uint64_t h = 0; void *old = TlsGetValue(s_tls);
    TlsSetValue(s_tls, &h); int32_t *r = o_open(q, res, path, params, flags); TlsSetValue(s_tls, old);
    if (h && mods_is_pack(h)) g_pack_read = GetTickCount();
    if (h && mods_is_pack(h)) { auto x = mods_index(); int f = x->find(h); bool ok = f >= 0 && merge(q, r, h, *x, f); loaded_set(h, f < 0 ? "" : ok ? x->source(h) : "!" + x->source(h)); }
    if (size_t n = 0; h && *r < 0) if (const uint8_t *g = gesture_pack(h, &n)) if (uint8_t *b = (uint8_t *)malloc(n)) { memcpy(b, g, n); if (Stream *s = new_stream(b, n)) { q->type = 2; q->stream = s; *r = 0; put("gestures: the game loads their pack (%u bytes)", (unsigned)n); } }
    if (size_t n = 0; h && *r < 0) if (const uint8_t *g = voice_pack(h, &n)) if (uint8_t *b = (uint8_t *)malloc(n)) { memcpy(b, g, n); if (Stream *s = new_stream(b, n)) { q->type = 2; q->stream = s; *r = 0; } }
    if (std::vector<uint8_t> v; h && *r < 0 && radio_file(h, &v)) if (uint8_t *b = (uint8_t *)malloc(v.size())) { memcpy(b, v.data(), v.size()); if (Stream *s = new_stream(b, v.size())) { q->type = 2; q->stream = s; *r = 0; } }
    if (size_t n = 0; h && *r < 0) if (const uint8_t *g = extra_pack(h, &n)) if (uint8_t *b = (uint8_t *)malloc(n)) { memcpy(b, g, n); if (Stream *s = new_stream(b, n)) { q->type = 2; q->stream = s; *r = 0; put("look: the game loads %016llx (%u bytes)", h, (unsigned)n); } }
    if (h && *r < 0) if (const auto *v = gear_body_pack(h)) if (uint8_t *b = (uint8_t *)malloc(v->size())) { memcpy(b, v->data(), v->size()); if (Stream *s = new_stream(b, v->size())) { q->type = 2; q->stream = s; *r = 0; put("gear: the game loads the outfit, %016llx (%u bytes)", h, (unsigned)v->size()); } }
    if (std::vector<uint8_t> v; h && *r >= 0 && gear_uses(h)) {
        if (q->type != 2) put("! gear: %016llx was opened in another way (%d)", h, (int)q->type);
        else if (size_t n = 0; uint8_t *orig = read_original(q->stream, &n)) { if (gear_pack(h, orig, n, &v)) if (uint8_t *b = (uint8_t *)malloc(v.size())) { memcpy(b, v.data(), v.size()); if (Stream *s = new_stream(b, v.size())) { s_release(q->stream); q->stream = s; put("gear: the game loads %016llx (%u bytes)", h, (unsigned)v.size()); } else free(b); } free(orig); }
    }
    if (std::vector<uint8_t> v; h && *r >= 0 && q->type == 2 && gadget_uses(h)) if (size_t n = 0; uint8_t *orig = read_original(q->stream, &n)) { if (gadget_pack(h, orig, n, &v)) if (uint8_t *b = (uint8_t *)malloc(v.size())) { memcpy(b, v.data(), v.size()); if (Stream *s = new_stream(b, v.size())) { s_release(q->stream); q->stream = s; put("gadgets: the game loads %016llx (%u bytes)", h, (unsigned)v.size()); } else free(b); } free(orig); }
    if (h && *r >= 0 && q->type == 2 && look_uses(h)) add_points(q, h);
    if (h && *r >= 0 && q->type == 2 && head_uses(h)) if (size_t n = 0; uint8_t *orig = read_original(q->stream, &n)) { if (uint8_t *b = head_add(orig, &n)) { if (Stream *s = new_stream(b, n)) { s_release(q->stream); q->stream = s; } else free(b); } free(orig); }
    return r;
}

// ---- startup ----
static uint8_t *g_tramp;
static void jump(uint8_t *at, const void *to) { static const uint8_t j[6] = {0xff,0x25,0,0,0,0}; memcpy(at, j, 6); memcpy(at + 6, &to, 8); }
static void *copy_start(uint8_t *fn, int steal) { uint8_t *t = g_tramp; g_tramp += 64; memcpy(t, fn, steal); jump(t + steal, fn + steal); return t; } // steal: whole instructions that can be moved as they are
static int hook(uint8_t *fn, const void *to) {
    DWORD old, tmp; if (!VirtualProtect(fn, 14, PAGE_EXECUTE_READWRITE, &old)) return 0;
    jump(fn, to); VirtualProtect(fn, 14, old, &tmp); FlushInstructionCache(GetCurrentProcess(), fn, 14); return 1;
}
static void *hook_both(uint8_t *fn, int steal, const void *to) { void *o = copy_start(fn, steal); return hook(fn, to) ? o : nullptr; } // and how to call what was there
#define RESTART L"CIPHER_RESTART"
void game_restart()
{
    wchar_t exe[1024] = {}, dir[1024] = {}, pid[16]; GetModuleFileNameW(0, exe, 1000); GetCurrentDirectoryW(1000, dir); std::wstring cmd = GetCommandLineW(); swprintf(pid, 16, L"%lu", GetCurrentProcessId()); SetEnvironmentVariableW(RESTART, pid);
    STARTUPINFOW si = {}; si.cb = sizeof si; PROCESS_INFORMATION pi = {}; BOOL ok = CreateProcessW(exe, &cmd[0], 0, 0, FALSE, 0, 0, dir, &si, &pi); DWORD e = GetLastError(); SetEnvironmentVariableW(RESTART, 0);
    if (!ok) { feed("! The game could not be started again (error %lu)", e); return; }
    gear_exit(); put("restarting: the new game is process %lu", pi.dwProcessId); TerminateProcess(GetCurrentProcess(), 0);
}
static void start()
{
    wchar_t was[16] = {}; if (GetEnvironmentVariableW(RESTART, was, 16)) { SetEnvironmentVariableW(RESTART, 0); if (HANDLE o = OpenProcess(SYNCHRONIZE, FALSE, wcstoul(was, 0, 10))) { WaitForSingleObject(o, 20000); CloseHandle(o); } } // started by game_restart: the old one has to be gone first
    wchar_t p[1024]; DWORD n = GetModuleFileNameW(0, p, 1000); std::wstring exe(p, n); size_t cut = exe.find_last_of(L"\\/") + 1;
    if (_wcsicmp(exe.c_str() + cut, L"mgsvtpp.exe")) { if (!_wcsicmp(exe.c_str() + cut, L"mgsvmgo.exe")) away_back(exe.substr(0, cut)); return; } // stay out of MGO and everything else
    g_home = exe.substr(0, cut) + L"cipher"; CreateDirectoryW(g_home.c_str(), 0); log_open(g_home + L"\\cipher.log"); settings_load();
    uint8_t *base = (uint8_t *)GetModuleHandleW(0);
    put("# Cipher " CIPHER_VERSION ", exe stamp %08lx", ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->FileHeader.TimeDateStamp);
    away_start(base, exe.substr(0, cut)); freeze_start(hook); Found fd; s_tls = TlsAlloc();
    if (!scan_game(base, &fd) || s_tls == TLS_OUT_OF_INDEXES || !(g_tramp = (uint8_t *)VirtualAlloc(0, 16384, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE))) {
        put("# FAILED: this exe does not match (%d %d %d %d), nothing was changed", fd.nfind, fd.nhash, fd.nrelease, fd.nopen); return;
    }
    s_find = (FindFn)fd.find; s_game_hash = (HashFn)fd.hash; s_release = (ReleaseFn)fd.release;
    o_first = (FirstFn)copy_start(fd.first, 14); o_open = (OpenFn)copy_start(fd.open, 18);
    int a = hook(fd.first, (void *)h_first), b = a && hook(fd.open, (void *)h_open); put(a && b ? "# ready" : "# FAILED: could not hook (%d %d)", a, b);
    crash_start(base); live_start(base); player_start(base); world_start(base); menu_start(base); scope_start(base, hook_both); marks_start(base, hook_both); head_start(base, hook_both); effect_start(base, hook_both); pose_start(base, hook_both); blend_start(base, hook_both); arms_start(base, hook_both); gadget_start(base, hook_both); stealth_start(base, hook_both); wear_rules(base, hook_both); line_start(base, hook_both); gear_hook(base, hook_both); look_hook(base, hook_both); if (g_look_ok) knock_start(base, hook_both); lips_start(base, hook_both); overlay_start(base);
}

// ---- passing the real msacm32 functions through ----
static uint32_t WINAPI unsupported(void) { return 8; } // MMSYSERR_NOTSUPPORTED
extern "C" { extern const char *const acm_names[]; extern void *acm_ptrs[]; void *acm_resolve(uint32_t i); }
extern "C" __attribute__((used)) void *acm_resolve(uint32_t i) {
    static HMODULE real; HMODULE m = real;
    if (!m) { wchar_t p[MAX_PATH + 20]; UINT n = GetSystemDirectoryW(p, MAX_PATH); lstrcpyW(p + n, L"\\msacm32.dll"); m = LoadLibraryW(p); if (m == g_self) m = 0; real = m; }
    void *f = m ? (void *)GetProcAddress(m, acm_names[i]) : 0;
    return acm_ptrs[i] = f ? f : (void *)unsupported;
}
extern "C" BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID x) { (void)x; if (why == DLL_PROCESS_ATTACH) { g_self = h; DisableThreadLibraryCalls(h); start(); } else if (why == DLL_PROCESS_DETACH) gear_exit(); return TRUE; }
