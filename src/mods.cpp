// The mods in cipher\mods: .mgsv files (read in place) and plain folders.
#include "common.h"
#include <zlib.h>
#include <algorithm>
#include <functional>
#include <commdlg.h>
std::mutex g_mods_mtx; std::vector<ModP> g_mods; volatile bool g_scanning; volatile LONG g_index_gen;
static uint64_t (*s_hash)(const char *); static uint64_t X_FPK, X_FPKD;
static std::mutex s_idx_mtx; static std::shared_ptr<const Index> s_idx = std::make_shared<Index>();
static std::mutex s_load_mtx; static std::unordered_map<uint64_t, std::string> s_loaded;
#define NOT_ASSETS (1ull << 50) // set by the game on paths outside /Assets/

std::wstring mods_dir() { return g_home + L"\\mods"; }
int mods_is_pack(uint64_t h) { return h >> 51 == X_FPK ? 1 : h >> 51 == X_FPKD ? 2 : 0; }
std::shared_ptr<const Index> mods_index() { std::lock_guard<std::mutex> lk(s_idx_mtx); return s_idx; }
uint64_t g_tex_type[7]; // .ftex, .1.ftexs to .6.ftexs
static bool is_tex(uint64_t h) { for (uint64_t x : g_tex_type) if (h >> 51 == x) return true; return false; }
#define BASE ((1ull << 50) - 1) // the path without its type: all parts of a texture share it
void loaded_set(uint64_t h, const std::string &src) { if (is_tex(h)) live_saw(h & BASE); std::lock_guard<std::mutex> lk(s_load_mtx); s_loaded[h] = src; }
bool loaded_get(uint64_t h, std::string &src) { std::lock_guard<std::mutex> lk(s_load_mtx); auto i = s_loaded.find(h); if (i == s_loaded.end()) return false; src = i->second; return true; }
std::vector<uint64_t> loaded_stale()
{
    auto x = mods_index(); std::vector<uint64_t> r; std::lock_guard<std::mutex> lk(s_load_mtx);
    for (auto &l : s_loaded) if (is_tex(l.first)) { std::string is = x->source(l.first); if (l.second != is && l.second != "!" + is) r.push_back(l.first & BASE); }
    std::sort(r.begin(), r.end()); r.erase(std::unique(r.begin(), r.end()), r.end()); return r;
}
void loaded_forget(uint64_t b) { std::lock_guard<std::mutex> lk(s_load_mtx); for (auto i = s_loaded.begin(); i != s_loaded.end();) if (is_tex(i->first) && (i->first & BASE) == b) i = s_loaded.erase(i); else ++i; }
static std::unordered_map<uint64_t, std::shared_ptr<const Index>> s_header; static std::set<uint64_t> s_swapped; // both under s_load_mtx
std::shared_ptr<const Index> tex_index(uint64_t h, std::shared_ptr<const Index> now)
{
    if (!is_tex(h)) return now;
    uint64_t b = h & BASE; std::lock_guard<std::mutex> lk(s_load_mtx);
    if (h >> 51 == g_tex_type[0]) { s_header[b] = now; s_swapped.erase(b); return now; }
    auto x = s_header.find(b); return s_swapped.count(b) && x != s_header.end() ? x->second : now;
}
void tex_swapped(uint64_t b, bool on) { std::lock_guard<std::mutex> lk(s_load_mtx); if (on) s_swapped.insert(b); else s_swapped.erase(b); }
bool tex_is_swapped(uint64_t b) { std::lock_guard<std::mutex> lk(s_load_mtx); return s_swapped.count(b) != 0; }
bool tex_original(uint64_t b)
{
    std::shared_ptr<const Index> was; { std::lock_guard<std::mutex> lk(s_load_mtx); auto x = s_header.find(b); if (x == s_header.end()) return false; was = x->second; }
    auto now = mods_index(); for (uint64_t t : g_tex_type) for (uint64_t n : { (uint64_t)0, NOT_ASSETS }) if (was->source(b | n | t << 51) != now->source(b | n | t << 51)) return false;
    return true;
}
std::string Index::source(uint64_t h) const
{
    std::string s; int r = find(h); if (r < 0) return s;
    if (!mods_is_pack(h)) return refs[r].mod->id;
    for (; r >= 0; r = refs[r].next) s += (s.empty() ? "" : "|") + refs[r].mod->id; // packs are merged from all of them
    return s;
}

