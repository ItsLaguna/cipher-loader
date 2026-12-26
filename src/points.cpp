// Things a character carries hang from points on its model, listed in a .fcnp file. A few models were
// never meant to carry anything and lack some, so the weapon ends up inside the body. The missing ones
// are taken from an outfit that has them. A point belongs to a bone: if the model lacks that too, the
// point goes to the next bone up that it does have, moved by the distance between the two.
#include "common.h"
#include "fpk.h"
#include "points.h"
#include <map>
#include <math.h>
struct Bone { uint64_t name; int up; float at[4]; }; // at: in the whole model
struct Point { std::string name, bone; uint32_t flags; float place[12]; }; // position, rotation, size
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static const struct { const char *name; uint64_t hash; } BONES[] = { // models only have the hashes of their bones, and a point needs the name
    { "SKL_300_ASRROOT", 0xf9bbec70c442 }, { "SKL_306_SNRROOT", 0x11fd735bdd7c }, { "SKL_000_WAIST", 0xed0636c5b26b }, { "SKL_001_SPINE", 0xb2fd174af667 }, { "SKL_002_CHEST", 0xa8f432a17e1c }, { "SKL_003_NECK", 0xa81eac42ff22 }, { "SKL_004_HEAD", 0x1566c3a88a1b } };
static uint64_t bone_hash(const std::string &n) { for (auto &b : BONES) if (n == b.name) return b.hash; return 0; }
static const char *bone_name(uint64_t h) { for (auto &b : BONES) if (h == b.hash) return b.name; return nullptr; }

