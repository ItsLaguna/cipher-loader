// Looks that no player outfit in the game has: Skull Face, and Quiet's outfits as a buddy. The game does have their models, for its own
// characters. Here they are made into packs like the ones of the player's outfits, out of the game's files, in memory. What the player needs
// (targets, effects) comes from the pack of Ocelot or Quiet, except how weapons swing on the back: these models have no bones for that. The model with everything that belongs to it comes from theirs.
#include "common.h"
#include <math.h>
#include <array>
#include <set>
#include "fpk.h"
#include "points.h"
#include <algorithm>
#include <map>
typedef std::vector<uint8_t> Bytes; typedef std::pair<uint64_t, std::string> Str; // a string and the game's hash of it
struct Made { int id; const char *name, *from, *model, *more; /* a second pack with textures */ uint64_t base; Str fcnp, parts; std::vector<std::pair<const char *, const char *>> swap; std::vector<const char *> drop, add; int st; uint64_t hash[4]; Bytes pack[3]; };
static Made s_extra[] = {
    { LOOK_SKULL, "skullface", "/Assets/tpp/pack/mission2/common/mis_com_skullface", "wsp0_main0_def", "/Assets/tpp/pack/fova/chara/wsp/wsp0_main0_v00", 0x522bccff1af25b27, { 0xae72fbf1350b, "/Assets/tpp/chara/cg/cg_skullface_def.fcnp" }, { 0x659e7bc37b03, "/Assets/tpp/parts/chara/cg/cg_skullface_v00.parts" }, { { "oce0_main0_hair.sim", "wsp0_main0_def_s00.sim" } }, { "oce0_main0_def.sim", "ooc0_main1_asr.sim" }, { "ClothDescription" }, 0, {}, {} },
    { LOOK_SKHAT, "skullhat", "/Assets/tpp/pack/mission2/common/mis_com_skullface", "wsp0_main0_def", "/Assets/tpp/pack/fova/chara/wsp/wsp0_main0_v00", 0x522bccff1af25b27, { 0x2fcdfca2d7b4, "/Assets/tpp/chara/cg/cg_skullhat_def.fcnp" }, { 0xf2e0dabf6922, "/Assets/tpp/parts/chara/cg/cg_skullhat_v00.parts" }, { { "oce0_main0_hair.sim", "wsp0_main0_def_s00.sim" } }, { "oce0_main0_def.sim", "ooc0_main1_asr.sim" }, { "ClothDescription" }, 0, {}, {} },
    { LOOK_XOF, "xofquiet", "/Assets/tpp/pack/buddy/quiet/buddy_quiet2_04", "qui4_main0_def", nullptr, 0x522862b4ee0a7498, { 0x81e6780ff704, "/Assets/tpp/chara/cg/cg_xofquiet_def.fcnp" }, { 0x7e791736d36c, "/Assets/tpp/parts/chara/cg/cg_xofquiet_v00.parts" }, { { "quip_main0_def.sim", "qui4_hair_s01.sim" } }, { "sna0_main0_asr.sim" }, {}, 0, {}, {} },
    { LOOK_WOLF, "wolfquiet", "/Assets/tpp/pack/buddy/quiet/buddy_quiet2_05", "qui5_main0_def", nullptr, 0x522862b4ee0a7498, { 0xf48bb47bf273, "/Assets/tpp/chara/cg/cg_wolfquiet_def.fcnp" }, { 0x37dfe0883a73, "/Assets/tpp/parts/chara/cg/cg_wolfquiet_v00.parts" }, { { "quip_main0_def.sim", "qui5_body_s00.sim" } }, { "sna0_main0_asr.sim" }, {}, 0, {}, {} },
    { LOOK_HOSP, "hospquiet", "/Assets/tpp/pack/mission2/story/s10010/s10010_d01", "qui1_main0_def", nullptr, 0x522862b4ee0a7498, { 0x5fdcba14c010, "/Assets/tpp/chara/cg/cg_hospquiet_def.fcnp" }, { 0x1510d9e32460, "/Assets/tpp/parts/chara/cg/cg_hospquiet_v00.parts" }, { { "quip_main0_def.sim", "qui1_hair_s02.sim" } }, { "sna0_main0_asr.sim" }, {}, 0, {}, {} } }; // from the prologue. That pack has the whole scene
static uint64_t (*s_hash)(const char *); static std::mutex s_mtx;
void extra_start(uint64_t (*hash)(const char *))
{
    static const char *const EXT[] = { ".fpk", ".fpkd", ".pftxs" }; s_hash = hash;
    for (auto &x : s_extra) { for (int i = 0; i < 3; i++) x.hash[i] = hash((std::string("/Assets/tpp/pack/player/parts/plparts_cg_") + x.name + EXT[i]).c_str()); x.hash[3] = hash(x.parts.second.c_str()); }
}
static bool ends(const std::string &s, const std::string &e) { return s.size() >= e.size() && !s.compare(s.size() - e.size(), e.size(), e); }
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static uint64_t u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }

// ---- the game's setup files (.parts): a list of entities, and the strings they mention by hash ----
struct Ent { uint32_t addr; Bytes b; };
struct Fox { std::vector<Ent> ents; std::map<uint64_t, std::string> str; bool ok = false; };
static Fox fox_read(Blob f)
{
    Fox x; const uint8_t *d = f.data; if (f.size < 32) return x;
    uint32_t n = u32(d + 8), so = u32(d + 12), at = u32(d + 16); if (n > 500 || so >= f.size) return x;
    for (uint32_t i = 0; i < n; i++) { if ((uint64_t)at + 64 > so) return x; uint32_t size = u32(d + at + 48); if (u16(d + at) != 64 || size < 64 || (uint64_t)at + size > so) return x; x.ents.push_back({ u32(d + at + 10), Bytes(d + at, d + at + size) }); at += size; }
    for (at = so; ; ) { if ((uint64_t)at + 8 > f.size) return x; uint64_t h = u64(d + at); if (!h) break; if ((uint64_t)at + 12 > f.size) return x; uint32_t l = u32(d + at + 8); if ((uint64_t)at + 12 + l > f.size) return x; x.str[h].assign((const char *)d + at + 12, l); at += 12 + l; }
    x.ok = !x.ents.empty(); return x;
}
static uint8_t *prop(const Fox &x, Ent &e, const char *name) // where it starts: hash, type, kind, count, 32, size. The value is 32 further
{
    uint32_t at = 64, n = u16(&e.b[36]) + u16(&e.b[38]);
    for (uint32_t i = 0; i < n && at + 32 <= e.b.size(); i++) { auto s = x.str.find(u64(&e.b[at])); uint32_t size = u16(&e.b[at + 14]); if (size < 32 || at + size > e.b.size()) return nullptr; if (s != x.str.end() && s->second == name) return &e.b[at]; at += size; }
    return nullptr;
}
static std::string kind(const Fox &x, const Ent &e) { auto s = x.str.find(u64(&e.b[28])); return s == x.str.end() ? "" : s->second; }
static bool swap_str(Fox &x, const std::string &end, const Str &to) // every mention of the string that ends like this
{
    uint64_t was = 0; for (auto &s : x.str) if (ends(s.second, end)) was = s.first;
    if (!was || !to.first) return false;
    for (auto &e : x.ents) for (size_t i = 64; i + 8 <= e.b.size(); i += 8) if (u64(&e.b[i]) == was) memcpy(&e.b[i], &to.first, 8);
    x.str.erase(was); x.str[to.first] = to.second; return true;
}
static Str find_str(const Fox &x, const std::string &end) { for (auto &s : x.str) if (ends(s.second, end)) return s; return { 0, "" }; }
namespace { struct Item { uint64_t key; uint32_t addr; }; }
static bool items(Fox &x, std::vector<Item> *v, const std::vector<Item> *to) // the list of what is in the file, kept by the first entity
{
    Ent &e = x.ents[0]; uint8_t *p = prop(x, e, "dataList"); if (!p || p[9] != 2) return false;
    uint32_t n = u16(p + 10); size_t at = p - &e.b[0]; if (at + 32 + n * 16 != e.b.size()) return false; // it is the last one
    if (v) for (uint32_t i = 0; i < n; i++) v->push_back({ u64(p + 32 + i * 16), u32(p + 40 + i * 16) });
    if (to) {
        e.b.resize(at + 32 + to->size() * 16); p = &e.b[at]; uint16_t c = (uint16_t)to->size(), s = (uint16_t)(32 + c * 16); memcpy(p + 10, &c, 2); memcpy(p + 14, &s, 2);
        for (size_t i = 0; i < to->size(); i++) { uint64_t a = (*to)[i].addr; memcpy(p + 32 + i * 16, &(*to)[i].key, 8); memcpy(p + 40 + i * 16, &a, 8); }
        uint32_t size = (uint32_t)e.b.size(); memcpy(&e.b[44], &size, 4); memcpy(&e.b[48], &size, 4);
    }
    return true;
}
static bool drop_ent(Fox &x, const std::string &mentions)
{
    uint64_t h = find_str(x, mentions).first; std::vector<Item> v, w; if (!h || !items(x, &v, nullptr)) return false;
    for (size_t k = 1; k < x.ents.size(); k++) for (size_t i = 64; i + 8 <= x.ents[k].b.size(); i += 8) if (u64(&x.ents[k].b[i]) == h) {
        for (auto &j : v) if (j.addr != x.ents[k].addr) w.push_back(j);
        x.ents.erase(x.ents.begin() + k); x.str.erase(h); return w.size() + 1 == v.size() && items(x, nullptr, &w);
    }
    return false;
}
static bool add_ent(Fox &x, Fox &from, const std::string &cls)
{
    std::vector<Item> v, w; if (!items(x, &v, nullptr) || !items(from, &w, nullptr)) return false;
    for (auto &f : from.ents) if (kind(from, f) == cls) {
        Item it = {}; for (auto &j : w) if (j.addr == f.addr) it = j;
        if (!it.key) return false;
        for (auto &j : v) if (j.key == it.key) return false;
        Ent e = f; uint64_t a = 0x10000000; for (bool used = true; used;) { a += 0x70; used = false; for (auto &o : x.ents) used |= o.addr == a; }
        e.addr = it.addr = (uint32_t)a; memcpy(&e.b[10], &a, 8); uint8_t *p = prop(from, e, "dataSet"); if (!p) return false;
        uint64_t set = x.ents[0].addr; memcpy(p + 32, &set, 8);
        if ((p = prop(from, e, "depends"))) for (int i = 0; i < u16(p + 10); i++) { // what it belongs to: its file, its name and where it is, which is not the same in this file
            uint64_t to = 0; for (auto &o : from.ents) if (o.addr == u64(p + 56 + i * 32)) for (auto &q : x.ents) if (kind(x, q) == kind(from, o)) { to = q.addr; break; }
            if (!to) return false; memcpy(p + 56 + i * 32, &to, 8);
        } auto use = [&](uint64_t h) { auto s = from.str.find(h); if (s != from.str.end()) x.str[h] = s->second; };
        use(it.key); for (size_t i = 28; i + 8 <= e.b.size(); i += 4) use(u64(&e.b[i]));
        v.push_back(it); x.ents.push_back(e); return items(x, nullptr, &v);
    }
    return false;
}
static Bytes fox_write(const Fox &x, Blob like)
{
    Bytes o(like.data, like.data + 32); auto w = [&](size_t p, uint32_t v) { memcpy(&o[p], &v, 4); }; w(16, 32); w(8, (uint32_t)x.ents.size());
    for (auto &e : x.ents) o.insert(o.end(), e.b.begin(), e.b.end());
    w(12, (uint32_t)o.size()); for (auto &s : x.str) { uint8_t h[12]; uint32_t n = (uint32_t)s.second.size(); memcpy(h, &s.first, 8); memcpy(h + 8, &n, 4); o.insert(o.end(), h, h + 12); o.insert(o.end(), s.second.begin(), s.second.end()); }
    o.resize((o.size() + 8 + 15) & ~(size_t)15); static const uint8_t end[16] = { 0, 0, 'e', 'n', 'd' }; o.insert(o.end(), end, end + 16); return o;
}