static uint64_t hash_rel(const std::string &rel) // rel: Assets/tpp/... with forward slashes
{
    if (!rel.compare(0, 7, "Assets/")) return s_hash(("/" + rel).c_str()) | (rel.compare(7, 7, "tpptest") ? 0 : NOT_ASSETS);
    size_t n = rel.find('.');
    if (n != std::string::npos && n >= 10 && n <= 13 && rel.find_first_not_of("0123456789abcdef") >= n) // named by its hash, because nobody knows its real name
        return (s_hash(("x" + rel.substr(n)).c_str()) & ~((1ull << 51) - 1)) | _strtoui64(rel.c_str(), 0, 16);
    return s_hash(rel.c_str()) | NOT_ASSETS;
}
static void add(Mod &m, ModFile f)
{
    static const char *const OK[] = { "bnk","ffnt","fmtt","fpk","fpkd","fsm","fsop","ftex","ftexs","json","lua","pftxs","sbp","subp","wem" };
    if (!_strnicmp(f.rel.c_str(), "GameDir/", 8)) {
        f.rel.erase(0, 8); if (gamedir_refused(f.rel)) { put("!   %s is not allowed in the game folder, skipped", f.rel.c_str()); m.refused++; return; }
        if (!f.zip) { size_t n; if (uint8_t *b = mods_read(m, f, &n)) { f.crc = crc32(0, b, (uInt)n); free(b); } }
        std::string k = gamedir_key(f.rel); if (k == "ihhook_config-defaults.lua") m.is_ihhook = true; else if (!k.compare(0, 4, "mod/")) m.needs_ih = true;
        m.game.push_back(std::move(f)); return;
    }
    if (f.rel == "Assets/tpp/script/ih/InfInit.lua") m.is_ih = true;
    if (f.rel == "Assets/tpp/script/zeta/ZetaInit.lua") m.is_zeta = true;
    size_t dot = f.rel.rfind('.'); if (dot == std::string::npos) return;
    for (auto x : OK) if (f.rel.substr(dot + 1) == x) { f.hash = hash_rel(f.rel); if (mods_is_pack(f.hash)) m.packs++; m.files.push_back(std::move(f)); return; }
}

