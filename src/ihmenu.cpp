// Infinite Heaven's menu. Its scripts run inside the game, so the two talk through two small files: Cipher
// asks in ih_ask.txt, and the add-on that gamedir.cpp puts in (CipherLive.lua) answers in ih_say.txt. One
// question at a time, and only while the tab is shown. What an option is, may be set to and does is all
// up to Infinite Heaven, so the menus of its add-ons show up too.
#include "common.h"
#include <map>
#include <algorithm>
#include <math.h>
static std::mutex s_mtx; static std::shared_ptr<const IhState> s_state = std::make_shared<IhState>();
static std::vector<std::string> s_menus, s_todo; static volatile DWORD s_shown; static bool s_running;
static std::map<std::string, std::pair<double, unsigned>> s_pending; // option: value, and the question it was in (0: not asked yet)

static std::vector<std::string> split(const std::string &s, char c) { std::vector<std::string> v; size_t p = 0; for (;;) { size_t e = s.find(c, p); v.push_back(s.substr(p, e == std::string::npos ? e : e - p)); if (e == std::string::npos) return v; p = e + 1; } }
static std::string plain(const std::string &s) // undoes clean() of the add-on
{
    std::string o; for (size_t i = 0; i < s.size(); i++) if (s[i] == '\\' && i + 1 < s.size()) { o += s[++i] == 'n' ? '\n' : s[i]; } else o += s[i];
    size_t e = o.find_last_not_of(" \n"); o.erase(e == std::string::npos ? 0 : e + 1); return o;
}
static double number(const std::string &s) { double v = strtod(s.c_str(), nullptr); return v == v && fabs(v) < 1e15 ? v : 0; }
static bool read_all(const std::wstring &p, std::string &out)
{
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0); if (h == INVALID_HANDLE_VALUE) return false;
    DWORD n = GetFileSize(h, 0), got = 0; if (n > 8u << 20) n = 0; out.resize(n); bool ok = n && ReadFile(h, &out[0], n, &got, 0) && got == n; CloseHandle(h); if (!ok) return false;
    out.erase(std::remove(out.begin(), out.end(), '\r'), out.end()); return out.size() > 3 && !out.compare(out.size() - 3, 3, "\n.\n"); // the end is there
}
static bool answer(const std::string &t, unsigned asked, bool tree) // true: it was the answer to this question
{
    auto lines = split(t, '\n'); size_t sp = lines[0].find(' '); if (sp == std::string::npos || strtoul(lines[0].c_str(), nullptr, 10) != asked) return false;
    std::string top = lines[0].substr(sp + 1); std::lock_guard<std::mutex> lk(s_mtx); auto st = std::make_shared<IhState>(*s_state); st->error.clear();
    if (top[0] == '-') { st->why = top.substr(1); st->top.clear(); st->menus.clear(); st->all = false; } else { st->why.clear(); if (st->top != top) { st->top = top; st->menus.clear(); st->all = false; st->ops.clear(); st->ops_now = 0; } if (tree) st->all = true; } // on a mission there are other menus
    IhMenu *m = nullptr;
    for (auto &l : lines) {
        if (l.size() < 3 || l[1] != '\t' || !st->all) continue; auto f = split(l, '\t');
        if (f[0] == "Q") { st->ops.clear(); st->ops_now = f[1].empty() ? 'n' : f[1][0]; }
        else if (f[0] == "q" && f.size() >= 6) { SideOp s; s.id = f[1]; s.number = atoi(f[2].c_str()); s.name = game_text((uint32_t)(int64_t)number(f[3])); if (s.name.empty()) s.name = s.id; s.place = atoi(f[4].c_str()); s.mod = f[5] == "m"; st->ops.push_back(s); }
        else if (f[0] == "m" && f.size() >= 4) { m = &st->menus[f[1]]; *m = IhMenu(); m->ref = f[1]; m->name = plain(f[2]); m->help = plain(f[3]); }
        else if (f[0] == "o" && f.size() >= 13 && m && !f[2].empty()) {
            IhOption o; o.ref = f[1]; o.kind = f[2][0]; o.v = number(f[3]); o.min = number(f[4]); o.max = number(f[5]); o.step = number(f[6]); if (!(o.step > 0)) o.step = 1; o.def = number(f[7]); o.flags = f[8];
            if (!f[9].empty()) for (auto &n : split(f[9], '\x1f')) o.names.push_back(plain(n));
            o.text = plain(f[10]); o.name = plain(f[11]); o.help = plain(f[12]); m->items.push_back(o);
        } else if (f[0] == "e" && f.size() >= 3) st->error = plain(f[2]);
    }
    for (auto i = s_pending.begin(); i != s_pending.end();) { if (i->second.second == asked) i = s_pending.erase(i); else ++i; }
    if (!st->error.empty()) put("! Infinite Heaven's menu: %s", st->error.c_str());
    s_state = st; return true;
}
static DWORD WINAPI worker(void *)
{
    const std::wstring ask = g_home + L"\\ih_ask.txt", say = g_home + L"\\ih_say.txt"; unsigned n = GetTickCount() / 1000 * 1000, waiting = 0; DWORD since = 0, last = 0; std::string t; std::vector<std::string> had; bool tree = false;
    for (;;) {
        Sleep(30); DWORD now = GetTickCount(); bool shown = s_shown && now - s_shown < 700;
        if (waiting) {
            if (read_all(say, t) && answer(t, waiting, tree)) { DeleteFileW(say.c_str()); waiting = 0; last = now; }
            else if (now - since > 2500) { // the game is loading, paused, or gone. Ask again: a change that was not made is made then
                std::lock_guard<std::mutex> lk(s_mtx); auto st = std::make_shared<IhState>(*s_state); if (st->top.empty() || now - since > 60000) st->why = "quiet"; else st->why = "slow"; s_state = st; if (!shown) { waiting = 0; s_pending.clear(); s_todo.clear(); DeleteFileW(ask.c_str()); }
            }
            continue;
        }
        std::string q; {
            std::lock_guard<std::mutex> lk(s_mtx); if (s_todo.empty() && (!shown || (now - last < 700 && had == s_menus && s_state->all))) continue;
            waiting = ++n; q = std::to_string(n) + "\n"; for (auto &d : s_todo) q += d + "\n";
            s_todo.clear(); for (auto &p : s_pending) if (!p.second.second) p.second.second = n;
            tree = !s_state->all; if (tree) q += "tree\n";
            had = s_menus; for (auto &m : had) q += "menu " + m + "\n";
        }
        q += ".\n"; since = now; DeleteFileW(say.c_str()); std::wstring tmp = ask + L".new"; HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); DWORD w = 0;
        if (h != INVALID_HANDLE_VALUE) { WriteFile(h, q.data(), (DWORD)q.size(), &w, 0); CloseHandle(h); MoveFileExW(tmp.c_str(), ask.c_str(), MOVEFILE_REPLACE_EXISTING); }
    }
}
std::shared_ptr<const IhState> ih_state() { std::lock_guard<std::mutex> lk(s_mtx); return s_state; }
void ih_look(const std::vector<std::string> &menus)
{
    std::lock_guard<std::mutex> lk(s_mtx); s_menus = menus; s_shown = mark(GetTickCount());
    if (!s_running) { s_running = true; if (HANDLE t = CreateThread(0, 0, worker, 0, 0, 0)) CloseHandle(t); }
}
void ih_do(const std::string &what, const std::string &ref, double v)
{
    char b[40] = ""; if (what == "set") snprintf(b, sizeof b, " %.10g", v);
    std::lock_guard<std::mutex> lk(s_mtx); std::string head = what + " " + ref;
    if (what == "set") s_todo.erase(std::remove_if(s_todo.begin(), s_todo.end(), [&](const std::string &d) { return !d.compare(0, head.size() + 1, head + " "); }), s_todo.end()); // only the last one counts
    s_todo.push_back(head + b); if (what == "set") s_pending[ref] = { v, 0 };
}
bool ih_pending(const std::string &ref, double *v) { std::lock_guard<std::mutex> lk(s_mtx); auto i = s_pending.find(ref); if (i == s_pending.end()) return false; *v = i->second.first; return true; }
