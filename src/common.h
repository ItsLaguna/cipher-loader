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
#define CIPHER_VERSION "0.24.0"

// ---- log.cpp: cipher.log, the activity list and small helpers ----
void log_open(const std::wstring &path);
void put(const char *fmt, ...);  // a line in cipher.log
void feed(const char *fmt, ...); // the same, also shown in the window
int away_back(const std::wstring &dir); void away_start(uint8_t *base, const std::wstring &dir); // IHHook, while Metal Gear Online starts
std::vector<std::string> feed_lines();
std::string narrow(const std::wstring &w);
std::wstring wide(const std::string &s);
extern std::wstring g_home; // <game folder>\cipher

// ---- settings.cpp: cipher\settings.ini ----
enum { GEAR_SLOTS = 4 }; enum { PICK_SKIN, PICK_HAIR, PICK_EYES, PICK_EYE2, PICK_BROWS, PICK_BEARD, PICK_LENGTH, PICK_MARK, PICK_CUT, AVATAR_PICKS };
struct Settings {
    float ui_scale = 1.0f;         // on top of the automatic resolution scale
    int theme = 0;                 // 0 dark, 1 light, 2 classic
    int font = 0;                  // 0 system, 1 Roboto, 2 pixel, 3 font_file
    std::string font_file;         // in cipher\fonts
    bool last_wins = false;        // top of the list = lowest priority
    float opacity = 0.94f, rounding = 6.0f;
    bool custom_accent = false;
    float accent[4] = { 0.26f, 0.59f, 0.98f, 1.0f };
    bool custom_part[4] = {}; // colours of their own for: tick boxes, sliders, background, fields
    float part[4][3] = { { 0.26f, 0.59f, 0.98f }, { 0.26f, 0.59f, 0.98f }, { 0.06f, 0.06f, 0.06f }, { 0.26f, 0.59f, 0.98f } };
    int toggle_key = VK_F9, ping_key = 'B', pad_icons = 0; // ping_key: what a marker says, in the Int-Scope. pad_icons: in Cipher's hints, 0 as the controller, 1 PlayStation, 2 Xbox
   
