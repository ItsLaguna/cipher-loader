// Files that mods want in the game folder (IHHook's DLL, Infinite Heaven's and Zeta's scripts), the
// snakebite.xml Infinite Heaven reads, and the list of mods that change the same file.
//
// These files have to be real ones: IHHook and the scripts open them on their own. Cipher keeps a list
// of what it put there (cipher\gamefiles.cfg). A file that was there before goes to cipher\backup and
// comes back when the mod is turned off. A file that was changed since is never deleted, it goes to
// cipher\kept, and comes back when the same version of the mod is turned on again.
#include "common.h"
#include <sstream>
#include "fpk.h"
#include <zlib.h>
#include <algorithm>
struct Own { std::string rel, mod; uint32_t crc; bool backup; };
struct Want { ModP m; const ModFile *f; };
typedef std::map<std::string, Own> Owned; typedef std::map<std::string, Want> Wanted;
static Owned s_own; static std::map<std::string, std::pair<std::string, uint32_t>> s_boot; // s_boot: what was there when the game started, mod and version
static std::mutex s_mtx; static std::shared_ptr<const GameDir> s_now = std::make_shared<GameDir>(); static HANDLE s_wake; static std::map<std::string, int> s_failed;
std::shared_ptr<const GameDir> gamedir_get() { std::lock_guard<std::mutex> lk(s_mtx); return s_now; }

std::string gamedir_key(const std::string &rel) { std::string k = rel; for (char &c : k) c = c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; return k; }
bool gamedir_refused(const std::string &rel)
{
    static const char *const NO[] = { "mgsvtpp.exe","mgsvmgo.exe","steam_api64.dll","steam_appid.txt","version_info.txt","chunk0.dat","chunk1.dat","chunk2.dat","chunk3.dat","texture0.dat","texture1.dat","texture2.dat","texture3.dat","texture4.dat","00.dat","01.dat","snakebite.xml","msacm32.dll" };
    std::string k = gamedir_key(rel); if (k.empty() || k.size() > 200 || !k.compare(0, 7, "cipher/") || !k.compare(0, 7, "master/")) return true;
    for (auto n : NO) if (k == n) return true;
    for (size_t a = 0; a <= k.size();) { // each part of the path
        size_t b = std::min(k.find('/', a), k.size()); std::string p = k.substr(a, b - a); a = b + 1;
        if (p.empty() || p.back() == '.' || p.back() == ' ') return true; // also "." and ".."
        for (char c : p) if ((unsigned char)c < 32 || strchr(":*?\"<>|", c)) return true;
    }
    return false;
}
static bool is_dll(const std::string &k) { return k.size() > 4 && (!k.compare(k.size() - 4, 4, ".dll") || !k.compare(k.size() - 4, 4, ".asi")); } // loaded before Cipher runs

