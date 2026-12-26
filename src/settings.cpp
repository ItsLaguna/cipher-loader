// cipher\settings.ini, plain "key = value" lines.
#include "common.h"
Settings g_set;
static std::mutex s_mtx, s_file; static std::map<std::string, std::string> s_pages; // s_mtx guards s_pages, s_file the file
std::string page_version(const std::string &mod) { std::lock_guard<std::mutex> lk(s_mtx); auto i = s_pages.find(mod); return i == s_pages.end() ? "" : i->second; }
void page_version_set(const std::string &mod, const std::string &v)
{
    { std::lock_guard<std::mutex> lk(s_mtx); auto i = s_pages.find(mod); if (v.empty() ? i == s_pages.end() : i != s_pages.end() && i->second == v) return; if (v.empty()) s_pages.erase(i); else s_pages[mod] = v; }
    settings_save();
}
void settings_load()
{
    FILE *f = _wfopen((g_home + L"\\settings.ini").c_str(), L"rb"); if (!f) return;
    char l[600], k[64], v[160];
    while (fgets(l, sizeof l, f)) {
        if (!strncmp(l, "open:", 5)) { std::string o = l + 5; size_t e = o.rfind(" = "); if (e != std::string::npos) g_set.open[o.substr(0, e)] = atoi(o.c_str() + e + 3) != 0; continue; }
        if (!strncmp(l, "ignore:", 7)) { std::string o = l + 7; while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back(); size_t e = o.rfind(" = "); if (e != std::string::npos) g_set.ignored[o.substr(0, e)] = o.substr(e + 3); continue; }
        if (!strncmp(l, "page:", 5)) { std::string o = l + 5; while (!o.empty() && (o.back() == '\n' || o.back() == '\r')) o.pop_back(); size_t e = o.rfind(" = "); if (e != std::string::npos) s_pages[o.substr(0, e)] = o.substr(e + 3); continue; }
        if (sscanf(l, " %63[a-z_] = %159[^\r\n]", k, v) != 2) continue;
        float fv = (float)atof(v); int iv = atoi(v), a[3] = { 0, 0, 0 }; std::string s = k;
        if (s == "update_check") g_set.update_check = iv != 0; else if (s == "theme") g_set.theme = iv; else if (s == "pad_combo") g_set.pad_combo = iv; else if (s == "pad_back") g_set.pad_back = iv; else if (s == "pad_wheel") g_set.pad_wheel = iv; else if (s == "block_input") g_set.block_input = iv != 0; else if (s == "trace_log") g_set.trace_log = iv != 0; else if (s == "toast_seconds") g_set.toast_seconds = fv;
        else if (s == "radio") { int r = 0, x = 0, side = 0, loud = 0; if (sscanf(v, "%d %d %d %d", &r, &x, &side, &loud) >= 2) g_set.radio = r != 0, g_set.radio_voice = std::max(0, std::min(7, x)), g_set.radio_side = side != 0, g_set.radio_loud = loud != 0; }
        else if (s == "preset_texts") g_set.chat = atoi(v) != 0;
        else if (s == "radio_lines") { int l[8]; if (sscanf(v, "%d %d %d %d %d %d %d %d", l, l + 1, l + 2, l + 3, l + 4, l + 5, l + 6, l + 7) == 8) for (int i = 0; i < 8; i++) g_set.radio_line[i] = std::max(-1, std::min(31, l[i])); }
        else if (s == "ui_scale") g_set.ui_scale = fv; else if (s == "font") g_set.font = iv;
        else if (s == "opacity") g_set.opacity = fv; else if (s == "rounding") g_set.rounding = fv;
        else if (s == "custom_accent") g_set.custom_accent = iv != 0;
        else if (s == "own_colours") { int a[4] = {}; sscanf(v, "%d %d %d %d", &a[0], &a[1], &a[2], &a[3]); for (int i = 0; i < 4; i++) g_set.custom_part[i] = a[i] != 0; }
        else if (s == "tick_colour" || s == "slider_colour" || s == "background_colour" || s == "field_colour") { float *p = g_set.part[s[0] == 't' ? 0 : s[0] == 's' ? 1 : s[0] == 'b' ? 2 : 3]; sscanf(v, "%f %f %f", &p[0], &p[1], &p[2]); }
        else if (s == "accent") sscanf(v, "%f %f %f %f", &g_set.accent[0], &g_set.accent[1], &g_set.accent[2], &g_set.accent[3]);
        else if (s == "toggle_key") g_set.toggle_key = iv; else if (s == "cam_fly") sscanf(v, "%d %d %f %d %d %d", &a[0], &a[1], &g_set.cam_speed, &g_set.cam_key, &g_set.pad_cam, &a[2]), g_set.cam_fly = a[0] != 0, g_set.cam_invert = a[1] != 0, g_set.cam_clean = a[2] != 0; else if (s == "look") sscanf(v, "%d %d %d %d", &g_set.look[0], &g_set.look[1], &g_set.look[2], &g_set.look[3]); else if (s == "look_camo") sscanf(v, "%d %d %d", &g_set.look_camo[0], &g_set.look_camo[1], &g_set.look_camo[2]); else if (s == "live_models") g_set.live_models = iv != 0; else if (s == "live_textures") g_set.live_textures = iv != 0; else if (s == "hide_swaps") g_set.hide_swaps = iv != 0; else if (s == "pad_toggle") g_set.pad_toggle = iv != 0;
        else if (s == "gestures") g_set.gestures = atoi(v) != 0; else if (s == "gesture_neutral") { char w[40] = "-"; sscanf(v, "%39s", w); g_set.neutral = w; } else if (s == "gesture_sound") sscanf(v, "%d %f", &g_set.tone, &g_set.tone_volume);
        else if (s == "gesture_wheel") { char w[8][40] = {}; int n = sscanf(v, "%39s %39s %39s %39s %39s %39s %39s %39s", w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]); for (int i = 0; i < n; i++) g_set.wheel[i] = w[i]; }
        else if (s == "avatar") g_set.avatar = std::max(-1, std::min(4, atoi(v)));
        else if (s == "selected") g_set.selected = std::string(v).substr(0, strspn(v, "0123456789,;-"));
        else if (s == "skull_moves") g_set.skull = atoi(v) != 0; else if (s == "skull_hat") g_set.hat = atoi(v) != 0; else if (s == "look_effects") g_set.look_fx = atoi(v) != 0;
        else if (s == "acc_together") g_set.acc_direct = atoi(v) != 0;
        else if (s == "fov") sscanf(v, "%f %f", &g_set.fov[0], &g_set.fov[1]); else if (s == "camera_distance") sscanf(v, "%f %f", &g_set.cam_far[0], &g_set.cam_far[1]); else if (s == "hide_weapons") { int a = 0, b = 0, c = 1; sscanf(v, "%d %d %d", &a, &b, &c); g_set.hide_back = a != 0; g_set.hide_hip = b != 0; g_set.hide_quick = c != 0; }
        else if (s == "toast") g_set.toast = iv != 0; else if (s == "new_mods_enabled") g_set.new_mods_enabled = iv != 0;
        else if (s == "show_activity") g_set.show_activity = iv != 0;
        else if (s == "feed_height") g_set.feed_height = fv; else if (s == "detail_width") g_set.detail_width = fv;
    }
    fclose(f);
    // Keep values sane if the file was edited by hand.
    for (int i = 0; i < 4; i++) look_check(i, &g_set.look[i], &g_set.look_camo[i]);
    if (!(g_set.ui_scale >= 0.5f && g_set.ui_scale <= 3)) g_set.ui_scale = 1;
    if (!(g_set.opacity >= 0.2f && g_set.opacity <= 1)) g_set.opacity = 0.94f;
    if (!(g_set.rounding >= 0 && g_set.rounding <= 12)) g_set.rounding = 6;
    for (float &d : g_set.fov) if (!(d >= 50 && d <= 120)) d = 0;
    for (float &d : g_set.cam_far) if (!(d >= .5f && d <= 3)) d = 1;
    if (g_set.font < 0 || g_set.font > 2) g_set.font = 0;
    if (g_set.theme < 0 || g_set.theme > 2) g_set.theme = 0;
    if (!(g_set.toast_seconds >= 2 && g_set.toast_seconds <= 20)) g_set.toast_seconds = 8;
    if (g_set.pad_combo <= 0 || g_set.pad_combo > 0xffff) g_set.pad_combo = 0x30;
    if (g_set.pad_back <= 0 || g_set.pad_back > 0xffff) g_set.pad_back = 0xc0;
    if (g_set.pad_wheel <= 0 || g_set.pad_wheel > 0xffff) g_set.pad_wheel = 0x8040;
    if (g_set.tone < 0 || g_set.tone > 3) g_set.tone = 1;
    if (!(g_set.tone_volume >= 0 && g_set.tone_volume <= 1)) g_set.tone_volume = .5f;
    if (!(g_set.cam_speed >= .5f && g_set.cam_speed <= 100)) g_set.cam_speed = 6;
    if (g_set.pad_cam <= 0 || g_set.pad_cam > 0xffff) g_set.pad_cam = 0x8080;
    if (g_set.cam_key <= 0 || g_set.cam_key > 0xfe) g_set.cam_key = VK_F8;
    if (g_set.toggle_key <= 0 || g_set.toggle_key > 0xfe) g_set.toggle_key = VK_F9;
    if (!(g_set.feed_height >= 40 && g_set.feed_height <= 2000)) g_set.feed_height = 130;
    if (!(g_set.detail_width >= 200 && g_set.detail_width <= 4000)) g_set.detail_width = 340;
    for (float &c : g_set.accent) if (!(c >= 0 && c <= 1)) c = 1;
    for (auto &p : g_set.part) for (float &c : p) if (!(c >= 0 && c <= 1)) c = 0;
}
void settings_save()
{
    std::lock_guard<std::mutex> one(s_file);
    FILE *f = _wfopen((g_home + L"\\settings.ini").c_str(), L"wb"); if (!f) return;
    fprintf(f, "ui_scale = %g\nfont = %d\nopacity = %g\nrounding = %g\ncustom_accent = %d\naccent = %g %g %g %g\ntoggle_key = %d\npad_toggle = %d\nlive_textures = %d\nhide_swaps = %d\ntoast = %d\nnew_mods_enabled = %d\nshow_activity = %d\nfeed_height = %g\ndetail_width = %g\n",
        g_set.ui_scale, g_set.font, g_set.opacity, g_set.rounding, g_set.custom_accent, g_set.accent[0], g_set.accent[1], g_set.accent[2], g_set.accent[3],
        g_set.toggle_key, g_set.pad_toggle, g_set.live_textures, g_set.hide_swaps, g_set.toast, g_set.new_mods_enabled, g_set.show_activity, g_set.feed_height, g_set.detail_width);
    fprintf(f, "theme = %d\npad_combo = %d\npad_back = %d\npad_wheel = %d\nblock_input = %d\ntrace_log = %d\ntoast_seconds = %g\n", g_set.theme, g_set.pad_combo, g_set.pad_back, g_set.pad_wheel, g_set.block_input, g_set.trace_log, g_set.toast_seconds);
    fprintf(f, "look_effects = %d\ngesture_neutral = %s\n", g_set.look_fx, g_set.neutral.empty() ? "-" : g_set.neutral.c_str());
    fprintf(f, "preset_texts = %d\n", g_set.chat); fprintf(f, "radio = %d %d %d %d\nradio_lines =", g_set.radio, g_set.radio_voice, g_set.radio_side, g_set.radio_loud); for (int l : g_set.radio_line) fprintf(f, " %d", l); fprintf(f, "\n");
    fprintf(f, "gesture_sound = %d %g\n", g_set.tone, g_set.tone_volume);
    fprintf(f, "cam_fly = %d %d %g %d %d %d\n", g_set.cam_fly, g_set.cam_invert, g_set.cam_speed, g_set.cam_key, g_set.pad_cam, g_set.cam_clean);
    fprintf(f, "update_check = %d\nlive_models = %d\n", g_set.update_check, g_set.live_models);
    fprintf(f, "own_colours = %d %d %d %d\n", g_set.custom_part[0], g_set.custom_part[1], g_set.custom_part[2], g_set.custom_part[3]);
    static const char *const part[4] = { "tick", "slider", "background", "field" }; for (int i = 0; i < 4; i++) fprintf(f, "%s_colour = %g %g %g\n", part[i], g_set.part[i][0], g_set.part[i][1], g_set.part[i][2]);
    fprintf(f, "camera_distance = %g %g\n", g_set.cam_far[0], g_set.cam_far[1]);
    if (!g_set.selected.empty()) fprintf(f, "selected = %s\n", g_set.selected.c_str());
    fprintf(f, "avatar = %d\nacc_together = %d\ngestures = %d\ngesture_wheel =", g_set.avatar, g_set.acc_direct, g_set.gestures); for (auto &w : g_set.wheel) fprintf(f, " %s", w.empty() ? "-" : w.c_str()); fprintf(f, "\n"); fprintf(f, "fov = %g %g\nhide_weapons = %d %d %d\n", g_set.fov[0], g_set.fov[1], g_set.hide_back, g_set.hide_hip, g_set.hide_quick);
    fprintf(f, "look = %d %d %d %d\nskull_moves = %d\nskull_hat = %d\nlook_camo = %d %d %d\n", g_set.look[0], g_set.look[1], g_set.look[2], g_set.look[3], g_set.skull, g_set.hat, g_set.look_camo[0], g_set.look_camo[1], g_set.look_camo[2]);
    for (auto &o : g_set.ignored) fprintf(f, "ignore:%s = %s\n", o.first.c_str(), o.second.c_str());
    { std::lock_guard<std::mutex> lk(s_mtx); for (auto &o : s_pages) fprintf(f, "page:%s = %s\n", o.first.c_str(), o.second.c_str()); }
    for (auto &o : g_set.open) fprintf(f, "open:%s = %d\n", o.first.c_str(), o.second);
    fclose(f);
}