    bool live_models = true;       // load the character again when its packs change
    float fov[2] = { 0, 0 }; // degrees, walking around and aiming. 0: the game's own
    bool cam_fly = false, cam_invert = false, cam_clean = false; float cam_speed = 6; int cam_key = VK_F8, pad_cam = 0x8080; // the no-clip camera: its shortcuts work, up and down the other way round, without the HUD, metres a second, and the shortcuts: a key, R3 + Y
    float cam_far[2] = { 1, 1 }; // the camera's distance, times this. The same two
    bool hide_back = false, hide_hip = false, hide_quick = true; // the weapon there, while it isn't in use. hide_quick: without waiting until it is put away
    int look[4] = { -1, -1, -1, -1 }, look_camo[4] = { -1, -1, -1, -1 }; // the outfit to show on Snake, male and female soldiers, and on Quiet if you play as her. -1: the selected one
    std::map<std::string, std::string> gear_colour[2]; // the first and the second colour of each piece that got one
#define HER_FACES 28 // the next one is her own, from the game's editor
    struct Own { bool there = false; uint8_t b[77] = {}; } her_own, man_own; /* what was made in the game's editor: the 17 choices as the game has them, then the 60 sliders in the order of the menus */
    bool no_gear = false; /* turned off in the sortie preparation: the avatar wears this game's uniforms */ bool customize = true; /* off: the avatar is as the game has him, and what was picked waits */ bool free_told = false; /* what that does was explained once */ bool free_gear = false; /* gear that Metal Gear Online keeps apart can be mixed */ bool woman = false; int man_face = 0; /* 0: his own, then the 28 of the game */ int avatar_pick[2][AVATAR_PICKS] = { { -1, -1, -1, -1, -1, -1, -1, -1, -1 }, { -1, -1, -1, -1, -1, -1, -1, -1, -1 } }; /* a man's, a woman's. -1: the one of the face */ struct Slides { int8_t v[60]; Slides() { memset(v, -1, sizeof v); } } avatar_slide[2]; /* 0 to 10, and -1: the one of the face */ int avatar_voice = -1; /* of the eight that the game has for soldiers, as radio_voice. -1: Snake's, -2: never picked */ bool more_physics = false; /* also where Metal Gear Online has the bones for it, but no file */ int her_face = 0, her_hair = 0; /* 0: the one of the face */ // the avatar as a woman: Metal Gear Online's heads and haircuts for her
    int skin = 0; /* the avatar's, 0 to 4, as the game last asked for it */ std::string gear[GEAR_SLOTS];  // what the avatar wears from Metal Gear Online: headgear, eyes, chest, outfit
    int voice_pitch = 0; /* -4 to 4, half a semitone each, for the voices of Metal Gear Online */ struct Preset { std::string label; /* its own name, or none */ Own own; bool used = false; int pitch = 0, face = 0, hair = 0, voice = -1, pick[AVATAR_PICKS] = {}; Slides slide; std::string gear[GEAR_SLOTS], colour[GEAR_SLOTS][2]; } preset[2][4]; struct Fit { bool there = false; int voice = -1, pitch = 0; std::string gear[GEAR_SLOTS], colour[GEAR_SLOTS][2]; } fit[2]; /* what him and her had on last, for when they come back */ // whole avatars to come back to, a man's and a woman's
    bool horn_small = false;       // the horn stays at its first stage, whatever you do
    bool look_fx = true; // a look has the effects of its outfit and camo
    int skull = 1; bool hat = true; // Skull Face: 1 with a moving coat, 0 with a stiff one, because he did not load. With his hat
    int avatar = 0;                // who to play as. 0: the selected one, 1: the avatar, 2: Ocelot, 3: Quiet, 4: Snake. -1: the selected one again, but the game still has to be told
    std::string selected;          // who was selected before Cipher put somebody else there, for world.cpp
    bool acc_direct = true;        // Ocelot and Quiet are there when the Aerial Command Center loads. Turned off if the game ever hangs with it: they come in right after, then
    bool gestures = false; std::string wheel[8] = { "Salute", "VenomSnake", "QuietThumbsUpGood", "Pointing", "Disappointed", "StandAttention", "GutsPose", "Ocelot" }, neutral = "-"; // from the top, clockwise, and the one in the middle
    bool live_textures = true;     // swap textures the game has already loaded
    bool hide_swaps = true;        // hold the picture still while textures swap
    bool pad_toggle = true;        // a controller shortcut opens and closes the window
    int pad_combo = 0x30;          // its buttons, Back + Start
    int pad_back = 0xc0;           // switches between the game and the window while that stays open, L3 + R3
    int tone = 1; float tone_volume = .5f; // the sound while a gesture is held: 0 none, 1 melody, 2 guitar, 3 bass
    bool radio = false; int radio_voice = 0, radio_line[8] = { 20, 25, 15, 0, 3, 24, 31, 23 }; bool radio_side = false, radio_loud = false, chat = false; /* its preset texts */ bool ping = true, ping_look = true; int ping_type = 0, ping_line[3] = { 15, 4, 16 }; /* the lines for markers from the Int-Scope: enemy, attack, defend */ // Metal Gear Online's radio lines for Snake, Ocelot and the avatar: the left side from the top, then the right one, as it has them. side: its wheel was the last one
    int pad_wheel = 0x8040;        // for gestures, L3 + Y
    int gesture_key = 0x12; bool wheel_shown = false; // the same on the keyboard, Alt. Whether it opens the wheel. Metal Gear Online has none, there it starts with Neutral
    bool block_input = true;       // the game gets no input while the window is open
    bool trace_log = false;        // every file the game opens goes in cipher.log
    float toast_seconds = 8;
    bool toast = true;
    bool update_check = false;     // look for updates when the game starts
    std::map<std::string, std::string> ignored; // mod -> a version on Nexus Mods not to mention again
    bool new_mods_enabled = true;
    bool show_activity = true, file_names = false, lock_window = false; // file_names: the list of mods shows those
    std::map<std::string, bool> open; // folders in the list: open or closed
    float feed_height = 130.0f, detail_width = 340.0f; // unscaled
};
extern Settings g_set;
void settings_load();
void settings_save();
void preset_take(int i), preset_wear(int i); /* the avatar as it is now, for the body that is picked */ void settings_keep(); // a copy of them, settings_before_reset.ini
// The version a mod's page had when it was downloaded. Many files carry another number than their page.
// Until the page is checked the first time it is "?" and the time, which counts for two days.
std::string page_version(const std::string &mod); // "" if not known
void page_version_set(const std::string &mod, const std::string &version); // "" forgets it. Saved right away