// ---- reading .mgsv files (zip) ----
static bool read_at(HANDLE h, uint64_t at, void *b, uint32_t n)
{
    for (uint32_t done = 0; done < n;) {
        OVERLAPPED o = {}; o.Offset = (DWORD)(at + done); o.OffsetHigh = (DWORD)((at + done) >> 32); DWORD w = 0;
        if (!ReadFile(h, (uint8_t *)b + done, n - done, &w, &o) || !w) return false;
        done += w;
    }
    return true;
}
static uint16_t r16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint8_t *zip_read(HANDLE h, uint64_t at, uint32_t c, uint32_t n) // at: local header
{
    uint8_t l[30]; if (n > 0x7ffffff0 || !read_at(h, at, l, 30) || r32(l) != 0x04034b50) return nullptr;
    int method = r16(l + 8); at += 30 + r16(l + 26) + r16(l + 28);
    uint8_t *in = (uint8_t *)malloc((size_t)c + 1); if (!in) return nullptr;
    if (!read_at(h, at, in, c)) { free(in); return nullptr; }
    if (!method) { if (c == n) return in; free(in); return nullptr; }
    uint8_t *o = method == 8 ? (uint8_t *)malloc((size_t)n + 1) : nullptr; z_stream z = {}; bool ok = false;
    if (o && inflateInit2(&z, -15) == Z_OK) { z.next_in = in; z.avail_in = c; z.next_out = o; z.avail_out = n; int r = inflate(&z, Z_FINISH); ok = (r == Z_STREAM_END || (r == Z_BUF_ERROR && !n)) && z.total_out == n; inflateEnd(&z); }
    free(in); if (!ok) { free(o); return nullptr; }
    return o;
}
static std::string unescape(const std::string &s)
{
    static const struct { const char *a; char c; } X[] = { {"&quot;",'"'},{"&amp;",'&'},{"&lt;",'<'},{"&gt;",'>'},{"&apos;",'\''},{"&#xD;",0},{"&#xA;",'\n'},{"&#13;",0},{"&#10;",'\n'} };
    std::string o;
    for (size_t i = 0; i < s.size();) {
        bool hit = false;
        if (s[i] == '&') for (auto &x : X) if (!s.compare(i, strlen(x.a), x.a)) { if (x.c) o += x.c; i += strlen(x.a); hit = true; break; }
        if (!hit) { if (s[i] != '\r') o += s[i]; i++; }
    }
    return o;
}
static void read_info(Mod &m, const std::string &x) // metadata.xml
{
    size_t e = x.find("<ModEntry"), end = e == std::string::npos ? e : x.find('>', e); if (end == std::string::npos) return;
    std::string tag = x.substr(e, end - e);
    auto attr = [&](const char *n) { std::string k = std::string(" ") + n + "=\""; size_t a = tag.find(k), b = a == std::string::npos ? a : tag.find('"', a + k.size()); return b == std::string::npos ? std::string() : unescape(tag.substr(a + k.size(), b - a - k.size())); };
    std::string n = attr("Name"); if (!n.empty()) m.name = n;
    m.version = attr("Version"); m.author = attr("Author"); m.website = attr("Website");
    size_t a = x.find("<Description>"), b = a == std::string::npos ? a : x.find("</Description>", a); if (b != std::string::npos) m.about = unescape(x.substr(a + 13, b - a - 13));
}
static bool load_zip(Mod &m)
{
    LARGE_INTEGER fs; m.h = CreateFileW(m.path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (m.h == INVALID_HANDLE_VALUE || !GetFileSizeEx(m.h, &fs) || fs.QuadPart < 22) return false;
    std::vector<uint8_t> b((size_t)std::min<int64_t>(fs.QuadPart, 65557)); if (!read_at(m.h, fs.QuadPart - b.size(), b.data(), (uint32_t)b.size())) return false;
    size_t e = b.size() - 22; while (r32(&b[e]) != 0x06054b50) if (!e--) return false;
    uint32_t count = r16(&b[e + 10]), size = r32(&b[e + 12]), at = r32(&b[e + 16]);
    if ((uint64_t)at + size > (uint64_t)fs.QuadPart) return false; // also refuses files over 4 GB
    b.assign((size_t)size + 1, 0); if (!read_at(m.h, at, b.data(), size)) return false;
    for (uint32_t i = 0, p = 0; i < count && p + 46 <= size && r32(&b[p]) == 0x02014b50; i++) {
        uint32_t nl = r16(&b[p + 28]); if (p + 46 + nl > size) break;
        ModFile f = {}; f.zip = true; f.crc = r32(&b[p + 16]); f.csize = r32(&b[p + 20]); f.size = r32(&b[p + 24]); f.at = r32(&b[p + 42]); f.rel.assign((char *)&b[p + 46], nl);
        for (char &c : f.rel) if (c == '\\') c = '/';
        f.rel.erase(0, std::min(f.rel.find_first_not_of('/'), f.rel.size()));
        if (!_stricmp(f.rel.c_str(), "metadata.xml")) { if (uint8_t *x = zip_read(m.h, f.at, f.csize, f.size)) { read_info(m, std::string((char *)x, f.size)); free(x); } }
        else if (!f.rel.empty() && f.rel.back() != '/') add(m, std::move(f));
        p += 46 + nl + r16(&b[p + 30]) + r16(&b[p + 32]);
    }
    return true;
}
static void walk(Mod &m, const std::wstring &dir, const std::string &rel)
{
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (d.cFileName[0] == L'.') continue;
        std::string r = (rel.empty() ? "" : rel + "/") + narrow(d.cFileName); std::wstring p = dir + L"\\" + d.cFileName;
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { walk(m, p, r); continue; }
        ModFile f = {}; f.size = d.nFileSizeLow; f.rel = r; f.path = p; add(m, std::move(f));
    } while (FindNextFileW(h, &d));
    FindClose(h);
}
uint8_t *mods_read(const Mod &m, const ModFile &f, size_t *size)
{
    if (f.zip) { *size = f.size; return zip_read(m.h, f.at, f.csize, f.size); }
    HANDLE h = CreateFileW(f.path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0); LARGE_INTEGER n; uint8_t *b = nullptr;
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    if (GetFileSizeEx(h, &n) && n.QuadPart < 0x7ffffff0 && (b = (uint8_t *)malloc((size_t)n.QuadPart + 1))) { *size = (size_t)n.QuadPart; if (!read_at(h, 0, b, (uint32_t)n.QuadPart)) { free(b); b = nullptr; } }
    CloseHandle(h); return b;
}