// ---- textures ----
// Packs of textures: 16 bytes, then "TEXL", its size, how many, 0, then the textures one after the other: "FTEX", its size, its name as a hash...
static std::vector<uint64_t> wanted(Blob f) // the textures of a model
{
    const uint8_t *d = f.data; std::vector<uint64_t> v; if (f.size < 64 || memcmp(d, "FMDL", 4)) return v;
    uint32_t desc = u32(d + 8), n = u32(d + 32), base = u32(d + 40); if (n > 64 || (uint64_t)desc + n * 8 > f.size) return v;
    for (uint32_t i = 0; i < n; i++) { const uint8_t *h = d + desc + i * 8; uint64_t c = h[1] * 0x10000u + u16(h + 2), at = (uint64_t)base + u32(h + 4); if (h[0] == 21 && at + c * 8 <= f.size) for (uint64_t k = 0; k < c; k++) v.push_back(u64(d + at + k * 8)); }
    return v;
}
static bool textures(const uint8_t *t, size_t n) { return t && n >= 32 && !memcmp(t + 16, "TEXL", 4) && u32(t + 20) + 16 == n; }
static void only(Bytes &t, const std::vector<uint64_t> &want) // leaves out the others
{
    Bytes o(t.begin(), t.begin() + 32); uint32_t c = 0;
    for (size_t at = 32; at + 20 <= t.size() && !memcmp(&t[at], "FTEX", 4); ) { uint32_t z = u32(&t[at + 4]); if (z < 20 || at + z > t.size()) return; if (std::find(want.begin(), want.end(), u64(&t[at + 8])) != want.end()) { o.insert(o.end(), t.begin() + at, t.begin() + at + z); c++; } at += z; }
    if (!c) return;
    uint32_t z = (uint32_t)o.size() - 16; memcpy(&o[20], &z, 4); memcpy(&o[24], &c, 4); t.swap(o);
}

static const char *const HEADS[] = { "chara/qui/Pictures/qui0_face0_def_bsm", "chara/qui/Pictures/qui1_face0_def_bsm", "chara/qui/Pictures/qui1_face1_def_bsm", "chara/qui/Pictures/qui5_face0_def_bsm", "chara/qui/Pictures/qui0_hair0_def_bsm_alp", "chara/qui/Pictures/qui1_hair1_def_bsm_alp", "chara/qui/Pictures/qui5_hair0_def_bsm_alp",
    "chara/qui/Pictures/qui0_eyls0_def_bsm_alp", "common_source/chara/human/Pictures/cm_mout0_hig_c00_bsm", "common_source/chara/human/Pictures/cm_eyes0_def_bsm", "common_source/chara/human/Pictures/cm_eyes1_def_bsm", "common_source/chara/human/Pictures/cm_eyes2_def_bsm", "common_source/chara/human/Pictures/cm_shdw0_bsm_alp", "chara/wsp/Pictures/wsp0_face0_def_bsm", "chara/wsp/Pictures/wsp0_mout0_def_bsm", "chara/wsp/Pictures/wsp0_eysd0_def_bsm_alp", "chara/wsp/Pictures/wsp0_eqhd0_def_bsm" };