// ---- mods.cpp: the mods in cipher\mods ----
struct ModFile { uint64_t hash; bool zip; uint32_t crc, csize, size; uint64_t at; std::string rel; std::wstring path; };
struct Extra { std::string name; int file; bool update; }; // a script of its own that a mod adds to the game's, see find_extras
struct Mod {
    std::string id, name, version, author, website, about; // id: its file or folder name
    std::wstring path; uint64_t stamp = 0; HANDLE h = INVALID_HANDLE_VALUE;
    bool is_folder = false, enabled = true, broken = false, fresh = false;
    std::vector<ModFile> files, game; int packs = 0, refused = 0; // game: files for the game folder, refused: those Cipher won't put there
    bool sep = false, sep_center = false, sep_bold = false, sep_closed = false; // a separator line in the list: name is its title, and it is never enabled
    std::string folder, alias;                       // folder in the list ("A/B"), and a name given in the list
    int page = 0;                                    // its page on Nexus Mods, when set by hand
    std::vector<Extra> extras;                       // with these, Infinite Heaven's Tpp.lua and TppMain.lua can stay
    bool wins = false;                               // set by hand: comes before every mod that isn't, wherever it is in the list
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
    std::unordered_map<uint64_t, std::vector<std::pair<ModP, int>>> texts; // the texts of mods with side ops that are off: the game reads those only once, and they can be turned on later
    std::string source(uint64_t h) const;            // names the mod(s) a file comes from, "" for the game's own
};
extern std::mutex g_mods_mtx;      // guards g_mods and each mod's enabled/fresh
extern std::vector<ModP> g_mods;   // top = highest priority
std::vector<ModP> mods_order();    // g_mods_mtx held: g_mods, with the ones that always win first
extern std::set<std::string> g_exclusive; // folders where only one mod can be on
extern volatile bool g_scanning;
extern volatile LONG g_index_gen;
void mods_start(uint64_t (*hash)(const char *));     // first scan, on the game's first file request
void mods_rescan();                                  // on a thread of its own
void mods_changed();                                 // after an edit in the window: saves and applies it. g_mods_mtx held
void mods_move(const Mod &m, bool up);               // past the next one in the same folder. g_mods_mtx held
void mods_enable(Mod &m, bool on);                   // also turns the others off in an only-one-at-a-time folder. g_mods_mtx held
bool mods_delete(const ModP &m);                      // takes it out of the list and the mods folder. g_mods_mtx held
void mods_normalize(std::vector<ModP> &mods);        // keeps the mods of a folder together
int page_in_name(const std::string &zip);            // the Nexus Mods page in the name of a downloaded .zip, or 0
void mods_add(std::vector<std::wstring> paths);      // copies files into the mods folder, on a thread
void mods_add_dialog();
std::string mods_list_text(bool only_on = false); bool mods_list_ok(const std::string &t); std::set<std::string> mods_missing(const std::string &t); // for backups: the list as text, whether a text is one, and the mods in it that are not here
void mods_apply(const std::string &t, bool all, const std::string &name); // takes over such a list. all: with its order, folders and names, otherwise only what is on and off
// ---- backup.cpp ----
struct Backup { std::string file, name; bool full = false, ih = false, own = false; /* has Infinite Heaven's settings, or Cipher's */ uint64_t size = 0; int64_t at = 0; };
struct BackupState { std::vector<Backup> list; uint64_t mods_size = 0, on_size = 0; /* of all mods, and of those that are on */ bool ready = false; int busy = 0, percent = 0; /* 1 saving, 2 putting back, 3 waiting for Infinite Heaven */ std::string added; };
BackupState backup_state(); bool backup_refresh(), backup_save(const std::string &name, bool full, bool only_on), backup_restore(const std::string &file, bool only_on_off, bool ih, bool own), backup_delete(const std::string &file); void backup_cancel(), backup_seen(); std::wstring backup_dir();
bool backup_is(const std::wstring &path), backup_add(const std::wstring &path);
std::shared_ptr<const Index> mods_index();
uint64_t mods_hash(const std::string &rel);           // Assets/tpp/...
bool mods_texts_there(const Mod &m); void mods_texts_note(uint64_t hash, const std::string &id, bool only_adds = false); bool loaded_same(uint64_t hash, const std::string &was, const std::string &is, const std::string &mod); /* as far as this mod goes, does the game have what it would get now? */ // did the game get the names of its side ops?
void mods_hold(const ModP &m, const std::set<uint64_t> &files); // these stay there until the next start, even if the mod is turned off. g_mods_mtx held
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
extern uint64_t g_pack_type[2];       // hashes of .fpk and .fpkd
void loaded_forget_pack(uint64_t hash);
extern uint64_t g_tex_type[7];        // hashes of .ftex and .1.ftexs to .6.ftexs
std::wstring mods_dir();