// ---- the list ----
// mods.cfg, top = highest priority: "1|file name" or "0|file name", "=|title" a separator, "*|folder" one
// where only one mod can be on. Then optional fields after tabs: @folder, =given name, !c centered b bold x closed.
static std::wstring cfg() { return g_home + L"\\mods.cfg"; }
std::set<std::string> g_exclusive;
static void save_list() // g_mods_mtx held
{
    std::wstring t = cfg() + L".new"; FILE *f = _wfopen(t.c_str(), L"wb"); if (!f) return;
    for (auto &m : g_mods) {
        fprintf(f, "%s|%s", m->sep ? "=" : m->enabled ? "1" : "0", (m->sep ? m->name : m->id).c_str());
        if (!m->folder.empty()) fprintf(f, "\t@%s", m->folder.c_str());
        if (!m->alias.empty()) fprintf(f, "\t=%s", m->alias.c_str());
        if (m->sep_center || m->sep_bold || m->sep_closed) fprintf(f, "\t!%s%s%s", m->sep_center ? "c" : "", m->sep_bold ? "b" : "", m->sep_closed ? "x" : "");
        fputs("\n", f);
    }
    for (auto &x : g_exclusive) fprintf(f, "*|%s\n", x.c_str());
    bool ok = !ferror(f); if (fclose(f) || !ok) return;
    MoveFileExW(t.c_str(), cfg().c_str(), MOVEFILE_REPLACE_EXISTING);
}
static std::vector<ModP> read_list()
{
    std::vector<ModP> r; FILE *f = _wfopen(cfg().c_str(), L"rb"); if (!f) return r;
    char l[2400]; while (fgets(l, sizeof l, f)) {
        l[strcspn(l, "\r\n")] = 0; if (l[0] == '*' && l[1] == '|') { if (l[2]) g_exclusive.insert(l + 2); continue; }
        if (!strchr("01=", l[0]) || l[1] != '|') continue;
        auto m = std::make_shared<Mod>(); std::string s = l + 2; size_t t = s.find('\t'); m->sep = l[0] == '='; m->enabled = l[0] == '1'; (m->sep ? m->name : m->id) = s.substr(0, t);
        while (t != std::string::npos) {
            size_t e = s.find('\t', t + 1); std::string v = s.substr(t + 1, e == std::string::npos ? e : e - t - 1); t = e;
            if (v.size() < 2) continue;
            if (v[0] == '@') m->folder = v.substr(1); else if (v[0] == '=') m->alias = v.substr(1);
            else if (v[0] == '!') { m->sep_center = v.find('c') != v.npos; m->sep_bold = v.find('b') != v.npos; m->sep_closed = v.find('x') != v.npos; }
        }
        r.push_back(m);
    }
    fclose(f); return r;
}
void mods_normalize(std::vector<ModP> &mods) // each folder becomes one block, where its first mod was
{
    std::vector<ModP> out; std::vector<bool> used(mods.size());
    std::function<void(const std::string &)> emit = [&](const std::string &P) {
        std::set<std::string> done;
        for (size_t i = 0; i < mods.size(); i++) {
            if (used[i]) continue;
            const std::string &f = mods[i]->folder; if (f == P) { used[i] = true; out.push_back(mods[i]); continue; }
            if (P.empty() ? f.empty() : !(f.size() > P.size() && !f.compare(0, P.size(), P) && f[P.size()] == '/')) continue;
            std::string child = f.substr(0, f.find('/', P.empty() ? 0 : P.size() + 1)); if (done.insert(child).second) emit(child);
        }
    };
    emit(""); mods.swap(out);
}
void mods_move(const Mod &m, bool up)
{
    int at = -1, to = -1; for (int i = 0; i < (int)g_mods.size(); i++) if (g_mods[i].get() == &m) at = i;
    if (at < 0) return;
    for (int i = at + (up ? -1 : 1); i >= 0 && i < (int)g_mods.size() && to < 0; i += up ? -1 : 1) if (g_mods[i]->folder == m.folder && !(g_mods[i]->sep && g_mods[i]->name.empty())) to = i;
    if (to < 0) return;
    ModP p = g_mods[at]; g_mods.erase(g_mods.begin() + at); g_mods.insert(g_mods.begin() + to, p); mods_normalize(g_mods);
}
void mods_enable(Mod &m, bool on)
{
    m.enabled = on; m.fresh = false; if (!on || m.folder.empty() || !g_exclusive.count(m.folder)) return;
    for (auto &o : g_mods) if (o.get() != &m && o->folder == m.folder) o->enabled = false;
}
static void build_index() // g_mods_mtx held
{
    auto x = std::make_shared<Index>();
    for (size_t i = g_mods.size(); i--;) { // from the bottom up, so the top one comes first
        ModP &m = g_mods[i]; if (!m->enabled || m->broken) continue;
        x->keep.push_back(m);
        for (int k = 0; k < (int)m->files.size(); k++) {
            auto r = x->first.emplace(m->files[k].hash, -1); x->refs.push_back({ m.get(), k, r.first->second }); r.first->second = (int)x->refs.size() - 1;
        }
    }
    { std::lock_guard<std::mutex> lk(s_idx_mtx); s_idx = x; }
    InterlockedIncrement(&g_index_gen);
}
void mods_changed() { save_list(); build_index(); gamedir_changed(); }

