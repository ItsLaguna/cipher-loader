// The mods in cipher\mods: .mgsv files (read in place) and plain folders.
#include "common.h"
#include <time.h>
#include <set>
#include <zlib.h>
#include <algorithm>
#include <functional>
#include <commdlg.h>
std::mutex g_mods_mtx; std::vector<ModP> g_mods; volatile bool g_scanning; volatile LONG g_index_gen;
static uint64_t (*s_hash)(const char *); uint64_t g_pack_type[2];
#define X_FPK g_pack_type[0]
#define X_FPKD g_pack_type[1]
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
void loaded_forget_pack(uint64_t h) { std::lock_guard<std::mutex> lk(s_load_mtx); s_loaded.erase(h); }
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
uint64_t mods_hash(const std::string &rel) { return hash_rel(rel); }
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
static bool load_zip(Mod &m, std::vector<ModFile> *all = nullptr) // all: only list what is in it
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
        if (all) all->push_back(f);
        else if (!_stricmp(f.rel.c_str(), "metadata.xml")) { if (uint8_t *x = zip_read(m.h, f.at, f.csize, f.size)) { read_info(m, std::string((char *)x, f.size)); free(x); } }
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
// mods.cfg, top = highest priority, or lowest with last_wins in the settings: "1|file name" or "0|file name", "=|title" a separator, "*|folder" one
// where only one mod can be on. Then optional fields after tabs: @folder, =given name, !c centered b bold x closed, #page on Nexus Mods.
static std::wstring cfg() { return g_home + L"\\mods.cfg"; }
std::set<std::string> g_exclusive;
static std::string list_text(bool names, bool only_on = false) // g_mods_mtx held. names: also what the mods call themselves, for backups. only_on: without the mods that are off
{
    std::string t; auto clean = [](std::string s) { for (char &c : s) if ((unsigned char)c < 32) c = ' '; return s.substr(0, 300); };
    for (auto &m : g_mods) {
        if (only_on && !m->sep && !m->enabled) continue;
        t += std::string(m->sep ? "=" : m->enabled ? "1" : "0") + "|" + (m->sep ? m->name : m->id);
        if (!m->folder.empty()) t += "\t@" + m->folder;
        if (!m->alias.empty()) t += "\t=" + m->alias;
        if (m->page) t += "\t#" + std::to_string(m->page);
        if (m->wins) t += "\t^1";
        if (m->sep_center || m->sep_bold || m->sep_closed) t += std::string("\t!") + (m->sep_center ? "c" : "") + (m->sep_bold ? "b" : "") + (m->sep_closed ? "x" : "");
        if (names && !m->sep && !m->broken && m->name != m->id) t += "\t~" + clean(m->name);
        t += "\n";
    }
    for (auto &x : g_exclusive) t += "*|" + x + "\n";
    return t;
}
static void save_list() // g_mods_mtx held
{
    std::wstring t = cfg() + L".new"; FILE *f = _wfopen(t.c_str(), L"wb"); if (!f) return; const std::string s = list_text(false); fwrite(s.data(), 1, s.size(), f);
    bool ok = !ferror(f); if (fclose(f) || !ok) return;
    MoveFileExW(t.c_str(), cfg().c_str(), MOVEFILE_REPLACE_EXISTING);
}
static std::vector<ModP> list_of(const std::string &all, std::set<std::string> *exclusive)
{
    std::vector<ModP> r; for (size_t at = 0; at < all.size();) {
        size_t end = all.find('\n', at); if (end == std::string::npos) end = all.size(); std::string l = all.substr(at, end - at); at = end + 1; while (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.size() < 2 || l[1] != '|') continue; if (l[0] == '*') { if (l[2]) exclusive->insert(l.substr(2)); continue; }
        if (!strchr("01=", l[0])) continue;
        auto m = std::make_shared<Mod>(); std::string s = l.substr(2); size_t t = s.find('\t'); m->sep = l[0] == '='; m->enabled = l[0] == '1'; (m->sep ? m->name : m->id) = s.substr(0, t);
        while (t != std::string::npos) {
            size_t e = s.find('\t', t + 1); std::string v = s.substr(t + 1, e == std::string::npos ? e : e - t - 1); t = e;
            if (v.size() < 2) continue;
            if (v[0] == '@') m->folder = v.substr(1); else if (v[0] == '=') m->alias = v.substr(1); else if (v[0] == '#') m->page = std::max(0, atoi(v.c_str() + 1)); else if (v[0] == '^') m->wins = true; else if (v[0] == '~') m->name = v.substr(1);
            else if (v[0] == '!') { m->sep_center = v.find('c') != v.npos; m->sep_bold = v.find('b') != v.npos; m->sep_closed = v.find('x') != v.npos; }
        }
        r.push_back(m);
    }
    return r;
}
static std::vector<ModP> read_list()
{
    std::string t; FILE *f = _wfopen(cfg().c_str(), L"rb"); if (!f) return {}; char b[4096]; while (size_t n = fread(b, 1, sizeof b, f)) t.append(b, n); fclose(f); return list_of(t, &g_exclusive);
}
// Backups (backup.cpp). A mod that has another file name by now is still found by its own name, which is how an update of it looks.
static ModP same_mod(const std::vector<ModP> &here, const Mod &m, const std::vector<ModP> &want)
{
    for (auto &h : here) if (!h->sep && !_stricmp(h->id.c_str(), m.id.c_str())) return h;
    if (!m.name.empty()) for (auto &h : here) if (!h->sep && h->name == m.name) { bool other = false; for (auto &w : want) other |= !w->sep && !_stricmp(w->id.c_str(), h->id.c_str()); if (!other) return h; } return nullptr;
}
std::string mods_list_text(bool only_on) { std::lock_guard<std::mutex> lk(g_mods_mtx); return "# A list of mods, saved by Cipher " CIPHER_VERSION "\n" + list_text(true, only_on); }
bool mods_list_ok(const std::string &t) { std::set<std::string> x; return !t.empty() && !list_of(t, &x).empty(); }
std::set<std::string> mods_missing(const std::string &t) { std::set<std::string> x, r; auto w = list_of(t, &x); std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : w) if (!m->sep && !same_mod(g_mods, *m, w)) r.insert(m->id); return r; }
namespace { struct Apply { std::string text, name; bool all; }; } static std::mutex s_apply_mtx; static std::unique_ptr<Apply> s_apply; // for the next scan
void mods_apply(const std::string &t, bool all, const std::string &name) { { std::lock_guard<std::mutex> lk(s_apply_mtx); s_apply.reset(new Apply{ t, name, all }); } mods_rescan(); }
static void take_over(const Apply &a, std::vector<ModP> *list) // g_mods_mtx held
{
    std::set<std::string> only; const auto want = list_of(a.text, &only); std::vector<ModP> out; std::set<ModP> seen; std::string missing; int gone = 0;
    for (auto &w : want) {
        if (w->sep) { out.push_back(w); continue; } ModP m = same_mod(*list, *w, want); if (!m) { if (gone++ < 5) missing += (missing.empty() ? "" : ", ") + (w->alias.empty() ? w->name.empty() ? w->id : w->name : w->alias); continue; } if (!seen.insert(m).second) continue;
        m->enabled = w->enabled; m->fresh = false; if (a.all) m->folder = w->folder, m->alias = w->alias, m->page = w->page ? w->page : m->page, m->wins = w->wins; out.push_back(m);
    }
    int off = 0; for (auto &m : *list) if (!m->sep && !seen.count(m)) { off += m->enabled; m->enabled = false; m->fresh = false; out.push_back(m); }
    if (a.all) { *list = out; g_exclusive = only; } else { std::set<std::string> had; for (auto &m : *list) if (!m->sep && m->enabled && !m->folder.empty() && g_exclusive.count(m->folder) && !had.insert(m->folder).second) m->enabled = false; }
    feed(a.all ? "Restored the list from %s" : "Turned mods on and off as in %s", a.name.c_str()); if (off) feed("%d mod%s not in it, now off", off, off == 1 ? " was" : "s were");
    if (gone) feed("! %d mod%s of it %s not in your mods folder: %s%s", gone, gone == 1 ? "" : "s", gone == 1 ? "is" : "are", missing.c_str(), gone > 5 ? "..." : "");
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
static const char TPP[] = "Assets/tpp/script/lib/Tpp.lua", TPPMAIN[] = "Assets/tpp/script/lib/TppMain.lua";
std::vector<ModP> mods_order() { auto l = g_mods; if (g_set.last_wins) std::reverse(l.begin(), l.end()); std::stable_partition(l.begin(), l.end(), [](const ModP &m) { return m->wins; }); return l; }
static std::vector<std::pair<ModP, std::set<uint64_t>>> s_hold; // for side ops that the game already knows about: see gamedir.cpp
void mods_hold(const ModP &m, const std::set<uint64_t> &files) { for (auto &s : s_hold) if (s.first == m) { s.second.insert(files.begin(), files.end()); return; } s_hold.push_back({ m, files }); }
static bool is_text(const ModFile &f) { return !f.rel.compare(0, 28, "Assets/tpp/pack/ui/lang/lang") && mods_is_pack(f.hash); }
static bool has_side_ops(const Mod &m) { for (auto &f : m.game) if (!gamedir_key(f.rel).compare(0, 11, "mod/quests/")) return true; return false; }
static std::mutex s_text_mtx; static std::map<uint64_t, std::map<std::string, bool>> s_text_from; // text packs that the game has read, and whose texts were in them. true: it only adds some, and replaces none
void mods_texts_note(uint64_t hash, const std::string &id, bool only_adds) { std::lock_guard<std::mutex> lk(s_text_mtx); auto &s = s_text_from[hash]; if (id.empty()) s.clear(); else s[id] = only_adds; }
bool loaded_same(uint64_t hash, const std::string &was, const std::string &is, const std::string &mod) // a pack of texts comes from many mods, and some of its texts can be there before their mod is on
{
    if (was == is) return true; if (was.empty() || was[0] == '!') return false;
    std::lock_guard<std::mutex> lk(s_text_mtx); auto t = s_text_from.find(hash); if (t == s_text_from.end()) return false;
    const auto f = t->second.find(mod); const bool there = f != t->second.end(); return ("|" + is + "|").find("|" + mod + "|") != std::string::npos ? there : !there || f->second; // off: texts that it only added do no harm
}
bool mods_texts_there(const Mod &m) { std::lock_guard<std::mutex> lk(s_text_mtx); for (auto &f : m.files) if (is_text(f)) { auto t = s_text_from.find(f.hash); if (t != s_text_from.end() && !t->second.count(m.id)) return false; } return true; }
static void build_index() // g_mods_mtx held
{
    auto x = std::make_shared<Index>(); auto l = mods_order(); bool ih = false; for (auto &m : l) ih |= m->is_ih && m->enabled && !m->broken;
    for (size_t i = l.size(); i--;) { // from the bottom up, so the top one comes first
        ModP &m = l[i]; if (!m->enabled || m->broken) continue;
        x->keep.push_back(m);
        for (int k = 0; k < (int)m->files.size(); k++) {
            if (ih && !m->extras.empty() && (m->files[k].rel == TPP || m->files[k].rel == TPPMAIN)) continue; // Infinite Heaven runs what this mod adds
            auto r = x->first.emplace(m->files[k].hash, -1); x->refs.push_back({ m.get(), k, r.first->second }); r.first->second = (int)x->refs.size() - 1;
        }
    }
    if (ih) for (auto &m : l) if (!m->enabled && !m->broken && !m->sep && has_side_ops(*m)) for (int k = 0; k < (int)m->files.size(); k++) if (is_text(m->files[k])) x->texts[m->files[k].hash].push_back({ m, k });
    for (auto &s : s_hold) { // only what nobody else has
        bool any = false; for (int k = 0; k < (int)s.first->files.size(); k++) if (const uint64_t h = s.first->files[k].hash; s.second.count(h) && x->first.emplace(h, (int)x->refs.size()).second) { x->refs.push_back({ s.first.get(), k, -1 }); any = true; }
        if (any) x->keep.push_back(s.first);
    }
    { std::lock_guard<std::mutex> lk(s_idx_mtx); s_idx = x; }
    InterlockedIncrement(&g_index_gen);
}
void mods_changed() { save_list(); build_index(); gamedir_changed(); }

// ---- new files: from Add mods, and .zip files as downloaded ----
// They wait in cipher\incoming and go to cipher\mods from there. One that is a newer version of a mod
// that is already there takes its place in the list, and the old file goes to cipher\old (emptied at the next start).
static uint64_t stamp_of(const FILETIME &t, DWORD size) { return (((uint64_t)t.dwHighDateTime << 32) | t.dwLowDateTime) + size; }
static std::mutex s_new_mtx; static std::set<std::wstring> s_new; // names of files being added that were downloaded lately
static bool lately(const std::wstring &path) // written, or put where it is, in the last two days. Some browsers give a download the date it has on the server
{
    HANDLE h = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    FILE_BASIC_INFO b = {}; bool ok = GetFileInformationByHandleEx(h, FileBasicInfo, &b, sizeof b); CloseHandle(h); FILETIME t; GetSystemTimeAsFileTime(&t); int64_t now = (int64_t)stamp_of(t, 0);
    return ok && now - std::max(b.LastWriteTime.QuadPart, b.ChangeTime.QuadPart) < 2 * 864000000000ll;
}
static std::wstring real_path(const std::wstring &p) // where it really is, "" if that can't be found out
{
    HANDLE h = CreateFileW(p.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, 0); if (h == INVALID_HANDLE_VALUE) return L"";
    std::vector<wchar_t> b(4096); DWORD n = GetFinalPathNameByHandleW(h, b.data(), (DWORD)b.size(), 0); CloseHandle(h); return n && n < b.size() ? std::wstring(b.data(), n) : L"";
}
// A .mgsv goes to cipher\old, which is emptied at the next start, because the game may be reading from it
// right now. A folder goes to cipher\deleted and stays there: it can hold someone's own work, so Cipher
// never deletes what is in it. Links are left alone, because moving one under Wine moves what it points to.
bool mods_delete(const ModP &p)
{
    static int n; auto i = std::find(g_mods.begin(), g_mods.end(), p); if (i == g_mods.end() || p->sep || g_scanning) return false;
    if (GetFileAttributesW(p->path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        std::wstring dir = real_path(mods_dir()), it = real_path(p->path), want = dir + L"\\" + p->path.substr(p->path.find_last_of(L'\\') + 1);
        if (dir.empty() || it.empty() || _wcsicmp(it.c_str(), want.c_str())) { feed("! %s was not deleted: it is a link to another place. Remove the link from cipher\\mods yourself, then press Rescan.", p->shown().c_str()); return false; }
    }
    std::wstring dir = g_home + (p->is_folder ? L"\\deleted" : L"\\old"), to; CreateDirectoryW(dir.c_str(), 0);
    if (p->is_folder) { to = dir + L"\\" + wide(p->id); for (int k = 2; GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES; k++) to = dir + L"\\" + wide(p->id) + L" (" + std::to_wstring(k) + L")"; }
    else to = dir + L"\\" + std::to_wstring(GetTickCount()) + L"_d" + std::to_wstring(n++) + L".mgsv";
    if (!MoveFileExW(p->path.c_str(), to.c_str(), 0)) { DWORD e = GetLastError(); if (e != ERROR_FILE_NOT_FOUND) { feed("! %s could not be deleted (error %lu)", p->shown().c_str(), e); return false; } }
    g_mods.erase(i); page_version_set(p->id, ""); feed("Deleted %s", p->shown().c_str()); mods_changed(); return true;
}
static bool was_new(const std::wstring &name) { std::lock_guard<std::mutex> lk(s_new_mtx); return s_new.erase(name) > 0; }
struct Hint { int page = 0; bool off = false, recent = false; }; // what a .zip says about a mod from it
static std::map<std::string, Hint> s_hints; static std::map<std::string, std::string> s_renamed; // s_renamed: old id -> new id. Both only used while scanning
static std::wstring incoming() { return g_home + L"\\incoming"; }
static bool same_text(const std::string &a, const std::string &b) { return !_stricmp(a.c_str(), b.c_str()); }
int page_in_name(const std::string &zip) // "IHHook_1226_r25_2026-09-22T04-45Z_JyUdJDbsN.zip" or "Zeta_IH_Add-on-1309-r22-1690401437.zip": Nexus Mods puts the page in the name
{
    std::string n = zip.substr(0, zip.rfind('.')); // without ".zip", and without " (1)" from downloading it twice
    if (!n.empty() && n.back() == ')') { size_t o = n.rfind('('); if (o != std::string::npos && o + 2 < n.size() && n.find_first_not_of("0123456789", o + 1) == n.size() - 1) { n.erase(o); while (!n.empty() && n.back() == ' ') n.pop_back(); } }
    for (char &c : n) if (c == ' ') c = '_';
    auto split = [&](char sep) { std::vector<std::string> v; size_t p = 0, e; do { e = n.find(sep, p); v.push_back(n.substr(p, e == std::string::npos ? e : e - p)); p = e + 1; } while (e != std::string::npos); return v; };
    auto digits = [](const std::string &t) { return !t.empty() && t.size() < 8 && t.find_first_not_of("0123456789") == std::string::npos; };
    auto a = split('_'); for (size_t i = 2; i < a.size(); i++) if (a[i].size() == 17 && a[i][4] == '-' && a[i][10] == 'T' && a[i][16] == 'Z') { // name, page, version, date. A file without a version has none in the name either
        int k = digits(a[i - 2]) ? (int)i - 2 : digits(a[i - 1]) ? (int)i - 1 : 0; if (k < 1 || (k > 1 && digits(a[k - 1])) || atoi(a[k].c_str()) < 10) return 0; // more numbers, or a small one: can't tell
        return atoi(a[k].c_str());
    }
    auto b = split('-'); // without a version, only "-" comes after the page
    for (size_t i = 1; i + 1 < b.size(); i++) if (digits(b[i])) { // name, page, version (dots are dashes), and the time as a number in newer ones
        int k = atoi(b[i].c_str()); if (k < 10 || k >= 10000) return 0; // more likely part of the name
        for (size_t v = i + 1; v < b.size(); v++) { if (b[v].empty()) continue; const char *t = b[v].c_str(); while (isalpha((unsigned char)*t)) t++; if (!isdigit((unsigned char)*t)) return 0; } // not a version, so that wasn't the page
        return k;
    }
    return 0;
}
static bool put_file(const std::wstring &to, const uint8_t *b, size_t n)
{
    HANDLE h = CreateFileW(to.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true; for (size_t at = 0; ok && at < n;) { DWORD w = 0, k = (DWORD)std::min<size_t>(n - at, 1 << 24); ok = WriteFile(h, b + at, k, &w, 0) && w == k; at += w; }
    ok &= CloseHandle(h) != 0; if (!ok) DeleteFileW(to.c_str());
    return ok;
}
static void unpack_zip(const std::wstring &path, const std::string &label) // takes the .mgsv files out, then deletes the .zip
{
    Mod z; z.path = path; std::vector<ModFile> l; if (!load_zip(z, &l)) { feed("! %s is not readable, is the download complete?", label.c_str()); return; }
    std::vector<ModFile> m; for (auto &f : l) if (f.rel.size() > 5 && same_text(f.rel.substr(f.rel.size() - 5), ".mgsv")) m.push_back(f);
    if (m.empty()) { feed("! There is no .mgsv in %s, so it was left alone", label.c_str()); return; }
    int page = page_in_name(label); bool all = true, recent = was_new(path.substr(path.find_last_of(L'\\') + 1));
    put("  %s: page %d in its name, %s", label.c_str(), page, recent ? "a recent download" : "not a recent download");
    CreateDirectoryW(incoming().c_str(), 0);
    for (auto &f : m) {
        std::string name = f.rel.substr(f.rel.rfind('/') + 1); for (char &c : name) if (strchr(":*?\"<>|", c)) c = '_';
        uint8_t *b = zip_read(z.h, f.at, f.csize, f.size); bool ok = b && crc32(0, b, f.size) == f.crc && put_file(incoming() + L"\\" + wide(name), b, f.size); free(b);
        if (ok) s_hints[name] = { page, m.size() > 1, recent }; else { all = false; feed("! %s could not be taken out of %s", name.c_str(), label.c_str()); }
    }
    CloseHandle(z.h); z.h = INVALID_HANDLE_VALUE; if (!all) return;
    if (!DeleteFileW(path.c_str())) feed("! %s could not be deleted", label.c_str());
    if (m.size() > 1) feed("%s holds %d mods. New ones start turned off, so you can pick", label.c_str(), (int)m.size());
}
static bool same_file(const std::wstring &a, const std::wstring &b)
{
    HANDLE x = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0), y = CreateFileW(b.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    LARGE_INTEGER n, k; bool same = x != INVALID_HANDLE_VALUE && y != INVALID_HANDLE_VALUE && GetFileSizeEx(x, &n) && GetFileSizeEx(y, &k) && n.QuadPart == k.QuadPart; std::vector<uint8_t> p(1 << 20), q(1 << 20);
    for (int64_t at = 0; same && at < n.QuadPart; at += p.size()) { uint32_t c = (uint32_t)std::min<int64_t>(p.size(), n.QuadPart - at); same = read_at(x, at, p.data(), c) && read_at(y, at, q.data(), c) && !memcmp(p.data(), q.data(), c); }
    if (x != INVALID_HANDLE_VALUE) CloseHandle(x);
    if (y != INVALID_HANDLE_VALUE) CloseHandle(y);
    return same;
}
// Many mods add a script of their own, list it in the game's Tpp.lua, and have it called from TppMain.lua.
// Infinite Heaven has its own versions of those two, so either the mod or Infinite Heaven would stop
// working. The added script is all that matters, and Infinite Heaven can run it (see gamedir.cpp).
static void find_extras(Mod &m)
{
    static const char *const GAME[] = { "Tpp","TppAnimal","TppAnimalBlock","TppCassette","TppCheckPoint","TppClock","TppDbgStr32","TppDebug","TppDefine","TppDemo","TppDemoBlock","TppDevelopFile","TppEmblem","TppEneFova","TppEnemy","TppException","TppFreeHeliRadio","TppGVars","TppGeneInter","TppGimmick","TppHelicopter","TppHero","TppInterrogation","TppLandingZone","TppLocation","TppMain","TppMarker","TppMath","TppMbFreeDemo","TppMission","TppMovie","TppPackList","TppPaz","TppPlayer","TppQuest","TppRadio","TppRanking","TppRatBird","TppReinforceBlock","TppResult","TppRevenge","TppReward","TppSave","TppScriptBlock","TppSequence","TppSound","TppStory","TppTelop","TppTerminal","TppTrap","TppTrophy","TppTutorial","TppUI","TppVarInit","TppWeather" };
    int tpp = -1, main = -1; for (size_t i = 0; i < m.files.size(); i++) { if (m.files[i].rel == TPP) tpp = (int)i; if (m.files[i].rel == TPPMAIN) main = (int)i; }
    if (tpp < 0 || main < 0 || m.is_ih) return;
    auto text = [&](int i) { size_t n = 0; uint8_t *b = mods_read(m, m.files[i], &n); std::string s(b ? (char *)b : "", b ? n : 0); free(b); return s; };
    std::string list = text(tpp), calls = text(main);
    for (size_t i = 0; i < m.files.size(); i++) {
        const std::string &r = m.files[i].rel; static const std::string DIR = "Assets/tpp/script/lib/"; if (r.compare(0, DIR.size(), DIR) || r.size() < DIR.size() + 5 || r.compare(r.size() - 4, 4, ".lua")) continue;
        std::string n = r.substr(DIR.size(), r.size() - DIR.size() - 4); bool plain = !n.empty() && n.size() < 60 && !isdigit((unsigned char)n[0]); for (char c : n) plain &= isalnum((unsigned char)c) || c == '_';
        for (auto g : GAME) plain &= n != g;
        if (plain && list.find("/" + r) != std::string::npos) m.extras.push_back({ n, (int)i, calls.find(n + ".Update") != std::string::npos });
    }
}
static ModP load_mod(const std::string &id, const std::wstring &path, uint64_t stamp, bool folder)
{
    auto m = std::make_shared<Mod>(); m->id = m->name = id; m->stamp = stamp; m->is_folder = folder; m->path = path;
    if (folder) walk(*m, path, ""); else m->broken = !load_zip(*m);
    if (m->is_ih || m->is_ihhook) m->needs_ih = false;
    if (!m->broken) find_extras(*m);
    return m;
}
static void take_in(std::vector<ModP> &found)
{
    std::vector<std::string> names; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((incoming() + L"\\*.mgsv").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do { const wchar_t *x = wcsrchr(d.cFileName, L'.'); if (x && !_wcsicmp(x, L".mgsv")) names.push_back(narrow(d.cFileName)); } while (FindNextFileW(h, &d));
    FindClose(h);
    for (auto &id : names) {
        std::wstring from = incoming() + L"\\" + wide(id), to = mods_dir() + L"\\" + wide(id); std::string name, version, author; bool bad;
        { ModP m = load_mod(id, from, 0, false); bad = m->broken; name = m->name; version = m->version; author = m->author; }
        if (was_new(wide(id))) s_hints[id].recent = true;
        if (bad) { feed("! %s is damaged, or not a .mgsv mod", id.c_str()); DeleteFileW(from.c_str()); s_hints.erase(id); continue; }
        ModP old; for (auto &m : found) if (same_text(m->id, id)) old = m; // the same file name, or the same mod in a newer version
        if (!old && name != id && !version.empty()) for (auto &m : found) if (!m->is_folder && !m->broken && same_text(m->name, name) && same_text(m->author, author) && !m->version.empty() && version_cmp(version, m->version) > 0 && (!old || version_cmp(m->version, old->version) > 0)) old = m;
        if (old && same_text(old->id, id) && same_file(old->path, from)) { s_hints[id].recent = true; feed("%s is already in the mods folder", id.c_str()); DeleteFileW(from.c_str()); continue; } // adding it again says: this is what there is
        if (old) {
            static int n; std::wstring away = g_home + L"\\old"; CreateDirectoryW(away.c_str(), 0); away += L"\\" + std::to_wstring(GetTickCount()) + L"_" + std::to_wstring(n++) + L".mgsv";
            if (!MoveFileExW(old->path.c_str(), away.c_str(), 0)) { feed("! %s could not be replaced (error %lu)", old->id.c_str(), GetLastError()); continue; }
            if (!MoveFileExW(from.c_str(), to.c_str(), 0)) { feed("! %s could not be put in the mods folder (error %lu)", id.c_str(), GetLastError()); MoveFileExW(away.c_str(), old->path.c_str(), 0); continue; }
            found.erase(std::remove(found.begin(), found.end(), old), found.end()); page_version_set(old->id, ""); if (old->id != id) s_renamed[old->id] = id;
            if (!old->version.empty() && old->version != version) feed("Updated %s, %s to %s", name.c_str(), old->version.c_str(), version.c_str()); else feed("Replaced %s", name.c_str());
        } else if (MoveFileExW(from.c_str(), to.c_str(), 0)) feed("Added %s", name.c_str());
        else { feed("! %s could not be put in the mods folder (error %lu)", id.c_str(), GetLastError()); continue; }
        WIN32_FILE_ATTRIBUTE_DATA a = {}; GetFileAttributesExW(to.c_str(), GetFileExInfoStandard, &a); found.push_back(load_mod(id, to, stamp_of(a.ftLastWriteTime, a.nFileSizeLow), false));
    }
    RemoveDirectoryW(incoming().c_str());
}

static void scan()
{
    std::unique_ptr<Apply> job; { std::lock_guard<std::mutex> lk(s_apply_mtx); job = std::move(s_apply); } // before looking at the folder, so that the mods that came with it are found
    std::vector<std::wstring> zips;
    std::vector<ModP> old, found; { std::lock_guard<std::mutex> lk(g_mods_mtx); old = g_mods; }
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((mods_dir() + L"\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            bool folder = d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY; const wchar_t *x = wcsrchr(d.cFileName, L'.');
            if (d.cFileName[0] != L'.' && !folder && x && !_wcsicmp(x, L".zip")) zips.push_back(d.cFileName);
            if (d.cFileName[0] == L'.' || (!folder && (!x || _wcsicmp(x, L".mgsv")))) continue;
            std::string id = narrow(d.cFileName); uint64_t stamp = stamp_of(d.ftLastWriteTime, d.nFileSizeLow);
            ModP same; for (auto &o : old) if (o->id == id && !folder && !o->is_folder && o->stamp == stamp && !o->broken) same = o;
            if (same) { found.push_back(same); continue; }
            found.push_back(load_mod(id, mods_dir() + L"\\" + d.cFileName, stamp, folder));
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    for (auto &z : zips) { std::lock_guard<std::mutex> lk(s_new_mtx); WIN32_FILE_ATTRIBUTE_DATA a; FILETIME t; GetSystemTimeAsFileTime(&t); if (GetFileAttributesExW((mods_dir() + L"\\" + z).c_str(), GetFileExInfoStandard, &a) && stamp_of(t, 0) - stamp_of(a.ftLastWriteTime, 0) < 2 * 864000000000ull) s_new.insert(z); } // put there by hand: only its own date counts
    for (auto &z : zips) if (const std::wstring p = mods_dir() + L"\\" + z; backup_is(p)) { if (backup_add(p)) DeleteFileW(p.c_str()); } else unpack_zip(mods_dir() + L"\\" + z, narrow(z));
    take_in(found);
    for (auto &m : found) if (std::find(old.begin(), old.end(), m) == old.end()) put("  %s (%s): %d file(s), %d of them packs, %d for the game folder%s%s", m->name.c_str(), m->id.c_str(), (int)m->files.size(), m->packs, (int)m->game.size(), m->is_ih ? ", this is Infinite Heaven" : m->is_ihhook ? ", this is IHHook" : "", m->broken ? ", NOT READABLE" : "");
    // the saved order, then new mods on top (of those, the last by name goes highest)
    std::lock_guard<std::mutex> lk(g_mods_mtx); std::vector<ModP> saved = g_mods.empty() ? read_list() : g_mods, list; int fresh = 0;
    for (auto &m : saved) { auto n = m->sep ? s_renamed.end() : s_renamed.find(m->id); if (n == s_renamed.end()) continue; auto c = std::make_shared<Mod>(); c->id = n->second; c->enabled = m->enabled; c->folder = m->folder; c->alias = m->alias; c->page = m->page; c->wins = m->wins; m = c; } // an update with another file name keeps its place
    s_renamed.clear(); std::sort(found.begin(), found.end(), [](const ModP &a, const ModP &b) { return _stricmp(a->id.c_str(), b->id.c_str()) > 0; });
    for (auto &m : found) {
        bool known = false; for (auto &s : saved) if (!s->sep && s->id == m->id) known = true;
        if (!known) { m->enabled = g_set.new_mods_enabled && !(s_hints.count(m->id) && s_hints[m->id].off); m->fresh = true; fresh++; list.push_back(m); }
    }
    for (auto &s : saved) {
        if (s->sep) { list.push_back(s); continue; }
        for (auto &m : found) if (m->id == s->id) { if (m != s) { m->enabled = s->enabled; m->folder = s->folder; m->alias = s->alias; m->page = s->page; m->wins = s->wins; } m->fresh = false; if (std::find(list.begin(), list.end(), m) == list.end()) list.push_back(m); }
    }
    for (auto &m : list) { auto t = s_hints.find(m->id); if (m->sep || t == s_hints.end() || !t->second.page || m->page || t->second.page == nexus_page(m->website)) continue; m->page = t->second.page; put("  %s: page %d on Nexus Mods, from the name of its .zip", m->name.c_str(), m->page); }
    bool recent = false; for (auto &h : s_hints) if (h.second.recent) { recent = true; page_version_set(h.first, "?" + std::to_string((long long)time(nullptr))); }
    if (g_set.last_wins && fresh) { std::reverse(list.begin(), list.begin() + fresh); std::rotate(list.begin(), list.begin() + fresh, list.end()); for (size_t i = list.size(); i--;) if (list[i]->sep && list[i]->folder.empty() && !list[i]->name.empty()) { list[i]->sep_closed = false; break; } } // where the highest ones are
    s_hints.clear(); if (job) take_over(*job, &list); mods_normalize(list); int total = (int)found.size();
    g_mods = list; mods_changed(); int on = 0; for (auto &m : g_mods) on += m->enabled;
    feed("%d mod(s), %d enabled%s", total, on, fresh ? (", " + std::to_string(fresh) + " new").c_str() : "");
    if (recent && updates_state().checked) updates_check();
}
void mods_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; X_FPK = hash("x.fpk") >> 51; X_FPKD = hash("x.fpkd") >> 51; for (int i = 0; i < 7; i++) g_tex_type[i] = hash(i ? ("x." + std::to_string(i) + ".ftexs").c_str() : "x.ftex") >> 51;
    CreateDirectoryW(mods_dir().c_str(), 0);
    put("# loading mods, the %s of the list wins", g_set.last_wins ? "bottom" : "top"); scan(); gamedir_start();
}
static void run(DWORD (WINAPI *fn)(void *), void *arg) { HANDLE t = CreateThread(0, 0, fn, arg, 0, 0); if (t) CloseHandle(t); }
static volatile LONG s_scan_lock;
static volatile LONG s_again; // asked for while one was running
static DWORD WINAPI scan_thread(void *) { do scan(); while (InterlockedExchange(&s_again, 0)); g_scanning = false; InterlockedExchange(&s_scan_lock, 0); if (InterlockedExchange(&s_again, 0)) mods_rescan(); return 0; }
void mods_rescan() { if (!s_hash) return; if (InterlockedExchange(&s_scan_lock, 1)) { InterlockedExchange(&s_again, 1); return; } g_scanning = true; run(scan_thread, 0); }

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
        const wchar_t *x = dot == std::wstring::npos ? L"" : nm.c_str() + dot; if (!folder && backup_is(src)) { backup_add(src); continue; } bool mgsv = !folder && !_wcsicmp(x, L".mgsv"), zip = !folder && !_wcsicmp(x, L".zip");
        if (!folder && !mgsv && !zip) { feed(!_wcsicmp(x, L".7z") || !_wcsicmp(x, L".rar") ? "%s: this kind of archive has to be extracted first" : "%s: only .mgsv, .zip and folders can be added", label.c_str()); continue; }
        if (!folder && !_wcsicmp(src.c_str(), to.c_str())) { n++; continue; } // picked in the mods folder itself
        if (folder) { if (GetFileAttributesW(to.c_str()) != INVALID_FILE_ATTRIBUTES) feed("%s is already in the mods folder", label.c_str()); else if (copy_tree(src, to) > 0) { n++; feed("Added %s", label.c_str()); } else feed("Could not copy %s", label.c_str()); continue; }
        if (mgsv) { CreateDirectoryW(incoming().c_str(), 0); to = incoming() + L"\\" + nm; } // the scan takes it from there
        if (lately(src)) { std::lock_guard<std::mutex> lk(s_new_mtx); s_new.insert(nm); }
        std::wstring part = to + L".part"; if (CopyFileW(src.c_str(), part.c_str(), FALSE) && MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) n++; else { DeleteFileW(part.c_str()); feed("Could not copy %s", label.c_str()); }
    }
    if (n) mods_rescan();
    return 0;
}
void mods_add(std::vector<std::wstring> paths) { if (!paths.empty()) run(add_thread, new std::vector<std::wstring>(std::move(paths))); }
static volatile LONG s_picking;
static DWORD WINAPI pick_thread(void *)
{
    std::vector<wchar_t> b(65536); OPENFILENAMEW o = {}; o.lStructSize = sizeof o; o.hwndOwner = g_game_hwnd; o.lpstrFilter = L"Mods (*.mgsv, *.zip)\0*.mgsv;*.zip;*.cipherlist\0All files\0*.*\0"; o.lpstrFile = b.data(); o.nMaxFile = (DWORD)b.size(); o.lpstrTitle = L"Add mods";
    o.Flags = OFN_ALLOWMULTISELECT | OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR; std::vector<std::wstring> paths;
    if (GetOpenFileNameW(&o)) { std::wstring first = b.data(); const wchar_t *p = b.data() + first.size() + 1; if (!*p) paths.push_back(first); else for (; *p; p += wcslen(p) + 1) paths.push_back(first + L"\\" + p); }
    InterlockedExchange(&s_picking, 0); mods_add(paths); return 0;
}
void mods_add_dialog() { if (!InterlockedExchange(&s_picking, 1)) run(pick_thread, 0); } // one picker at a time