// ---- gamedir.cpp: files for the game folder, and mods that change the same file ----
struct Clash { std::string win, lose, path, inner; };  // win, lose: mod ids. inner: the file inside a pack, or ""
struct GameDir { // Never changes once made, a new one replaces it
    std::unordered_map<std::string, std::string> want; // file -> the mod it comes from
    std::set<std::string> restart;                     // mods whose files only count from the next start
    std::set<std::string> acc;                         // mods whose side ops change once you are in the Aerial Command Center
    std::set<std::string> soon;                        // of those, the ones Infinite Heaven takes over by itself
    uint64_t live_file = 0;                            // a file of the game that Infinite Heaven is about to use again
    std::set<std::string> through;                     // mods whose scripts run through Infinite Heaven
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
void updates_apply(); void updates_tidy(); // Cipher itself

// ---- Infinite Heaven's menu, see ihmenu.cpp ----
struct IhOption {
    std::string ref, name, help, text, flags; // text: what the setting is called now, if Infinite Heaven works that out itself
    char kind = 0;                            // M a menu, C something to do, V a value
    double v = 0, min = 0, max = 0, step = 1, def = 0; std::vector<std::string> names;
    bool has(char f) const { return flags.find(f) != std::string::npos; } // a: can be used, s: saved, f: not whole, n: may go past its limits, p: percent, m: closes the menu
};
struct IhMenu { std::string ref, name, help; std::vector<IhOption> items; };
struct SideOp { std::string id, name; int number = 0, place = 0; bool mod = false; }; // number: the one in the iDroid, place: the game's number for the location
struct IhState { std::vector<SideOp> ops; char ops_now = 0; /* the completed side ops. now: y they can be reset, i once the iDroid is closed, n only in the ACC, 0 not asked yet */ bool all = false; std::string top, why, error; std::map<std::string, IhMenu> menus; }; // all: every menu under top is here, why: there is nothing to show
bool gamedir_bridge(); // is Infinite Heaven on, and did it get Cipher's add-on?
std::shared_ptr<const IhState> ih_state();
void ih_look(const std::vector<std::string> &menus); // every frame that the tab is shown: these are open
void ih_do(const std::string &what, const std::string &ref, double v = 0); // set, reset, act, run, resetmenu
bool ih_pending(const std::string &ref, double *v); // a change that Infinite Heaven has not confirmed yet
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

// ---- world.cpp: camera, time, weather and weapons ----
enum { WORLD_WAIT, WORLD_OK, WORLD_ACC, WORLD_ONLINE }; // WAIT: loading, a cutscene, or not started yet
struct WorldState { int how = WORLD_WAIT, clock = -1, weather = -1, slot = -1, mission = 0, use = 0, type = -1, has_avatar = 1, can = 0, gestures = 0, want_weather = -2, fog_kind = 0; float fog = .1f, speed = -1; DWORD at = 0; }; // want_weather: -2 left to the game. speed: below 0 the game's own
void world_start(uint8_t *base);
extern volatile bool g_fov_ok, g_world_ok, g_hide_ok, g_far_ok;
void stealth_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); // stealth.cpp
void gadget_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)), gadget_give(int which), gadget_script(bool (*run)(void *, const std::string &, std::string *), void *L, bool playing), gadget_files(uint64_t (*hash)(const char *)); bool gadget_ok(); const std::vector<uint8_t> *gadget_picture(uint64_t hash); bool gadget_uses(uint64_t hash), gadget_pack(uint64_t hash, const uint8_t *d, size_t n, std::vector<uint8_t> *to); // gadget.cpp, the export in gear.cpp
void world_script(void *L, int (*call)(void *, int, int, int)), world_early(void *L, int (*call)(void *, int, int, int));
WorldState world_state();
void world_gesture(int i), world_gesture_stop(), world_wheel(); // i: see gesture.cpp
void world_time(int seconds);
void world_speed(float times);
void world_weather(int which, float fog, int kind);
float fov_default(int which); // in degrees

// ---- flycam.cpp: the no-clip camera ----
extern volatile bool g_cam_on, g_cam_keys; extern volatile DWORD g_cam_hint; // it flies, so the game gets no input. Whether keyboard and mouse were used last, not a controller. Until when to show how it works
struct Stage { int shot; float pitch, yaw; }; /* 1 the whole body, 2 the head, 3 the chest, 8 the face, 9 him or her. 4 to 7: for the page with all gear, in its order */ void cam_stage_over(); void cam_stage(const Stage &s), cam_person(float x, float y, float z, float turn); float cam_person_up(); /* above the floor. It is the middle of the character, 0.8 when standing */ void cam_stage_hide(bool on); float cam_lens(float was); // the avatar in the page for clothes: called while it shows. Where the avatar is
void cam_toggle(bool with_key), cam_faster(bool up), cam_mouse(int dx, int dy, int wheel), cam_view(uint8_t *cam, void (*view)(uint8_t *));
bool cam_poll(const struct _XINPUT_GAMEPAD &pad, WORD buttons);