// ---- the hat ----
// Skull Face's hat is a model of its own that hangs from a point on his head. The player's own models have nothing like that, and on a player it
// does not show. So the hat is put into the model of the body here: its points move to where the head is, and all of them follow the bone of the head.
#define SKL_HEAD 0x1566c3a88a1bull
namespace {
struct Model { // where everything is
    const uint8_t *d = nullptr; uint32_t size = 0, desc = 0, n = 0, n1 = 0, base = 0, len = 0, shapes = 0, info = 0, info_len = 0, buf_at = 0; bool ok = false;
    struct List { uint32_t at = 0, n = 0; bool is = false; } l[32]; uint32_t bufs[3][3] = {}; // type, size, where
    Model(Blob f)
    {
        d = f.data; size = f.size; if (size < 64 || memcmp(d, "FMDL", 4)) return;
        desc = u32(d + 8); n = u32(d + 32); n1 = u32(d + 36); base = u32(d + 40); len = u32(d + 44); shapes = u32(d + 48); static const struct { int t; uint32_t size; } NEED[] = { { 0, 48 }, { 1, 8 }, { 2, 32 }, { 3, 48 }, { 4, 16 }, { 5, 68 }, { 6, 4 }, { 7, 4 }, { 8, 4 }, { 9, 8 }, { 10, 8 }, { 11, 4 }, { 13, 32 }, { 14, 16 }, { 17, 8 }, { 21, 8 }, { 22, 8 } };
        if (n > 64 || n1 != 2 || (uint64_t)desc + n * 8 + 24 > base || (uint64_t)base + len > shapes || shapes > size || (uint64_t)shapes + u32(d + 52) != size) return;
        for (uint32_t i = 0; i < n; i++) { const uint8_t *h = d + desc + i * 8; if (h[0] < 32) l[h[0]] = { base + u32(h + 4), h[1] * 0x10000u + u16(h + 2), true }; }
        for (auto &i : NEED) if (!l[i.t].is || l[i.t].at + (uint64_t)l[i.t].n * i.size > base + (uint64_t)len || l[i.t].n > 60000) return;
        const uint8_t *e = d + desc + n * 8; if (u32(e) != 0 || u32(e + 4) != 0 || u32(e + 12) != 2 || u32(e + 16) < u32(e + 8) || (uint64_t)shapes + u32(e + 16) + u32(e + 20) != size || u32(e + 8) & 15 || l[14].n != 3) return;
        info = shapes; info_len = u32(e + 8); buf_at = shapes + u32(e + 16);
        uint32_t end = 0; for (int i = 0; i < 3; i++) { const uint8_t *q = d + l[14].at + i * 16; for (int k = 0; k < 3; k++) bufs[i][k] = u32(q + k * 4); if (bufs[i][2] != end || bufs[i][1] & 15 || bufs[i][1] > size) return; end += bufs[i][1]; }
        ok = end == u32(e + 20) && l[3].n && l[9].n == l[3].n && !(l[17].n % l[3].n);
    }
    const uint8_t *at(int t, uint32_t i, uint32_t z) const { return d + l[t].at + i * z; }
};
}
static bool point_at(Blob f, const char *name, float *to) // one of the points things hang from: its place, seen from its bone
{
    for (uint32_t at = 32; (uint64_t)at + 96 <= f.size; ) { const uint8_t *q = f.data + at; uint32_t s = u32(q + 4), next = u32(q + 32); if ((uint64_t)at + s + strlen(name) < f.size && !strcmp((const char *)q + s, name)) { memcpy(to, q + 48, 12); return true; } if (!next || next > f.size) break; at += next; }
    return false;
}
static std::vector<uint8_t> joined(Blob body, Blob hat, Blob points, const float *at, bool own) // empty if that is not possible. own: it stays where it is and on its own bones, which the body has too
{
    const Model a(body), b(hat); float to[3]; if (!a.ok || !b.ok || (!at && !point_at(points, "CNP_EQHD", to))) return {};
    if (at) memcpy(to, at, 12); uint32_t head = ~0u; for (uint32_t i = 0; i < a.l[0].n; i++) { uint16_t s = u16(a.at(0, i, 48)); if (s < a.l[22].n && (u64(a.at(22, s, 8)) & 0xffffffffffffull) == SKL_HEAD) head = i; }
    if (head == ~0u) return {};
    const uint8_t *hb = a.at(0, head, 48); for (int i = 0; i < 3; i++) { float w; memcpy(&w, hb + 32 + i * 4, 4); to[i] += w; } if (own) to[0] = to[1] = to[2] = 0; // the bones all point the same way in this pose
    std::vector<uint16_t> bone(b.l[0].n, (uint16_t)head); if (own) for (uint32_t i = 0; i < b.l[0].n; i++) { const uint32_t w = u16(b.at(0, i, 48)); bool there = false; for (uint32_t k = 0; k < a.l[0].n && !there; k++) { const uint32_t v = u16(a.at(0, k, 48)); if (w < b.l[22].n && v < a.l[22].n && !((u64(a.at(22, v, 8)) ^ u64(b.at(22, w, 8))) & 0xffffffffffffull)) bone[i] = (uint16_t)k, there = true; } if (!there) return {}; }
    auto copy = [](const Model &m, int t, uint32_t z) { return Bytes(m.at(t, 0, z), m.at(t, 0, z) + m.l[t].n * z); };
    auto add16 = [](uint8_t *p, uint32_t v) { uint16_t x = (uint16_t)(u16(p) + v); memcpy(p, &x, 2); }; auto add32 = [](uint8_t *p, uint32_t v) { v += u32(p); memcpy(p, &v, 4); };
    std::map<int, Bytes> out; std::map<int, uint32_t> width; const uint32_t names = a.l[22].n;
    auto join = [&](int t, uint32_t z, auto fix) { Bytes x = copy(a, t, z), y = copy(b, t, z); for (uint32_t i = 0; i < b.l[t].n; i++) fix(&y[i * z]); x.insert(x.end(), y.begin(), y.end()); out[t] = x; width[t] = z; };
    Bytes shape[3]; for (int i = 0; i < 3; i++) shape[i].assign(b.d + b.buf_at + b.bufs[i][2], b.d + b.buf_at + b.bufs[i][2] + b.bufs[i][1]);
    for (uint32_t m = 0; m < b.l[3].n; m++) { // its points
        const uint8_t *f = b.at(9, m, 8); const uint32_t count = u16(b.at(3, m, 48) + 10); uint32_t ff = u16(f + 4), fv = u16(f + 6);
        for (int k = 0; k < f[0]; k++) { if (ff + k >= b.l[10].n) return {}; const uint8_t *z = b.at(10, ff + k, 8); if (z[0] > 1 || fv + z[1] > b.l[11].n) return {};
            for (int j = 0; j < z[1]; j++, fv++) { const uint8_t *v = b.at(11, fv, 4); if (v[0] != 0) continue; if (v[1] != 1 || (uint64_t)u32(z + 4) + (uint64_t)count * z[2] > shape[z[0]].size() || u16(v + 2) + 12u > z[2]) return {};
                for (uint32_t p = 0; p < count; p++) for (int c = 0; c < 3; c++) { uint8_t *q = &shape[z[0]][u32(z + 4) + p * z[2] + u16(v + 2) + c * 4]; float x; memcpy(&x, q, 4); x += to[c]; memcpy(q, &x, 4); } } }
    }
    const uint32_t nm = a.l[3].n, nr = a.l[17].n; uint32_t params = a.info_len / 16;
    join(22, 8, [](uint8_t *) {}); join(21, 8, [](uint8_t *) {}); join(8, 4, [&](uint8_t *p) { add16(p, names); add16(p + 2, names); }); join(6, 4, [&](uint8_t *p) { add16(p, names); add16(p + 2, a.l[21].n); });
    std::vector<bool> is_tex(b.l[7].n); for (uint32_t i = 0; i < b.l[4].n; i++) { const uint8_t *q = b.at(4, i, 16); for (int k = 0; k < q[6]; k++) if (u16(q + 8) + k < (int)b.l[7].n) is_tex[u16(q + 8) + k] = true; }
    { uint32_t i = 0; join(7, 4, [&](uint8_t *p) { add16(p, names); add16(p + 2, is_tex[i++] ? a.l[6].n : params); }); }
    join(4, 16, [&](uint8_t *p) { add16(p, names); add16(p + 4, a.l[8].n); add16(p + 8, a.l[7].n); add16(p + 10, a.l[7].n); });
    join(5, 68, [&](uint8_t *p) { for (int k = 0; k < u16(p + 2) && k < 32; k++) { const uint16_t i = u16(p + 4 + k * 2), h = i < bone.size() ? bone[i] : (uint16_t)head; memcpy(p + 4 + k * 2, &h, 2); } });
    // how many levels of detail there are goes for the whole model: the hat repeats its last one, or leaves some out
    const uint32_t la = a.l[17].n / nm, lb = b.l[17].n / b.l[3].n; uint32_t mesh = 0; Bytes ranges; for (uint32_t m = 0; m < b.l[3].n; m++) for (uint32_t z = 0; z < la; z++) { const uint32_t i = u32(b.at(3, m, 48) + 24) + std::min(z, lb - 1); if (i >= b.l[17].n) return {}; ranges.insert(ranges.end(), b.at(17, i, 8), b.at(17, i, 8) + 8); }
    join(3, 48, [&](uint8_t *p) { add16(p + 4, a.l[4].n); add16(p + 6, a.l[5].n); add16(p + 8, nm); add32(p + 16, a.bufs[2][1] / 2); uint32_t at = nr + mesh++ * la; memcpy(p + 24, &at, 4); });
    join(9, 8, [&](uint8_t *p) { add16(p + 4, a.l[10].n); add16(p + 6, a.l[11].n); }); join(10, 8, [&](uint8_t *p) { add32(p + 4, a.bufs[p[0] & 1][1]); }); join(11, 4, [](uint8_t *) {}); { Bytes x = copy(a, 17, 8); x.insert(x.end(), ranges.begin(), ranges.end()); out[17] = x; width[17] = 8; }
    Bytes parts = copy(a, 2, 32), boxes = copy(a, 13, 32); if (parts.empty() || boxes.empty()) return {};
    { uint8_t o[32]; memcpy(o, &parts[0], 32); uint16_t v[3] = { 0, (uint16_t)b.l[3].n, (uint16_t)nm }; if (own) for (uint32_t g = 0; g < a.l[1].n; g++) { const uint32_t w = u16(a.at(1, g, 8)); if (w < a.l[22].n && (u64(a.at(22, w, 8)) & 0xffffffffffffull) == 0xff131a166b34ull) v[0] = (uint16_t)g; } /* MESH_body */ memcpy(o + 4, v, 6); memcpy(o + 16, &nr, 4); parts.insert(parts.end(), o, o + 32); } out[2] = parts; width[2] = 32;
    for (uint32_t k : { 0u, (uint32_t)u16(hb + 4) }) if (k < a.l[13].n && b.l[13].n) for (int c = 0; c < 3; c++) for (int s = 0; s < 2; s++) { float x, y; memcpy(&x, &boxes[k * 32 + s * 16 + c * 4], 4); memcpy(&y, b.at(13, 0, 32) + s * 16 + c * 4, 4); y += to[c]; x = s ? std::min(x, y) : std::max(x, y); memcpy(&boxes[k * 32 + s * 16 + c * 4], &x, 4); } // how much room it takes
    out[13] = boxes; width[13] = 32;
    Bytes sizes = copy(a, 14, 16); uint32_t total = 0; for (int i = 0; i < 3; i++) { uint32_t z = a.bufs[i][1] + b.bufs[i][1]; memcpy(&sizes[i * 16 + 4], &z, 4); memcpy(&sizes[i * 16 + 8], &total, 4); total += z; } out[14] = sizes; width[14] = 16;
    Bytes o(a.d, a.d + a.shapes); for (auto &t : out) { uint32_t e = 0; for (uint32_t i = 0; i < a.n; i++) if (o[a.desc + i * 8] == t.first) e = a.desc + i * 8; uint32_t c = (uint32_t)t.second.size() / width[t.first], at = (uint32_t)o.size() - a.base; uint16_t c16 = (uint16_t)c; o[e + 1] = (uint8_t)(c >> 16); memcpy(&o[e + 2], &c16, 2); memcpy(&o[e + 4], &at, 4); o.insert(o.end(), t.second.begin(), t.second.end()); o.resize((o.size() + 15) & ~(size_t)15); }
    const uint32_t shapes = (uint32_t)o.size(), len = shapes - a.base, info = a.info_len + b.info_len, all = info + total; uint8_t *e = &o[a.desc + a.n * 8]; memcpy(e + 8, &info, 4); memcpy(e + 16, &info, 4); memcpy(e + 20, &total, 4); memcpy(&o[44], &len, 4); memcpy(&o[48], &shapes, 4); memcpy(&o[52], &all, 4);
    o.insert(o.end(), a.d + a.info, a.d + a.info + a.info_len); o.insert(o.end(), b.d + b.info, b.d + b.info + b.info_len);
    for (int i = 0; i < 3; i++) { const uint8_t *p = a.d + a.buf_at + a.bufs[i][2]; o.insert(o.end(), p, p + a.bufs[i][1]); o.insert(o.end(), shape[i].begin(), shape[i].end()); }
    return o;
}

