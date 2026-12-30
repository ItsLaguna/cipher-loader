// cipher\settings.ini, plain "key = value" lines.
#include "common.h"
#include <sstream>
Settings g_set;
static std::mutex s_mtx, s_file; static std::map<std::string, std::string> s_pages; // s_mtx guards s_pages, s_file the file
static const int PICK_MOST[AVATAR_PICKS] = { 4, 4, 15, 15, 10, 5, 2, 30, 3 }; // the last choice of each detail of the face
std::string page_version(const std::string &mod) { std::lock_guard<std::mutex> lk(s_mtx); auto i = s_pages.find(mod); return i == s_pages.end() ? "" : i->second; }
void page_version_set(const std::string &mod, const std::string &v)
{
    { std::lock_guard<std::mutex> lk(s_mtx); auto i = s_pages.find(mod); if (v.empty() ? i == s_pages.end() : i != s_pages.end() && i->second == v) return; if (v.empty()) s_pages.erase(i); else s_pages[mod] = v; }
    settings_save();
}
std::string face_text(const HerOwn &o) { std::string t; if (o.there) for (int i = 0; i < 77; i++) t += (i ? "," : "") + std::to_string(o.b[i]); return t; }
static HerOwn face_of(const char *t) { HerOwn o; for (int i = 0; i < 77; i++) { char *z; const long n = strtol(t, &z, 10); if (z == t || n < 0 || n > 255 || (i > 16 && n > 10)) return {}; o.b[i] = (uint8_t)n; t = z + (*z == ','); } o.there = true; return o; }
// One line each: body, place, face, hair, voice, the details, the 60 sliders, then what is worn with its two colours
static void preset_read(const char *l)
{
    std::istringstream in(l); int b = -1, i = -1, n = 0; Settings::Preset p; if (!(in >> b >> i >> p.face >> p.hair >> p.voice) || b < 0 || b > 1 || i < 0 || i > 3) return;
    p.face = std::max(0, std::min(HER_FACES + !b, p.face)); p.hair = std::max(0, std::min(4, p.hair)); p.voice = std::max(-1, std::min(7, p.voice));
    for (int k = 0; k < AVATAR_PICKS; k++) { if (!(in >> n)) return; p.pick[k] = std::max(-1, std::min(PICK_MOST[k], n)); } for (int k = 0; k < 60; k++) { if (!(in >> n)) return; p.slide.v[k] = (int8_t)std::max(-1, std::min(10, n)); }
    for (int k = 0; k < GEAR_SLOTS; k++) for (std::string *t : { &p.gear[k], &p.colour[k][0], &p.colour[k][1] }) { if (!(in >> *t) || t->size() > 23) return; if (*t == "-") t->clear(); } std::string own; if (in >> own) p.own = face_of(own.c_str()); if (p.face == HER_FACES + !b && !p.own.there) p.face = 0; p.used = true; p.pitch = g_set.preset[b][i].pitch; /* it has a line of its own, before this one */ g_set.preset[b][i] = p;
}
void preset_take(int i)
{
    const bool b = g_set.woman; Settings::Preset p; p.used = true; p.face = b ? g_set.her_face : g_set.man_face; p.hair = g_set.her_hair; p.voice = g_set.avatar_voice; p.pitch = g_set.voice_pitch; memcpy(p.pick, g_set.avatar_pick[b], sizeof p.pick); p.slide = g_set.avatar_slide[b]; if (p.face == HER_FACES + !b) p.own = b ? g_set.her_own : g_set.man_own;
    for (int k = 0; k < GEAR_SLOTS; k++) { p.gear[k] = g_set.gear[k]; for (int c = 0; c < 2; c++) { const auto f = g_set.gear_colour[c].find(p.gear[k]); if (f != g_set.gear_colour[c].end()) p.colour[k][c] = f->second; } } p.label = g_set.preset[b][i].label; g_set.preset[b][i] = p;
}
void preset_wear(int i)
{
    const bool b = g_set.woman; const Settings::Preset &p = g_set.preset[b][i]; if (!p.used) return; (b ? g_set.her_face : g_set.man_face) = p.face; if (b) g_set.her_hair = p.hair; if (p.face == HER_FACES + !b && p.own.there) (b ? g_set.her_own : g_set.man_own) = p.own; if (p.voice >= 0) g_set.avatar_voice = g_set.radio_voice = p.voice; else g_set.avatar_voice = -1; g_set.voice_pitch = p.pitch;
    memcpy(g_set.avatar_pick[b], p.pick, sizeof p.pick); g_set.avatar_slide[b] = p.slide;
    for (int k = 0; k < GEAR_SLOTS; k++) { g_set.gear[k] = p.gear[k]; if (!p.gear[k].empty()) for (int c = 0; c < 2; c++) if (p.colour[k][c].empty()) g_set.gear_colour[c].erase(p.gear[k]); else g_set.gear_colour[c][p.gear[k]] = p.colour[k][c]; }
}
void settings_load()
{
    { const std::wstring back = g_home + L"\\settings_restored.ini", now = g_home + L"\\settings.ini"; if (GetFileAttributesW(back.c_str()) != INVALID_FILE_ATTRIBUTES) { CopyFileW(now.c_str(), (g_home + L"\\settings_before_reset.ini").c_str(), FALSE); if (MoveFileExW(back.c_str(), now.c_str(), MOVEFILE_REPLACE_EXISTING)) put("settings: those of a backup are used from now on"); } }
    FILE *f = _wfopen((g_home + L"\\settings.ini").c_str(), L"rb"); if (!f) return;
    static char l[2400], v[2300]; char k[64]; bool voiced = false;
    while (fgets(l, sizeof l, f)) {
        if (!strncmp(l, "open:", 5)) { std::string o = l + 5; size_t e = o.rfind(" = "); if (e != std::string::npos) g_set.open[o.substr(0, e)] = atoi(o.c_str() + e + 3) != 0; continue; }
        if (!strncmp(l, "ignore:", 7)) { std::string o = l + 7; while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back(); size_t e = o.rfind(" = "); if (e != std::string::npos) g_set.ignored[o.substr(0, e)] = o.substr(e + 3); continue; }
        if (!strncmp(l, "preset:", 7)) { preset_read(l + 7); continue; }
        if (!strncmp(l, "preset_name:", 12)) { int b = -1, i = -1, n = 0; if (sscanf(l + 12, "%d %d %n", &b, &i, &n) >= 2 && n && b >= 0 && b < 2 && i >= 0 && i < 4) { std::string o = l + 12 + n; while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back(); if (o.size() <= 100) g_set.preset[b][i].label = o; } continue; }
        if (!strncmp(l, "page:", 5)) { std::string o = l + 5; while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back(); size_t e = o.rfind(" = "); if (e != std::string::npos) s_pages[o.substr(0, e)] = o.substr(e + 3); continue; }
        if (sscanf(l, " %63[a-z_] = %2299[^\r\n]", k, v) != 2) continue;
        float fv = (float)atof(v); int iv = atoi(v), a[3] = { 0, 0, 0 }; std::string s = k;
        if (s == "update_check") g_set.update_check = iv != 0; else if (s == "theme") g_set.theme = iv; else if (s == "pad_combo") g_set.pad_combo = iv; else if (s == "pad_back") g_set.pad_back = iv; else if (s == "pad_wheel") g_set.pad_wheel = iv; else if (s == "block_input") g_set.block_input = iv != 0; else if (s == "trace_log") g_set.trace_log = iv != 0; else if (s == "toast_seconds") g_set.toast_seconds = fv;
        else if (s == "radio") { int r = 0, x = 0, side = 0, loud = 0; if (sscanf(v, "%d %d %d %d", &r, &x, &side, &loud) >= 2) g_set.radio = r != 0, g_set.radio_voice = std::max(0, std::min(7, x)), g_set.radio_side = side != 0, g_set.radio_loud = loud != 0; }
        else if (s == "preset_texts") g_set.chat = atoi(v) != 0;
        else if (s == "ping_look") g_set.ping_look = atoi(v) != 0;
        else if (s == "ping") { int l[5]; if (sscanf(v, "%d %d %d %d %d", l, l + 1, l + 2, l + 3, l + 4) == 5) { g_set.ping = l[0] != 0; g_set.ping_type = std::max(0, std::min(3, l[1])); for (int i = 0; i < 3; i++) g_set.ping_line[i] = std::max(-1, std::min(31, l[i + 2])); } } else if (s == "radio_lines") { int l[8]; if (sscanf(v, "%d %d %d %d %d %d %d %d", l, l + 1, l + 2, l + 3, l + 4, l + 5, l + 6, l + 7) == 8) for (int i = 0; i < 8; i++) g_set.radio_line[i] = std::max(-1, std::min(31, l[i])); }
        else if (s == "ui_scale") g_set.ui_scale = fv; else if (s == "font") g_set.font = iv; else if (s == "font_file") { g_set.font_file = v; while (!g_set.font_file.empty() && g_set.font_file.back() == ' ') g_set.font_file.pop_back(); } else if (s == "last_wins") g_set.last_wins = iv != 0;
        else if (s == "opacity") g_set.opacity = fv; else if (s == "rounding") g_set.rounding = fv;
        else if (s == "custom_accent") g_set.custom_accent = iv != 0;
        else if (s == "own_colours") { int a[4] = {}; sscanf(v, "%d %d %d %d", &a[0], &a[1], &a[2], &a[3]); for (int i = 0; i < 4; i++) g_set.custom_part[i] = a[i] != 0; }
        else if (s == "tick_colour" || s == "slider_colour" || s == "background_colour" || s == "field_colour") { float *p = g_set.part[s[0] == 't' ? 0 : s[0] == 's' ? 1 : s[0] == 'b' ? 2 : 3]; sscanf(v, "%f %f %f", &p[0], &p[1], &p[2]); }
        else if (s == "accent") sscanf(v, "%f %f %f %f", &g_set.accent[0], &g_set.accent[1], &g_set.accent[2], &g_set.accent[3]);
        else if (s == "toggle_key") g_set.toggle_key = iv; else if (s == "ping_key") g_set.ping_key = iv; else if (s == "gesture_key") g_set.gesture_key = iv; else if (s == "gesture_wheel_shown") g_set.wheel_shown = iv != 0; else if (s == "pad_icons") g_set.pad_icons = std::max(0, std::min(2, iv)); else if (s == "cam_fly") sscanf(v, "%d %d %f %d %d %d", &a[0], &a[1], &g_set.cam_speed, &g_set.cam_key, &g_set.pad_cam, &a[2]), g_set.cam_fly = a[0] != 0, g_set.cam_invert = a[1] != 0, g_set.cam_clean = a[2] != 0; else if (s == "look") sscanf(v, "%d %d %d %d", &g_set.look[0], &g_set.look[1], &g_set.look[2], &g_set.look[3]); else if (s == "look_camo") sscanf(v, "%d %d %d", &g_set.look_camo[0], &g_set.look_camo[1], &g_set.look_camo[2]); else if (s == "live_models") g_set.live_models = iv != 0; else if (s == "live_textures") g_set.live_textures = iv != 0; else if (s == "hide_swaps") g_set.hide_swaps = iv != 0; else if (s == "pad_toggle") g_set.pad_toggle = iv != 0;
        else if (s == "gestures") g_set.gestures = atoi(v) != 0; else if (s == "gesture_neutral") { char w[40] = "-"; sscanf(v, "%39s", w); g_set.neutral = w; } else if (s == "gesture_sound") sscanf(v, "%d %f", &g_set.tone, &g_set.tone_volume);
        else if (s == "gesture_wheel") { char w[8][40] = {}; int n = sscanf(v, "%39s %39s %39s %39s %39s %39s %39s %39s", w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]); for (int i = 0; i < n; i++) g_set.wheel[i] = w[i]; }
        else if (s == "customize") g_set.customize = atoi(v) != 0;
        else if (s == "no_gear") g_set.no_gear = atoi(v) != 0;
        else if (s == "avatar") g_set.avatar = std::max(-1, std::min(4, atoi(v)));
        else if (s == "selected") g_set.selected = std::string(v).substr(0, strspn(v, "0123456789,;-"));
        else if (s == "skull_moves") g_set.skull = atoi(v) != 0; else if (s == "skull_hat") g_set.hat = atoi(v) != 0; else if (s == "look_effects") g_set.look_fx = atoi(v) != 0;
        else if (s == "gear_colour") { char w[3][24] = {}; if (sscanf(v, "%23s %23s %23s", w[0], w[1], w[2]) == 3) for (int i = 0; i < 2; i++) if (strcmp(w[i + 1], "-")) g_set.gear_colour[i][w[0]] = w[i + 1]; }
        else if (s == "fit_him" || s == "fit_her") { Settings::Fit f; std::istringstream in(v); bool ok = !!(in >> f.voice >> f.pitch); for (int i = 0; i < GEAR_SLOTS && ok; i++) for (std::string *t : { &f.gear[i], &f.colour[i][0], &f.colour[i][1] }) { if (!(in >> *t) || t->size() > 23) { ok = false; break; } if (*t == "-") t->clear(); } f.voice = std::max(-1, std::min(7, f.voice)); f.pitch = std::max(-4, std::min(4, f.pitch)); if (ok) f.there = true, g_set.fit[s == "fit_her"] = f; }
        else if (s == "avatar_skin") g_set.skin = std::max(0, std::min(4, atoi(v)));
        else if (s == "avatar_woman") { int a = 0, b = 0, c = 0; sscanf(v, "%d %d %d", &a, &b, &c); g_set.woman = a != 0; g_set.her_face = std::max(0, std::min(HER_FACES, b)); g_set.her_hair = std::max(0, std::min(4, c)); }
        else if (s == "avatar_gear") { char w[GEAR_SLOTS][24] = {}; int n = sscanf(v, "%23s %23s %23s %23s", w[0], w[1], w[2], w[3]); for (int i = 0; i < n; i++) g_set.gear[i] = strcmp(w[i], "-") ? w[i] : ""; }
        else if (s == "horn_small") g_set.horn_small = atoi(v) != 0;
        else if (s == "acc_together") g_set.acc_direct = atoi(v) != 0;
        else if (s == "fov") sscanf(v, "%f %f", &g_set.fov[0], &g_set.fov[1]); else if (s == "camera_distance") sscanf(v, "%f %f", &g_set.cam_far[0], &g_set.cam_far[1]); else if (s == "hide_weapons") { int a = 0, b = 0, c = 1; sscanf(v, "%d %d %d", &a, &b, &c); g_set.hide_back = a != 0; g_set.hide_hip = b != 0; g_set.hide_quick = c != 0; }
        else if (s == "toast") g_set.toast = iv != 0; else if (s == "new_mods_enabled") g_set.new_mods_enabled = iv != 0;
        else if (s == "avatar_slides") { char *q = v; for (;;) { char *z; long n[3]; int k = 0; for (; k < 3; k++) { n[k] = strtol(q, &z, 10); if (z == q) break; q = z; } if (k < 3) break; if (n[0] >= 0 && n[0] < 2 && n[1] >= 0 && n[1] < 60 && n[2] >= 0 && n[2] <= 10) g_set.avatar_slide[n[0]].v[n[1]] = (int8_t)n[2]; } }
        else if (s == "her_own_face") g_set.her_own = face_of(v); else if (s == "his_own_face") g_set.man_own = face_of(v);
        else if (s == "avatar_look") { char *q = v; g_set.man_face = std::max(0, std::min(HER_FACES + 1, (int)strtol(q, &q, 10))); for (auto &b : g_set.avatar_pick) for (int i = 0; i < AVATAR_PICKS; i++) { char *z; const long n = strtol(q, &z, 10); if (z == q) break; q = z; b[i] = (int)std::max(-1l, std::min((long)PICK_MOST[i], n)); } }
        else if (s == "avatar_voice") g_set.avatar_voice = std::max(-1, std::min(7, iv)), voiced = true; else if (s == "voice_pitch") { int v[9] = {}; sscanf(l, "voice_pitch = %d %d %d %d %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6, v + 7, v + 8); for (int &x : v) x = std::max(-4, std::min(4, x)); g_set.voice_pitch = v[0]; for (int i = 0; i < 8; i++) g_set.preset[i / 4][i % 4].pitch = v[1 + i]; } else if (s == "free_gear") g_set.free_gear = iv != 0; else if (s == "free_told") g_set.free_told = iv != 0; else if (s == "more_physics") g_set.more_physics = iv != 0; else if (s == "file_names") g_set.file_names = iv != 0; else if (s == "lock_window") g_set.lock_window = iv != 0;
        else if (s == "show_activity") g_set.show_activity = iv != 0;
        else if (s == "feed_height") g_set.feed_height = fv; else if (s == "detail_width") g_set.detail_width = fv;
    }
    if (!voiced && g_set.woman) g_set.avatar_voice = g_set.radio_voice; // from before there was a choice
    fclose(f);
    // Keep values sane if the file was edited by hand.
    for (int i = 0; i < 4; i++) look_check(i, &g_set.look[i], &g_set.look_camo[i]);
    if (!(g_set.ui_scale >= 0.5f && g_set.ui_scale <= 3)) g_set.ui_scale = 1;
    if (!(g_set.opacity >= 0.2f && g_set.opacity <= 1)) g_set.opacity = 0.94f;
    if (!(g_set.rounding >= 0 && g_set.rounding <= 12)) g_set.rounding = 6;
    for (float &d : g_set.fov) if (!(d >= 50 && d <= 120)) d = 0;
    for (float &d : g_set.cam_far) if (!(d >= .5f && d <= 3)) d = 1;
    if (g_set.font < 0 || g_set.font > 3) g_set.font = 0;
    if (g_set.theme < 0 || g_set.theme > 2) g_set.theme = 0;
    if (!(g_set.toast_seconds >= 2 && g_set.toast_seconds <= 20)) g_set.toast_seconds = 8;
    if (g_set.pad_combo <= 0 || g_set.pad_combo > 0xffff) g_set.pad_combo = 0x30;
    if (g_set.pad_back <= 0 || g_set.pad_back > 0xffff) g_set.pad_back = 0xc0;
    if (g_set.pad_wheel <= 0 || g_set.pad_wheel > 0xffff) g_set.pad_wheel = 0x8040;
    if (g_set.tone < 0 || g_set.tone > 4) g_set.tone = 1;
    if (!(g_set.tone_volume >= 0 && g_set.tone_volume <= 1)) g_set.tone_volume = .5f;
    if (!(g_set.cam_speed >= .5f && g_set.cam_speed <= 100)) g_set.cam_speed = 6;
    if (g_set.pad_cam <= 0 || g_set.pad_cam > 0xffff) g_set.pad_cam = 0x8080;
    if (g_set.cam_key <= 0 || g_set.cam_key > 0xfe) g_set.cam_key = VK_F8;
    if (g_set.gesture_key <= 0 || g_set.gesture_key > 0xfe) g_set.gesture_key = VK_MENU;
    if (g_set.toggle_key <= 0 || g_set.toggle_key > 0xfe) g_set.toggle_key = VK_F9;
    if (g_set.ping_key <= 0 || g_set.ping_key > 0xfe) g_set.ping_key = 'B';
    if (g_set.her_face == HER_FACES && !g_set.her_own.there) g_set.her_face = 0; if (g_set.man_face > HER_FACES && !g_set.man_own.there) g_set.man_face = 0;
    if (!(g_set.feed_height >= 40 && g_set.feed_height <= 2000)) g_set.feed_height = 130;
    if (!(g_set.detail_width >= 200 && g_set.detail_width <= 4000)) g_set.detail_width = 340;
    for (float &c : g_set.accent) if (!(c >= 0 && c <= 1)) c = 1;
    for (auto &p : g_set.part) for (float &c : p) if (!(c >= 0 && c <= 1)) c = 0;
}
void settings_keep() { std::lock_guard<std::mutex> one(s_file); CopyFileW((g_home + L"\\settings.ini").c_str(), (g_home + L"\\settings_before_reset.ini").c_str(), FALSE); }
void settings_save()
{
    std::lock_guard<std::mutex> one(s_file);
    FILE *f = _wfopen((g_home + L"\\settings.ini").c_str(), L"wb"); if (!f) return;
    fprintf(f, "ui_scale = %g\nfont = %d\nopacity = %g\nrounding = %g\ncustom_accent = %d\naccent = %g %g %g %g\ntoggle_key = %d\npad_toggle = %d\nlive_textures = %d\nhide_swaps = %d\ntoast = %d\nnew_mods_enabled = %d\nshow_activity = %d\nfeed_height = %g\ndetail_width = %g\n",
        g_set.ui_scale, g_set.font, g_set.opacity, g_set.rounding, g_set.custom_accent, g_set.accent[0], g_set.accent[1], g_set.accent[2], g_set.accent[3],
        g_set.toggle_key, g_set.pad_toggle, g_set.live_textures, g_set.hide_swaps, g_set.toast, g_set.new_mods_enabled, g_set.show_activity, g_set.feed_height, g_set.detail_width);
    fprintf(f, "theme = %d\npad_combo = %d\npad_back = %d\npad_wheel = %d\nblock_input = %d\ntrace_log = %d\ntoast_seconds = %g\n", g_set.theme, g_set.pad_combo, g_set.pad_back, g_set.pad_wheel, g_set.block_input, g_set.trace_log, g_set.toast_seconds);
    fprintf(f, "horn_small = %d\n", g_set.horn_small);
    { std::set<std::string> all; for (auto &m : g_set.gear_colour) for (auto &c : m) all.insert(c.first); for (auto &p : all) { const char *c[2]; for (int i = 0; i < 2; i++) { const auto k = g_set.gear_colour[i].find(p); c[i] = k == g_set.gear_colour[i].end() ? "-" : k->second.c_str(); } fprintf(f, "gear_colour = %s %s %s\n", p.c_str(), c[0], c[1]); } }
    for (int b = 0; b < 2; b++) if (const auto &o = g_set.fit[b]; o.there) { fprintf(f, "%s = %d %d", b ? "fit_her" : "fit_him", o.voice, o.pitch); for (int k = 0; k < GEAR_SLOTS; k++) for (const std::string *t : { &o.gear[k], &o.colour[k][0], &o.colour[k][1] }) fprintf(f, " %s", t->empty() ? "-" : t->c_str()); fprintf(f, "\n"); }
    fprintf(f, "last_wins = %d\nfont_file = %s\n", g_set.last_wins, g_set.font_file.c_str()); fprintf(f, "file_names = %d\nlock_window = %d\nfree_gear = %d\nfree_told = %d\ncustomize = %d\nno_gear = %d\n", g_set.file_names, g_set.lock_window, g_set.free_gear, g_set.free_told, g_set.customize, g_set.no_gear); fprintf(f, "avatar_look = %d", g_set.man_face); for (auto &b : g_set.avatar_pick) for (int x : b) fprintf(f, " %d", x); fprintf(f, "\navatar_slides ="); for (int b = 0; b < 2; b++) for (int i = 0; i < 60; i++) if (g_set.avatar_slide[b].v[i] >= 0) fprintf(f, " %d %d %d", b, i, g_set.avatar_slide[b].v[i]); fprintf(f, "\navatar_voice = %d\n", g_set.avatar_voice); fprintf(f, "voice_pitch = %d", g_set.voice_pitch); for (auto &b : g_set.preset) for (auto &p : b) fprintf(f, " %d", p.pitch); fprintf(f, "\n"); fprintf(f, "avatar_skin = %d\nmore_physics = %d\n", g_set.skin, g_set.more_physics); fprintf(f, "avatar_woman = %d %d %d\n", g_set.woman, g_set.her_face, g_set.her_hair); fprintf(f, "avatar_gear ="); for (auto &g : g_set.gear) fprintf(f, " %s", g.empty() ? "-" : g.c_str()); fprintf(f, "\n");
    if (g_set.her_own.there) fprintf(f, "her_own_face = %s\n", face_text(g_set.her_own).c_str()); if (g_set.man_own.there) fprintf(f, "his_own_face = %s\n", face_text(g_set.man_own).c_str());
    fprintf(f, "gesture_key = %d\ngesture_wheel_shown = %d\n", g_set.gesture_key, g_set.wheel_shown); fprintf(f, "look_effects = %d\ngesture_neutral = %s\n", g_set.look_fx, g_set.neutral.empty() ? "-" : g_set.neutral.c_str());
    fprintf(f, "ping_key = %d\npad_icons = %d\nping_look = %d\n", g_set.ping_key, g_set.pad_icons, g_set.ping_look); fprintf(f, "preset_texts = %d\nping = %d %d %d %d %d\n", g_set.chat, g_set.ping, g_set.ping_type, g_set.ping_line[0], g_set.ping_line[1], g_set.ping_line[2]); fprintf(f, "radio = %d %d %d %d\nradio_lines =", g_set.radio, g_set.radio_voice, g_set.radio_side, g_set.radio_loud); for (int l : g_set.radio_line) fprintf(f, " %d", l); fprintf(f, "\n");
    fprintf(f, "gesture_sound = %d %g\n", g_set.tone, g_set.tone_volume);
    fprintf(f, "cam_fly = %d %d %g %d %d %d\n", g_set.cam_fly, g_set.cam_invert, g_set.cam_speed, g_set.cam_key, g_set.pad_cam, g_set.cam_clean);
    fprintf(f, "update_check = %d\nlive_models = %d\n", g_set.update_check, g_set.live_models);
    fprintf(f, "own_colours = %d %d %d %d\n", g_set.custom_part[0], g_set.custom_part[1], g_set.custom_part[2], g_set.custom_part[3]);
    static const char *const part[4] = { "tick", "slider", "background", "field" }; for (int i = 0; i < 4; i++) fprintf(f, "%s_colour = %g %g %g\n", part[i], g_set.part[i][0], g_set.part[i][1], g_set.part[i][2]);
    fprintf(f, "camera_distance = %g %g\n", g_set.cam_far[0], g_set.cam_far[1]);
    if (!g_set.selected.empty()) fprintf(f, "selected = %s\n", g_set.selected.c_str());
    fprintf(f, "avatar = %d\nacc_together = %d\ngestures = %d\ngesture_wheel =", g_set.avatar, g_set.acc_direct, g_set.gestures); for (auto &w : g_set.wheel) fprintf(f, " %s", w.empty() ? "-" : w.c_str()); fprintf(f, "\n"); fprintf(f, "fov = %g %g\nhide_weapons = %d %d %d\n", g_set.fov[0], g_set.fov[1], g_set.hide_back, g_set.hide_hip, g_set.hide_quick);
    fprintf(f, "look = %d %d %d %d\nskull_moves = %d\nskull_hat = %d\nlook_camo = %d %d %d\n", g_set.look[0], g_set.look[1], g_set.look[2], g_set.look[3], g_set.skull, g_set.hat, g_set.look_camo[0], g_set.look_camo[1], g_set.look_camo[2]);
    for (int b = 0; b < 2; b++) for (int i = 0; i < 4; i++) if (const auto &p = g_set.preset[b][i]; p.used) { fprintf(f, "preset:%d %d %d %d %d", b, i, p.face, p.hair, p.voice); for (int x : p.pick) fprintf(f, " %d", x); for (int x : p.slide.v) fprintf(f, " %d", x); for (int k = 0; k < GEAR_SLOTS; k++) for (auto *t : { &p.gear[k], &p.colour[k][0], &p.colour[k][1] }) fprintf(f, " %s", t->empty() ? "-" : t->c_str()); if (p.own.there) fprintf(f, " %s", face_text(p.own).c_str()); fprintf(f, "\n"); if (!p.label.empty()) fprintf(f, "preset_name:%d %d %s\n", b, i, p.label.c_str()); }
    for (auto &o : g_set.ignored) fprintf(f, "ignore:%s = %s\n", o.first.c_str(), o.second.c_str());
    { std::lock_guard<std::mutex> lk(s_mtx); for (auto &o : s_pages) fprintf(f, "page:%s = %s\n", o.first.c_str(), o.second.c_str()); }
    for (auto &o : g_set.open) fprintf(f, "open:%s = %d\n", o.first.c_str(), o.second);
    fclose(f);
}