// ---- player.cpp: the model of the character ----
void player_start(uint8_t *base);
extern volatile bool g_player_ok;
std::set<uint64_t> player_queue(); // packs of the character that are being loaded again

extern volatile bool g_shown; // has there been a first frame?
static const float HER_ARM = .120004f; /* where her upper arm is. The game has .12 and allows 1e-5, so it still takes her for a woman, and arms.cpp knows her */ extern volatile bool g_armed; void arms_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); int push_under(std::vector<uint8_t> *shirt, const std::vector<uint8_t> &vest); /* extra.cpp */ void freeze_start(int (*hook)(uint8_t *, const void *)); int freeze_skipped(); /* freeze.cpp */ void crash_start(uint8_t *base); // crash.cpp: writes where a crash was to the log

// ---- look.cpp: another outfit's model on the character ----
struct LookOutfit { int id, who; const char *name; };
extern volatile bool g_look_ok; void extra_again(); const char *extra_how(); // extra.cpp: puts it together again. How Skull Face is made now
void look_start(uint8_t *anchor, uint8_t **wrap);
int look_slot(uint32_t i);
std::vector<LookOutfit> look_outfits(int who);                  // who: 0 Snake, 1 male soldiers, 2 female soldiers, 3 Quiet
std::vector<std::pair<int, const char *>> look_camos(int outfit); // empty if it has just one
void look_check(int who, int *outfit, int *camo);
bool look_paused(int who);                                      // its look waits while the avatar is around, in the Aerial Command Center
int look_who();                                                 // who is played now, or -1
bool look_differs(uint32_t i, const uint8_t *info), look_waiting(); extern volatile bool g_look_waiting;
enum { LOOK_SKULL = 28, LOOK_XOF, LOOK_WOLF, LOOK_HOSP, LOOK_SKHAT, LOOK_BODY }; // LOOK_BODY: an outfit from Metal Gear Online, for the avatar
//                   // looks that Cipher puts together itself: extra.cpp
// ---- gear.cpp: what the avatar wears from Metal Gear Online ----
struct GearPiece { const char *id, *name, *colour, *second; int flags; };
std::vector<GearPiece> gear_list(int slot); // 0 headgear, 1 eyes, 2 chest, 3 outfit
void gear_tidy(), gear_flip(), gear_sortie_poll(); void line_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); bool gear_flipped(int ms), gear_sortie_any(), look_neck(); bool gear_sortie(), gear_worn(), gear_her_uniform(), gear_woman(); void wear_rules(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); /* the pages for uniforms and headgear in the sortie preparation are open, for the avatar */ extern volatile bool g_stage; /* the editor is on Metal Gear Online's stage */ void gear_start(uint64_t (*hash)(const char *)); void gear_hook(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); bool gear_uses(uint64_t hash), gear_pack(uint64_t hash, const uint8_t *was, size_t size, std::vector<uint8_t> *to); void gear_exit(); bool gear_picture(uint64_t hash, std::vector<uint8_t> *to); std::vector<const char *> gear_colours(const GearPiece &g, int which, const char **now); std::vector<std::string> gear_all_colours(); uint64_t gear_colour_texture(const std::string &id, std::map<uint64_t, std::vector<uint8_t>> &got);
void surface_start(uint64_t (*hash)(const char *)); bool surface_file(uint64_t hash, std::vector<uint8_t> *to); int surface_number(int n); uint8_t *mgo_big(uint64_t hash, size_t *size); // surface.cpp: the metals
void swatch_tiles(); /* reads them for the game's own menu */ bool swatch_tiles_done(); bool picture_group(uint64_t name, std::map<uint64_t, std::vector<uint8_t>> &got, std::vector<uint8_t> &to); const std::vector<uint8_t> &swatch_pack(); void mgo_ui_read(); const char *gear_stand(bool on); const char *gear_rise_clip(); const char *gesture_rise(); float gesture_rise_from(); float gesture_rise_takes(); extern volatile DWORD g_pack_read; /* when the game read a pack last */ int gear_seen(); int pad_kind(); /* overlay.cpp: 0 keys, 1 a pad with letters, 2 one with shapes */ int player_move(); int gear_edit_tab(); uint64_t swatch_any(); bool swatch_tile(const std::string &id, uint64_t *picture, uint32_t *colour); struct ID3D11Device; void swatch_start(uint64_t (*hash)(const char *)), *swatch(ID3D11Device *dev, const std::string &id); // swatch.cpp: a picture of a colour, for ImGui
 const char *gear_state(bool *bad);
