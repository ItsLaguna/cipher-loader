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

// ---- scripts, while the game runs ----
// Infinite Heaven loads the scripts in mod\\modules once, and Zeta its mods in mod\\zeta. A small script of
// Cipher's own among them (CipherLive.lua) looks once a second whether cipher\\live.txt has a new list, and
// loads or drops what changed. It answers in cipher\\live_ok.txt. What Zeta only reads
// at the start still needs a restart.
// Side ops are only changed in the Aerial Command Center, with the iDroid closed: none is loaded there, and the
// game takes its list of them from the same tables with the next mission.
static const char BRIDGE[] =
    R"LUA(-- Written by Cipher. Lets it turn scripts on and off while the game runs, through Infinite Heaven.
local this={updateOutsideGame=true}
local dir=InfCore.gamePath.."cipher/"
local have,zeta,done,nextTime
local libs={}
local tables={}
local function log(text) InfCore.Log("[Cipher] "..text,false,true) end
-- The list and the scripts in it are read with io.open, not loadfile, so the game's own file loading has no part in it.
local function text_of(name)
  local f=io.open(dir..name,"r")
  if not f then return nil end
  local t=f:read("*all")
  f:close()
  return t
end
local function write(name,text)
  local f=io.open(dir..name,"w")
  if f then f:write(text) f:close() end
end
local function wanted() -- one thing on each line, a number on the first says which list this is
  local text=text_of("live.txt")
  local n=text and tonumber(text:match("^(%d+)"))
  if not n then return nil end
  local w={n=n,modules={},boot={},libs={},tables={},side={},bootSide={},zeta="",bootZeta=""}
  for kind,name,version,more in text:gmatch("(%a) (%S+) ?(%S*) ?(%S*)") do
    if kind=="m" then w.modules[name]=version
    elseif kind=="b" then w.boot[name]=version
    elseif kind=="s" then w.side[name]=version
    elseif kind=="o" then w.bootSide[name]=version
    elseif kind=="z" then w.zeta=name
    elseif kind=="y" then w.bootZeta=name
    elseif kind=="t" then w.tables[name]=version
    elseif kind=="l" then w.libs[name]={version=version,update=more=="1"} end
  end
  return w
end
local function same(a,b)
  for k,v in pairs(a) do if b[k]~=v then return false end end
  for k,v in pairs(b) do if a[k]~=v then return false end end
  return true
end
local function ready(checks)
  if not checks or not checks.missionCanStart or not (checks.inGame or checks.inSafeSpace) or checks.inDemo then return false end
  return not (TppScriptVars and TppScriptVars.IsSavingOrLoading and TppScriptVars.IsSavingOrLoading())
end
local function place(name,module) -- in the list Infinite Heaven goes through every frame
  for i=1,#InfModules do
    if InfModules[i].name==name then
      if module then InfModules[i]=module else table.remove(InfModules,i) end
      return
    end
  end
  if module then table.insert(InfModules,module) end
