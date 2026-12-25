// The order of the list: folders, and separators with what is under them. No drawing here, so it can
// be tested on its own. A separator and everything under it, up to the next separator in the same
// folder or the end of that folder, is one section. A section moves as a whole and is never put inside
// another one: it goes before or after it.
#pragma once
#include <algorithm>
#include <string>
#include <vector>
typedef std::vector<ModP> ModList;
static inline bool in_folder(const std::string &f, const std::string &P) { return P.empty() || f == P || (f.size() > P.size() && !f.compare(0, P.size(), P) && f[P.size()] == '/'); } // f is P or below it
static inline bool placeholder(const Mod &m) { return m.sep && m.name.empty(); } // a separator without a title keeps an empty folder in the list, and is never drawn
static inline bool is_title(const Mod &m, const std::string &folder) { return m.sep && !m.name.empty() && m.folder == folder; }
static inline int index_of(const ModList &l, const ModP &m) { auto i = std::find(l.begin(), l.end(), m); return i == l.end() ? -1 : (int)(i - l.begin()); }
static inline int section_end(const ModList &l, int at, const std::string &folder) // the first row after `at` that is in another section
{
    int i = at + 1; while (i < (int)l.size() && in_folder(l[i]->folder, folder) && !is_title(*l[i], folder)) i++;
    return i;
}
static inline bool in_section(const ModList &l, const ModP &sep, const ModP &m) { int a = index_of(l, sep), i = index_of(l, m); return a >= 0 && i >= a && i < section_end(l, a, sep->folder); }
static inline bool folder_in_section(const ModList &l, const ModP &sep, const std::string &f) // is this folder one of the things under it?
{
    if (f == sep->folder || !in_folder(f, sep->folder)) return false;
    for (auto &m : l) if (in_folder(m->folder, f)) return in_section(l, sep, m);
    return false;
}
// Where a section lands in `folder` when it is dropped on a row there: before a title, or after the
// section the row is in. row: -1 for the end of the folder.
static inline int section_spot(const ModList &l, int row, bool below, const std::string &folder)
{
    if (row >= 0) return !below && is_title(*l[row], folder) ? row : section_end(l, row, folder);
    int last = -1; for (int i = 0; i < (int)l.size(); i++) if (in_folder(l[i]->folder, folder)) last = i;
    return last < 0 ? (int)l.size() : last + 1;
}
static inline void move_section(ModList &l, const ModP &sep, const ModP &next_to, bool below, const std::string &folder) // next_to: null for the end of the folder
{
    if ((next_to && in_section(l, sep, next_to)) || folder_in_section(l, sep, folder)) return;
    int a = index_of(l, sep); if (a < 0) return;
    std::string from = sep->folder; int b = section_end(l, a, from); ModList part(l.begin() + a, l.begin() + b); l.erase(l.begin() + a, l.begin() + b);
    int to = section_spot(l, next_to ? index_of(l, next_to) : -1, below, folder);
    for (auto &m : part) { std::string rest = m->folder.substr(from.empty() ? 0 : std::min(m->folder.size(), from.size() + 1)); m->folder = rest.empty() ? folder : folder.empty() ? rest : folder + "/" + rest; }
    l.insert(l.begin() + to, part.begin(), part.end());
}
static inline void move_mods(ModList &l, const ModList &group, const ModP &next_to, bool below, const std::string &folder) // keeps the order they have among each other
{
    int at = next_to ? index_of(l, next_to) : -1; if (at < 0) at = (int)l.size(); else if (below) at++;
    ModList rest, part; int to = 0;
    for (int i = 0; i < (int)l.size(); i++) if (index_of(group, l[i]) >= 0) part.push_back(l[i]); else { rest.push_back(l[i]); if (i < at) to++; }
    for (auto &m : part) m->folder = folder;
    rest.insert(rest.begin() + to, part.begin(), part.end()); l.swap(rest);
}
