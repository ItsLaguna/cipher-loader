// Backups of the list of mods, in cipher\backups. A .cipherlist holds only the list: its order, folders, separators, given names, and what is on.
// A .zip has the same list in it (cipher-list.txt) and the mods themselves (mods/...), not compressed, because most of what is in them already is.
// Putting one back: its mods go into cipher\mods first, and the next scan then takes over its list (mods_apply).
#include "common.h"
#include <time.h>
#include <zlib.h>
#include <algorithm>
static const char LIST[] = "cipher-list.txt";
static std::mutex s_mtx; static BackupState s_st; static volatile LONG s_running, s_stop;
BackupState backup_state() { std::lock_guard<std::mutex> lk(s_mtx); return s_st; }
void backup_cancel() { InterlockedExchange(&s_stop, 1); }
void backup_seen() { std::lock_guard<std::mutex> lk(s_mtx); s_st.added.clear(); }
std::wstring backup_dir() { return g_home + L"\\backups"; }
static void progress(uint64_t done, uint64_t total) { std::lock_guard<std::mutex> lk(s_mtx); s_st.percent = total ? (int)(done * 100 / total) : 0; }
static bool ends(const std::string &s, const char *x) { const size_t n = strlen(x); return s.size() > n && !_stricmp(s.c_str() + s.size() - n, x); }
static bool there(const std::wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

// ---- .zip files, also over 4 GB ----
struct Entry { std::string name; uint32_t crc = 0; uint64_t size = 0, packed = 0, at = 0; int method = 0; };
static uint16_t g16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t g32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint64_t g64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static bool get(HANDLE h, uint64_t at, void *to, uint32_t n)
{
    for (uint32_t done = 0; done < n;) { OVERLAPPED o = {}; o.Offset = (DWORD)(at + done); o.OffsetHigh = (DWORD)((at + done) >> 32); DWORD w = 0; if (!ReadFile(h, (uint8_t *)to + done, n - done, &w, &o) || !w) return false; done += w; }
    return true;
}
struct File { HANDLE h; File(const std::wstring &p, bool write = false) { h = CreateFileW(p.c_str(), write ? GENERIC_WRITE : GENERIC_READ, write ? 0 : FILE_SHARE_READ | FILE_SHARE_DELETE, 0, write ? CREATE_ALWAYS : OPEN_EXISTING, 0, 0); } ~File() { close(); } bool ok() const { return h != INVALID_HANDLE_VALUE; } bool close() { bool r = !ok() || CloseHandle(h); h = INVALID_HANDLE_VALUE; return r; } };
static bool entries(HANDLE h, std::vector<Entry> *out)
{
    LARGE_INTEGER fs; if (!GetFileSizeEx(h, &fs) || fs.QuadPart < 22) return false; const uint64_t all = fs.QuadPart;
    std::vector<uint8_t> b((size_t)std::min<uint64_t>(all, 65557)); if (!get(h, all - b.size(), b.data(), (uint32_t)b.size())) return false;
    size_t e = b.size() - 22; while (g32(&b[e]) != 0x06054b50) if (!e--) return false;
    uint64_t count = g16(&b[e + 10]), size = g32(&b[e + 12]), at = g32(&b[e + 16]);
    if (e >= 20 && g32(&b[e - 20]) == 0x07064b50) { uint8_t z[56]; if (!get(h, g64(&b[e - 12]), z, 56) || g32(z) != 0x06064b50) return false; count = g64(z + 32); size = g64(z + 40); at = g64(z + 48); }
    if (size > 0x10000000 || at > all || size > all - at) return false;
    b.assign((size_t)size, 0); if (size && !get(h, at, b.data(), (uint32_t)size)) return false;
    for (uint64_t i = 0, p = 0; i < count; i++) {
        if (p + 46 > size || g32(&b[p]) != 0x02014b50) return false; const uint32_t nl = g16(&b[p + 28]), xl = g16(&b[p + 30]), cl = g16(&b[p + 32]); if (p + 46 + nl + xl + cl > size) return false;
        Entry x; x.method = g16(&b[p + 10]); x.crc = g32(&b[p + 16]); x.packed = g32(&b[p + 20]); x.size = g32(&b[p + 24]); x.at = g32(&b[p + 42]); x.name.assign((char *)&b[p + 46], nl); for (char &c : x.name) if (c == '\\') c = '/';
        for (uint32_t q = 0; q + 4 <= xl;) { const uint8_t *f = &b[p + 46 + nl + q]; const uint32_t n = g16(f + 2); if (q + 4 + n > xl) break; if (g16(f) == 1) { uint32_t k = 4; for (uint64_t *v : { &x.size, &x.packed, &x.at }) if (*v == 0xffffffff && k + 8 <= 4 + n) { *v = g64(f + k); k += 8; } } q += 4 + n; }
        out->push_back(x); p += 46 + nl + xl + cl;
    }
    return true;
}
static bool take(HANDLE h, const Entry &e, HANDLE to, std::string *text, uint64_t *done, uint64_t total) // to a file, or a small one as text
{
    uint8_t l[30]; if (!get(h, e.at, l, 30) || g32(l) != 0x04034b50 || (e.method && e.method != 8) || (!e.method && e.packed != e.size)) return false;
    uint64_t at = e.at + 30 + g16(l + 26) + g16(l + 28), left = e.packed, out = 0; std::vector<uint8_t> in(1 << 20), o(1 << 20); uint32_t crc = 0; bool ok = true, end = false; z_stream z = {}; if (e.method && inflateInit2(&z, -15) != Z_OK) return false;
    auto give = [&](const uint8_t *p, uint32_t n) { crc = crc32(crc, p, n); out += n; if (done) *done += n, progress(*done, total); if (out > e.size) return false; if (text) { text->append((const char *)p, n); return true; } DWORD w = 0; return !n || (WriteFile(to, p, n, &w, 0) && w == n); };
    while (ok && left && !end) {
        const uint32_t n = (uint32_t)std::min<uint64_t>(left, in.size()); if (s_stop || !get(h, at, in.data(), n)) { ok = false; break; } at += n; left -= n; if (!e.method) { ok = give(in.data(), n); continue; }
        z.next_in = in.data(); z.avail_in = n; do { z.next_out = o.data(); z.avail_out = (uInt)o.size(); const int r = inflate(&z, Z_NO_FLUSH); if (r != Z_OK && r != Z_STREAM_END && r != Z_BUF_ERROR) ok = false; else ok = give(o.data(), (uint32_t)(o.size() - z.avail_out)); end = r == Z_STREAM_END; } while (ok && !end && !z.avail_out);
    }
    if (e.method) inflateEnd(&z); return ok && out == e.size && crc == e.crc;
}
namespace { struct Writer {
    HANDLE h; uint64_t at = 0; std::vector<uint8_t> dir; uint64_t n = 0;
    static void p16(std::vector<uint8_t> &b, uint32_t v) { b.push_back((uint8_t)v); b.push_back((uint8_t)(v >> 8)); }
    static void p32(std::vector<uint8_t> &b, uint32_t v) { p16(b, v); p16(b, v >> 16); }
    static void p64(std::vector<uint8_t> &b, uint64_t v) { p32(b, (uint32_t)v); p32(b, (uint32_t)(v >> 32)); }
    bool out(const void *p, uint32_t k) { DWORD w = 0; if (k && (!WriteFile(h, p, k, &w, 0) || w != k)) return false; at += k; return true; }
    static std::vector<uint8_t> head(const std::string &name, uint32_t crc, uint32_t size) { std::vector<uint8_t> b; p32(b, 0x04034b50); p16(b, 20); p16(b, 0x800); p16(b, 0); p16(b, 0); p16(b, 0x5b9f); p32(b, crc); p32(b, size); p32(b, size); p16(b, (uint32_t)name.size()); p16(b, 0); b.insert(b.end(), name.begin(), name.end()); return b; }
    bool add(const std::string &name, const uint8_t *text, uint32_t len, HANDLE from, uint64_t *done, uint64_t total) // a text or a file
    {
        const uint64_t start = at; uint32_t crc = 0, size = len; auto b = head(name, 0, 0); if (!out(b.data(), (uint32_t)b.size())) return false;
        if (text) { crc = crc32(0, text, len); if (!out(text, len)) return false; }
        else { size = 0; std::vector<uint8_t> c(1 << 20); for (;;) { DWORD r = 0; if (s_stop || !ReadFile(from, c.data(), (DWORD)c.size(), &r, 0)) return false; if (!r) break; if ((uint64_t)size + r >= 0xffffffffu) return false; crc = crc32(crc, c.data(), r); size += r; if (!out(c.data(), r)) return false; *done += r; progress(*done, total); } }
        b = head(name, crc, size); LARGE_INTEGER p; p.QuadPart = (LONGLONG)start; DWORD w = 0; if (!SetFilePointerEx(h, p, 0, FILE_BEGIN) || !WriteFile(h, b.data(), (DWORD)b.size(), &w, 0) || w != b.size()) return false; p.QuadPart = (LONGLONG)at; if (!SetFilePointerEx(h, p, 0, FILE_BEGIN)) return false;
        const bool far_ = start >= 0xffffffffu; auto &d = dir; p32(d, 0x02014b50); p16(d, far_ ? 45 : 20); p16(d, far_ ? 45 : 20); p16(d, 0x800); p16(d, 0); p16(d, 0); p16(d, 0x5b9f); p32(d, crc); p32(d, size); p32(d, size); p16(d, (uint32_t)name.size()); p16(d, far_ ? 12 : 0); p16(d, 0); p16(d, 0); p16(d, 0); p32(d, 0); p32(d, far_ ? 0xffffffffu : (uint32_t)start);
        d.insert(d.end(), name.begin(), name.end()); if (far_) { p16(d, 1); p16(d, 8); p64(d, start); } n++; return true;
    }
    bool finish()
    {
        const uint64_t start = at; for (size_t i = 0; i < dir.size(); i += 1 << 20) if (!out(&dir[i], (uint32_t)std::min<size_t>(1 << 20, dir.size() - i))) return false;
        std::vector<uint8_t> b; if (start >= 0xffffffffu || n >= 0xffff) { const uint64_t z = at; p32(b, 0x06064b50); p64(b, 44); p16(b, 45); p16(b, 45); p32(b, 0); p32(b, 0); p64(b, n); p64(b, n); p64(b, dir.size()); p64(b, start); p32(b, 0x07064b50); p32(b, 0); p64(b, z); p32(b, 1); }
        p32(b, 0x06054b50); p32(b, 0); const uint32_t k = (uint32_t)std::min<uint64_t>(n, 0xffff); p16(b, k); p16(b, k); p32(b, (uint32_t)dir.size()); p32(b, (uint32_t)std::min<uint64_t>(start, 0xffffffffu)); p16(b, 0); return out(b.data(), (uint32_t)b.size());
    }
}; }

// ---- what there is ----
static void files_in(const std::wstring &dir, const std::string &rel, std::vector<std::pair<std::string, std::wstring>> *out, uint64_t *size)
{
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do { if (!wcscmp(d.cFileName, L".") || !wcscmp(d.cFileName, L"..")) continue; const std::string r = rel + "/" + narrow(d.cFileName); const std::wstring p = dir + L"\\" + d.cFileName; if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { files_in(p, r, out, size); continue; } out->push_back({ r, p }); *size += (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow; } while (FindNextFileW(h, &d));
    FindClose(h);
}
static uint64_t gather(std::vector<std::pair<std::string, std::wstring>> *out, bool only_on) // the files of all mods in the list
{
    std::vector<ModP> l; { std::lock_guard<std::mutex> lk(g_mods_mtx); l = g_mods; } uint64_t size = 0;
    for (auto &m : l) { if (m->sep || (only_on && !m->enabled)) continue; if (m->is_folder) { files_in(m->path, "mods/" + m->id, out, &size); continue; } WIN32_FILE_ATTRIBUTE_DATA a; if (GetFileAttributesExW(m->path.c_str(), GetFileExInfoStandard, &a)) { out->push_back({ "mods/" + m->id, m->path }); size += (uint64_t)a.nFileSizeHigh << 32 | a.nFileSizeLow; } }
    return size;
}
// Infinite Heaven's settings are after the list, below this line, those that are not at their defaults. Its save file is only read. Cipher's add-on
// for it (put_back in gamedir.cpp) sets them, right away or the next time Infinite Heaven runs.
static const char IH[] = "# Infinite Heaven's settings\n";
static std::string text_of(const std::wstring &p) { std::string t; File f(p); LARGE_INTEGER n; if (f.ok() && GetFileSizeEx(f.h, &n) && n.QuadPart < 16 << 20) { t.resize((size_t)n.QuadPart); if (!t.empty() && !get(f.h, 0, &t[0], (uint32_t)t.size())) t.clear(); } return t; }
static std::string ih_now() // "" if it has never run
{
    const std::string s = text_of(g_home.substr(0, g_home.find_last_of(L"\\/")) + L"\\mod\\saves\\ih_save.lua"); size_t at = s.find("this.evars={"); if (at == std::string::npos) return ""; std::string r = IH; at = s.find('\n', at);
    while (at != std::string::npos) {
        size_t e = s.find('\n', at + 1); std::string l = s.substr(at + 1, e == std::string::npos ? e : e - at - 1); at = e; l.erase(0, std::min(l.find_first_not_of(" \t"), l.size())); while (!l.empty() && strchr("\r, ", l.back())) l.pop_back(); if (l == "}") return r;
        if (!l.compare(0, 2, "[\"")) { const size_t q = l.find("\"]"); if (q == std::string::npos) continue; l = l.substr(2, q - 2) + l.substr(q + 2); } const size_t q = l.find('='); if (q == std::string::npos || !q) continue; char *end; strtod(l.c_str() + q + 1, &end); if (end == l.c_str() + q + 1 || *end) continue; r += l + "\n";
    }
    return "";
}
// Cipher's own settings are lines of the list that begin with "s|", which older versions of Cipher skip
static std::string own_now() { const std::string s = text_of(g_home + L"\\settings.ini"); std::string r; for (size_t at = 0; at < s.size();) { size_t e = s.find('\n', at); if (e == std::string::npos) e = s.size(); std::string l = s.substr(at, e - at); at = e + 1; while (!l.empty() && l.back() == '\r') l.pop_back(); if (!l.empty()) r += "s|" + l + "\n"; } return r; }
static std::string own_of(const std::string &t) { std::string r; for (size_t at = 0; at < t.size();) { size_t e = t.find('\n', at); if (e == std::string::npos) e = t.size(); if (!t.compare(at, 2, "s|")) r += t.substr(at + 2, e - at - 2) + "\n"; at = e + 1; } return r; }
static bool list_in(const std::wstring &path, std::string *text);
static std::string backup_text(const std::string &file) { const std::wstring p = backup_dir() + L"\\" + wide(file); std::string t; if (!ends(file, ".zip")) return text_of(p); return list_in(p, &t) ? t : ""; }
static void look() // reads what is in the folder again
{
    std::vector<Backup> l; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((backup_dir() + L"\\*").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) { do { std::string f = narrow(d.cFileName); const bool full = ends(f, ".zip"); if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || (!full && !ends(f, ".cipherlist"))) continue; Backup b; b.file = f; b.name = f.substr(0, f.rfind('.')); b.full = full; b.size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow; b.at = (int64_t)(((uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime) / 10000000 - 11644473600ull); l.push_back(b); } while (FindNextFileW(h, &d)); FindClose(h); }
    for (auto &b : l) { const std::string t = backup_text(b.file); const size_t k = t.find(IH); b.ih = k != std::string::npos; b.own = !own_of(t.substr(0, k)).empty(); }
    std::sort(l.begin(), l.end(), [](const Backup &a, const Backup &b) { return a.at != b.at ? a.at > b.at : a.name < b.name; });
    std::vector<std::pair<std::string, std::wstring>> f; const uint64_t size = gather(&f, false); f.clear(); const uint64_t on = gather(&f, true); std::lock_guard<std::mutex> lk(s_mtx); s_st.list = l; s_st.mods_size = size; s_st.on_size = on; s_st.ready = true;
}

// ---- the work, on a thread of its own ----
namespace { struct Job { int what; std::string name; bool ih, only_on, own; }; } enum { SAVE_LIST, SAVE_FULL, PUT_BACK, ON_OFF, REMOVE, LOOK };
static bool write_text(const std::wstring &to, const std::string &t) { File f(to, true); DWORD w = 0; const bool ok = f.ok() && WriteFile(f.h, t.data(), (DWORD)t.size(), &w, 0) && w == t.size(); return f.close() && ok; }
static bool save_list(const std::string &name, bool only_on = false) { CreateDirectoryW(backup_dir().c_str(), 0); return write_text(backup_dir() + L"\\" + wide(name) + L".cipherlist", mods_list_text(only_on) + own_now() + ih_now()); }
static void save_full(const std::string &name, bool only_on)
{
    CreateDirectoryW(backup_dir().c_str(), 0); std::vector<std::pair<std::string, std::wstring>> f; const uint64_t total = gather(&f, only_on); const std::string text = mods_list_text(only_on) + own_now() + ih_now(); const std::wstring to = backup_dir() + L"\\" + wide(name) + L".zip", part = to + L".part"; uint64_t done = 0;
    ULARGE_INTEGER room; if (GetDiskFreeSpaceExW(backup_dir().c_str(), &room, 0, 0) && room.QuadPart < total + (64 << 20)) { feed("! There is not enough space for this backup: it needs %.1f GB", total / 1073741824.); return; }
    std::string bad; bool ok; { File o(part, true); Writer w{ o.h }; ok = o.ok() && w.add(LIST, (const uint8_t *)text.data(), (uint32_t)text.size(), 0, 0, 0);
        for (auto &x : f) { if (!ok) break; File in(x.second); if (!in.ok() || !w.add(x.first, nullptr, 0, in.h, &done, total)) { ok = false; bad = x.first.substr(5); } }
        ok = ok && w.finish(); ok = o.close() && ok; }
    if (ok) ok = MoveFileExW(part.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
    if (ok) feed("Saved the backup %s, with %s", name.c_str(), only_on ? "the mods that are on" : "all mods"); else { DeleteFileW(part.c_str()); if (s_stop) feed("The backup was cancelled"); else feed("! The backup could not be saved%s%s", bad.empty() ? "" : ", it stopped at ", bad.c_str()); }
}
static bool harmless(const std::string &r) // a name from a .zip that stays inside of the folder
{
    if (r.empty() || r[0] == '/' || r.find_first_of(":*?\"<>|") != std::string::npos) return false;
    for (size_t p = 0; p <= r.size();) { size_t e = r.find('/', p); if (e == std::string::npos) e = r.size(); const std::string s = r.substr(p, e - p); if (s.empty() || s == "." || s == ".." || s.back() == ' ' || s.back() == '.') return false; p = e + 1; } return true;
}
static bool list_in(const std::wstring &path, std::string *text)
{
    File f(path); std::vector<Entry> l; if (!f.ok() || !entries(f.h, &l)) return false; for (auto &e : l) if (e.name == LIST && e.size < 16 << 20) return take(f.h, e, 0, text, nullptr, 0); return false;
}
bool backup_is(const std::wstring &path) { std::string t; if (ends(narrow(path), ".cipherlist")) return true; return ends(narrow(path), ".zip") && list_in(path, &t); }
static bool bring_mods(const std::wstring &path, const std::string &list) // those that are not here
{
    File f(path); std::vector<Entry> l; if (!f.ok() || !entries(f.h, &l)) return false; std::map<std::string, std::vector<const Entry *>> mods; uint64_t total = 0, done = 0; int n = 0; bool ok = true; const std::set<std::string> miss = mods_missing(list);
    for (auto &e : l) if (!e.name.compare(0, 5, "mods/") && e.name.back() != '/') { const std::string r = e.name.substr(5), id = r.substr(0, r.find('/')); if (!miss.count(id) || !harmless(r) || there(mods_dir() + L"\\" + wide(id))) continue; mods[id].push_back(&e); total += e.size; }
    ULARGE_INTEGER room; if (GetDiskFreeSpaceExW(g_home.c_str(), &room, 0, 0) && room.QuadPart < total + (64 << 20)) { feed("! There is not enough space to put these mods back: they need %.1f GB", total / 1073741824.); return false; }
    const std::wstring tmp = backup_dir() + L"\\" + L"part"; int k = 0;
    for (auto &m : mods) { // each one is made elsewhere first, so that no half of it is ever in the mods folder
        const std::wstring at = tmp + std::to_wstring(GetTickCount()) + L"_" + std::to_wstring(k++); std::vector<std::wstring> made, dirs; bool good = true;
        for (auto e : m.second) { std::wstring to = at; const std::string r = e->name.substr(5); for (size_t p = r.find('/'); p != std::string::npos; ) { if (std::find(dirs.begin(), dirs.end(), to) == dirs.end()) { CreateDirectoryW(to.c_str(), 0); dirs.push_back(to); } const size_t q = r.find('/', p + 1); to += L"\\" + wide(r.substr(p + 1, q == std::string::npos ? q : q - p - 1)); p = q; }
            File o(to, true); made.push_back(to); good = o.ok() && take(f.h, *e, o.h, nullptr, &done, total); good = o.close() && good; if (!good) break; }
        if (good) good = MoveFileExW(at.c_str(), (mods_dir() + L"\\" + wide(m.first)).c_str(), 0);
        if (good) { n++; continue; } for (auto &x : made) DeleteFileW(x.c_str()); for (size_t i = dirs.size(); i--;) RemoveDirectoryW(dirs[i].c_str()); if (s_stop) return false; ok = false; feed("! %s could not be taken out of the backup", m.first.c_str());
    }
    if (n) feed("Put %d mod%s back from the backup", n, n == 1 ? "" : "s"); (void)ok; return true;
}
static void put_back(const Job &j)
{
    const std::wstring path = backup_dir() + L"\\" + wide(j.name); std::string text = backup_text(j.name), ih; const bool full = ends(j.name, ".zip"); if (const size_t k = text.find(IH); k != std::string::npos) { ih = text.substr(k + sizeof IH - 1); text.resize(k); if (j.ih) ih = "all\n" + ih; else ih.clear(); }
    if (!mods_list_ok(text)) { feed("! The backup %s can't be read, nothing was changed", j.name.c_str()); return; }
    if (full && j.what == PUT_BACK && !bring_mods(path, text)) { feed(s_stop ? "Cancelled, the list stays as it was" : "! Nothing was changed in the list"); mods_rescan(); return; }
    if (!save_list("Before the last restore")) { feed("! The list of now could not be kept, so nothing was changed"); return; } mods_apply(text, j.what == PUT_BACK, j.name.substr(0, j.name.rfind('.')));
    if (const std::string own = j.own ? own_of(text) : ""; !own.empty()) { const std::wstring to = g_home + L"\\settings_restored.ini"; if (write_text(to + L".new", own) && MoveFileExW((to + L".new").c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) feed("Cipher's settings come back the next time the game starts"); else feed("! Cipher's settings could not be put back"); }
    if (ih.empty()) return; const std::wstring ask = g_home + L"\\ih_restore.txt"; if (!write_text(ask + L".new", ih) || !MoveFileExW((ask + L".new").c_str(), ask.c_str(), MOVEFILE_REPLACE_EXISTING)) { feed("! Infinite Heaven's settings could not be put back"); return; }
    { std::lock_guard<std::mutex> lk(s_mtx); s_st.busy = 3; } std::string say; for (int i = 0; i < 40 && !s_stop; i++) { Sleep(100); say = text_of(ask); if (!say.compare(0, 4, "done") || !say.compare(0, 4, "some")) break; say.clear(); }
    if (say.empty()) feed("Infinite Heaven's settings come back the next time it runs, in a mission or the Aerial Command Center"); else { const int n = atoi(say.c_str() + 5); feed("Infinite Heaven: %d setting%s changed%s", n, n == 1 ? "" : "s", say[0] == 's' ? ". Those of add-ons that aren't running yet come after a restart" : ""); }
}
static DWORD WINAPI work(void *p)
{
    std::unique_ptr<Job> j((Job *)p); if (j->what == SAVE_LIST) feed(save_list(j->name, j->only_on) ? "Saved the list as %s" : "! The list could not be saved as %s", j->name.c_str());
    else if (j->what == SAVE_FULL) save_full(j->name, j->only_on); else if (j->what == PUT_BACK || j->what == ON_OFF) put_back(*j);
    else if (j->what == REMOVE) feed(DeleteFileW((backup_dir() + L"\\" + wide(j->name)).c_str()) ? "Deleted the backup %s" : "! The backup %s could not be deleted", j->name.c_str());
    look(); { std::lock_guard<std::mutex> lk(s_mtx); s_st.busy = 0; } InterlockedExchange(&s_running, 0); return 0;
}
static bool start(int what, const std::string &name, bool ih = false, bool only_on = false, bool own = false)
{
    if (InterlockedExchange(&s_running, 1)) return false; InterlockedExchange(&s_stop, 0); { std::lock_guard<std::mutex> lk(s_mtx); s_st.busy = what == SAVE_FULL ? 1 : what == PUT_BACK ? 2 : 0; s_st.percent = 0; }
    HANDLE t = CreateThread(0, 0, work, new Job{ what, name, ih, only_on, own }, 0, 0); if (t) CloseHandle(t); else InterlockedExchange(&s_running, 0); return t;
}
bool backup_save(const std::string &name, bool full, bool only_on) { return start(full ? SAVE_FULL : SAVE_LIST, name, false, only_on); }
bool backup_restore(const std::string &file, bool only_on_off, bool ih, bool own) { return start(only_on_off ? ON_OFF : PUT_BACK, file, ih, false, own); }
bool backup_delete(const std::string &file) { return start(REMOVE, file); }
bool backup_refresh() { return start(LOOK, ""); }
bool backup_add(const std::wstring &from) // one that was dropped on the game or picked: it goes to the others, and the window asks what to do with it
{
    CreateDirectoryW(backup_dir().c_str(), 0); const std::wstring nm = from.substr(from.find_last_of(L"\\/") + 1), to = backup_dir() + L"\\" + nm;
    if (_wcsicmp(from.c_str(), to.c_str()) && !there(to)) { const std::wstring part = to + L".part"; if (!CopyFileW(from.c_str(), part.c_str(), FALSE) || !MoveFileExW(part.c_str(), to.c_str(), 0)) { DeleteFileW(part.c_str()); feed("Could not copy %s", narrow(nm).c_str()); return false; } }
    look(); std::lock_guard<std::mutex> lk(s_mtx); s_st.added = narrow(nm); return true;
}