// ---- files ----
static std::wstring root() { return g_home.substr(0, g_home.size() - 6); } // with the backslash
static std::wstring slashes(const std::string &rel) { std::wstring w = wide(rel); for (wchar_t &c : w) if (c == L'/') c = L'\\'; return w; }
static std::wstring at(const std::string &rel) { return root() + slashes(rel); }
static std::wstring backup(const std::string &rel) { return g_home + L"\\backup\\" + slashes(rel); }
static std::wstring kept(const std::string &rel, uint32_t crc) { char b[12]; snprintf(b, sizeof b, ".%08x", crc); return g_home + L"\\kept\\" + slashes(rel) + wide(b); }
static bool there(const std::wstring &p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
static void make_dirs(const std::wstring &file) { for (size_t i = root().size(); (i = file.find(L'\\', i)) != std::wstring::npos; i++) CreateDirectoryW(file.substr(0, i).c_str(), 0); }
static bool move(const std::wstring &a, const std::wstring &b) { make_dirs(b); return MoveFileExW(a.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING) != 0; }
static bool crc_of(const std::wstring &p, uint32_t *crc)
{
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    std::vector<uint8_t> b(1 << 16); DWORD n = 0; uLong c = crc32(0, 0, 0); bool ok;
    while ((ok = ReadFile(h, b.data(), (DWORD)b.size(), &n, 0) != 0) && n) c = crc32(c, b.data(), n);
    CloseHandle(h); *crc = (uint32_t)c; return ok;
}
static bool write_file(const std::wstring &p, const void *d, size_t n)
{
    make_dirs(p); HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = WriteFile(h, d, (DWORD)n, &w, 0) && w == n; CloseHandle(h); if (!ok) DeleteFileW(p.c_str());
    return ok;
}
static bool set_aside(const std::wstring &p) // a DLL in use can't be deleted or replaced, but it can be moved out of the way
{
    static int n; wchar_t b[64]; swprintf(b, 64, L"\\old\\%lu_%d", GetTickCount(), n++); return move(p, g_home + b);
}
static bool drop(const std::wstring &p) { return DeleteFileW(p.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND || set_aside(p); }
static void empty_old()
{
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((g_home + L"\\old\\*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return;
    do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((g_home + L"\\old\\" + d.cFileName).c_str()); while (FindNextFileW(h, &d));
    FindClose(h); RemoveDirectoryW((g_home + L"\\old").c_str());
}

// ---- the list of what is ours: "+|version|had a backup|mod|file", or "-|file" for one that is gone ----
static std::wstring cfg() { return g_home + L"\\gamefiles.cfg"; }
static void line(FILE *f, const Own &o) { fprintf(f, "+|%08x|%d|%s|%s\n", o.crc, o.backup, o.mod.c_str(), o.rel.c_str()); }
static bool note_down(const Own *o, const std::string &gone) // written before the file changes, so a crash can't leave one behind that nobody knows about
{
    FILE *f = _wfopen(cfg().c_str(), L"ab"); if (!f) return false;
    if (o) line(f, *o); else fprintf(f, "-|%s\n", gone.c_str());
    return !fclose(f);
}
static void load_own()
{
    FILE *f = _wfopen(cfg().c_str(), L"rb"); if (!f) return;
    char l[1600]; while (fgets(l, sizeof l, f)) {
        size_t n = strcspn(l, "\r\n"); if (!l[n]) continue; // cut short
        l[n] = 0; std::string s = l;
        if (!s.compare(0, 2, "-|")) { s_own.erase(gamedir_key(s.substr(2))); continue; }
        size_t a = s.find('|', 13), b; if (s.compare(0, 2, "+|") || s.size() < 14 || s[10] != '|' || s[12] != '|' || a == std::string::npos) continue;
        b = a + 1; Own o = { s.substr(b), s.substr(13, a - 13), (uint32_t)strtoul(s.c_str() + 2, 0, 16), s[11] == '1' }; if (!gamedir_refused(o.rel)) s_own[gamedir_key(o.rel)] = o;
    }
    fclose(f);
}
static void save_own()
{
    std::wstring t = cfg() + L".new"; FILE *f = _wfopen(t.c_str(), L"wb"); if (!f) return;
    for (auto &o : s_own) line(f, o.second);
    bool ok = !ferror(f); if (fclose(f) || !ok) return;
    MoveFileExW(t.c_str(), cfg().c_str(), MOVEFILE_REPLACE_EXISTING);
}

// ---- putting files in and taking them out ----
static bool take_out(const std::string &key)
{
    Own o = s_own[key]; std::wstring p = at(o.rel); uint32_t c;
    if (there(p)) {
        if (!crc_of(p, &c)) return false;
        if (c == o.crc) { if (!drop(p)) return false; }
        else { if (!move(p, kept(o.rel, o.crc))) return false; feed("%s was changed since, so your version is kept", o.rel.c_str()); }
    }
    if (o.backup && there(backup(o.rel))) { if (!move(backup(o.rel), p)) return false; put("  the original %s is back", o.rel.c_str()); }
    note_down(0, o.rel); s_own.erase(key);
    for (std::wstring d = p; d.size() > root().size();) { d.resize(d.find_last_of(L'\\')); if (d.size() < root().size() || !RemoveDirectoryW(d.c_str())) break; } // folders left empty
    return true;
}
static bool put_in(const std::string &key, const Want &w)
{
    std::wstring p = at(w.f->rel), tmp = p + L".cipher-new"; size_t n = 0; uint32_t c; uint8_t *b = mods_read(*w.m, *w.f, &n);
    if (!b || crc32(0, b, (uInt)n) != w.f->crc) { free(b); feed("! %s in %s is damaged", w.f->rel.c_str(), w.m->name.c_str()); return false; }
    auto had = s_own.find(key); Own o = { w.f->rel, w.m->id, w.f->crc, had != s_own.end() && had->second.backup }; bool back = there(kept(o.rel, o.crc)), ok = true;
    if (there(p)) {
        if (!crc_of(p, &c)) ok = false;
        else if (had == s_own.end()) { // not ours
            if (there(backup(o.rel))) ok = move(p, kept(o.rel, c)); else { ok = move(p, backup(o.rel)); put("  %s was there already, moved to cipher\\backup", o.rel.c_str()); }
            o.backup = true;
        } else if (c != had->second.crc) { ok = move(p, kept(o.rel, had->second.crc)); feed("%s was changed since, so your version is in cipher\\kept", o.rel.c_str()); }
    }
    ok = ok && note_down(&o, ""); if (ok) s_own[key] = o;
    if (ok && back) { ok = move(kept(o.rel, o.crc), p); if (ok) feed("Your changed %s is back", o.rel.c_str()); }
    else if (ok) { ok = write_file(tmp, b, n); if (ok && !MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING)) ok = set_aside(p) && MoveFileExW(tmp.c_str(), p.c_str(), 0); if (!ok) DeleteFileW(tmp.c_str()); }
    free(b); if (!ok) feed("! %s could not be put in the game folder (error %lu)", o.rel.c_str(), GetLastError());
    return ok;
}

// ---- snakebite.xml: Infinite Heaven looks up which packs mods add in it ----
static std::string esc(const std::string &s) { std::string o; for (char c : s) { if (c == '&') o += "&amp;"; else if (c == '<') o += "&lt;"; else if (c == '>') o += "&gt;"; else if (c == '"') o += "&quot;"; else if ((unsigned char)c >= 32) o += c; } return o; }
static void write_xml(const std::vector<ModP> &on)
{
    std::wstring p = root() + L"snakebite.xml", bak = g_home + L"\\backup\\snakebite.xml"; std::string old; static bool told;
    if (FILE *f = _wfopen(p.c_str(), L"rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) old.append(b, n); fclose(f); }
    if (!old.empty() && old.find("Written by Cipher") == std::string::npos) {
        if (old.find("<ModEntry") != std::string::npos) {
            if (!told) { told = true; feed("! SnakeBite's list still has mods in it, so it is left alone"); put("!   If the game files are clean, delete snakebite.xml from the game folder. Otherwise remove those mods with SnakeBite first."); }
            return;
        }
        if (!move(p, bak)) return;
        old.clear();
    }
    if (on.empty()) { if (!old.empty()) DeleteFileW(p.c_str()); if (there(bak)) move(bak, p); return; }
    std::string x = "<?xml version=\"1.0\"?>\n<!-- Written by Cipher, for Infinite Heaven. Cipher writes it again on every start. -->\n<Settings>\n  <GameData DatHash=\"\">\n    <QarEntries />\n    <FpkEntries />\n    <FileEntries />\n  </GameData>\n  <Mods>\n";
    for (auto &m : on) {
        x += "    <ModEntry Name=\"" + esc(m->name) + "\" Version=\"" + esc(m->version) + "\" Author=\"" + esc(m->author) + "\" Website=\"" + esc(m->website) + "\">\n      <QarEntries>\n";
        for (auto &f : m->files) for (int i = 0; i < (m->files.size() == 1 ? 2 : 1); i++) x += "        <QarEntry FilePath=\"/" + esc(f.rel) + "\" />\n"; // a single one is listed twice, because Infinite Heaven's reader misses it otherwise
        x += "      </QarEntries>\n      <FpkEntries />\n      <FileEntries />\n    </ModEntry>\n";
    }
    x += "  </Mods>\n</Settings>\n"; if (x != old && !write_file(p, x.data(), x.size())) feed("! snakebite.xml could not be written");
}

// ---- mods that change the same file ----
static std::vector<Clash> find_clashes(const Index &x, const std::vector<ModP> &on)
{
    std::vector<Clash> r;
    for (auto &e : x.first) {
        int first = e.second; if (x.refs[first].next < 0) continue;
        const ModFile &top = x.file(first);
        if (!mods_is_pack(e.first)) {
            for (int k = x.refs[first].next; k >= 0; k = x.refs[k].next) { const ModFile &f = x.file(k); if (!f.crc || f.crc != top.crc || f.size != top.size) r.push_back({ x.refs[first].mod->id, x.refs[k].mod->id, top.rel, "" }); }
            continue;
        }
        struct Seen { const Mod *m; uint32_t crc, size; }; struct Arg { std::map<std::string, Seen> seen; const Mod *m; std::vector<Clash> *r; const std::string *rel; } a = { {}, 0, &r, &top.rel };
        for (int k = first; k >= 0; k = x.refs[k].next) { // packs are merged, so only the same file inside them counts
            size_t n = 0; uint8_t *b = mods_read(*x.refs[k].mod, x.file(k), &n); a.m = x.refs[k].mod;
            if (b) fpk_list({ b, n }, [](void *p, const char *name, const uint8_t *d, uint32_t size) {
                Arg &a = *(Arg *)p; Seen s = { a.m, (uint32_t)crc32(0, d, size), size }; auto i = a.seen.emplace(name, s); const Seen &w = i.first->second;
                if (!i.second && w.m != a.m && (w.crc != s.crc || w.size != size)) a.r->push_back({ w.m->id, a.m->id, *a.rel, name });
            }, &a);
            free(b);
        }
    }
    std::map<std::string, Want> top;
    for (auto &m : on) for (auto &f : m->game) { auto i = top.emplace(gamedir_key(f.rel), Want{ m, &f }); const Want &w = i.first->second; if (!i.second && w.m != m && w.f->crc != f.crc) r.push_back({ w.m->id, m->id, f.rel, "" }); }
    std::sort(r.begin(), r.end(), [](const Clash &a, const Clash &b) { return a.path != b.path ? a.path < b.path : a.inner < b.inner; }); return r;
}

// ---- Zeta: the mods here, shown in its menu ----
// Zeta lists the scripts in mod\zeta. Each mod in Cipher gets a small one there, with a way to turn it on
// and off. That writes a cipher\zeta_<id>_<n>.txt, which the thread below reads.
static bool s_zeta;
static std::string lua_text(std::string s, size_t most)
{
    if (s.size() > most) { while (most && ((unsigned char)s[most] & 0xc0) == 0x80) most--; s = s.substr(0, most) + "..."; }
    std::string o = "\""; for (char c : s) { if (c == '"' || c == '\\') o += '\\'; if ((unsigned char)c >= 32) o += c; else if (o.back() != ' ') o += ' '; } return o + "\"";
}
static std::string zeta_id(const Mod &m) { char b[12]; snprintf(b, sizeof b, "%08lx", (unsigned long)crc32(0, (const Bytef *)m.id.data(), (uInt)m.id.size())); return b; }
static void write_zeta()
{
    std::map<std::wstring, std::string> files; std::wstring dir = root() + L"mod\\zeta\\"; s_zeta = false;
    {
        std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) s_zeta |= m->is_zeta && m->enabled && !m->broken;
        if (s_zeta) for (auto &m : g_mods) {
            if (m->sep || m->broken || m->is_zeta || m->is_ih || m->is_ihhook) continue;
            files[L"Cipher_" + wide(zeta_id(*m)) + L".lua"] = "-- Written by Cipher, so Zeta can show this mod. It is written again when something changes.\nlocal id,on,name=\"" + zeta_id(*m) + "\"," + (m->enabled ? "true" : "false") + "," + lua_text(m->shown(), 60) + "\n"
                "local function title() return (on and \"[On] \" or \"[Off] \")..name end\n"
                "local this={modName=title(),modDesc=" + lua_text(m->about.empty() ? "A mod in Cipher." : m->about, 200) + ",modCategory=\"Cipher\",modAuthor=" + lua_text(m->author.empty() ? "Unknown" : m->author, 60) + ",modIsToggleable=false,modHasLoadOrder=false}\n"
                // The game's Lua can't open files with "a" ("Domain error"), so every request is a file of its own.
                "local sent=0\n"
                "local function tell(what)\n"
                "  sent=sent+1\n"
                "  local f,err=io.open(InfCore.gamePath..\"cipher/zeta_\"..id..\"_\"..sent..\".txt\",\"w\")\n"
                "  InfCore.Log(\"[Cipher] \"..name..\": \"..what..(f and \"\" or \" FAILED \"..tostring(err)),false,true)\n"
                "  if not f then return false end\n"
                "  f:write(id..\" \"..what..\"\\n\") f:close() return true\n"
                "end\n"
                "-- Infinite Heaven saves settings and Zeta keeps old menu pages around, so the option is set to the real state whenever it is shown.\n"
                "local asked=0\n"
                "local function show(option)\n"
                "  local now=on and 1 or 0\n"
                "  this.modName=title()\n"
                "  if option and option.name then\n"
                "    option.default=now\n"
                "    if ivars then ivars[option.name]=now end\n"
                "    if evars then evars[option.name]=now end\n"
                "  end\n"
                "  local key=\"Cipher_\"..id..\"1Menu\"\n"
                "  if InfLang and InfLang.eng then InfLang.eng[key]=this.modName end\n"
                "  if ZetaUI and ZetaUI.langStrings then ZetaUI.langStrings.eng[key]=this.modName end\n"
                "end\n"
                "-- Turned on or off in Cipher's window meanwhile: Cipher has written this script again.\n"
                "local function look()\n"
                "  if not (os and os.time) or os.time()-asked<3 then return end\n"
                "  local f=io.open(InfCore.gamePath..\"mod/zeta/Cipher_\"..id..\".lua\",\"r\")\n"
                "  if not f then return end\n"
                "  local text=f:read(\"*all\") f:close()\n"
                "  local now=text and text:match('name=\"%x+\",(%a+),')\n"
                "  if now==\"true\" then on=true elseif now==\"false\" then on=false end\n"
                "end\n"
                "function this.ModMenu()\n"
                "  return {\n"
                "    {var=\"Active\",name=\"Active\",desc=\"Turns this mod on or off in Cipher. Textures change right away, other files the next time the game loads them.\",default=on and 1 or 0,\n"
                "    select=function(self) look() show(self) end,\n"
                "    func=function(self,setting)\n"
                "      local want=setting==1\n"
                "      if want~=on and tell(want and \"1\" or \"0\") then on=want if os and os.time then asked=os.time() end end\n"
                "      show(self)\n"
                "      if InfMenu and InfMenu.menuOn then InfMenu.DisplayCurrentMenu() end\n"
                "    end},\n"
                "    {var=\"MoveUp\",name=\"Move up\",desc=\"Moves this mod up in Cipher's list. Mods higher in the list win when two of them change the same file.\",command=function() tell(\"up\") end},\n"
                "    {var=\"MoveDown\",name=\"Move down\",desc=\"Moves this mod down in Cipher's list.\",command=function() tell(\"down\") end},\n"
                "  }\n"
                "end\nreturn this\n";
        }
    }
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"Cipher_*.lua").c_str(), &d);
    if (h != INVALID_HANDLE_VALUE) { do if (!files.count(d.cFileName)) DeleteFileW((dir + d.cFileName).c_str()); while (FindNextFileW(h, &d)); FindClose(h); if (files.empty()) { RemoveDirectoryW(dir.c_str()); RemoveDirectoryW((root() + L"mod").c_str()); } }
    for (auto &f : files) { uint32_t c; if (there(dir + f.first) && crc_of(dir + f.first, &c) && c == (uint32_t)crc32(0, (const Bytef *)f.second.data(), (uInt)f.second.size())) continue; write_file(dir + f.first, f.second.data(), f.second.size()); }
}
static std::vector<std::wstring> zeta_files()
{
    std::vector<std::pair<uint64_t, std::wstring>> v; WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((g_home + L"\\zeta_*.txt").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return {};
    do v.push_back({ (uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime, g_home + L"\\" + d.cFileName }); while (FindNextFileW(h, &d));
    FindClose(h); std::sort(v.begin(), v.end()); std::vector<std::wstring> o; for (auto &x : v) o.push_back(x.second); return o; // oldest first
}
static void read_zeta()
{
    std::string all; for (auto &p : zeta_files()) {
        HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) continue; // still being written, next time
        char b[64]; DWORD n = 0; ReadFile(h, b, sizeof b, &n, 0); CloseHandle(h); if (DeleteFileW(p.c_str())) all.append(b, n);
    }
    if (all.empty()) return;
    std::istringstream f(all); std::string l;
    char id[16], what[16]; bool any = false; std::lock_guard<std::mutex> lk(g_mods_mtx);
    while (std::getline(f, l)) {
        if (sscanf(l.c_str(), "%8s %15s", id, what) != 2) continue;
        ModP m; for (auto &o : g_mods) if (!o->sep && !o->broken && zeta_id(*o) == id) m = o;
        if (!m) continue;
        any = true; if (!strcmp(what, "up") || !strcmp(what, "down")) { mods_move(*m, what[0] == 'u'); feed("%s moved %s in Zeta", m->shown().c_str(), what); }
        else if (m->enabled != (what[0] == '1')) { mods_enable(*m, what[0] == '1'); feed("%s turned %s in Zeta", m->shown().c_str(), m->enabled ? "on" : "off"); }
    }
    if (any) mods_changed();
}

// ---- applying the list ----
static void sync(bool start)
{
    std::vector<ModP> on; std::shared_ptr<const Index> x; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) if (m->enabled && !m->broken) on.push_back(m); x = mods_index(); }
    Wanted want; for (auto &m : on) for (auto &f : m->game) want.emplace(gamedir_key(f.rel), Want{ m, &f }); // the top one wins
    if (start) for (auto &o : s_own) if (is_dll(o.first) && there(at(o.second.rel))) s_boot[o.first] = { o.second.mod, o.second.crc }; // already loaded, or not, by now
    int in = 0, out = 0; s_failed.clear(); std::vector<std::string> gone;
    for (auto &o : s_own) if (!want.count(o.first) && (start || is_dll(o.first))) gone.push_back(o.first); // the rest stays until the next start: scripts may still be using it
    for (auto &k : gone) if (take_out(k)) out++; else { s_failed[s_own[k].mod]++; feed("! %s could not be taken out of the game folder", s_own[k].rel.c_str()); }
    for (auto &w : want) {
        auto o = s_own.find(w.first); if (o != s_own.end() && o->second.crc == w.second.f->crc && there(at(o->second.rel))) { o->second.mod = w.second.m->id; continue; }
        if (put_in(w.first, w.second)) in++; else s_failed[w.second.m->id]++;
    }
    if (in || out) feed("Game folder: %d file(s) put in, %d taken out", in, out);
    save_own(); write_xml(on); write_zeta();
    if (start) for (auto &o : s_own) if (!is_dll(o.first)) s_boot[o.first] = { o.second.mod, o.second.crc };
    auto g = std::make_shared<GameDir>(); g->failed = s_failed; for (auto &w : want) g->want[w.first] = w.second.m->id;
    for (auto &w : want) { auto b = s_boot.find(w.first); if (b == s_boot.end() || b->second.second != w.second.f->crc) { g->restart.insert(w.second.m->id); if (b != s_boot.end()) g->restart.insert(b->second.first); } }
    for (auto &b : s_boot) if (!want.count(b.first)) g->restart.insert(b.second.first);
    if (!start) {
        g->clash = find_clashes(*x, on); std::set<std::string> ih; for (auto &m : on) if (m->is_ih) ih.insert(m->id);
        for (auto &c : g->clash) { const std::string &n = c.inner.empty() ? c.path : c.inner; if (ih.count(c.lose) && n.size() > 4 && !n.compare(n.size() - 4, 4, ".lua")) g->breaks_ih.insert(c.win); }
        static std::set<std::string> told; for (auto &c : g->clash) if (told.insert(c.win + "|" + c.lose + "|" + c.path + "|" + c.inner).second) put("  both change %s%s%s: %s wins over %s", c.path.c_str(), c.inner.empty() ? "" : " > ", c.inner.c_str(), c.win.c_str(), c.lose.c_str());
    }
    std::lock_guard<std::mutex> lk(s_mtx); s_now = g;
}
static DWORD WINAPI worker(void *) { for (;;) if (WaitForSingleObject(s_wake, s_zeta ? 400 : INFINITE) == WAIT_OBJECT_0) sync(false); else read_zeta(); }
void gamedir_start()
{
    DeleteFileW((g_home + L"\\zeta.txt").c_str()); for (auto &p : zeta_files()) DeleteFileW(p.c_str()); empty_old(); load_own(); sync(true); s_wake = CreateEventW(0, FALSE, TRUE, 0); HANDLE t = CreateThread(0, 0, worker, 0, 0, 0); if (t) CloseHandle(t);
    std::vector<ModP> l; { std::lock_guard<std::mutex> lk(g_mods_mtx); l = g_mods; }
    for (auto &m : l) { bool bad; std::string s = gamedir_dll_note(*m, &bad); if (!s.empty()) put("%s %s: %s", bad ? "!" : "#", m->name.c_str(), s.c_str()); }
    if (g_set.update_check) updates_check();
}
void gamedir_changed() { if (s_wake) SetEvent(s_wake); }

std::string gamedir_dll_note(const Mod &m, bool *bad)
{
    static bool wine = GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version") != nullptr; *bad = false; if (!m.enabled || m.broken) return "";
    auto g = gamedir_get(); std::string note;
    for (auto &f : m.game) {
        std::string k = gamedir_key(f.rel); auto w = g->want.find(k); if (!is_dll(k) || k.find('/') != std::string::npos || w == g->want.end() || w->second != m.id) continue;
        bool boot = s_boot.count(k) != 0; if (boot && GetModuleHandleW(at(f.rel).c_str())) continue; // loaded
        std::string n = k.substr(0, k.size() - 4); char v[1024] = {}; if (wine) GetEnvironmentVariableA("WINEDLLOVERRIDES", v, sizeof v);
        if (wine && !strstr(gamedir_key(v).c_str(), n.c_str())) { *bad = boot; return "On Linux, Steam's launch options also have to name " + f.rel + ", or the game won't load it:\nWINEDLLOVERRIDES=\"msacm32," + n + "=n,b\" %command%"; }
        if (boot) { *bad = true; note = "The game did not load " + f.rel + "."; }
    }
    return note;
}