static void scan()
{
    std::vector<ModP> old, found; { std::lock_guard<std::mutex> lk(g_mods_mtx); old = g_mods; }
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((mods_dir() + L"\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            bool folder = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY; const wchar_t *x = wcsrchr(d.cFileName, L'.');
            if (d.cFileName[0] == L'.' || (!folder && (!x || _wcsicmp(x, L".mgsv")))) continue;
            std::string id = narrow(d.cFileName); uint64_t stamp = (((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime) + d.nFileSizeLow;
            ModP same; for (auto &o : old) if (o->id == id && !folder && !o->is_folder && o->stamp == stamp && !o->broken) same = o;
            if (same) { found.push_back(same); continue; }
            auto m = std::make_shared<Mod>(); m->id = m->name = id; m->stamp = stamp; m->is_folder = folder; m->path = mods_dir() + L"\\" + d.cFileName;
            if (folder) walk(*m, m->path, ""); else m->broken = !load_zip(*m);
            if (m->is_ih || m->is_ihhook) m->needs_ih = false;
            put("  %s (%s): %d file(s), %d of them packs, %d for the game folder%s%s", m->name.c_str(), id.c_str(), (int)m->files.size(), m->packs, (int)m->game.size(), m->is_ih ? ", this is Infinite Heaven" : m->is_ihhook ? ", this is IHHook" : "", m->broken ? ", NOT READABLE" : "");
            found.push_back(m);
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    // the saved order, then new mods on top (of those, the last by name goes highest)
    std::lock_guard<std::mutex> lk(g_mods_mtx); std::vector<ModP> saved = g_mods.empty() ? read_list() : g_mods, list; int fresh = 0;
    std::sort(found.begin(), found.end(), [](const ModP &a, const ModP &b) { return _stricmp(a->id.c_str(), b->id.c_str()) > 0; });
    for (auto &m : found) {
        bool known = false; for (auto &s : saved) if (!s->sep && s->id == m->id) known = true;
        if (!known) { m->enabled = g_set.new_mods_enabled; m->fresh = true; fresh++; list.push_back(m); }
    }
    for (auto &s : saved) {
        if (s->sep) { list.push_back(s); continue; }
        for (auto &m : found) if (m->id == s->id) { if (m != s) { m->enabled = s->enabled; m->folder = s->folder; m->alias = s->alias; } m->fresh = false; if (std::find(list.begin(), list.end(), m) == list.end()) list.push_back(m); }
    }
    mods_normalize(list); int total = (int)found.size();
    g_mods = list; mods_changed(); int on = 0; for (auto &m : g_mods) on += m->enabled;
    feed("%d mod(s), %d enabled%s", total, on, fresh ? (", " + std::to_string(fresh) + " new").c_str() : "");
}
void mods_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; X_FPK = hash("x.fpk") >> 51; X_FPKD = hash("x.fpkd") >> 51; for (int i = 0; i < 7; i++) g_tex_type[i] = hash(i ? ("x." + std::to_string(i) + ".ftexs").c_str() : "x.ftex") >> 51;
    CreateDirectoryW(mods_dir().c_str(), 0);
    put("# loading mods, the top of the list wins"); scan(); gamedir_start();
}
static void run(DWORD (WINAPI *fn)(void *), void *arg) { HANDLE t = CreateThread(0, 0, fn, arg, 0, 0); if (t) CloseHandle(t); }
static volatile LONG s_scan_lock;
static DWORD WINAPI scan_thread(void *) { scan(); g_scanning = false; InterlockedExchange(&s_scan_lock, 0); return 0; }
void mods_rescan() { if (!s_hash || InterlockedExchange(&s_scan_lock, 1)) return; g_scanning = true; run(scan_thread, 0); }

static int copy_tree(const std::wstring &from, const std::wstring &to)
{
    CreateDirectoryW(to.c_str(), 0); int n = 0; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((from + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue;
        std::wstring a = from + L"\\" + d.cFileName, b = to + L"\\" + d.cFileName;
        n += (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? copy_tree(a, b) : CopyFileW(a.c_str(), b.c_str(), TRUE) != 0;
    } while (FindNextFileW(h, &d));
    FindClose(h); return n;
}
static DWORD WINAPI add_thread(void *p)
{
    std::unique_ptr<std::vector<std::wstring>> paths((std::vector<std::wstring> *)p); int n = 0;
    for (auto &src : *paths) {
        std::wstring nm = src.substr(src.find_last_of(L"\\/") + 1), to = mods_dir() + L"\\" + nm; std::string label = narrow(nm); DWORD at = GetFileAttributesW(src.c_str());
        bool folder = at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY); size_t dot = nm.rfind(L'.');
        if (nm.empty() || at == INVALID_FILE_ATTRIBUTES) { feed("Not found: %s", label.c_str()); continue; }
        if (!folder && (dot == std::wstring::npos || _wcsicmp(nm.c_str() + dot, L".mgsv"))) { feed("%s: only .mgsv files and folders can be added", label.c_str()); continue; }
        if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES) { feed("%s is already in the mods folder", label.c_str()); continue; }
        if (folder ? copy_tree(src, to) > 0 : CopyFileW(src.c_str(), to.c_str(), TRUE)) { n++; feed("Added %s", label.c_str()); } else feed("Could not copy %s", label.c_str());
    }
    if (n) mods_rescan();
    return 0;
}
void mods_add(std::vector<std::wstring> paths) { if (!paths.empty()) run(add_thread, new std::vector<std::wstring>(std::move(paths))); }
static volatile LONG s_picking;
static DWORD WINAPI pick_thread(void *)
{
    std::vector<wchar_t> b(65536); OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = g_game_hwnd; o.lpstrFilter = L"Mods (*.mgsv)\0*.mgsv\0All files\0*.*\0"; o.lpstrFile = b.data(); o.nMaxFile = (DWORD)b.size(); o.lpstrTitle = L"Add mods";
    o.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR; std::vector<std::wstring> paths;
    if (GetOpenFileNameW(&o)) { std::wstring first = b.data(); const wchar_t *p = b.data() + first.size() + 1; if (!*p) paths.push_back(first); else for (; *p; p += wcslen(p) + 1) paths.push_back(first + L"\\" + p); }
    InterlockedExchange(&s_picking, 0); mods_add(paths); return 0;
}
void mods_add_dialog() { if (!InterlockedExchange(&s_picking, 1)) run(pick_thread, 0); } // one picker at a time
