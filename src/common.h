#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <set>
#include <map>
#define CIPHER_VERSION "0.7.4"

// ---- log.cpp: cipher.log, the activity list and small helpers ----
void log_open(const std::wstring &path);
void put(const char *fmt, ...);  // a line in cipher.log
void feed(const char *fmt, ...); // the same, also shown in the window
std::vector<std::string> feed_lines();
std::string narrow(const std::wstring &w);
std::wstring wide(const std::string &s);
extern std::wstring g_home; // <game folder>\cipher

// ---- settings.cpp: cipher\settings.ini ----
struct Settings {
    float ui_scale = 1.0f;         // on top of the automatic resolution scale
    int theme = 0;                 // 0 dark, 1 light, 2 classic
    int font = 0;                  // 0 system, 1 Roboto, 2 pixel
    float opacity = 0.94f, rounding = 6.0f;
    bool custom_accent = false;
    float accent[4] = { 0.26f, 0.59f, 0.98f, 1.0f };
    int toggle_key = VK_F9;
    bool pad_game = false;         // the controller keeps working in the game while the window is open
    bool live_textures = true;     // swap textures the game has already loaded
    bool hide_swaps = true;        // hold the picture still while textures swap
    bool pad_toggle = true;        // a controller shortcut opens and closes the window
    int pad_combo = 0x30;          // its buttons, Back + Start
    bool block_input = true;       // the game gets no input while the window is open
    bool trace_log = false;        // every file the game opens goes in cipher.log
    float toast_seconds = 8;
    bool toast = true;
    bool update_check = false;     // look for updates when the game starts
    std::map<std::string, std::string> ignored; // mod -> a version on Nexus Mods not to mention again
    bool new_mods_enabled = true;
    bool show_activity = true;
    std::map<std::string, bool> open; // folders in the list: open or closed
    float feed_height = 130.0f, detail_width = 340.0f; // unscaled
};
extern Settings g_set;
void settings_load();
void settings_save();
// The version a mod's page had when it was downloaded. Many files carry another number than their page.
// Until the page is checked the first time it is "?" and the time, which counts for two days.
std::string page_version(const std::string &mod); // "" if not known
void page_version_set(const std::string &mod, const std::string &version); // "" forgets it. Saved right away

// ---- mods.cpp: the mods in cipher\mods ----
struct ModFile { uint64_t hash; bool zip; uint32_t crc, csize, size; uint64_t at; std::string rel; std::wstring path; };
struct Mod {
    std::string id, name, version, author, website, about; // id: its file or folder name
    std::wstring path; uint64_t stamp = 0; HANDLE h = INVALID_HANDLE_VALUE;
    bool is_folder = false, enabled = true, broken = false, fresh = false;
    std::vector<ModFile> files, game; int packs = 0, refused = 0; // game: files for the game folder, refused: those Cipher won't put there
    bool sep = false, sep_center = false, sep_bold = false, sep_closed = false; // a separator line in the list: name is its title, and it is never enabled
    std::string folder, alias;                       // folder in the list ("A/B"), and a name given in the list
    int page = 0;                                    // its page on Nexus Mods, when set by hand
    const std::string &shown() const { return alias.empty() ? name : alias; }
    bool is_ih = false, is_ihhook = false, is_zeta = false, needs_ih = false; // Infinite Heaven, IHHook, and add-ons for the first
    ~Mod() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};