// A shirt is made to be worn alone. Under a vest it comes through in places, more so on her. Nothing is taken out of it, because the holes would show at
// the arms and the neck as soon as the character moves. The points that come through, or nearly do, move in until they are below the vest.
struct Mesh { std::vector<std::array<float, 3>> p; std::vector<uint32_t> at; struct Tri { uint32_t a, b, c; }; std::vector<Tri> t; }; // at: where each point is in the file
static bool mesh_of(Blob f, Mesh *to)
{
    const Model m(f); if (!m.ok) return false;
    for (uint32_t i = 0; i < m.l[3].n; i++) {
        const uint8_t *q = m.at(3, i, 48), *g = m.at(9, i, 8); const uint32_t count = u16(q + 10), first = (uint32_t)to->p.size(); uint32_t ff = u16(g + 4), fv = u16(g + 6); bool got = false;
        for (int k = 0; k < g[0]; k++) { if (ff + k >= m.l[10].n) return false; const uint8_t *z = m.at(10, ff + k, 8); if (z[0] > 1 || fv + z[1] > m.l[11].n) return false;
            for (int j = 0; j < z[1]; j++, fv++) { const uint8_t *v = m.at(11, fv, 4); if (v[0] != 0 || v[1] != 1 || got) continue; if ((uint64_t)u32(z + 4) + (uint64_t)count * z[2] > m.bufs[z[0]][1] || u16(v + 2) + 12u > z[2]) return false;
                const uint8_t *x = m.d + m.buf_at + m.bufs[z[0]][2] + u32(z + 4) + u16(v + 2); for (uint32_t n = 0; n < count; n++) { std::array<float, 3> a; memcpy(&a, x + n * z[2], 12); to->p.push_back(a); to->at.push_back((uint32_t)(x + n * z[2] - f.data)); } got = true; } }
        if (!got) return false; const uint32_t lods = m.l[17].n / m.l[3].n, r = u32(q + 24); // the same points for all distances
        for (uint32_t k = 0; k < lods; k++) { if (r + k >= m.l[17].n) return false; const uint8_t *w = m.at(17, r + k, 8); const uint64_t from = ((uint64_t)u32(q + 16) + u32(w)) * 2; const uint32_t n = u32(w + 4); if (from + n * 2ull > m.bufs[2][1]) return false;
            const uint32_t at = m.buf_at + m.bufs[2][2] + (uint32_t)from; for (uint32_t j = 0; j + 2 < n; j += 3) { const uint8_t *e = f.data + at + j * 2; if (u16(e) >= (int)count || u16(e + 2) >= (int)count || u16(e + 4) >= (int)count) return false; to->t.push_back({ first + u16(e), first + u16(e + 2), first + u16(e + 4) }); } }
    }
    return true;
}
typedef std::array<float, 3> P3;
static P3 operator-(const P3 &a, const P3 &b) { return { a[0] - b[0], a[1] - b[1], a[2] - b[2] }; } static P3 cross(const P3 &a, const P3 &b) { return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] }; } static float dot(const P3 &a, const P3 &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
int push_under(Bytes *shirt, const Bytes &vest) // how many points have moved, or -1
{
    const float BELOW = .010f; Mesh s, v; if (!mesh_of({ shirt->data(), (uint32_t)shirt->size() }, &s) || !mesh_of({ vest.data(), (uint32_t)vest.size() }, &v)) return -1;
    std::map<std::array<int, 3>, uint32_t> places; std::vector<uint32_t> of(s.p.size()); std::vector<P3> p, n; std::vector<std::array<uint32_t, 3>> tri; // points at the same place are one, so that seams stay closed
    for (size_t i = 0; i < s.p.size(); i++) { auto k = places.emplace(std::array<int, 3>{ (int)lroundf(s.p[i][0] * 5000), (int)lroundf(s.p[i][1] * 5000), (int)lroundf(s.p[i][2] * 5000) }, (uint32_t)p.size()); if (k.second) p.push_back(s.p[i]); of[i] = k.first->second; }
    n.resize(p.size()); { std::set<std::array<uint32_t, 3>> had; for (auto &t : s.t) { std::array<uint32_t, 3> x = { of[t.a], of[t.b], of[t.c] }, y = x; if (x[0] == x[1] || x[1] == x[2] || x[0] == x[2]) continue; std::sort(y.begin(), y.end()); if (had.insert(y).second) tri.push_back(x); } }
    double way = 0; for (auto &t : tri) { const P3 c = cross(p[t[1]] - p[t[0]], p[t[2]] - p[t[0]]); for (uint32_t i : t) for (int k = 0; k < 3; k++) n[i][k] += c[k]; } for (size_t i = 0; i < p.size(); i++) way += p[i][0] * n[i][0] + p[i][2] * n[i][2]; for (auto &x : n) { const float l = sqrtf(dot(x, x)) * (way < 0 ? -1 : 1); if (l) for (float &y : x) y /= l; } // outwards
    std::vector<std::array<float, 4>> ball; for (auto &t : v.t) { std::array<float, 4> b = {}; for (int k = 0; k < 3; k++) b[k] = (v.p[t.a][k] + v.p[t.b][k] + v.p[t.c][k]) / 3; for (uint32_t i : { t.a, t.b, t.c }) { const P3 q = v.p[i] - P3{ b[0], b[1], b[2] }; b[3] = std::max(b[3], dot(q, q)); } b[3] = sqrtf(b[3]) + .031f; b[3] *= b[3]; ball.push_back(b); } // around each triangle, to skip those that are far away
    auto in = [&](const P3 &o, const P3 &d) { // how far it has to go in to be below the vest
        float need = 0; for (size_t i = 0; i < ball.size(); i++) { const auto &b = ball[i]; const float x = o[0] - b[0], y = o[1] - b[1], zz = o[2] - b[2]; if (x * x + y * y + zz * zz > b[3]) continue; const auto &t = v.t[i]; const P3 &a = v.p[t.a], q = o - a; const P3 e1 = v.p[t.b] - a, e2 = v.p[t.c] - a, h = cross(d, e2); const float det = dot(e1, h); if (fabsf(det) < 1e-12f) continue;
            const float u = dot(q, h) / det; if (u < 0 || u > 1) continue; const P3 r = cross(q, e1); const float w = dot(d, r) / det; if (w < 0 || u + w > 1) continue; const float at = dot(e2, r) / det; if (at > -.03f && at < BELOW) need = std::max(need, BELOW - at); } return need; };
    const std::vector<P3> was = p; std::vector<float> gone(p.size()); float pit = 9; for (auto &q : p) if (fabsf(q[0]) > .2f) pit = std::min(pit, q[1]); // the sleeves stay as they are: from the armpit up, only the middle of the chest and back moves
    auto may = [&](const P3 &q) { const float a = 1 - (q[1] - pit) / .05f, b = (.15f - fabsf(q[0])) / .05f; return std::max(0.f, std::min(1.f, std::max(a, b))); };
    for (int round = 0; round < 3; round++) { // the middles of the triangles count too
        std::vector<float> need(p.size()); for (size_t i = 0; i < p.size(); i++) need[i] = in(p[i], n[i]);
        for (auto &t : tri) for (int k = 0; k < 4; k++) { const uint32_t a = t[k % 3], b = t[(k + 1) % 3], c = t[(k + 2) % 3]; P3 m, d; for (int j = 0; j < 3; j++) { m[j] = k == 3 ? (p[a][j] + p[b][j] + p[c][j]) / 3 : (p[a][j] + p[b][j]) / 2; d[j] = k == 3 ? (n[a][j] + n[b][j] + n[c][j]) / 3 : (n[a][j] + n[b][j]) / 2; } const float l = sqrtf(dot(d, d)); if (l < .1f) continue; for (float &x : d) x /= l; const float x = in(m, d); need[a] = std::max(need[a], x); need[b] = std::max(need[b], x); if (k == 3) need[c] = std::max(need[c], x); }
        bool any = false; for (size_t i = 0; i < p.size(); i++) if (need[i] > .0005f) { const float x = std::min(need[i], .04f * may(was[i]) - gone[i]); if (x <= 0) continue; gone[i] += x; for (int k = 0; k < 3; k++) p[i][k] = was[i][k] - n[i][k] * gone[i]; any = true; } if (!any) break;
    }
    int moved = 0; for (size_t i = 0; i < s.p.size(); i++) if (gone[of[i]] > 0) { P3 to; for (int k = 0; k < 3; k++) to[k] = s.p[i][k] - n[of[i]][k] * gone[of[i]]; memcpy(&(*shirt)[s.at[i]], &to, 12); moved++; }
    return moved;
}
std::vector<uint8_t> with_hat(Blob body, Blob hat, Blob points, const float *at) { return joined(body, hat, points, at, false); }

// ---- what is hidden in first person ----
// The game hides parts of the player's model by name: MESH_body and MESH_arm behind binoculars, MESH_body and MESH_head with the iDroid,
// and so on. The models of other characters don't have these: everything is in one part, or in ones that only their own scenes know. So their
// pieces are sorted into the three here. Heads go by the texture. The rest goes by the bones: a coat is one piece with its sleeves, so each of its triangles goes where it belongs.
enum { P_BODY, P_ARM, P_HEAD, NP };
static const uint64_t PART[NP] = { 0xff131a166b34ull, 0x92574e74fd8cull, 0x0619a9e88501ull };
#define MESH_MIC 0x3c0e4fbd6492ull // Quiet's microphone, in front of her mouth
#define SKL_LUARM 0x5a22bfd2403full
#define SKL_RUARM 0xf0f4a5c49657ull
static Bytes sorted(Blob f, int *moved) // empty if that is not possible. A model: 64 bytes, what is where (type, how many, where), the lists, the shapes
{
    const uint8_t *d = f.data; memset(moved, 0, NP * sizeof *moved); if (f.size < 64 || memcmp(d, "FMDL", 4)) return {};
    const uint32_t desc = u32(d + 8), n = u32(d + 32), n1 = u32(d + 36), base = u32(d + 40), len = u32(d + 44), shapes = u32(d + 48), shlen = u32(d + 52);
    if (n > 64 || n1 > 8 || (uint64_t)desc + n * 8 + n1 * 12 > base || (uint64_t)base + len > shapes || shapes > f.size || shapes & 15) return {};
    struct List { uint32_t at = 0, n = 0, entry = 0; } l[32]; static const struct { int t; uint32_t size; } NEED[] = { { 0, 48 }, { 1, 8 }, { 2, 32 }, { 3, 48 }, { 4, 16 }, { 5, 68 }, { 6, 4 }, { 7, 4 }, { 9, 8 }, { 10, 8 }, { 11, 4 }, { 14, 16 }, { 17, 8 }, { 21, 8 }, { 22, 8 } };
    for (uint32_t i = 0; i < n; i++) { const uint8_t *h = d + desc + i * 8; if (h[0] < 32) l[h[0]] = { base + u32(h + 4), h[1] * 0x10000u + u16(h + 2), desc + i * 8 }; }
    for (auto &i : NEED) if (!l[i.t].entry || l[i.t].at + (uint64_t)l[i.t].n * i.size > base + (uint64_t)len) return {};
    const List &bones = l[0], &meshes = l[3], &names = l[22], &paths = l[21]; const uint32_t nm = meshes.n; if (names.n > 60000 || !nm || nm > 1000 || l[9].n != nm || l[17].n % nm) return {};
    const uint32_t lods = l[17].n / nm; auto str = [&](uint32_t k) { return k < names.n ? u64(d + names.at + k * 8) & 0xffffffffffffull : 0; };
    std::vector<uint64_t> heads; for (auto t : HEADS) heads.push_back(s_hash((std::string("/Assets/tpp/") + t + ".ftex").c_str()));
    auto is_head = [&](uint32_t mesh) { // by the first texture of its material
        uint32_t m = u16(d + meshes.at + mesh * 48 + 4); if (m >= l[4].n) return false;
        const uint8_t *q = d + l[4].at + m * 16; uint32_t ref = u16(q + 8), tex; if (!q[6] || ref >= l[7].n || (tex = u16(d + l[7].at + ref * 4 + 2)) >= l[6].n) return false;
        uint32_t p = u16(d + l[6].at + tex * 4 + 2); return p < paths.n && std::find(heads.begin(), heads.end(), u64(d + paths.at + p * 8)) != heads.end(); };
    auto part_of = [&](uint32_t b) { for (int k = 0; b < bones.n && k < 100; k++) { const uint8_t *q = d + bones.at + b * 48; uint64_t h = str(u16(q)); if (h == SKL_HEAD) return P_HEAD; if (h == SKL_LUARM || h == SKL_RUARM) return P_ARM; b = u16(q + 2); } return P_BODY; };

    // the shapes: points, what else there is to know about them, and which three make a triangle
    struct { uint64_t at = 0, size = 0; } buf[3]; uint32_t s_entry = 0; for (uint32_t i = 0; i < n1; i++) if (u32(d + desc + n * 8 + i * 12) == 2) s_entry = desc + n * 8 + i * 12;
    bool cut = s_entry && l[14].n == 3; if (cut) for (int i = 0; i < 3; i++) { const uint8_t *q = d + l[14].at + i * 16; buf[i].at = (uint64_t)shapes + u32(d + s_entry + 4) + u32(q + 8); buf[i].size = u32(q + 4); cut = cut && buf[i].at + buf[i].size <= f.size; }
    cut = cut && buf[2].at + buf[2].size == (uint64_t)shapes + u32(d + s_entry + 4) + u32(d + s_entry + 8) && buf[2].at + buf[2].size == f.size && (uint64_t)shapes + shlen == f.size; // the triangles are the last thing in the file, so there can be more of them

    Bytes groups(d + l[1].at, d + l[1].at + l[1].n * 8), strings(d + names.at, d + names.at + names.n * 8), parts, mesh(d + meshes.at, d + meshes.at + nm * 48), form(d + l[9].at, d + l[9].at + nm * 8), range(d + l[17].at, d + l[17].at + l[17].n * 8), more;
    int mine[NP] = { -1, -1, -1 }; for (uint32_t g = 0; g < l[1].n; g++) for (int p = 0; p < NP; p++) if (str(u16(&groups[g * 8])) == PART[p]) return {}; // it is made for a player
    auto group_of = [&](int p) { if (mine[p] < 0) { uint8_t g[8]; memcpy(g, d + l[1].at, 8); uint16_t id = (uint16_t)(strings.size() / 8), zero[2] = { 0, 0 }; memcpy(g, &id, 2); memcpy(g + 2, zero, 4); mine[p] = (int)groups.size() / 8; groups.insert(groups.end(), g, g + 8); strings.insert(strings.end(), (uint8_t *)&PART[p], (uint8_t *)&PART[p] + 8); } return (uint16_t)mine[p]; };
    struct Piece { uint32_t mesh; int g; const uint8_t *part; }; std::vector<Piece> pieces;
    for (uint32_t i = 0; i < l[2].n; i++) {
        const uint8_t *p = d + l[2].at + i * 32; const uint32_t g = u16(p + 4), c = u16(p + 6), first = u16(p + 8); if (g >= l[1].n || first + c > nm) return {};
        const bool hidden = u16(d + l[1].at + g * 8 + 2) != 0; const uint64_t name = str(u16(d + l[1].at + g * 8)); // hidden: off until the game shows it, by its own name
        for (uint32_t m = first; m < first + c; m++) {
            if (hidden) { pieces.push_back({ m, (int)g, p }); continue; }
            if (name == MESH_MIC || is_head(m)) { pieces.push_back({ m, group_of(P_HEAD), p }); moved[P_HEAD]++; continue; }
            const uint8_t *q = d + meshes.at + m * 48; const uint32_t bg = u16(q + 6), points = u16(q + 10), start = u32(q + 16), fr = u32(q + 24); if (bg >= l[5].n || fr + lods > l[17].n) return {};
            const uint8_t *b = d + l[5].at + bg * 68; const uint32_t nb = std::min<uint32_t>(u16(b + 2), 32); int where[32] = {}, seen[NP] = {}; for (uint32_t k = 0; k < nb; k++) seen[where[k] = part_of(u16(b + 4 + k * 2))]++;
            const int most = seen[P_ARM] * 2 > (int)nb ? P_ARM : seen[P_HEAD] * 2 > (int)nb ? P_HEAD : P_BODY; int kinds = 0; for (int s : seen) kinds += s > 0;
        bool ok = cut && kinds > 1; const uint8_t *weight = nullptr, *index = nullptr; uint32_t step = 0;
            if (ok) { // where its weights are
                const uint8_t *a = d + l[9].at + m * 8; uint32_t ff = u16(a + 4), fv = u16(a + 6); ok = (uint64_t)ff + a[0] <= l[10].n;
                for (int k = 0; ok && k < a[0]; k++) { const uint8_t *z = d + l[10].at + (ff + k) * 8; if (z[0] > 1 || fv + z[1] > l[11].n || !z[2] || u32(z + 4) + (uint64_t)points * z[2] > buf[z[0]].size) { ok = false; break; }
                    for (int j = 0; j < z[1]; j++, fv++) { const uint8_t *v = d + l[11].at + fv * 4; if (u16(v + 2) + 4u > z[2]) continue; const uint8_t *at = d + buf[z[0]].at + u32(z + 4) + u16(v + 2); if (v[0] == 1 && v[1] == 8) weight = at, step = z[2]; else if (v[0] == 7 && v[1] == 9) index = at; } }
                ok = ok && weight && index;
            }
            Bytes kind(ok ? points : 0); for (uint32_t k = 0; k < kind.size(); k++) { uint32_t sum[NP] = {}; for (int j = 0; j < 4; j++) if (uint8_t w = weight[k * step + j]) { uint32_t x = index[k * step + j]; if (x >= nb) { ok = false; break; } sum[where[x]] += w; } kind[k] = sum[P_ARM] > sum[P_BODY] + sum[P_HEAD] ? P_ARM : sum[P_HEAD] > sum[P_BODY] + sum[P_ARM] ? P_HEAD : P_BODY; }
            std::vector<uint8_t> to[NP]; std::vector<uint32_t> count[NP]; // the triangles of each part, for every level of detail
            for (uint32_t z = 0; ok && z < lods; z++) {
                const uint8_t *r = d + l[17].at + (fr + z) * 8; const uint64_t s = (uint64_t)start + u32(r), e = s + u32(r + 4); if (e * 2 > buf[2].size || u32(r + 4) % 3) { ok = false; break; }
                for (int p = 0; p < NP; p++) count[p].push_back((uint32_t)to[p].size() / 2);
                for (uint64_t k = s; k < e; k += 3) { const uint8_t *t = d + buf[2].at + k * 2; uint32_t v[3] = { u16(t), u16(t + 2), u16(t + 4) }; if (std::max({ v[0], v[1], v[2] }) >= points) { ok = false; break; } int c2[NP] = {}; for (uint32_t x : v) c2[kind[x]]++; int p = c2[P_ARM] > 1 ? P_ARM : c2[P_HEAD] > 1 ? P_HEAD : P_BODY; to[p].insert(to[p].end(), t, t + 6); }
            }
            int used = 0, only = most; for (int p = 0; ok && p < NP; p++) if (!to[p].empty()) used++, only = p;
            if (!ok || used < 2) { pieces.push_back({ m, group_of(only), p }); moved[only]++; continue; }
            bool first_one = true; for (int k = 0; k < NP; k++) if (!to[k].empty()) {
                uint32_t id = m, at = (uint32_t)((buf[2].size + more.size()) / 2), fi = fr; count[k].push_back((uint32_t)to[k].size() / 2);
                if (!first_one) { id = (uint32_t)mesh.size() / 48; fi = (uint32_t)range.size() / 8; mesh.insert(mesh.end(), q, q + 48); Bytes own(d + l[9].at + m * 8, d + l[9].at + m * 8 + 8); form.insert(form.end(), own.begin(), own.end()); range.resize(range.size() + lods * 8); }
                first_one = false; uint16_t id16 = (uint16_t)id; uint32_t c0 = count[k][1] - count[k][0]; memcpy(&mesh[id * 48 + 8], &id16, 2); memcpy(&mesh[id * 48 + 16], &at, 4); memcpy(&mesh[id * 48 + 20], &c0, 4); memcpy(&mesh[id * 48 + 24], &fi, 4);
                for (uint32_t z = 0; z < lods; z++) { uint32_t r[2] = { count[k][z], count[k][z + 1] - count[k][z] }; memcpy(&range[(fi + z) * 8], r, 8); }
                more.insert(more.end(), to[k].begin(), to[k].end()); pieces.push_back({ id, group_of(k), p }); moved[k]++;
            }
        }
    }
    if (mesh.size() / 48 > 1000) return {};
    std::stable_sort(pieces.begin(), pieces.end(), [](auto &a, auto &b) { return a.g != b.g ? a.g < b.g : a.mesh < b.mesh; });
    for (size_t i = 0; i < pieces.size(); ) { // those that follow each other are listed together
        size_t e = i + 1; while (e < pieces.size() && pieces[e].g == pieces[i].g && pieces[e].mesh == pieces[e - 1].mesh + 1) e++;
        uint8_t o[32]; memcpy(o, pieces[i].part, 32); uint16_t v[3] = { (uint16_t)pieces[i].g, (uint16_t)(e - i), (uint16_t)pieces[i].mesh }; memcpy(o + 4, v, 6); memcpy(o + 16, &mesh[pieces[i].mesh * 48 + 24], 4); parts.insert(parts.end(), o, o + 32); i = e;
    }
    more.resize((more.size() + 15) & ~(size_t)15); Bytes sizes(d + l[14].at, d + l[14].at + l[14].n * 16); if (!more.empty()) { uint32_t z = (uint32_t)(buf[2].size + more.size()); memcpy(&sizes[36], &z, 4); }
    Bytes o(d, d + shapes); auto put_list = [&](int t, const Bytes &b, uint32_t size) { uint32_t at = (uint32_t)o.size() - base, count = (uint32_t)b.size() / size; uint16_t c = (uint16_t)count; o[l[t].entry + 1] = (uint8_t)(count >> 16); memcpy(&o[l[t].entry + 2], &c, 2); memcpy(&o[l[t].entry + 4], &at, 4); o.insert(o.end(), b.begin(), b.end()); o.resize((o.size() + 15) & ~(size_t)15); };
    put_list(1, groups, 8); put_list(2, parts, 32); put_list(22, strings, 8);
    if (!more.empty()) { put_list(3, mesh, 48); put_list(9, form, 8); put_list(17, range, 8); put_list(14, sizes, 16); uint32_t a = u32(d + s_entry + 8) + (uint32_t)more.size(), b = shlen + (uint32_t)more.size(); memcpy(&o[s_entry + 8], &a, 4); memcpy(&o[52], &b, 4); }
    uint32_t at = (uint32_t)o.size(), size = at - base; memcpy(&o[44], &size, 4); memcpy(&o[48], &at, 4); o.insert(o.end(), d + shapes, d + f.size); o.insert(o.end(), more.begin(), more.end()); return o;
}

// ---- putting a pack together ----
typedef std::vector<std::pair<std::string, Blob>> Files;
static void collect(void *arg, const char *name, const uint8_t *d, uint32_t n) { std::string s = name; for (auto &c : s) if (c == '\\') c = '/'; if (s.empty() || s[0] != '/') s = "/" + s; ((Files *)arg)->push_back({ s, { d, n } }); }
static const std::pair<std::string, Blob> *file(const Files &f, const std::string &end) { for (auto &i : f) if (ends(i.first, end)) return &i; return nullptr; }
const char *extra_how() { return g_set.hat ? g_set.skull ? "with his hat and a moving coat" : "with his hat and a stiff coat" : g_set.skull ? "with a moving coat" : "with a stiff coat"; }
void extra_again() { std::lock_guard<std::mutex> lk(s_mtx); for (auto &x : s_extra) if (!x.add.empty()) x.st = 0; } // Skull Face
static bool make(Made &x) // s_mtx held
{
    if (x.st) return x.st > 0;
    const bool cloth = g_set.skull && !x.add.empty(), hat = x.id == LOOK_SKHAT;
    x.st = -1; const uint64_t low = (1ull << 51) - 1; const char *why = nullptr; const std::string m = x.model; Files bf, bd, sf, sd, of, od; Bytes points, parts; std::string what;
    std::vector<uint8_t *> hold; auto read = [&](uint64_t h, Files *f) { size_t n = 0; uint8_t *d = game_read(h, &n); hold.push_back(d); if (!d || !fpk_check(d, n) || !fpk_list({ d, n }, collect, f)) { why = "its files are not there"; return Blob{}; } return Blob{ d, n }; };
    const uint64_t d_type = s_hash("/Assets/x.fpkd") & ~low; std::string from = x.from; Files unused; Blob base = read(x.base, &bf); read((x.base & low) | d_type, &bd); read(s_hash((from + ".fpk").c_str()), &sf); read(s_hash((from + ".fpkd").c_str()), &sd); Blob fatigues = read(PACK_FATIGUES, &unused);
    if (!why) do {
        why = "a part of it is missing"; auto model = file(sf, "/" + m + ".fmdl"), cnp = file(sf, "/" + m + ".fcnp"), help = file(sf, "/" + m + ".frdv"), lip = file(sf, ".ladb"), bp = file(bd, ".parts"), sp = file(sd, "/" + m + "_v00.parts"); auto was = file(bf, ".fcnp");
        if (!model || !cnp || !help || !bp || !sp || !was) break;
        // attachment points: what the player's own model has, then what the fatigues have
        points.assign(cnp->second.data, cnp->second.data + cnp->second.size);
        for (Blob donor : { base, fatigues }) {
            Bytes p = pack_of({ { model->first, model->second }, { cnp->first, { points.data(), points.size() } } }, false); std::string w; Bytes add = points_fix({ p.data(), p.size() }, donor, &w); Files a; if (!add.empty() && fpk_list({ add.data(), add.size() }, collect, &a) && a.size() == 1) { points.assign(a[0].second.data, a[0].second.data + a[0].second.size); what += (what.empty() ? "" : ", ") + w; }
        }
        why = "its setup could not be read"; Fox f = fox_read(bp->second), g = fox_read(sp->second); if (!f.ok || !g.ok) break;
        const std::string old = was->first.substr(was->first.rfind('/')); const std::string stem = old.substr(0, old.size() - 5);
        why = "its setup is different"; bool ok = swap_str(f, stem + ".fmdl", find_str(g, "/" + m + ".fmdl")) && swap_str(f, stem + ".frdv", find_str(g, "/" + m + ".frdv")) && (!lip || swap_str(f, ".ladb", find_str(g, ".ladb"))) && swap_str(f, old, x.fcnp);
        for (auto &s : x.swap) ok = ok && swap_str(f, std::string("/") + s.first, find_str(g, std::string("/") + s.second));
        for (auto &s : x.drop) ok = ok && drop_ent(f, std::string("/") + s);
        for (auto a : x.add) if (cloth) ok = ok && add_ent(f, g, a);
        ok = ok && swap_str(f, bp->first.substr(bp->first.rfind('/')), x.parts); swap_str(f, sp->first.substr(sp->first.rfind('/')), x.parts); // its parts point at each other by the name of the file
        if (!ok) break;
        parts = fox_write(f, bp->second);
        for (auto &i : bf) if (!ends(i.first, stem + ".fmdl") && !ends(i.first, ".fcnp") && !ends(i.first, stem + ".frdv") && (!lip || !ends(i.first, ".ladb"))) of.push_back(i);
        Blob whole = model->second; Bytes top; if (hat) { auto a = file(sf, "/wsp0_eqhd0_def.fmdl"); if (a) top = with_hat(whole, a->second, cnp->second, nullptr); if (top.empty()) put("! look: his hat does not fit on the model"); else whole = { top.data(), (uint32_t)top.size() }; }
        int moved[NP]; Bytes body = sorted(whole, moved); if (!body.empty()) of.push_back({ model->first, { body.data(), body.size() } }); else of.push_back({ model->first, whole }); of.push_back({ x.fcnp.second, { points.data(), points.size() } }); of.push_back(*help); if (lip) of.push_back(*lip); // without one of its own, the mouth moves like the player's
        for (auto &i : bd) { bool gone = ends(i.first, ".parts"); for (auto &s : x.swap) gone |= ends(i.first, std::string("/") + s.first); for (auto &s : x.drop) gone |= ends(i.first, std::string("/") + s); if (!gone) od.push_back(i); }
        for (auto &s : x.swap) if (auto i = file(sd, std::string("/") + s.second)) od.push_back(*i); else ok = false;
        if (cloth) { auto a = file(sf, "/" + m + ".fclo"), b = file(sd, "/" + m + ".clo"); if (a && b) { of.push_back(*a); od.push_back(*b); } else ok = false; }
        od.push_back({ x.parts.second, { parts.data(), parts.size() } }); why = "a part of it is missing"; if (!ok) break;
        size_t n = 0; uint8_t *t = game_read(s_hash((from + ".pftxs").c_str()), &n); hold.push_back(t); if (!textures(t, n)) { why = "its textures are not there"; break; }
        Bytes tex(t, t + n);
        if (x.id == LOOK_HOSP) only(tex, wanted(model->second));
        if (x.more) {
            t = game_read(s_hash((std::string(x.more) + ".pftxs").c_str()), &n); hold.push_back(t);
            if (!textures(t, n)) { why = "its textures are not there"; break; }
            uint32_t c = u32(&tex[24]) + u32(t + 24); tex.insert(tex.end(), t + 32, t + n); uint32_t z = (uint32_t)tex.size() - 16; memcpy(&tex[20], &z, 4); memcpy(&tex[24], &c, 4);
        }
        if (hat && !top.empty()) { int there = 0; for (auto t : { "bsm", "nrm", "srm" }) { uint64_t h = s_hash((std::string("/Assets/tpp/chara/wsp/Pictures/wsp0_eqhd0_def_") + t + ".ftex").c_str()); for (size_t at = 32; at + 20 <= tex.size() && !memcmp(&tex[at], "FTEX", 4); at += std::max(20u, u32(&tex[at + 4]))) there += u64(&tex[at + 8]) == h; } put("look: his hat is on, %d of its 3 textures are there", there); }
        // The game loads the files of a pack in order, by type, and what a file needs has to be there. If not, the model comes out empty and the game crashes
        std::stable_sort(of.begin(), of.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 0) < fpk_rank(b.first.c_str(), 0); });
        std::stable_sort(od.begin(), od.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 1) < fpk_rank(b.first.c_str(), 1); });
        put("look: %s: %d pieces of the body, %d of the arms and %d of the head", x.name, moved[P_BODY], moved[P_ARM], moved[P_HEAD]); x.pack[0] = pack_of(of, false); x.pack[1] = pack_of(od, true); x.pack[2] = std::move(tex); x.st = 1;
    } while (0);
    for (auto d : hold) free(d);
    if (x.st > 0) put("look: %s made (%u, %u and %u bytes), points: %s%s", x.name, (unsigned)x.pack[0].size(), (unsigned)x.pack[1].size(), (unsigned)x.pack[2].size(), what.empty() ? "nothing missing" : what.c_str(), x.add.empty() ? "" : cloth ? ", moving coat" : ", stiff coat"); else feed("! The look %s could not be made: %s", x.name, why);
    return x.st > 0;
}
uint64_t extra_file(int id, int what) { std::lock_guard<std::mutex> lk(s_mtx); for (auto &x : s_extra) if (x.id == id && s_hash && make(x)) return x.hash[what ? 3 : 0]; return 0; }
const uint8_t *extra_pack(uint64_t h, size_t *size)
{
    for (auto &x : s_extra) for (int i = 0; i < 3; i++) if (h && h == x.hash[i]) { std::lock_guard<std::mutex> lk(s_mtx); if (!make(x)) return nullptr; *size = x.pack[i].size(); return x.pack[i].data(); }
    return nullptr;
}