const std::vector<uint8_t> *radio_lips(const std::string &event); void lips_line(const std::string &event), lips_frame(), lips_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); bool look_is_avatar(); // lips.cpp: the mouth, while a line plays
void look_faces(); bool gear_can_woman(); int gear_voice(); void look_hook(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); bool look_can_face(); int gear_slider(int i); /* what the face has there, without what was moved */ void gear_own(const uint8_t *face); /* 77 bytes: the choices and sliders in the save */ bool gear_look(const uint8_t *was, uint8_t *to); void knock_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *)); bool look_own_arms(); void knock_moves(bool soldier); extern bool g_voice_ok; int gear_face(); void gear_poll(), gear_commit(), gear_proven(); long gear_gen(); bool gear_body(), gear_fits(int slot, const char *id = nullptr), look_body(); void gear_wait(), gear_seen(uint64_t hash); const std::vector<uint8_t> *gear_body_pack(uint64_t hash); uint64_t body_file(int what); /* extra.cpp: 0 to 2 its pack, 3 the setup file */ const char *body_pack(const std::vector<uint8_t> &model, const std::vector<uint8_t> &over, const std::vector<uint8_t> &sim, const std::vector<uint8_t> &pics, std::vector<uint8_t> *to, const std::pair<uint64_t, std::string> *lips = nullptr, const std::vector<uint8_t> *lip_data = nullptr, const std::vector<uint8_t> *head = nullptr); /* lips: a woman, the name of her file for them */ std::pair<uint64_t, std::string> fox_name(const std::vector<uint8_t> &setup, const char *end); int gear_classes(int slot, const std::string &id); const char *gear_why(int slot); bool gear_give_up(); bool look_wears(), look_wears_new(uint32_t i); // look.cpp: is the avatar there with what is picked now?
void extra_start(uint64_t (*hash)(const char *)); uint64_t extra_file(int id, int what); const uint8_t *extra_pack(uint64_t hash, size_t *size); // what: 0 its pack, 1 the setup file in it. 0: it could not be made
bool look_uses(uint64_t pack);                                  // is this the pack of a look that can lack attachment points?
#define PACK_FATIGUES 0x5229fe7cc36ee2b2ull                      // the pack of an outfit that has them all
void look_me(uint8_t *me);
uint32_t look_me_index();                                       // which character is played, 99 if unknown
int look_parts_worn(uint32_t i, int parts);                     // which outfit character i counts as wearing, if that one is selected. The same one if it has no look
int look_camo_worn(uint32_t i, int parts, int camo);            // and which camo
bool look_shown(uint32_t i);                                    // was this character loaded as something else than the selected outfit?
int look_give_up(uint32_t i);                                   // its look did not load: back to the selected outfit. 0 if it had none, 2 or 3 if Skull Face is tried again, without the moving coat or the hat
bool look_loaded(uint32_t i);                                   // are all of its packs in?
void look_mark(bool on);                                        // a look is being loaded. If the game never gets past it, the next start does without
bool look_is_played(uint32_t i);                                 // is it the player, being loaded as the avatar, Ocelot or Quiet?
bool look_arm_held(const uint8_t *vars, uint32_t i);              // is this character using the bionic arm right now?
extern volatile bool g_play_ok; void look_unlock(bool on);        // can Ocelot and Quiet be played as, and may they now?
bool look_armless(int outfit);                                   // a look with its own left arm, so without the bionic one
bool player_updated(); bool player_settled(); int player_state(); // settled: in the Aerial Command Center everybody is there, and the game is done with preparing the avatar's face, for which it makes you the avatar for a moment. state: 0 there is none, 1 it is there, 2 it is being loaded, 3 its bionic arm is in use
void player_pulse(); extern volatile LONG g_opens;
extern volatile bool g_look_arm;                                 // a new look waits until the bionic arm is put away
extern const char *volatile g_look_note;                        // what went wrong, for the window