typedef std::shared_ptr<Mod> ModP;
struct Index { // what the enabled mods change. Never changes once made, a new one replaces it
    struct Ref { Mod *mod; int file, next; };       // next: the same file in a mod further down the list, or -1
    std::vector<ModP> keep; std::vector<Ref> refs; std::unordered_map<uint64_t, int> first;
    int find(uint64_t h) const { auto i = first.find(h); return i == first.end() ? -1 : i->second; }
    const ModFile &file(int r) const { return refs[r].mod->files[refs[r].file]; }
    std::string source(uint64_t h) const;            // names the mod(s) a file comes from, "" for the game's own
};
extern std::mutex g_mods_mtx;      // guards g_mods and each mod's enabled/fresh
extern std::vector<ModP> g_mods;   // top = highest priority
extern std::set<std::string> g_exclusive; // folders where only one mod can be on
extern volatile bool g_scanning;
extern volatile LONG g_index_gen;
void mods_start(uint64_t (*hash)(const char *));     // first scan, on the game's first file request
void mods_rescan();                                  // on a thread of its own
void mods_changed();                                 // after an edit in the window: saves and applies it. g_mods_mtx held
void mods_move(const Mod &m, bool up);               // past the next one in the same folder. g_mods_mtx held
void mods_enable(Mod &m, bool on);                   // also turns the others off in an only-one-at-a-time folder. g_mods_mtx held
void mods_normalize(std::vector<ModP> &mods);        // keeps the mods of a folder together
int page_in_name(const std::string &zip);            // the Nexus Mods page in the name of a downloaded .zip, or 0
void mods_add(std::vector<std::wstring> paths);      // copies files into the mods folder, on a thread
void mods_add_dialog();
std::shared_ptr<const Index> mods_index();
uint8_t *mods_read(const Mod &m, const ModFile &f, size_t *size); // malloc'd contents
int mods_is_pack(uint64_t hash);                     // 0 no, 1 fpk, 2 fpkd
void loaded_set(uint64_t hash, const std::string &source); // the game has just read this file
bool loaded_get(uint64_t hash, std::string &source);
std::vector<uint64_t> loaded_stale(); // textures the game holds from somewhere else than it would now (one per texture)
// The game keeps the sizes from the .ftex it read. After an instant swap its parts have to keep matching that one.
std::shared_ptr<const Index> tex_index(uint64_t hash, std::shared_ptr<const Index> now);
void tex_swapped(uint64_t base, bool on); // Cipher shows another texture in its place
bool tex_is_swapped(uint64_t base);     // false once the game has loaded it again by itself
bool tex_original(uint64_t base);      // is what the game loaded what it would get now?
void loaded_forget(uint64_t hash);     // the game no longer has this texture
extern uint64_t g_tex_type[7];        // hashes of .ftex and .1.ftexs to .6.ftexs
std::wstring mods_dir();

// ---- gamedir.cpp: files for the game folder, and mods that change the same file ----
struct Clash { std::string win, lose, path, inner; };  // win, lose: mod ids. inner: the file inside a pack, or ""
struct GameDir { // Never changes once made, a new one replaces it
    std::unordered_map<std::string, std::string> want; // file -> the mod it comes from
    std::set<std::string> restart;                     // mods whose files only count from the next start
    std::map<std::string, int> failed;                 // mod -> files that could not be put in place
    std::vector<Clash> clash;
    std::set<std::string> breaks_ih;                   // mods that replace Infinite Heaven's scripts
};
std::shared_ptr<const GameDir> gamedir_get();
std::string gamedir_key(const std::string &rel);
bool gamedir_refused(const std::string &rel); // the game's own files, Cipher's, and anything outside the game folder
void gamedir_start();                         // after the first scan, before the game runs its scripts
void gamedir_changed();                       // applies the list on a thread
std::string gamedir_dll_note(const Mod &m, bool *bad); // is the game going to load this mod's DLL?

void game_restart(); // cipher.cpp: starts the game again and ends this one

// ---- updates.cpp: new versions of Cipher (GitHub) and of the mods (Nexus Mods) ----
enum { UP_IDLE, UP_BUSY, UP_DONE, UP_ERROR };
enum { IT_CURRENT, IT_NEWER, IT_UNREACHABLE, IT_NOSOURCE, IT_UNKNOWN, IT_GONE, IT_NONE, IT_INSTALLED, IT_FAILED }; // UNKNOWN: no version to compare, GONE: not on Nexus Mods any more, NONE: no release yet
struct UpdateItem { std::string id, what, now, next, title, url, sum, why; int page = 0, st = IT_CURRENT; }; // page: its number on Nexus Mods
struct UpdateState { int state = UP_IDLE; bool checked = false; std::string msg; UpdateItem cipher; std::vector<UpdateItem> mods; };
UpdateState updates_state();
void updates_check(); // both on a thread of their own
void updates_apply(); // Cipher itself
int version_cmp(const std::string &a, const std::string &b); // <0, 0, >0
int nexus_page(const std::string &site);
int mod_page(const Mod &m); // the one set by hand, or the one its file names. 0: none
std::string nexus_url(int page);

// ---- live.cpp: textures the game has already loaded ----
void live_start(uint8_t *base);
extern volatile bool g_live_ok;
std::set<uint64_t> live_queue();        // textures waiting to be swapped or still loading
void live_saw(uint64_t base);           // the game asked for a part of this texture
enum { HOLD_NO, HOLD_ASKED, HOLD_ON };  // the picture: moving, about to be held, held
extern volatile LONG g_hold;
void live_frame(struct ID3D11Device *dev, struct ID3D11DeviceContext *ctx); // between two frames
uint8_t *game_read(uint64_t hash, size_t *size); // cipher.cpp: a whole file as the game would get it now, malloc'd

// ---- overlay.cpp and input.cpp ----
void overlay_start();
extern HWND g_game_hwnd;
extern volatile bool g_ui_open, g_pad_hold;
void input_install();
void input_ui_opened();