// ---- the outfits of Metal Gear Online, for the avatar (gear.cpp) ----
// They are made for the bodies of that game, which have the same bones as the ones here, only fewer: this game's have more for weapons, pouches
// and the face. So such an outfit gets the bones of the fatigues, in their order, because other files go by that, and its points get the new numbers.
static Bytes dressed(Blob bones, Blob outfit, Blob head) // head: a woman's, or nothing. The bones of a face are where they are in it. Her arms are 4 cm further in, so the bones go where the outfit has them, and the ones that only this game has move along
{
    const bool her = head.size != 0; const Model a(bones), b(outfit), face(head); if (!a.ok || !b.ok || (her && !face.ok)) return {}; std::map<uint64_t, const uint8_t *> hers; if (her) for (uint32_t i = 0; i < face.l[0].n; i++) if (const uint32_t w = u16(face.at(0, i, 48)); w < face.l[22].n) hers[u64(face.at(22, w, 8)) & 0xffffffffffffull] = face.at(0, i, 48);
    auto copy = [](const Model &m, int t, uint32_t z) { return Bytes(m.at(t, 0, z), m.at(t, 0, z) + m.l[t].n * z); };
    Bytes names = copy(b, 22, 8), list = copy(a, 0, 48), boxes = copy(a, 13, 32), groups = copy(b, 5, 68); const uint64_t LOW = 0xffffffffffffull;
    auto name = [&](uint64_t h) { for (uint32_t i = 0; i < names.size() / 8; i++) if (!((u64(&names[i * 8]) ^ h) & LOW)) return i; names.insert(names.end(), (uint8_t *)&h, (uint8_t *)&h + 8); return (uint32_t)names.size() / 8 - 1; };
    auto put16 = [](uint8_t *p, uint32_t v) { const uint16_t x = (uint16_t)v; memcpy(p, &x, 2); }; std::map<uint64_t, uint32_t> where;
    for (uint32_t i = 0; i < a.l[0].n; i++) { const uint32_t w = u16(a.at(0, i, 48)); if (w >= a.l[22].n) return {}; const uint64_t h = u64(a.at(22, w, 8)); where[h & LOW] = i; put16(&list[i * 48], name(h)); }
    std::vector<uint32_t> now(b.l[0].n); std::vector<bool> set(a.l[0].n);
    for (uint32_t i = 0; i < b.l[0].n; i++) {
        const uint8_t *q = b.at(0, i, 48); const uint32_t w = u16(q), up = u16(q + 2), box = u16(q + 4); if (w >= b.l[22].n || box >= b.l[13].n) return {}; const uint64_t h = u64(b.at(22, w, 8)) & LOW; const auto f = where.find(h);
        if (f == where.end()) { if (up != 0xffff && up >= i) return {}; now[i] = (uint32_t)list.size() / 48; where[h] = now[i]; list.insert(list.end(), q, q + 48); uint8_t *n = &list[now[i] * 48]; put16(n + 2, up == 0xffff ? up : now[up]); put16(n + 4, (uint32_t)boxes.size() / 32); boxes.insert(boxes.end(), b.at(13, box, 32), b.at(13, box, 32) + 32); continue; }
        now[i] = f->second; if (her && now[i] < set.size()) { memcpy(&list[now[i] * 48 + 16], q + 16, 32); set[now[i]] = true; } const uint32_t to = u16(&list[now[i] * 48 + 4]); if (to * 32 + 32u > boxes.size()) return {}; // it takes the room of both
        for (int s = 0; s < 2; s++) for (int c = 0; c < 3; c++) { float x, y; memcpy(&x, &boxes[to * 32 + s * 16 + c * 4], 4); memcpy(&y, b.at(13, box, 32) + s * 16 + c * 4, 4); x = s ? std::min(x, y) : std::max(x, y); memcpy(&boxes[to * 32 + s * 16 + c * 4], &x, 4); }
    }
    if (her) for (uint32_t i = 0; i < set.size(); i++) if (const uint32_t up = u16(&list[i * 48 + 2]); !set[i] && up < i) {
        if (const auto f = hers.find(u64(a.at(22, u16(a.at(0, i, 48)), 8)) & LOW); f != hers.end()) { for (int c = 0; c < 3; c++) { float x, y; memcpy(&x, f->second + 32 + c * 4, 4); memcpy(&y, &list[up * 48 + 32 + c * 4], 4); memcpy(&list[i * 48 + 32 + c * 4], &x, 4); x -= y; memcpy(&list[i * 48 + 16 + c * 4], &x, 4); } continue; }
        for (int c = 0; c < 3; c++) { float x, y, z; memcpy(&x, &list[up * 48 + 32 + c * 4], 4); memcpy(&y, a.at(0, up, 48) + 32 + c * 4, 4); memcpy(&z, &list[i * 48 + 32 + c * 4], 4); z += x - y; memcpy(&list[i * 48 + 32 + c * 4], &z, 4); }
    }
    if (her && a.l[0].n > 6) { float x; memcpy(&x, &list[6 * 48 + 16], 4); if (fabsf(x - .12f) < 1e-5f) memcpy(&list[6 * 48 + 16], &HER_ARM, 4); }
    if (list.size() / 48 > 255) return {}; for (uint32_t g = 0; g < b.l[5].n; g++) for (int k = 0, n = u16(&groups[g * 68 + 2]); k < n && k < 32; k++) { uint8_t *p = &groups[g * 68 + 4 + k * 2]; if (u16(p) >= now.size()) return {}; put16(p, now[u16(p)]); }
    Bytes o(b.d, b.d + b.shapes); const std::pair<int, std::pair<const Bytes *, uint32_t>> out[] = { { 0, { &list, 48 } }, { 5, { &groups, 68 } }, { 13, { &boxes, 32 } }, { 22, { &names, 8 } } };
    for (auto &t : out) { uint32_t e = 0; for (uint32_t i = 0; i < b.n; i++) if (o[b.desc + i * 8] == t.first) e = b.desc + i * 8; const uint32_t c = (uint32_t)t.second.first->size() / t.second.second, at = (uint32_t)o.size() - b.base; o[e + 1] = (uint8_t)(c >> 16); put16(&o[e + 2], c); memcpy(&o[e + 4], &at, 4); o.insert(o.end(), t.second.first->begin(), t.second.first->end()); o.resize((o.size() + 15) & ~(size_t)15); }
    const uint32_t shapes = (uint32_t)o.size(), len = shapes - b.base; memcpy(&o[44], &len, 4); memcpy(&o[48], &shapes, 4); o.insert(o.end(), b.d + b.shapes, b.d + b.size); return o;
}
Str fox_name(const Bytes &setup, const char *end) { const Fox s = fox_read({ setup.data(), (uint32_t)setup.size() }); return find_str(s, end); } // a name that is in a setup file, and its hash
#define BODY "/Assets/tpp/parts/chara/cg/cg_mgobody_v00.parts"
uint64_t body_file(int what) { return s_hash ? s_hash(what == 3 ? BODY : (std::string("/Assets/tpp/pack/player/parts/plparts_cg_mgobody") + (what == 0 ? ".fpk" : what == 1 ? ".fpkd" : ".pftxs")).c_str()) : 0; }
const char *body_pack(const Bytes &model, const Bytes &over, const Bytes &sim, const Bytes &pics, Bytes *to, const Str *lips, const Bytes *lip_data, const Bytes *head) // the pack of the fatigues with another body in it. over: a part of it that is a model of its own. null, or what went wrong
{
    static const Str MODEL = { 0x95ad72ce5491, "/Assets/tpp/chara/cg/cg_mgobody_def.fmdl" }, PARTS = { 0x6dc7be7399d9, BODY };
    const uint64_t low = (1ull << 51) - 1; uint8_t *d[3]; size_t n[3] = {}; for (int i = 0; i < 3; i++) d[i] = game_read((PACK_FATIGUES & low) | (body_file(i) & ~low), &n[i]); struct Free { uint8_t **d; ~Free() { for (int i = 0; i < 3; i++) free(d[i]); } } hold = { d }; Files f, g, of, od;
    for (int i = 0; i < 2; i++) if (!d[i] || !fpk_check(d[i], n[i]) || !fpk_list({ d[i], (uint32_t)n[i] }, collect, i ? &g : &f)) return "the fatigues could not be read";
    if (!textures(d[2], n[2])) return "the textures of the fatigues could not be read"; auto was = file(f, "/sna0_main0_def.fmdl"), setup = file(g, ".parts"); if (!was || !setup) return "the fatigues are other ones"; // a mod can have changed them
    Bytes body = dressed(was->second, { model.data(), (uint32_t)model.size() }, head ? Blob{ head->data(), (uint32_t)head->size() } : Blob{}); if (body.empty()) return "its bones don't fit"; if (!over.empty()) { static const float HERE[3] = {}; Bytes both = joined({ body.data(), (uint32_t)body.size() }, { over.data(), (uint32_t)over.size() }, {}, HERE, true); if (both.empty()) return "the shirt doesn't fit it"; body.swap(both); } Fox x = fox_read(setup->second); if (!x.ok) return "the setup of the fatigues could not be read";
    if (!swap_str(x, "/sna0_main0_def.fmdl", MODEL) || !swap_str(x, setup->first.substr(setup->first.rfind('/')), PARTS)) return "the setup of the fatigues is another one"; if (!swap_str(x, "Knock", { 0xbb7095d4e8d, "Xnock" })) put("! gear: the sparks of knocking stay"); if (!swap_str(x, "EmblemFlare", { 0xad0eb45b9883, "XmblemFlare" })) put("! gear: the glow of the emblem stays"); /* the effects on the player go by such names. There is no metal arm in it, and no emblem of the Diamond Dogs that glows on the left one */ Str SIM = { 0, "" }; if (!sim.empty()) { const Fox s = fox_read({ sim.data(), (uint32_t)sim.size() }); SIM = find_str(s, ".sim"); } // it looks for what is in it by its own name, so it keeps that
    const bool swings = !sim.empty() && SIM.first && swap_str(x, "/sna0_main0_body.sim", SIM); const bool talks = lips && lips->first && lip_data && !lip_data->empty() && swap_str(x, "/sna0.ladb", *lips); const Bytes parts = fox_write(x, setup->second);
    std::vector<uint64_t> want = wanted({ over.data(), (uint32_t)over.size() }); for (auto &i : f) if (!ends(i.first, "/sna0_main0_def.fmdl") && !(talks && ends(i.first, "/sna0.ladb"))) { of.push_back(i); if (ends(i.first, ".fmdl")) for (uint64_t t : wanted(i.second)) want.push_back(t); } of.push_back({ MODEL.second, { body.data(), (uint32_t)body.size() } }); if (talks) of.push_back({ lips->second, { lip_data->data(), (uint32_t)lip_data->size() } });
    for (auto &i : g) if (!ends(i.first, ".parts") && !(swings && ends(i.first, "/sna0_main0_body.sim"))) od.push_back(i); od.push_back({ PARTS.second, { parts.data(), (uint32_t)parts.size() } }); if (swings) od.push_back({ SIM.second, { sim.data(), (uint32_t)sim.size() } });
    std::stable_sort(of.begin(), of.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 0) < fpk_rank(b.first.c_str(), 0); }); std::stable_sort(od.begin(), od.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 1) < fpk_rank(b.first.c_str(), 1); });
    Bytes t(d[2], d[2] + 32); uint32_t c = 0; std::set<uint64_t> there; auto take = [&](const uint8_t *p, size_t size, size_t at, bool all) { while (at + 20 <= size && !memcmp(p + at, "FTEX", 4)) { const uint32_t z = u32(p + at + 4); if (z < 20 || at + z > size) break; if ((all || std::find(want.begin(), want.end(), u64(p + at + 8)) != want.end()) && there.insert(u64(p + at + 8)).second) { t.insert(t.end(), p + at, p + at + z); c++; } at += z; } };
    take(d[2], n[2], 32, false); take(pics.data(), pics.size(), 0, true); const uint32_t z = (uint32_t)t.size() - 16; memcpy(&t[20], &z, 4); memcpy(&t[24], &c, 4);
    to[0] = pack_of(of, false); to[1] = pack_of(od, true); to[2] = std::move(t); return to[0].empty() || to[1].empty() ? "the pack could not be put together" : nullptr;
}