end
-- A script the game itself runs only once, at its start: a long list of calls that fill in the staff tables. Each of
-- these replaces the entry it is about (seen in the game's code), so they can be made again. First the script runs with
-- stand-ins that only note the calls. If there is any other call in it, or an error, the game does not get to see it.
local known={RegisterStaffTypePeaks=1,RegisterRandomRange=1,RegisterStaffBaseRankRange=1,RegisterStaffMinBaseRank=1,RegisterSectionLvLine=1,RegisterSkillDrawingParam=1,
  SortSkillDrawingParamTable=1,RegisterQuestSkillDrawingParam=1,SortQuestSkillDrawingParamTable=1,RegisterUniqueStaff=1,RegisterMissionBaseStaffTypes=1,RegisterBaseInitEnmityParam=1,
  RegisterInitEnmityOffset=1,RegisterTimeMinutePer1Enmity=1,RegisterMoraleParam=1,RegisterMedalParam=1,RegisterLanguageParam=1,RegisterPandemicParam=1,RegisterOgreUserVolunteerStaffParam=1,
  RegisterOgreUserVolunteerStaffTypes=1,RegisterCommonVolunteerStaffHeroicParam=1,RegisterCommonVolunteerStaffOgreParam=1,RegisterCommonVolunteerStaffClearTimeParam=1}
local function fill_table(name)
  local text=text_of("live/"..name..".lua")
  if not text then return "no file" end
  local chunk,err=loadstring(text,"@"..name..".lua")
  if not chunk then return err end
  local calls,other={},nil
  local stand=setmetatable({},{__index=function(_,k)
    return function(...)
      if not known[k] or type(TppMotherBaseManagement[k])~="function" then other=other or tostring(k) end
      calls[#calls+1]={k,select("#",...),...}
    end
  end})
  local env=setmetatable({TppMotherBaseManagement=stand},{__index=_G})
  env._G=env
  setfenv(chunk,env)
  local ok,why=pcall(chunk)
  if not ok then return why end
  if other then return "calls "..other end
  if #calls==0 then return "has no calls" end
  for i=1,#calls do
    local c=calls[i]
    TppMotherBaseManagement[c[1]](unpack(c,3,2+c[2]))
  end
  log(name..": "..#calls.." calls made again")
end
local function put_camera_back(checks)
  if checks.inGame and not checks.inSafeSpace and not checks.usingAltCamera and Player and Player.SetAroundCameraManualMode then pcall(Player.SetAroundCameraManualMode,false) end
end
local function apply(checks,want,say)
  local gone=false
  for name in pairs(have) do
    if not want.modules[name] then
      place(name,nil) _G[name]=nil package.loaded[name]=nil have[name]=nil gone=true
      if InfModules.externalModules then InfModules.externalModules[name]=nil end
      log(name.." is off")
    end
  end
  for name,version in pairs(want.modules) do
    if have[name]~=version then
      have[name]=version
      local ok,module=pcall(InfCore.LoadExternalModule,name,true)
      if ok and type(module)=="table" then
        module.name=name
        if InfModules.externalModules then InfModules.externalModules[name]=true end
        if module.registerIvars and Ivars and Ivars.RegisterIvars then pcall(Ivars.RegisterIvars,module,module.registerIvars) end
        place(name,module)
        if type(module.PostAllModulesLoad)=="function" then pcall(module.PostAllModulesLoad,true) end
        if module.registerMenus then say("r "..name) end
        log(name.." is on")
      else
        say("! "..name) log(name.." did not load: "..tostring(module))
      end
    end
  end
  for name in pairs(libs) do
    if not want.libs[name] then
      if _G[name]==libs[name].lib then _G[name]=nil end
      libs[name]=nil gone=true log(name.." is off")
    end
  end
  for name,w in pairs(want.libs) do
    if not libs[name] or libs[name].version~=w.version then
      local lib
      local text=text_of("live/"..name..".lua")
      local chunk,err
      if text then chunk,err=loadstring(text,"@"..name..".lua") else err="no file" end
      if chunk then
        local ok,r=pcall(chunk)
        if not ok then err=r elseif type(r)=="table" then lib=r else lib=_G[name] end
      end
      if type(lib)=="table" then
        _G[name]=lib libs[name]={lib=lib,version=w.version,update=w.update,bad=0} log(name.." is on")
      else
        libs[name]={version=w.version,bad=99} say("! "..name) log(name.." did not load: "..tostring(err))
      end
    end
  end
  if gone then put_camera_back(checks) end
  for name,version in pairs(want.tables) do
    if tables[name]~=version then
      tables[name]=version
      local ok,err=pcall(fill_table,name)
      if not ok or err then say("! "..name) log(name.." could not be used: "..tostring(err)) end
    end
  end
  if want.zeta~=zeta then
    zeta=want.zeta
    if ZetaCore and ZetaCore.ReloadMods then
      local ok,err=pcall(ZetaCore.ReloadMods,{force=true})
      if ok then log("Zeta loaded its mods again") else say("! zeta") log("Zeta: "..tostring(err)) end
    end
  end
end
local function forward(what,...)
  for name,l in pairs(libs) do
    local f=l.lib and l.bad<3 and l.lib[what]
    if type(f)=="function" and (what~="Update" or l.update) then
      local ok,err=pcall(f,...)
      if not ok then l.bad=l.bad+1 log(name.."."..what..": "..tostring(err)..(l.bad==3 and ", turned off" or "")) end
    end
  end
end
-- ---- side ops ----
-- Infinite Heaven puts its side ops into the game's tables once, at the start. This does the same for the ones that are
-- turned on later, with its own function, and takes the others out again. How far you got with a side op is kept in
-- cipher/side_ops.txt while its mod is off, because Infinite Heaven forgets it then.
local flags={"qst_questOpenFlag","qst_questRepopFlag","qst_questClearedFlag","qst_questActiveFlag"}
local kept,sideHave,sideDone={},nil,nil
local function keep_file()
  local t={}
  for name,f in pairs(kept) do t[#t+1]=name.." "..(f[1] and 1 or 0).." "..(f[2] and 1 or 0).." "..(f[3] and 1 or 0) end
  table.sort(t)
  write("side_ops.txt",table.concat(t,"\n").."\n")
end
do -- what is known from before, read before Infinite Heaven can write its file again
  for name,a,b,c in (text_of("side_ops.txt") or ""):gmatch("(%S+) (%d) (%d) (%d)") do kept[name]={a=="1",b=="1",c=="1"} end
end
local fromIH={}
do
  local f=io.open(InfCore.gamePath.."mod/saves/ih_quest_states.lua","r")
  local text=f and f:read("*all")
  if f then f:close() end
  local chunk=text and loadstring(text)
  if chunk then
    setfenv(chunk,{})
    local ok,t=pcall(chunk)
    if ok and type(t)=="table" then fromIH=t end
  end
end
local function set_flags(name,f,active)
  local i=TppDefine.QUEST_INDEX[name]
  if not i then return end
  for k=1,3 do gvars[flags[k]][i]=f and f[k] or false end
  gvars[flags[4]][i]=active or false
end
function this.OnStartTitle() -- Infinite Heaven has just set these for the side ops that are there
  if not InfQuest or not InfQuest.ihQuestsInfo then return end
  local changed=false
  for name,s in pairs(fromIH) do
    if type(s)=="table" and not InfQuest.ihQuestsInfo[name] and not kept[name] then kept[name]={s[flags[1]],s[flags[2]],s[flags[3]]} changed=true end
  end
  for name,f in pairs(kept) do
    if InfQuest.ihQuestsInfo[name] then
      local s=fromIH[name]
      if s and (s[flags[3]] or not f[3]) then kept[name]=nil changed=true -- it has all of it
      else set_flags(name,f) log("side op "..name..": "..(f[3] and "completed before" or "known from before")) end
    end
  end
  if changed then keep_file() end
end
function this.ClearSave() kept={} fromIH={} keep_file() end -- a new game
local function resettable(name,once) return InfQuest.ihQuestsInfo[name]~=nil or once[name]==false end
local function once_list() -- the game's own ones that can be done again and again. Its story looks at some of the others
  local once={}
  for _,area in ipairs(TppQuestList.questList) do for _,q in ipairs(area.infoList) do once[q.name]=(q.isOnce or q.isStory or q.defaultIsOnce or q.strictIsOnce) and true or false end end
  return once
end
local function side_list(checks,out) -- the completed ones, for Cipher's window
  if not InfQuest or not InfQuest.ihQuestsInfo or not TppQuest or not TppQuestList then return end
  out[#out+1]="Q\t"..(checks.inSafeSpace and (checks.inIdroid and "i" or "y") or "n")
  local once,code=once_list(),InfCore.StrCode32 or Fox.StrCode32
  for number,q in ipairs(TppQuest.GetQuestInfoTable()) do
    local i=TppDefine.QUEST_INDEX[q.questName]
    if i and gvars[flags[3]][i] and resettable(q.questName,once) then
      out[#out+1]="q\t"..q.questName.."\t"..number.."\t"..tostring(code("name_"..q.questName:sub(-6))).."\t"..tostring(q.locationId).."\t"..(InfQuest.ihQuestsInfo[q.questName] and "m" or "g")
    end
  end
end
local function side_forget(checks,name) -- as if it had never been completed
  if not checks.inSafeSpace or checks.inIdroid then error("only in the Aerial Command Center",0) end
  local i=TppDefine.QUEST_INDEX[name]
  if not i or not resettable(name,once_list()) then error(name.." can't be reset",0) end
  gvars[flags[3]][i]=false
  gvars[flags[2]][i]=false
  if type(fromIH[name])=="table" then fromIH[name][flags[3]]=false end
  if kept[name] then kept[name]=nil keep_file() end
end
local function out_of(list,name) for i=#list,1,-1 do if (type(list[i])=="table" and (list[i].name or list[i].questName) or list[i])==name then table.remove(list,i) end end end
local function side_out(name)
  local i=TppDefine.QUEST_INDEX[name]
  if i then kept[name]={gvars[flags[1]][i],gvars[flags[2]][i],gvars[flags[3]][i]} set_flags(name,nil) end
  TppQuest.GetCanOpenQuestTable()[name]=nil
  TppQuest.GetCanActiveQuestTable()[name]=nil
  for _,area in ipairs(TppQuestList.questList) do out_of(area.infoList,name) end
  TppQuestList.questAreaNameTable[name]=nil
  TppQuestList.questPackList[name]=nil
  local info,index=TppQuest.GetQuestInfoTable(),TppQuest.QUESTTABLE_INDEX
  out_of(info,name)
  for k in pairs(index) do index[k]=nil end
  for k,q in ipairs(info) do index[q.questName]=k index[k]=q.questName end
  if TppDefine.QUEST_RANDOM_FACE_DEFINE then out_of(TppDefine.QUEST_RANDOM_FACE_DEFINE,name) TppDefine.QUEST_RANDOM_FACE_DEFINE[name]=nil TppDefine.QUEST_RANDOM_FACE_INDEX=TppDefine.Enum(TppDefine.QUEST_RANDOM_FACE_DEFINE) end
  if TppDefine.QUEST_HELI_DEFINE then out_of(TppDefine.QUEST_HELI_DEFINE,name) end
  out_of(InfQuest.ihQuestNames,name)
  InfQuest.ihQuestsInfo[name]=nil
end -- its place in QUEST_DEFINE stays: the others are found by theirs
local function side_read(name,new)
  local f=io.open(InfCore.gamePath.."mod/quests/"..name..".lua","r")
  if not f then return nil,"no file" end
  local text=f:read("*all")
  f:close()
  local chunk,err=loadstring(text,"@"..name..".lua")
  if not chunk then return nil,err end
  local ok,m=pcall(chunk)
  if not ok then return nil,tostring(m) end
  if type(m)~="table" or type(m.questPackList)~="table" then return nil,"it is not a side op" end
  local number=tonumber(name:sub(-5))
  if not number then return nil,"it has no number" end
  for _,list in ipairs{InfQuest.ihQuestNames,new} do for _,other in ipairs(list) do if other~=name and tonumber(other:sub(-5))==number then return nil,other.." has the same number" end end end
  return m
end
local function side_apply(want,say)
  local on,off,new=0,0,{}
  for name,version in pairs(sideHave) do if want.side[name]~=version then side_out(name) sideHave[name]=nil if not want.side[name] then off=off+1 log("side op "..name.." is off") end end end
  local names={}
  for name in pairs(want.side) do if not sideHave[name] then names[#names+1]=name end end
  table.sort(names,function(a,b) return (tonumber(a:sub(-5)) or 0)<(tonumber(b:sub(-5)) or 0) end)
  local place,count={},#TppDefine.QUEST_DEFINE
  for _,name in ipairs(TppDefine.QUEST_DEFINE) do place[name]=true end
  for _,name in ipairs(names) do
    sideHave[name]=want.side[name]
    if InfQuest.ihQuestsInfo[name] then side_out(name) end
    local m,err=side_read(name,new)
    if m and not place[name] then if count+1>TppDefine.QUEST_MAX-1 then m,err=nil,"there is no room for more until the next start" else count=count+1 end end
    if m then InfQuest.ihQuestsInfo[name]=m new[#new+1]=name else say("! "..name.." "..tostring(err)) log("side op "..name..": "..tostring(err)) end
  end
  if #new>0 then
    local all,tried=InfQuest.ihQuestNames,{}
    for i,name in ipairs(new) do tried[i]=name end -- it takes those out of its own list that it can't use
    InfQuest.ihQuestNames=new
    local ok,err=pcall(InfQuest.RegisterQuests)
    InfQuest.ihQuestNames=all
    for _,name in ipairs(tried) do
      if ok and InfQuest.ihQuestsInfo[name] and TppQuestList.questAreaNameTable[name] and TppDefine.QUEST_INDEX[name] then
        all[#all+1]=name on=on+1
        local s=fromIH[name]
        set_flags(name,kept[name] or type(s)=="table" and {s[flags[1]],s[flags[2]],s[flags[3]]} or nil)
        log("side op "..name.." is on")
      else
        local was,why=kept[name],ok and "the place it is in is not there" or tostring(err)
        side_out(name) kept[name]=was
        say("! "..name.." "..why) log("side op "..name.." could not be added: "..why)
      end
    end
  end
  keep_file()
  if on+off>0 and TppQuest.UpdateActiveQuest then local ok,err=pcall(TppQuest.UpdateActiveQuest) if not ok then log("side ops: "..tostring(err)) end end
  return on,off
end
local function side_look(checks,want)
  if want.n==sideDone or not InfQuest or not InfQuest.ihQuestsInfo or not InfQuest.RegisterQuests or not TppQuestList or not TppQuest then return end
  if not sideHave then sideHave={} for k,v in pairs(want.bootSide) do sideHave[k]=v end end -- some of these it may have left out itself
  local on,off,said=0,0,{}
  if not same(sideHave,want.side) then
    if not checks.inSafeSpace or checks.inIdroid then return end
    write("live_busy.txt",tostring(want.n))
    local ok,a,b=pcall(side_apply,want,function(t) said[#said+1]=(t:gsub("[\r\n]"," ")) end)
    if ok then on,off=a,b else log("side ops: "..tostring(a)) said[#said+1]="! ? "..tostring(a):gsub("[\r\n]"," ") end
  end
  sideDone=want.n
  write("live_side.txt",want.n.." "..on.." "..off.."\n"..table.concat(said,"\n").."\n")
end
local since
local function look(checks,time)
  if not ready(checks) then since=nil return end
  since=since or time
  if time-since<4 then return end -- everything has settled after loading
  local want=wanted()
  if want then local ok,err=pcall(side_look,checks,want) if not ok then sideDone=want.n log("side ops: "..tostring(err)) end end
  if not want or want.n==done then return end
  done=want.n
  if not have then
    have={} for k,v in pairs(want.boot) do have[k]=v end
    zeta=want.bootZeta
  end
  if same(have,want.modules) and zeta==want.zeta and not next(want.libs) and not next(libs) and same(tables,want.tables) then return end -- nothing to do
  write("live_busy.txt",tostring(want.n))
  local said={}
  local ok,err=pcall(apply,checks,want,function(t) said[#said+1]=t end)
  if not ok then said[#said+1]="! Cipher" log("could not apply: "..tostring(err)) end
  write("live_ok.txt",want.n.."\n"..table.concat(said,"\n").."\n")
end
-- ---- Infinite Heaven's menu in Cipher's window ----
-- Cipher asks in ih_ask.txt, the answer goes to ih_say.txt. Options are read, changed and run with the functions
-- that the menu itself uses, so what they do and how they are saved stays the same.
local menu={}
local skip={["InfMenuCommands.GoBackItem"]=1,["InfMenuCommands.GoBackTopItem"]=1,["InfMenuCommands.MenuOffItem"]=1,["InfMenuCommands.ResetSettingsItem"]=1,["InfMenuCommands.GeneralHelpItem"]=1,
  ["InfMenuDefs.searchMenu"]=1,["InfMgsvToExt.TakeFocus"]=1,["Ivars.searchItem"]=1}
local function clean(s) return (tostring(s or ""):gsub("[\\\t\n\r\30\31]",{["\\"]="\\\\",["\t"]=" ",["\n"]="\\n",["\r"]="",["\30"]="",["\31"]=""})) end
local function call(f,...) if type(f)~="function" then return nil end local ok,r=pcall(f,...) if ok then return r end end
local function root(checks) -- the menu that Infinite Heaven would open right now
  if not checks or not checks.missionCanStart or (TppScriptVars and TppScriptVars.IsSavingOrLoading and TppScriptVars.IsSavingOrLoading()) then return nil,"wait" end
  if call(IvarProc.IsOnlineMission,vars.missionCode) then return nil,"online" end
  local d=InfMenuDefs
  if checks.inDemo then return "inDemoMenu" elseif InfMain.isAtTitle then return "titleMenu" elseif not checks.inGame then return nil,"wait" elseif checks.inSafeSpace then return "safeSpaceMenu" end
  return "inMissionMenu"
end
local function item(ref) if skip[ref] then return nil end return call(InfMenu.GetOptionFromRef,ref) end
local function text_for(o,v) local s=call(InfMenu.GetSettingText,o,v) return s and tostring(s) or "" end
local function bounds(o) local ok,a,b=pcall(IvarProc.GetRange,o) if not ok or type(a)~="number" or type(b)~="number" then return 0,0 end return a,b end
local function names_of(o,a,b,all) -- what the settings are called, if they have names
  if o.isFloat or b<a or b-a>600 then return "" end
  local r={}
  if type(o.GetSettingText)=="function" then
    if not all then return "" end
    for v=a,b do r[#r+1]=clean(text_for(o,v)) end
    local plain=true for i,s in ipairs(r) do if s~=tostring(a+i-1) then plain=false break end end
    if plain then return "" end
  elseif o.settingNames then
    local list=o.settingNames
    if type(list)=="string" then list=call(InfLangProc.LangTable,list) end
    if type(list)~="table" then return "" end
    for v=a,b do r[#r+1]=clean(list[v+1] or v) end
  end
  return table.concat(r,"\31")
end
local function title(o,name) return clean(o.description or call(InfLangProc.LangString,o.name or name) or name) end
local function help(o,name) return clean(call(InfLangProc.LangStringHelp,o.name or name)) end
local function tell_menu(ref,m,out,all) -- all: this menu is being looked at
  out[#out+1]="m\t"..ref.."\t"..title(m,ref).."\t"..help(m,ref)
  for _,r in ipairs(m.options) do
    local o=type(r)=="string" and item(r)
    if o and o.name then
      if o.options then out[#out+1]="o\t"..r.."\tM\t0\t0\t0\t0\t0\t\t\t\t"..title(o,r).."\t"..help(o,r)
      elseif o.optionType=="COMMAND" then out[#out+1]="o\t"..r.."\tC\t0\t0\t0\t0\t0\t"..(o.isMenuOff and "m" or "").."\t\t\t"..title(o,r).."\t"..help(o,r)
      elseif ivars[o.name]~=nil then
        if all and type(o.OnSelect)=="function" and not menu.seen[r] then menu.seen[r]=true pcall(o.OnSelect,o,ivars[o.name]) end
        local a,b=bounds(o)
        local v=ivars[o.name]
        if type(v)=="number" then
          local flags=(o.OnActivate and "a" or "")..(o.isFloat and "f" or "")..(o.save and "s" or "")..(o.isPercent and "p" or "")..(o.noBounds and "n" or "")..(o.isMode and "g" or "")
          out[#out+1]=table.concat({"o",r,"V",tostring(v),tostring(a),tostring(b),tostring(o.range and o.range.increment or 1),tostring(o.default or 0),flags,names_of(o,a,b,all),type(o.GetSettingText)=="function" and clean(text_for(o,v)) or "",title(o,r),help(o,r)},"\t")
        end
      end
    end
  end
end
local function find_menu(ref) local m=call(InfCore.GetStringRef,ref) if type(m)=="table" and m.options then return m end end
local function tell_all(ref,out,done)
  if done[ref] or skip[ref] then return end
  done[ref]=true
  local m=find_menu(ref)
  if not m then return end
  tell_menu(ref,m,out,false)
  for _,r in ipairs(m.options) do if type(r)=="string" and not skip[r] then local o=call(InfCore.GetStringRef,r) if type(o)=="table" and o.options then tell_all(r,out,done) end end end
end
local function change(o,v)
  local a,b=bounds(o)
  if not o.noBounds then if v<a then v=a elseif v>b then v=b end end
  IvarProc.SetSetting(o,v)
end
local function answer(checks,time)
  local text=text_of("ih_ask.txt")
  local n=text and text:match("^(%d+)\n")
  if not n or not text:find("\n%.\n?$") then return end
  if n==menu.n then return end
  menu.n=n menu.asked=time
  local top,why=root(checks)
  local out={n.." "..(top and "InfMenuDefs."..top or "-"..why)}
  if top then
    if menu.top~=top then menu.top=top menu.seen={} end
    local forgot
    for what,ref,value in text:gmatch("\n(%a+) ?(%S*) ?(%S*)") do
      if forgot and what~="forget" then forgot=nil pcall(TppQuest.UpdateActiveQuest) end
      local ok,err=true,nil
      if what=="tree" then ok,err=pcall(tell_all,"InfMenuDefs."..top,out,{})
      elseif what=="open" then menu.seen={}
      elseif what=="menu" and ref=="@ops" then ok,err=pcall(side_list,checks,out)
      elseif what=="forget" then ok,err=pcall(side_forget,checks,ref) forgot=true if ok then log("side op "..ref.." is no longer completed") end
      elseif what=="menu" then local m=find_menu(ref) if m then ok,err=pcall(tell_menu,ref,m,out,true) end
      elseif what=="resetmenu" then
        local m=find_menu(ref)
        if m then for _,r in ipairs(m.options) do local o=item(r) if o and o.save and not o.options and ivars[o.name]~=o.default then ok,err=pcall(IvarProc.SetSetting,o,o.default) end end menu.changed=time menu.seen={} end
      else
        local o=item(ref)
        if not o then ok,err=false,"not found"
        elseif what=="set" and tonumber(value) then ok,err=pcall(change,o,tonumber(value)) menu.changed=time menu.seen={}
        elseif what=="reset" then ok,err=pcall(IvarProc.SetSetting,o,o.default) menu.changed=time menu.seen={}
        elseif what=="act" then ok,err=pcall(o.OnActivate,o,ivars[o.name]) menu.changed=time menu.seen={}
)LUA"
    R"LUA(        elseif what=="run" then ok,err=pcall(IvarProc.SetSetting,o,ivars[o.name]==1 and 0 or 1) menu.changed=time menu.seen={} end
        log("menu: "..what.." "..ref.." "..value)
      end
      if not ok then out[#out+1]="e\t"..clean(ref).."\t"..clean(err) log("menu: "..what.." "..ref..": "..tostring(err)) end
    end
  end
  out[#out+1]=".\n"
  write("ih_say.txt",table.concat(out,"\n"))
end
-- Infinite Heaven's settings from a backup, see backup.cpp: "all" and a line for each that is not at its default. Those of add-ons that are not running
-- yet are tried once more after a restart ("some").
local function put_back(checks)
  if menu.back_later then return end
  local text=text_of("ih_restore.txt")
  local what=text and text:match("^(%a+)")
  if (what~="all" and what~="some") or not root(checks) then return end
  local want,left,n={},{},0
  for name,value in text:gmatch("\n([^=\n]+)=([^\n]+)") do want[name]=tonumber(value) end
  local function set(name,o,v) if ivars[name]~=nil and ivars[name]~=v then local ok,err=pcall(change,o,v) if ok then n=n+1 else log("settings: "..name..": "..tostring(err)) end end end
  if what=="all" then
    for name,o in pairs(Ivars) do if type(o)=="table" and o.save and o.save==IvarProc.CATEGORY_EXTERNAL and want[name]==nil and type(o.default)=="number" then set(name,o,o.default) end end
  end
  for name,v in pairs(want) do local o=Ivars[name] if type(o)=="table" and o.save then set(name,o,v) elseif what=="all" then left[#left+1]=name.."="..v end end
  menu.back_later=#left>0 or nil
  write("ih_restore.txt",(#left>0 and "some " or "done ")..n.."\n"..table.concat(left,"\n").."\n")
  menu.changed=menu.asked or 0 menu.seen={}
  log("settings: "..n.." put back from a backup, "..#left.." wait for a restart")
end
local function menu_update(checks,time)
  if menu.changed and (time-menu.changed>1 or time<menu.changed) then -- as when its menu is closed: this saves, and starts the camera or warp mode
    menu.changed=nil
    if not InfMenu.menuOn then local ok,err=pcall(InfMain.OnMenuClose,false) if not ok then log("menu: "..tostring(err)) end end
  end
  local rate=menu.asked and time-menu.asked<4 and time>=menu.asked and .1 or 1 -- quick only while it is being used
  if menu.next and time<menu.next and menu.next-time<=1 then return end
  menu.next=time+rate
  local ok,err=pcall(put_back,checks) if not ok then log("settings: "..tostring(err)) write("ih_restore.txt","done 0\n") end
  answer(checks,time)
end
function this.Update(checks,time)
  if not nextTime or time>=nextTime or nextTime-time>5 then
    nextTime=time+1
    local ok,err=pcall(look,checks,time)
    if not ok then log(tostring(err)) end
  end
  if InfMenu and InfMenuDefs and IvarProc and ivars then local ok,err=pcall(menu_update,checks,time) if not ok then log("menu: "..tostring(err)) end end
  forward("Update")
end
function this.OnAllocate(...) forward("OnAllocate",...) end
function this.Init(...) forward("Init",...) end
function this.OnReload(...) forward("OnReload",...) end
function this.OnMissionCanStart(...) forward("OnMissionCanStart",...) end
return this
)LUA";
struct Live { std::map<std::string, std::string> modules, side; std::string zeta; std::map<std::string, std::pair<uint32_t, bool>> libs; std::string table; bool operator==(const Live &o) const { return scripts(o) && side == o.side; } bool scripts(const Live &o) const { return modules == o.modules && zeta == o.zeta && libs == o.libs && table == o.table; } };
static bool s_bridge, s_tell; static int s_asked, s_answered, s_side_done; static Live s_live, s_live_boot; static std::map<std::string, std::pair<std::string, uint32_t>> s_asked_files; static std::set<std::string> s_stuck, s_fixed; // s_stuck: files that need a restart after all, s_fixed: those known beforehand
static bool core(const Mod &m) { return m.is_ih || m.is_ihhook || m.is_zeta; }
static bool side_key(const std::string &k) { return !k.compare(0, 11, "mod/quests/") && k.size() > 15 && !k.compare(k.size() - 4, 4, ".lua") && k.find_first_of(" /", 11) == std::string::npos; }
static bool script_key(const std::string &k) { for (char c : k) if (c == ' ') return false; return (!k.compare(0, 12, "mod/modules/") || !k.compare(0, 9, "mod/zeta/")) && k.size() > 4 && !k.compare(k.size() - 4, 4, ".lua") && k.find('/', k[4] == 'm' ? 12 : 9) == std::string::npos; }
static bool live_key(const std::string &k) { return script_key(k) || side_key(k); }
static std::set<std::string> s_side_bad; // side ops that need files nobody has: not offered
static bool zeta_static(const Mod &m, const ModFile &f) // Zeta uses these parts of a mod only when the game starts
{
    static const char *const T[] = { ".MbmCommonSetting", ".EquipDevelopConstSetting", ".WeaponPartsUiSetting", ".WeaponPartsCombinationSettings", ".MessageTable", ".SetMessageTable" };
    size_t n = 0; uint8_t *b = mods_read(m, f, &n); std::string s(b ? (char *)b : "", b ? n : 0); free(b); for (auto t : T) if (s.find(t) != std::string::npos) return true;
    return false;
}
static std::string stem(const std::string &rel) { size_t a = rel.find_last_of("/\\") + 1; return rel.substr(a, rel.size() - a - 4); }
// The game's list of what staff is like. The game reads it only at its start, but it can be filled in again: see BRIDGE
#define TABLE "MbmCommonSetting"
static uint64_t s_table; static std::string s_table_from; static int s_table_asked; static bool s_table_bad; // the file, whose version was asked for, in which question, and whether that failed
static void table_live(const std::vector<ModP> &on, const Index &x, Live *w) // notes the version it should have, if that is not the one it started with
{
    w->table = s_live.table; std::string was; if (!s_table || s_table_bad || !loaded_get(s_table, was) || (!was.empty() && was[0] == '!')) return; // not used so far: the game will read the right one
    std::string is = x.source(s_table); if (is == was && w->table.empty()) return;
    for (auto &m : on) for (auto &f : m->game) if (!gamedir_key(f.rel).compare(0, 9, "mod/zeta/")) { // Zeta has put changes of its own into it
        static std::map<uint32_t, bool> known; auto k = known.find(f.crc);
        if (k == known.end()) { size_t n = 0; uint8_t *b = mods_read(*m, f, &n); k = known.emplace(f.crc, std::string(b ? (char *)b : "", b ? n : 0).find("." TABLE) != std::string::npos).first; free(b); }
        if (k->second && !core(*m)) return;
    }
    size_t n = 0; uint8_t *b; int r = x.find(s_table);
    if (r >= 0) b = mods_read(*x.refs[r].mod, x.file(r), &n); else { b = game_read(s_table, &n); loaded_set(s_table, was); } // reading it is not using it
    if (!b || !n || std::string((char *)b, n).find("TppMotherBaseManagement") == std::string::npos) { put("! " TABLE ": %s is not readable (%llu bytes)", r < 0 ? "the game's own" : is.c_str(), (uint64_t)n); free(b); return; }
    char c[16]; snprintf(c, sizeof c, "%08lx", (unsigned long)crc32(0, b, (uInt)n));
    if (w->table == c) { if (s_table_asked) s_table_from = is; else loaded_set(s_table, is); } // the same contents
    else if (write_file(g_home + L"\\live\\" TABLE L".lua", b, n)) { w->table = c; s_table_from = is; s_table_asked = s_asked + 1; }
    free(b);
}
bool gamedir_bridge() { return s_bridge; }
static void write_live(const std::vector<ModP> &on, const std::unordered_map<std::string, ModFile> &ih_own, const std::map<std::string, std::pair<std::string, uint32_t>> &files, bool start, const Index &x, GameDir &g)
{
    bool ih = false; for (auto &m : on) ih |= m->is_ih;
    std::wstring me = root() + L"mod\\modules\\CipherLive.lua"; if (start) {
        s_bridge = ih; std::wstring busy = g_home + L"\\live_busy.txt"; DeleteFileW((g_home + L"\\live.lua").c_str()); DeleteFileW((g_home + L"\\live.txt").c_str()); DeleteFileW((g_home + L"\\live_ok.txt").c_str()); DeleteFileW((g_home + L"\\live_side.txt").c_str()); DeleteFileW((g_home + L"\\ih_ask.txt").c_str()); DeleteFileW((g_home + L"\\ih_say.txt").c_str());
        if (there(busy)) { DeleteFileW(busy.c_str()); if (s_bridge) { s_bridge = false; feed("! The game closed while scripts were being loaded, so this time they only change with a restart"); } }
        if (s_bridge) write_file(me, BRIDGE, sizeof BRIDGE - 1); else if (there(me)) DeleteFileW(me.c_str()); }
    if (!s_bridge) return;
    Live w; uLong z = 0; std::vector<std::pair<const Mod *, const Extra *>> libs; char c[16];
    for (auto &f : files) {
        if (!live_key(f.first) || ih_own.count(f.first)) continue;
        snprintf(c, sizeof c, "%08x", f.second.second); if (side_key(f.first)) { if (start || !s_side_bad.count(f.first)) w.side[stem(s_own.count(f.first) ? s_own[f.first].rel : f.first)] = c; } else if (f.first[4] == 'm') w.modules[stem(s_own.count(f.first) ? s_own[f.first].rel : f.first)] = c; else { z = crc32(z, (const Bytef *)f.first.data(), (uInt)f.first.size()); z = crc32(z, (const Bytef *)c, 8); }
    }
    snprintf(c, sizeof c, "%08lx", (unsigned long)z); w.zeta = c;
    if (ih) for (auto &m : on) for (auto &e : m->extras) if (!w.libs.count(e.name)) { uint32_t v = m->files[e.file].crc; if (!m->files[e.file].zip) { size_t n = 0; if (uint8_t *b = mods_read(*m, m->files[e.file], &n)) { v = crc32(0, b, (uInt)n); free(b); } } w.libs[e.name] = { v, e.update }; libs.push_back({ m.get(), &e }); g.through.insert(m->id); }
    if (!start) table_live(on, x, &w);
    if (start) s_live_boot = w, s_live_boot.libs.clear();
    if (!start && w == s_live) return;
    for (auto &l : libs) { size_t n = 0; if (uint8_t *b = mods_read(*l.first, l.first->files[l.second->file], &n)) { write_file(g_home + L"\\live\\" + wide(l.second->name) + L".lua", b, n); free(b); } }
    s_tell = !w.scripts(s_live); std::string t = std::to_string(++s_asked) + "\n"; for (auto &m : w.side) t += "s " + m.first + " " + m.second + "\n"; for (auto &m : s_live_boot.side) t += "o " + m.first + " " + m.second + "\n"; for (auto &m : w.modules) t += "m " + m.first + " " + m.second + "\n"; for (auto &m : s_live_boot.modules) t += "b " + m.first + " " + m.second + "\n";
    t += "z " + w.zeta + "\ny " + s_live_boot.zeta + "\n"; for (auto &l : w.libs) t += "l " + l.first + " " + std::to_string(l.second.first) + (l.second.second ? " 1\n" : " 0\n");
    if (!w.table.empty()) t += "t " TABLE " " + w.table + "\n";
    std::wstring p = g_home + L"\\live.txt", n = p + L".new"; if (write_file(n, t.data(), t.size())) MoveFileExW(n.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
    s_live = w; s_asked_files = files;
}
static void read_live() // the answer: a number, then a line for each script that did not work out
{
    std::wstring p = g_home + L"\\live_ok.txt"; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return;
    std::vector<char> b(8192); DWORD n = 0; ReadFile(h, b.data(), (DWORD)b.size() - 1, &n, 0); CloseHandle(h); DeleteFileW(p.c_str()); DeleteFileW((g_home + L"\\live_busy.txt").c_str());
    std::istringstream f(std::string(b.data(), n)); std::string l; std::getline(f, l); int k = atoi(l.c_str()); if (k != s_asked || k == s_answered) return;
    s_answered = k; for (auto i = s_stuck.begin(); i != s_stuck.end();) if (script_key(*i)) i = s_stuck.erase(i); else ++i; int bad = 0; bool table = s_table_asked > 0; s_table_asked = 0;
    while (std::getline(f, l)) { if (l.size() < 3) continue; std::string name = l.substr(2); while (!name.empty() && name.back() == '\r') name.pop_back(); if (l[0] == 'r') s_stuck.insert(gamedir_key("mod/modules/" + name + ".lua")); else { if (name == TABLE) { s_table_bad = true; table = false; } bad++; feed("! %s did not load, IHHook's log says why", name.c_str()); } }
    for (auto i = s_boot.begin(); i != s_boot.end();) if (script_key(i->first) && !s_stuck.count(i->first) && !s_fixed.count(i->first)) i = s_boot.erase(i); else ++i;
    for (auto &a : s_asked_files) if (script_key(a.first) && !s_stuck.count(a.first) && !s_fixed.count(a.first)) s_boot[a.first] = a.second;
    if (table) { loaded_set(s_table, s_table_from); feed("Staff settings changed, for soldiers that appear from now on"); } else if (k > 1 && !bad && s_tell) feed("Scripts loaded"); SetEvent(s_wake);
}

static void read_side() // the same for side ops, which wait until you are in the Aerial Command Center
{
    std::wstring p = g_home + L"\\live_side.txt"; HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return;
    std::vector<char> b(16384); DWORD n = 0; ReadFile(h, b.data(), (DWORD)b.size() - 1, &n, 0); CloseHandle(h); DeleteFileW(p.c_str()); DeleteFileW((g_home + L"\\live_busy.txt").c_str());
    std::istringstream f(std::string(b.data(), n)); std::string l; std::getline(f, l); int k = 0, on = 0, off = 0; sscanf(l.c_str(), "%d %d %d", &k, &on, &off);
    if (on || off) feed("Side ops: %d added, %d taken out", on, off);
    if (k != s_asked || k == s_side_done) return;
    s_side_done = k; for (auto i = s_stuck.begin(); i != s_stuck.end();) if (side_key(*i)) i = s_stuck.erase(i); else ++i;
    while (std::getline(f, l)) { while (!l.empty() && l.back() == '\r') l.pop_back(); if (l.size() < 3 || l[0] != '!') continue; size_t e = l.find(' ', 2); std::string name = l.substr(2, e == std::string::npos ? e : e - 2); s_stuck.insert(gamedir_key("mod/quests/" + name + ".lua")); feed("! Side op %s was not added: %s", name.c_str(), e == std::string::npos ? "?" : l.c_str() + e + 1); }
    for (auto i = s_boot.begin(); i != s_boot.end();) if (side_key(i->first) && !s_stuck.count(i->first)) i = s_boot.erase(i); else ++i;
    for (auto &a : s_asked_files) if (side_key(a.first) && !s_stuck.count(a.first)) s_boot[a.first] = a.second;
    SetEvent(s_wake);
}
static void side_ops(bool start, const Wanted *want);

// ---- applying the list ----
static void sync(bool start)
{
    std::vector<ModP> on; std::shared_ptr<const Index> x; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : mods_order()) if (m->enabled && !m->broken) on.push_back(m); x = mods_index(); if (!s_table) for (auto &m : g_mods) for (auto &f : m->files) if (f.rel == "Assets/tpp/motherbase/script/" TABLE ".lua") s_table = f.hash; }
    Wanted want; for (auto &m : on) for (auto &f : m->game) want.emplace(gamedir_key(f.rel), Want{ m, &f }); // the top one wins
    if (start) for (auto &o : s_own) if (is_dll(o.first) && there(at(o.second.rel))) s_boot[o.first] = { o.second.mod, o.second.crc }; // already loaded, or not, by now
    int in = 0, out = 0; s_failed.clear(); std::vector<std::string> gone;
    for (auto &o : s_own) if (!want.count(o.first) && (start || is_dll(o.first) || (s_bridge && live_key(o.first)))) gone.push_back(o.first); // the rest stays until the next start: scripts may still be using it
    for (auto &k : gone) if (take_out(k)) out++; else { s_failed[s_own[k].mod]++; feed("! %s could not be taken out of the game folder", s_own[k].rel.c_str()); }
    for (auto &w : want) {
        auto o = s_own.find(w.first); if (o != s_own.end() && o->second.crc == w.second.f->crc && there(at(o->second.rel))) { o->second.mod = w.second.m->id; continue; }
        if (put_in(w.first, w.second)) in++; else s_failed[w.second.m->id]++;
    }
    if (in || out) feed("Game folder: %d file(s) put in, %d taken out", in, out);
    save_own(); write_xml(on); write_zeta(); if (!start && s_bridge) side_ops(false, &want);
    if (start) for (auto &o : s_own) if (!is_dll(o.first)) s_boot[o.first] = { o.second.mod, o.second.crc };
    auto g = std::make_shared<GameDir>(); g->failed = s_failed; for (auto &w : want) g->want[w.first] = w.second.m->id;
    std::unordered_map<std::string, ModFile> own; std::map<std::string, std::pair<std::string, uint32_t>> files; auto &fixed = s_fixed;
    for (auto &m : on) if (core(*m)) for (auto &f : m->game) own[gamedir_key(f.rel)] = f;
    for (auto &w : want) { files[w.first] = { w.second.m->id, w.second.f->crc }; if (!w.first.compare(0, 9, "mod/zeta/") && !own.count(w.first)) { static std::map<uint32_t, bool> known; auto k = known.find(w.second.f->crc); if (k == known.end()) k = known.emplace(w.second.f->crc, zeta_static(*w.second.m, *w.second.f)).first; if (k->second) fixed.insert(w.first); } }
    write_live(on, own, files, start, *x, *g); if (s_table_asked) g->live_file = s_table;
    if (s_bridge) for (auto &w : want) { auto b = s_boot.find(w.first); if ((b == s_boot.end() || b->second.second != w.second.f->crc) && live_key(w.first) && !own.count(w.first) && !s_stuck.count(w.first) && !fixed.count(w.first)) g->soon.insert(w.second.m->id); }
    if (s_bridge) for (auto &b : s_boot) if (!want.count(b.first) && live_key(b.first) && !s_stuck.count(b.first)) g->soon.insert(b.second.first);
    for (auto &w : want) if (side_key(w.first)) { auto b = s_boot.find(w.first); if (s_side_bad.count(w.first)) { if (b == s_boot.end()) { g->soon.erase(w.second.m->id); s_boot[w.first] = { w.second.m->id, w.second.f->crc }; } } else if (b == s_boot.end() || b->second.second != w.second.f->crc) g->acc.insert(w.second.m->id); }
    for (auto &b : s_boot) if (!want.count(b.first) && side_key(b.first)) g->acc.insert(b.second.first);
    if (s_bridge && s_asked != s_answered) for (auto &m : on) if (g->through.count(m->id)) { g->restart.insert(m->id); g->soon.insert(m->id); }
    for (auto &w : want) { auto b = s_boot.find(w.first); if (b == s_boot.end() || b->second.second != w.second.f->crc) { g->restart.insert(w.second.m->id); if (b != s_boot.end()) g->restart.insert(b->second.first); } }
    for (auto &b : s_boot) if (!want.count(b.first)) g->restart.insert(b.second.first);
    if (!start) {
        g->clash = find_clashes(*x, on); std::set<std::string> ih; for (auto &m : on) if (m->is_ih) ih.insert(m->id);
        for (auto &c : g->clash) { const std::string &n = c.inner.empty() ? c.path : c.inner; if (ih.count(c.lose) && n.size() > 4 && !n.compare(n.size() - 4, 4, ".lua")) g->breaks_ih.insert(c.win); }
        static std::set<std::string> told; for (auto &c : g->clash) if (told.insert(c.win + "|" + c.lose + "|" + c.path + "|" + c.inner).second) put("  both change %s%s%s: %s wins over %s", c.path.c_str(), c.inner.empty() ? "" : " > ", c.inner.c_str(), c.win.c_str(), c.lose.c_str());
    }
    std::lock_guard<std::mutex> lk(s_mtx); s_now = g;
}

// ---- side ops without their files ----
// Infinite Heaven lists every side op in mod\\quests when the game starts, and the game waits forever for the
// files of one that are not there. So those a removed mod left behind are moved to cipher\\leftover, and come
// back once their files do. The files of side ops that are listed stay until the next start, even if their
// mod is turned off, because the list stays the same until then.
#define QUESTS "mod/quests/"
static std::vector<std::string> quest_packs(const std::string &t) // the packs in its questPackList. Empty if there is none, or it isn't written out
{
    std::vector<std::string> v; std::string s; // s: without the comments
    for (size_t i = 0; i < t.size();) {
        if (!t.compare(i, 4, "--[[")) { size_t e = t.find("]]", i); if (e == std::string::npos) break; i = e + 2; }
        else if (!t.compare(i, 2, "--")) { while (i < t.size() && t[i] != '\n' && t[i] != '\r') i++; }
        else if (t[i] == '"' || t[i] == '\'') { size_t e = i + 1; while (e < t.size() && t[e] != t[i] && t[e] != '\n') e += t[e] == '\\' ? 2 : 1; e = std::min(e + 1, t.size()); s.append(t, i, e - i); i = e; }
        else s += t[i++];
    }
    size_t a = s.find("questPackList"); if (a == std::string::npos) return v;
    a = s.find_first_not_of(" \t\r\n", a + 13); if (a == std::string::npos || s[a] != '=') return v;
    a = s.find_first_not_of(" \t\r\n", a + 1); if (a == std::string::npos || s[a] != '{') return v;
    int deep = 0; for (size_t i = a; i < s.size(); i++) {
        if (s[i] == '{') deep++; else if (s[i] == '}') { if (!--deep) break; }
        else if (s[i] == '"' || s[i] == '\'') { size_t e = s.find(s[i], i + 1); if (e == std::string::npos) break; std::string p = s.substr(i + 1, e - i - 1); if (p.size() > 12 && !p.compare(0, 8, "/Assets/") && !p.compare(p.size() - 4, 4, ".fpk")) v.push_back(p.substr(1)); i = e; }
    }
    return v;
}
static std::string read_text(const std::wstring &p)
{
    std::string s; if (FILE *f = _wfopen(p.c_str(), L"rb")) { char b[4096]; while (size_t n = fread(b, 1, sizeof b, f)) { s.append(b, n); if (s.size() > 4000000) break; } fclose(f); }
    return s;
}
static void side_ops(bool start, const Wanted *want) // want: later on, only the ones that are new are looked at
{
    static std::map<std::string, uint32_t> seen; if (!start) { bool any = false; for (auto &w : *want) if (side_key(w.first)) { auto s = seen.find(w.first); any |= s == seen.end() || s->second != w.second.f->crc || s_side_bad.count(w.first); } if (!any) return; }
    struct Op { std::wstring name; std::vector<std::string> packs; bool aside; }; std::vector<Op> ops; const std::wstring dir[2] = { root() + L"mod\\quests\\", g_home + L"\\leftover\\mod\\quests\\" };
    std::vector<ModP> on; bool ih = false; std::shared_ptr<const Index> x; { std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &m : g_mods) if (m->enabled && !m->broken) { on.push_back(m); ih |= m->is_ih; } x = mods_index(); } if (!ih) return;
    for (int i = 0; i < (start ? 2 : 1); i++) {
        WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir[i] + L"*.lua").c_str(), &d); if (h == INVALID_HANDLE_VALUE) continue;
        do if (!(d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) { auto p = quest_packs(read_text(dir[i] + d.cFileName)); if (!p.empty()) ops.push_back({ d.cFileName, p, i == 1 }); } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    if (ops.empty()) return;
    std::map<uint64_t, bool> have; for (auto &o : ops) for (auto &p : o.packs) have[mods_hash(p)] = false;
    have[PACK_FATIGUES] = false; DWORD t = GetTickCount(); const int n = game_archives(have); // that one is always there: if it isn't found, this doesn't work here
    const bool sure = n > 0 && have[PACK_FATIGUES]; if (!sure) { put("side ops: %d in the game folder, not checked (%d archives)", (int)ops.size(), n); if (start) return; }
    std::set<std::string> bad, named;
    int moved = 0, back = 0; std::map<ModP, std::set<uint64_t>> hold;
    for (auto &o : ops) {
        std::string gone; for (auto &p : o.packs) if (const uint64_t h = mods_hash(p); !have[h] && x->find(h) < 0) { gone = p; break; }
        const std::string rel = QUESTS + narrow(o.name); auto own = s_own.find(gamedir_key(rel)); const bool ours = own != s_own.end(); if (!start && !ours) continue;
        if (ours) { auto s = seen.find(own->first); const bool known = s != seen.end() && s->second == own->second.crc; seen[own->first] = own->second.crc; if (!start && known && !s_side_bad.count(own->first)) continue; if (!sure) gone.clear(); }
        if (ours && !gone.empty()) bad.insert(own->first); else if (ours) s_side_bad.erase(own->first);
        if (o.aside) { if (gone.empty() && !there(dir[0] + o.name) && move(dir[1] + o.name, dir[0] + o.name)) back++, put("  side op %s is back, its files are there again", rel.c_str()); continue; }
        if (gone.empty()) { for (auto &p : o.packs) if (const uint64_t h = mods_hash(p); !have[h]) if (int r = x->find(h); r >= 0) for (auto &m : on) if (m.get() == x->refs[r].mod) { const uint64_t low = (1ull << 51) - 1; hold[m].insert(h); hold[m].insert((h & low) | g_pack_type[1] << 51); } continue; }
        if (ours) { if (!start && s_side_bad.count(own->first)) continue; std::string who = own->second.mod; for (auto &m : on) if (m->id == who) who = m->shown(); feed(start ? "! A side op of %s needs %s, which is not there. The game may hang on it" : "! A side op of %s was left out. It needs %s, which is not there", who.c_str(), gone.c_str()); continue; }
        if (move(dir[0] + o.name, dir[1] + o.name)) moved++, put("  side op %s moved to cipher\\leftover: %s is not there", rel.c_str(), gone.c_str()); else feed("! %s could not be moved (error %lu). The game may hang on it", rel.c_str(), GetLastError());
    }
    if (moved) feed("%d side op(s) of removed mods turned off, because their files are gone", moved);
    if (back) feed("%d side op(s) turned on again, because their files are back", back);
    put("side ops: %d checked with %d archives, %lu ms", (int)ops.size(), n, GetTickCount() - t); s_side_bad.insert(bad.begin(), bad.end());
    if (!start) for (auto &w : *want) if (side_key(w.first) && !s_boot.count(w.first) && named.insert(w.second.m->id).second && !mods_texts_there(*w.second.m)) feed("%s: the names of its side ops show after a restart", w.second.m->shown().c_str());
    std::lock_guard<std::mutex> lk(g_mods_mtx); for (auto &h : hold) mods_hold(h.first, h.second);
}
static DWORD WINAPI worker(void *) { for (;;) if (WaitForSingleObject(s_wake, s_zeta || s_bridge ? 400 : INFINITE) == WAIT_OBJECT_0) sync(false); else { if (s_zeta) read_zeta(); if (s_bridge) { read_live(); read_side(); } } }
void gamedir_start()
{
    DeleteFileW((g_home + L"\\zeta.txt").c_str()); for (auto &p : zeta_files()) DeleteFileW(p.c_str()); empty_old(); updates_tidy(); load_own(); sync(true); side_ops(true, nullptr); s_wake = CreateEventW(0, FALSE, TRUE, 0); HANDLE t = CreateThread(0, 0, worker, 0, 0, 0); if (t) CloseHandle(t);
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