// ---- gesture.cpp: the gestures of Metal Gear Online ----
enum { GESTURES_READING, GESTURES_MGO, GESTURES_IH, GESTURES_NO_MGO, GESTURES_UNKNOWN }; // where they come from, or why there are none
void gesture_start(uint64_t (*hash)(const char *)); struct Idle { std::string path; float seconds; bool her; }; const std::vector<Idle> &gesture_idles(); const char *gesture_base(); bool gesture_stands(); /* whether that is Metal Gear Online's */ void gesture_base_off(); // what one does while standing around, and how one stands
// The name of a preset, typed as in Metal Gear Online. While g_typing is 1, what is typed goes there, and 2 until the keys are let go. None of it is for the game
extern volatile LONG g_typing; void name_char(wchar_t c, bool again), name_end(bool keep), name_let_go(bool held); std::string ask_popup(); void ask_answer(bool yes); /* the question whether a preset is to be replaced */ std::string name_popup(), name_word(); // what its box says, or nothing, and the word for the button
int gear_arms(bool there); // whether the weapons are to be seen in the editor, or -1 before there is an avatar. there: its model is on
 int gesture_state();
bool gesture_there(int i); int gesture_count(), gesture_find(const std::string &id); const char *gesture_name(int i), *gesture_id(int i), *gesture_pack_path();
std::string gesture_clip(int i, int part);                       // part: 0 its start, 1 the pose, 2 its end
uint8_t *gesture_more(uint64_t hash, const uint8_t *pack, size_t *size); // malloc'd, or null to leave it as it is
const uint8_t *gesture_pack(uint64_t hash, size_t *size);        // null if this is not the pack they are in
bool gesture_swap(std::vector<uint8_t> &clip, const std::vector<uint8_t> &mtar); // left and right
// ---- blend.cpp: the movement between gestures ----
void blend_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *));
std::vector<uint8_t> blend_clip(const std::vector<std::vector<uint8_t>> &layout); // the animation to mix into
void blend_source(const std::vector<uint8_t> &mtar), blend_prepare(), blend_begin(int g), blend_step(bool started); bool blend_ready(int g), blend_swapped(int g), gesture_dance(int g); uint64_t blend_name();
void blend_input(float x, float y, int first, const int *slots, bool swapped); // the stick, the gesture that was chosen, and the 8 around it, -1 for none
// ---- tone.cpp: the sounds of gestures ----
void tone_set(bool down, float note), tone_off(); // note: in semitones
// ---- pose.cpp: holding a gesture ----
inline DWORD mark(DWORD t) { return t ? t : 1; } // a time to remember, where 0 is for none. Never one that is still to come: it would count as long ago
extern bool g_pose_ok;
typedef void *(*HookBoth)(uint8_t *, int, const void *);
enum : uint64_t { SCOPE_ROWS = 0x9b53d2749eae, SCOPE_ROWS_MINE = 0xc1f4e2b00001 }; void scope_start(uint8_t *base, HookBoth hook), scope_say(bool on, int type, int key); bool scope_live(); bool scope_shown(); // scope.cpp: the row for markers in the Int-Scope
extern volatile bool g_effect_ok;                               // looks can have the effects of their outfit
void effect_start(uint8_t *base, HookBoth hook);
void effect_frame(uint8_t *me);
void pose_start(uint8_t *base, HookBoth hook);
void pose_ask(int g), pose_want(int g, bool first), pose_end(); bool pose_asked(), pose_on(), pose_mixed(), pose_ending(); int pose_first(); // ask: it is about to be played. on: it is held now, until pose_end

// ---- voice.cpp: the voices of Ocelot and Quiet ----
void voice_start(uint64_t (*hash)(const char *)); uint64_t voice_for(uint32_t type); const uint8_t *voice_pack(uint64_t hash, size_t *size);