static std::vector<Bone> bones_of(Blob f) // from a .fmdl
{
    std::vector<Bone> v; const uint8_t *d = f.data; if (f.size < 64 || memcmp(d, "FMDL", 4)) return v;
    uint32_t desc = u32(d + 8), types = u32(d + 16), n = u32(d + 32), base = u32(d + 40), bone = 0, bones = 0, name = 0, names = 0; (void)types;
    if (n > 64 || (uint64_t)desc + n * 8 > f.size) return v;
    for (uint32_t i = 0; i < n; i++) { const uint8_t *h = d + desc + i * 8; uint32_t c = h[1] * 0x10000u + u16(h + 2); if (h[0] == 0) { bones = c; bone = base + u32(h + 4); } else if (h[0] == 22) { names = c; name = base + u32(h + 4); } }
    if (!bones || !names || (uint64_t)bone + bones * 48ull > f.size || (uint64_t)name + names * 8ull > f.size) return v;
    for (uint32_t i = 0; i < bones; i++) { const uint8_t *b = d + bone + i * 48; Bone o; uint16_t k = u16(b); if (k >= names) return {}; memcpy(&o.name, d + name + k * 8, 8); o.name &= 0xffffffffffff; o.up = (int16_t)u16(b + 2); if (o.up >= (int)bones || u16(b + 6) & 4) o.up = -1; memcpy(o.at, b + 32, 16); v.push_back(o); }
    return v;
}
static bool text(Blob f, uint64_t at, std::string *s) { s->clear(); for (; at < f.size && f.data[at]; at++) { s->push_back(f.data[at]); if (s->size() > 60) return false; } return at < f.size && !s->empty(); }
static std::vector<Point> points_of(Blob f, uint32_t *last) // from a .fcnp. last: where the last one is
{
    std::vector<Point> v; const uint8_t *d = f.data; if (f.size < 128 || u32(d + 8) > f.size) return v;
    uint64_t at = u32(d + 4);
    for (int i = 0; i < 200; i++) {
        if (at + 48 > f.size || at < 32) return {};
        const uint8_t *n = d + at; Point p; uint64_t data = at + u32(n + 12), par = at + u32(n + 36); p.flags = u32(n + 8);
        if (!text(f, at + u32(n + 4), &p.name) || u32(n + 16) != 48 || data + 48 > f.size || par + 20 > f.size || u16(d + par) != 1 || !text(f, par + 12 + u32(d + par + 16), &p.bone)) return {};
        memcpy(p.place, d + data, 48); v.push_back(p); *last = (uint32_t)at; int32_t next = (int32_t)u32(n + 32); if (!next) return v;
        at += next;
    }
    return {};
}
static uint32_t name_hash(const std::string &s) { uint32_t h = (uint32_t)s.size(); for (size_t i = s.size(); i--;) h ^= (uint8_t)s[i] + h * 32 + (h >> 2); return h; }
static std::vector<uint8_t> with_points(Blob f, uint32_t last, const std::vector<Point> &add) // puts them after the others. What was there stays where it was
{
    std::vector<uint8_t> o(f.data, f.data + f.size); o.resize((o.size() + 15) & ~(size_t)15);
    uint32_t first = (uint32_t)o.size(), n = (uint32_t)add.size(), par = first + n * 96, str = par + n * 20; std::map<std::string, uint32_t> strings;
    o.resize(str); auto string_at = [&](const std::string &s) { auto i = strings.find(s); if (i != strings.end()) return i->second; uint32_t a = (uint32_t)o.size(); o.insert(o.end(), s.begin(), s.end()); o.push_back(0); return strings[s] = a; };
    for (uint32_t i = 0; i < n; i++) {
        uint32_t at = first + i * 96, pa = par + i * 20, sn = string_at(add[i].name), sp = string_at("Parent"), sb = string_at(add[i].bone); uint8_t *p = o.data() + at;
        w32(p, name_hash(add[i].name)); w32(p + 4, sn - at); w32(p + 8, add[i].flags); w32(p + 12, 48); w32(p + 16, 48); w32(p + 28, (i ? at - 96 : last) - at); w32(p + 32, i + 1 < n ? 96 : 0); w32(p + 36, pa - at); memcpy(p + 48, add[i].place, 48);
        p = o.data() + pa; w32(p, 1); w32(p + 4, name_hash("Parent")); w32(p + 8, sp - (pa + 4)); w32(p + 12, name_hash(add[i].bone)); w32(p + 16, sb - (pa + 12));
    }
    o.resize((o.size() + 15) & ~(size_t)15); w32(o.data() + last + 32, first - last); w32(o.data() + 8, (uint32_t)o.size()); return o;
}
namespace {
struct Model { std::string file; std::vector<Point> points; std::vector<Bone> bones; Blob fcnp = {}; uint32_t last = 0; };
}
static void look_in(void *arg, const char *name, const uint8_t *d, uint32_t n) { std::string s = name; size_t e = s.rfind('.'); if (e != std::string::npos && (s.substr(e) == ".fcnp" || s.substr(e) == ".fmdl")) (*(std::map<std::string, Blob> *)arg)[s] = { d, n }; }
static Model model_of(Blob pack) // the main model in a pack: the one with the most points
{
    std::map<std::string, Blob> f; Model m; if (!fpk_list(pack, look_in, &f)) return m;
    for (auto &i : f) {
        size_t e = i.first.size() - 5; if (i.first.substr(e) != ".fcnp") continue;
        auto g = f.find(i.first.substr(0, e) + ".fmdl"); if (g == f.end()) continue;
        uint32_t last = 0; auto p = points_of(i.second, &last); if (p.size() <= m.points.size()) continue;
        auto b = bones_of(g->second); if (b.empty()) continue;
        m.file = i.first; m.points = p; m.bones = b; m.fcnp = i.second; m.last = last;
    }
    return m;
}
std::vector<uint8_t> points_fix(Blob pack, Blob donor, std::string *what)
{
    Model to = model_of(pack), from = model_of(donor); std::vector<Point> add; what->clear();
    if (to.points.empty() || from.points.empty()) { *what = to.points.empty() ? "no attachment points found" : "the other outfit has none"; return {}; }
    auto find = [](const std::vector<Bone> &v, uint64_t h) { for (size_t i = 0; i < v.size(); i++) if (v[i].name == h) return (int)i; return -1; };
    for (auto p : from.points) {
        bool has = false; for (auto &q : to.points) has |= q.name == p.name;
        if (has) continue;
        int b = find(from.bones, bone_hash(p.bone)); if (b < 0) continue;
        int a = b; for (int k = 0; k < 64 && a >= 0 && !(bone_name(from.bones[a].name) && find(to.bones, from.bones[a].name) >= 0); k++) a = from.bones[a].up;
        if (a < 0) continue;
        for (int k = 0; k < 3; k++) p.place[k] += from.bones[b].at[k] - from.bones[a].at[k]; // bones have no rotation of their own in the model
        std::string was = p.bone; p.bone = bone_name(from.bones[a].name); add.push_back(p); char t[200]; snprintf(t, sizeof t, "%s%s on %s%s%s (%.3f %.3f %.3f)", what->empty() ? "" : ", ", p.name.c_str(), p.bone.c_str(), was == p.bone ? "" : " instead of ", was == p.bone ? "" : was.c_str(), p.place[0], p.place[1], p.place[2]); *what += t;
    }
    if (add.empty()) return {};
    auto f = with_points(to.fcnp, to.last, add); // a pack with just this file, to be merged into the other
    const uint32_t nl = (uint32_t)to.file.size() + 1, dat = (96 + nl + 1 + 15) & ~15u; std::vector<uint8_t> o(dat + ((f.size() + 15) & ~(size_t)15)); uint8_t *d = o.data();
    memcpy(d, "foxfpk", 6); memcpy(d + 7, "win", 3); w32(d + 10, (uint32_t)o.size()); w32(d + 32, 2); w32(d + 36, 1); w32(d + 48, dat); w32(d + 56, (uint32_t)f.size()); w32(d + 64, 96); w32(d + 72, nl);
    d[96] = '/'; for (size_t i = 0; i < to.file.size(); i++) d[97 + i] = to.file[i] == '\\' ? '/' : to.file[i];
    memcpy(d + dat, f.data(), f.size()); return o;
}