// ---- radio.cpp: the radio lines of Metal Gear Online, for the avatar ----
void radio_start(uint64_t (*hash)(const char *)), radio_read(); bool radio_ready(), radio_file(uint64_t hash, std::vector<uint8_t> *out); size_t radio_size(); // read: once they are turned on
enum { RADIO_VOICES = 10 }; void radio_who(int type); bool radio_has(int type); int radio_voice(); std::string radio_text_of(int voice, int line, bool loud, bool here); // eight for the avatar, then Snake and Ocelot. who: the type of the character
typedef Settings::Own HerOwn; std::string face_text(const HerOwn &o); void gear_edit_her(bool on); void gear_edit_his(bool on); int gear_edit_other(), gear_edit_hint(); /* what can be pressed on the page that shows: 1 a face at random, 2 undo that, 4 hear the voice, 8 save a preset, 16 see a gesture */ void gear_edit_press(int what); void gear_edit_go(), gear_edit_swap(), gear_edit_shut(bool open), set_body(bool woman); bool gear_edit_swapped(); bool gear_can_edit(), gear_edit_ready(bool *failed); /* 0 not yet, 1 go on, 2 back */ extern volatile bool g_ask_on; bool mgo_there(); extern volatile bool g_edit, g_edit_her, g_edit_here, g_dress, g_dress_still; /* still: with the character that the editor has, which can't fall */ bool gear_dress_can(); void gear_fell(); /* the last one: it shows the avatar in his or her clothes, without the face editor (gear.cpp) */ bool gear_dress_ready(); int gear_edit_to(); /* on the way to the other of its two sides: 1 the clothes, 2 the face */ bool gear_used(), gear_plain(); /* the game's editor for the avatar is open */ bool ping_ok(); void menu_scope(bool on); /* the Int-Scope is up, and markers from it have a line */ std::string radio_event(int line, bool loud), radio_text(int line, bool loud, bool here = false); void radio_first(uint64_t hash); int radio_lang(); // here: in the language of the game
#define RADIO_SENT "cipher_message_sent" /* the event for a sent message */
int game_archives(std::map<uint64_t, bool> &want); // gesture.cpp: which of these files are in the game's archives. How many archives there are, or -1 if one can't be read
uint8_t *mgo_read(uint64_t hash, size_t *size); // gesture.cpp: a file of Metal Gear Online, malloc'd
void world_radio(const std::string &event); bool mgo_pictures(const std::vector<uint64_t> &want, std::map<uint64_t, std::vector<uint8_t>> &got, uint64_t pack);
void game_texts(const uint8_t *pack, size_t size); std::string game_text(uint32_t id); // the texts in the game's pack for its language, with those of mods
std::string radio_event_of(int voice, int line, bool loud); void voice_tune(int pitch); /* for the radio lines */ std::string radio_label(uint32_t id); // a text of Metal Gear Online's menus, in the language of the game
void head_files(uint64_t (*hash)(const char *)), head_start(uint8_t *base, HookBoth hook), head_mode(int mode); bool head_uses(uint64_t hash), head_there(); uint8_t *head_add(const uint8_t *pack, size_t *size); // head.cpp: the title and the buttons of the radio
void menu_start(uint8_t *base), menu_radio(bool on), menu_quiet(); void menu_texts(); bool menu_ok(), menu_open(); // menu.cpp: the game's command menu. radio: its two sides have the radio lines

// ---- chat.cpp: the preset texts of Metal Gear Online ----
enum { CHAT_UP = 1, CHAT_DOWN = 2, CHAT_LEFT = 4, CHAT_RIGHT = 8, CHAT_YES = 16, CHAT_NO = 32, CHAT_MODE = 64, CHAT_WHO = 128, CHAT_LOG = 256 };
extern const float MARK_COLORS[3][3]; void marks_start(uint8_t *base, HookBoth hook), marks_before(), marks_after(int kind); // the look of the markers in the world
struct HintRow { int kind = 0, button = 0, key = 0; std::string text; bool flash = false; }; // kind 0: a button (X, A, B, Y, LT, RT, LB, RB), 1: the left stick. key: the game's number for one, instead. flash: when its text changes
void hint_start(uint8_t *base), hint_layout(const void *layout, uint64_t files), hint_window(const void *like, int a, int b), hint_gone(), hint_say(const std::vector<HintRow> &rows); bool hint_live(); void *button_fonts(); bool button_picture(void *ui, void *icon, int kind, int button, int key), button_kept(void *icon); // hint.cpp: the game's own rows for hints
bool chat_signs(); void chat_ready(uint8_t *base, HookBoth hook), chat_start(uint64_t (*hash)(const char *)), chat_message(std::vector<std::pair<std::string, std::vector<uint8_t>>> &files), chat_window(const void *like, int a, int b), chat_gone(), chat_sound(void *util, void *with), chat_added(int files), chat_ask(), chat_leave(), chat_press(int what);
void chat_said(const std::string &line); /* a radio line, for the log */ bool chat_wants(const char *name), chat_there(), chat_found(), chat_open(); const std::vector<uint8_t> *chat_picture(uint64_t hash);

// ---- overlay.cpp and input.cpp ----
void overlay_start(uint8_t *base);
extern HWND g_game_hwnd;
#define PAD_LT 0x0400 // the triggers, as buttons that XInput has no names for
#define PAD_RT 0x0800
extern volatile bool g_ui_open, g_pad_hold, g_pad_wheel, g_key_wheel; void wheel_mouse(int dx, int dy); extern volatile WORD g_radio_hide; /* the buttons of the radio, that are not for the game */ // g_pad_wheel: the gesture wheel is open, so its buttons are not for the game
void input_install();
void input_ui_opened();
