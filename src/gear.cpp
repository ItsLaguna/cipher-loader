// What the avatar wears from Metal Gear Online. A piece is a model there, with a small file (.fv2) that says how it goes on a character. This
// game puts the hair of the avatar on in the same way, out of a pack of its own for each haircut. So the pieces go into those packs, in memory:
// - what covers the eyes moves with the bones of the head: it is one more model in the pack, and one more line in the .fv2.
// - a hat hangs from a point of the head that this game's avatar does not have. It is put into the model of the hair, like Skull Face's (extra.cpp).
// Snake and the soldiers don't use these packs. Everything is read from the copy of Metal Gear Online that is installed.
#include <cmath>
#include "common.h"
#include "fpk.h"
#include "points.h"
#include <algorithm>
#include <zlib.h>
#include <mutex>
typedef std::vector<uint8_t> Bytes;
bool gear_can_woman();
namespace {
enum { BALD = 1, NO_HORN = 2, NO_EYES = 4, BAND = 8, BEARD = 16, HEAD = 32, STRIP = 64, NOTHING = 128, MANY = 256, ALONE = 512, SKIN = 1024 }; // under it the hair and the horn are left out, and nothing goes on the eyes with it. BAND: see show_band.
// ALONE: an outfit that vests don't go over, see fits(). SKIN: some of the skin shows.
// BEARD: the beard is left out too. HEAD: the whole head is, the piece has one. STRIP: the hair that is where a band goes. These are the rules of Metal Gear Online's own code
const GearPiece HATS[] = {
    { "none", "None (no horn)", nullptr, nullptr, NOTHING | NO_HORN }, { "hat_m22", "Afro", "com_c04", nullptr, BALD | NO_HORN }, { "hat_m17", "Alert!", nullptr, nullptr, NO_HORN }, { "teh_m04", "Armored Respirator", "com_c06", nullptr, MANY | BALD | BEARD | NO_HORN | NO_EYES },
    { "hat_m21", "Bandana", "com_c32", nullptr, BAND | NO_HORN }, { "hat_m00", "Baseball Cap", "com_c24", nullptr, BALD | NO_HORN }, { "hat_m02", "Beret", "com_c20", nullptr, BALD | NO_HORN },
    { "hat_m14", "Boxman", nullptr, nullptr, NO_HORN | NO_EYES }, { "hat_m03", "Busker Cap", "com_c22", nullptr, BALD | NO_HORN }, { "hat_m19", "Candy The Clown", nullptr, nullptr, BALD | BEARD | NO_HORN | NO_EYES },
    { "hat_m04", "Croc Cap", nullptr, nullptr, NO_HORN }, { "hat_m11", "Divine Equine", nullptr, nullptr, NO_HORN }, { "hat_m06", "Fishy Business", nullptr, nullptr, NO_HORN },
    { "teh_m00", "Heavy Respirator", "com_c16", "teh_c00", BALD | BEARD | NO_HORN | NO_EYES }, { "teh_m01", "Helmet And Visor", "com_c22", "teh_c05", MANY | BALD | NO_HORN | NO_EYES }, { "reh_m00", "Integrated Headset", "com_c05", "reh_c00", STRIP | BEARD | NO_HORN | NO_EYES },
    { "hat_m20", "Ishmael", "com_c12", nullptr, BALD | BEARD | NO_HORN | NO_EYES }, { "hat_m15", "Maverick", "com_c20", nullptr, BALD | NO_HORN }, { "hat_m13", "Metal Gear RAY", nullptr, nullptr, NO_HORN | NO_EYES },
    { "hat_m09", "Metal Gear REX", nullptr, nullptr, NO_HORN | NO_EYES }, { "hat_m16", "Outback Poacher", nullptr, nullptr, BALD | NO_HORN }, { "reh_m01", "Pilot Headset", "com_c15", nullptr, NO_HORN | NO_EYES },
    { "inh_m02", "Plated Ski Mask", "com_c06", "inh_c08", BALD | BEARD | NO_HORN | NO_EYES }, { "reh_m04", "Plated Ski Mask with NVG", "com_c06", "reh_c10", BALD | BEARD | NO_HORN | NO_EYES }, { "hat_m23", "Ponytail", "com_c23", nullptr, BALD | NO_HORN },
    { "inh_m03", "Reinforced Face Mask", "com_c06", "inh_c10", BALD | BEARD | NO_HORN | NO_EYES }, { "inh_m01", "Respirator", "com_c06", "inh_c03", BALD | BEARD | NO_HORN | NO_EYES }, { "hat_m08", "Ricky", nullptr, nullptr, NO_HORN | NO_EYES },
    { "hat_m01", "Skull Cap", "com_c06", nullptr, BALD | NO_HORN }, { "hat_m10", "Snorkel", nullptr, nullptr, NO_EYES }, { "hat_m12", "Stogie Bear", nullptr, nullptr, NO_HORN | NO_EYES },
    { "inh_m04", "Survivor Mask", "com_c06", nullptr, BALD | BEARD | NO_HORN | NO_EYES }, { "inh_m00", "Tactical Mask", "com_c06", "inh_c00", BALD | BEARD | NO_HORN | NO_EYES }, { "reh_m03", "Targeting Headset", "com_c05", "reh_c08", BALD | HEAD | NO_HORN | NO_EYES },
    { "reh_m02", "Targeting Monocle", "com_c05", "reh_c04", BALD | BEARD | NO_HORN | NO_EYES }, { "hat_m05", "The Cephalopod", nullptr, nullptr, NO_HORN | NO_EYES }, { "teh_m02", "Typhoon Type-K", "com_c22", nullptr, BALD | NO_HORN | NO_EYES },
    { "teh_m03", "V0-R 3.ES", "com_c06", "teh_c07", BALD | HEAD | NO_HORN | NO_EYES }, { "hat_m07", "Visitor", nullptr, nullptr, NO_HORN | NO_EYES }, { "hat_m18", "Who is there?", nullptr, nullptr, NO_HORN },
    { "ins_m01", "Sneaking Mask", "com_c06", "ins_c03", BALD | HEAD | NO_HORN | NO_EYES }, { "res_m01", "Ghillie Hood", "com_c05", "res_c03", MANY | BALD | BEARD | NO_HORN | NO_EYES }, { "tes_m01", "Battle Helmet", "com_c63", "tes_c03", MANY | BALD | NO_HORN | NO_EYES } };
const GearPiece EYES[] = {
    { "eye_m00", "Aviators", nullptr, nullptr, 0 }, { "eye_m04", "Eyepatch", "com_c06", nullptr, 0 }, { "eye_m05", "J.F.REY Hideo Gear", nullptr, nullptr, 0 },
    { "eye_m01", "J.F.REY Ocelot Gear", nullptr, nullptr, 0 }, { "eye_m02", "Pilot Goggles", "com_c09", nullptr, 0 }, { "eye_m03", "Ski Goggles", "com_c06", nullptr, 0 } };
// What goes over the chest hangs on the bones of the body, which are the same ones here. The game puts it on with the hair, like the other pieces
const GearPiece CHEST[] = {
    { "rec_m03", "Canvas Jacket", "com_c22", "rec_c09", MANY }, { "tec_m02", "Carrier Vest", "com_c22", "tec_c06", 0 }, { "inc_m06", "Chest Rig", "com_c01", nullptr, MANY },
    { "inc_m00", "Cold Weather Vest", "com_c06", "inc_c00", 0 }, { "inc_m03", "Heavy Chest Plate", "com_c06", "inc_c09", 0 }, { "tec_m04", "Heavy Magazine Vest", "com_c13", "tec_c12", 0 },
    { "tec_m01", "Heavy Plated Vest", "com_c22", "tec_c03", 0 }, { "tec_m00", "Interwoven Vest", "com_c22", "tec_c00", 0 }, { "inc_m01", "Minimalist Vest", "com_c15", "inc_c03", 0 },
    { "inc_m07", "Plate Vest", "com_c22", nullptr, MANY }, { "rec_m04", "Recon Vest", "com_c01", "rec_c12", MANY }, { "inc_m04", "Rib Cage Vest", "com_c06", "inc_c12", 0 },
    { "tec_m03", "Rigid Blast Vest", "com_c06", "tec_c09", 0 }, { "rec_m00", "Shoulder Hoodie", "com_c22", "rec_c00", MANY }, { "inc_m02", "Stealth Armor", "com_c01", "inc_c06", 0 },
    { "rec_m01", "Tactical Hoodie", "com_c05", "rec_c03", MANY }, { "rec_m02", "Tactical Scarf", "com_c51", "rec_c06", MANY }, { "inc_m05", "Tactical Vest", "com_c06", nullptr, MANY } };
// Whole outfits take the place of the body (extra.cpp). They have both arms, so there is no bionic one with them
const GearPiece OUTFITS[] = {
    { "tes_m00", "Battle Dress", "com_c63", "tes_c00", MANY | ALONE }, { "inb_m03", "BDU", "com_c20", "inb_c07", MANY }, { "cms_m02", "BDU & T-Shirt", "com_c09", "com_c06", MANY | ALONE | SKIN },
    { "cms_m01", "Fatigues Naked Snake", "com_c09", nullptr, MANY | ALONE | SKIN }, { "res_m00", "Ghillie Suit", "com_c05", "res_c00", MANY | ALONE }, { "res_m02", "Goblin Suit", "com_c22", nullptr, MANY | ALONE | SKIN },
    { "ins_m02", "Great White Suit", "com_c06", nullptr, MANY | ALONE | SKIN }, { "teb_m02", "Hardened Battle Gear", "com_c10", "teb_c00", MANY }, { "inb_m01", "IGA Tactical Gear", "com_c10", "inb_c00", MANY },
    { "reb_m01", "LRR Concealment", "com_c22", "reb_c00", MANY }, { "tes_m02", "Megalodon Suit", "com_c24", nullptr, MANY | ALONE | SKIN }, { "ins_m00", "Sneaking Suit", "com_c06", "ins_c00", ALONE } };
const GearPiece SHIRT = { "cmc_m01", "T-Shirt", "com_c06", "com_t34_c00", 0 }; // a part of its own of BDU & T-Shirt. The second colour of that outfit is the one of the shirt
const GearPiece TOP = { "cmc_m02", "Top", "com_c12", nullptr, 0 }; // and only for women, of the fatigues of Naked Snake
// Which colours a piece can have, in the order of Metal Gear Online's menu. The first 35 are plain, then 14 metals, and a few pieces also have the patterns
const char *const COLOURS[] = {
    "com_c08", "com_c22", "com_c13", "com_c09", "com_c01", "com_c21", "com_c04", "com_c12", "com_c15", "com_c14", "com_c16", "com_c05", "com_c07", "com_c27",
    "com_c10", "com_c19", "com_c23", "com_c02", "com_c03", "com_c33", "com_c24", "com_c32", "com_c20", "com_c11", "com_c06", "com_c26", "com_c28", "com_c34",
    "com_c17", "com_c35", "com_c25", "com_c00", "com_c29", "com_c30", "com_c31", "com_c72", "com_c18", "com_m100", "com_m101", "com_m102", "com_m103", "com_m104",
    "com_m105", "com_m106", "com_m107", "com_m108", "com_m109", "com_m111", "com_m112", "com_c63", "com_c71", "com_c74", "com_c50", "com_c67", "com_c73", "com_c51",
    "com_c68", "com_c61", "com_c57", "com_c66", "com_c52", "com_c53", "com_c54", "com_c55", "com_c56", "com_c58", "com_c59", "com_c60", "com_c64", "com_c65",
    "com_c69", "com_c70", "com_c62", "com_c75", "com_c76", "com_c77", "com_c78", "com_c79", "com_c80", "com_c81", "com_c82", "com_c83", "com_c84", "com_m000",
    "com_m001", "com_m002", "com_m003", "com_m004", "com_m005", "com_m006", "com_m007", "com_m008", "com_m009", "com_m010", "com_m011", "com_m012", "com_m013", "com_m014",
    "com_m015", "com_m016", "com_m017", "com_m018", "com_m019", "com_m020", "com_m021", "com_m022", "com_m023", "com_m024", "com_m025", "com_m026", "com_m027", "com_m028",
    "com_m029", "com_m030", "com_m031", "com_m032", "com_m033", "com_m034", "com_m035", "com_m036", "com_m037", "com_m038", "com_m039", "com_m040", "com_m041", "com_m042",
    "com_m043", "com_m044" }; enum { USUAL = 49 };
const char *const SECOND[][3] = { { "teh_c00", "teh_c01", "teh_c02" }, { "teh_c03", "teh_c04", "teh_c05" }, { "teh_c07", "teh_c08", "teh_c09" }, { "reh_c00", "reh_c01", "reh_c02" }, { "reh_c04", "reh_c05", "reh_c06" }, { "reh_c07", "reh_c08", "reh_c09" }, { "reh_c10", "reh_c12", "reh_c11" }, { "inh_c00", "inh_c01", "inh_c02" }, { "inh_c03", "inh_c04", "inh_c05" }, { "inh_c08", "inh_c06", "inh_c07" }, { "inh_c09", "inh_c10", "inh_c11" }, { "inb_c00", "inb_c01", "inb_c02" }, { "inb_c06", "inb_c07", "inb_c08" }, { "reb_c00", "reb_c02", "reb_c01" }, { "teb_c00", "teb_c01", "teb_c02" },
    { "inc_c00", "inc_c01", "inc_c02" }, { "inc_c03", "inc_c04", "inc_c05" }, { "inc_c06", "inc_c07", "inc_c08" }, { "inc_c09", "inc_c10", "inc_c11" }, { "inc_c12", "inc_c13", "inc_c14" }, { "rec_c00", "rec_c01", "rec_c02" }, { "rec_c03", "rec_c04", "rec_c05" }, { "rec_c06", "rec_c07", "rec_c08" }, { "rec_c09", "rec_c10", "rec_c11" }, { "rec_c12", "rec_c13", "rec_c14" }, { "tec_c00", "tec_c01", "tec_c02" }, { "tec_c03", "tec_c04", "tec_c05" }, { "tec_c06", "tec_c07", "tec_c08" }, { "tec_c09", "tec_c10", "tec_c11" }, { "tec_c12", "tec_c13", "tec_c14" } };
const char *const HAIR[] = { "a0_v00", "a0_v01", "b0_v00", "b0_v01", "c0_v00", "c0_v01" }; enum { NHAIR = 6 };
const float HAT_AT[3] = { 0, .103f, .011f }; // CNP_HEAD, seen from the bone of the head
Bytes s_her_moves, s_her_lip_data; std::pair<uint64_t, std::string> s_her_lips; // the movements of a woman's face, and what her lips do for a sound
uint64_t s_face_moves, s_head_sims[16], s_shape[16], s_shapes, s_her_skin[8][5], s_her_nrm[8], s_her_srm;
uint64_t (*s_hash)(const char *); uint64_t s_pack[NHAIR][2], s_moves[NHAIR], s_horns[3], s_faces[16][2]; std::mutex s_mtx;
struct Piece { const char *name = ""; bool on = false, bones = false; /* goes with the bones, otherwise it hangs from the point */ uint64_t ref[3] = {}; /* how the .fv2 calls its files */ std::string model_name, frdv_name, sim_name; Bytes model, frdv, sim; /* how loose parts swing */ std::vector<float> rest; /* how far they are from there */ std::vector<std::pair<int, int>> loose; /* its bones that hang on the head: which, and on which one */ };
// All of what was picked. It is made in the background and never changes after that. When something else is picked, a new one takes its place
// while no character is being loaded (gear_commit), and the avatar is loaded again (look.cpp, player.cpp). The ones before stay a while, for
// what is still using them.
struct Gear { mutable bool bald = false; /* no hair, but the pack with it is needed for the pieces */ uint8_t look[17] = {}, slide[60] = {}; uint32_t looks = 0; /* which of them are not the avatar's own. 1 << 17: the sliders */ uint64_t slid = 0; /* the ones that were moved */ Settings::Slides moved; int man = 0, picks[AVATAR_PICKS]; int voice = -1; bool her = false; int face = 0, cut = 0, type = 0, skin = 0, brow = 5; float shaped[60]; /* the sliders */ Bytes head, head_sim, shape, shapes, hair, head_pics; /* a woman: her model, how it moves, what the sliders do to it, her haircut */ bool dressed = false; Bytes body[3]; std::string col[GEAR_SLOTS][2]; /* the two colours of each */ Piece piece[GEAR_SLOTS + 1]; /* the last one: what belongs to the outfit */ Bytes pics; std::map<uint64_t, Bytes> files; uint64_t band = 0; int flags = 0; std::string want[GEAR_SLOTS]; bool any = false, failed = false; mutable volatile LONG said[3] = {}, times = 0; };
Gear *volatile s_now, *volatile s_next; std::vector<std::pair<DWORD, Gear *>> s_olds; std::mutex s_olds_mtx; volatile LONG s_gen = 1, s_proven, s_reading; volatile bool s_first, s_closed, s_gave_up; std::string s_asked[GEAR_SLOTS]; // s_first: the one from the start is not there yet
uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
uint64_t u64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
bool ends(const std::string &s, const std::string &e) { return s.size() >= e.size() && !s.compare(s.size() - e.size(), e.size(), e); }
typedef std::vector<std::pair<std::string, Bytes>> Files;
void collect(void *arg, const char *name, const uint8_t *d, uint32_t n) { std::string s = name; for (auto &c : s) if (c == '\\') c = '/'; if (s.empty() || s[0] != '/') s = "/" + s; ((Files *)arg)->push_back({ s, Bytes(d, d + n) }); }
Files mgo_files(const std::string &path) { Files f; size_t n = 0; if (uint8_t *p = mgo_read(s_hash(path.c_str()), &n)) { if (fpk_check(p, n)) fpk_list({ p, n }, collect, &f); free(p); } return f; }
const Bytes *file(const Files &f, const char *end, std::string *name = nullptr) { for (auto &i : f) if (ends(i.first, end)) { if (name) *name = i.first; return &i.second; } return nullptr; }
struct Lists { uint32_t at[32] = {}, n[32] = {}; bool ok = false; };
Lists lists(const Bytes &m) // of a model
{
    Lists l; if (m.size() < 64 || memcmp(&m[0], "FMDL", 4)) return l; const uint32_t desc = u32(&m[8]), n = u32(&m[32]), base = u32(&m[40]); if (n > 64 || (uint64_t)desc + n * 8 > m.size()) return l;
    static const uint32_t SIZE[23] = { 48, 8, 32, 48, 16, 68, 4, 4, 4, 8, 8, 4, 0, 32, 16, 0, 0, 8, 0, 0, 0, 8, 8 };
    for (uint32_t i = 0; i < n; i++) { const uint8_t *h = &m[desc + i * 8]; if (h[0] > 22) continue; l.at[h[0]] = base + u32(h + 4); l.n[h[0]] = h[1] * 0x10000u + u16(h + 2); if (l.at[h[0]] + (uint64_t)l.n[h[0]] * SIZE[h[0]] > m.size()) return l; }
    l.ok = true; return l;
}
// Materials with the same numbers share them in the file. Skin and cloth do, so a metal would get on the skin too. Each gets its own here
bool own_numbers(Bytes &m)
{
    const Lists l = lists(m); if (!l.ok || m.size() < 64) return false; const uint32_t two = u32(&m[8]) + u32(&m[32]) * 8, n2 = u32(&m[36]), shapes = u32(&m[48]); uint32_t at = 0, size = 0, e0 = ~0u; if (two + (uint64_t)n2 * 12 > m.size()) return false;
    for (uint32_t i = 0; i < n2; i++) if (!u32(&m[two + i * 12])) { e0 = two + i * 12; at = u32(&m[e0 + 4]); size = u32(&m[e0 + 8]); } if (e0 == ~0u || size % 16 || (uint64_t)shapes + at + size > m.size()) return false;
    std::map<uint32_t, uint32_t> of; std::map<std::pair<uint32_t, uint32_t>, uint32_t> given; Bytes more; // of: whose a number is
    for (uint32_t i = 0; i < l.n[4]; i++) { const uint8_t *q = &m[l.at[4] + i * 16]; const uint32_t c = q[7], from = u16(q + 10); for (uint32_t k = 0; k < c && from + k < l.n[7]; k++) {
        uint8_t *x = &m[l.at[7] + (from + k) * 4]; const uint32_t p = u16(x + 2), name = u16(x), who = i * 0x10000u + name; if (p * 16 + 16 > size) continue; if (of.emplace(p, who).second || of[p] == who) continue;
        auto g = given.emplace(std::make_pair(who, p), (uint32_t)(size + more.size()) / 16); if (g.second) more.insert(more.end(), m.begin() + shapes + at + p * 16, m.begin() + shapes + at + p * 16 + 16); const uint16_t to = (uint16_t)g.first->second; memcpy(x + 2, &to, 2); of.emplace(to, who); } }
    if (more.empty()) return true; const uint32_t z = (uint32_t)more.size(), len = size + z, all = u32(&m[52]) + z; memcpy(&m[e0 + 8], &len, 4); memcpy(&m[52], &all, 4);
    for (uint32_t i = 0; i < n2; i++) { const uint32_t e = two + i * 12, o = u32(&m[e + 4]); if (e != e0 && o >= at + size) { const uint32_t v = o + z; memcpy(&m[e + 4], &v, 4); } }
    m.insert(m.begin() + shapes + at + size, more.begin(), more.end()); return true;
}
bool own_pictures(Bytes &m) // the same for the textures: a pattern would get on the skin
{
    const Lists l = lists(m); if (!l.ok || m.size() < 64) return false; const uint32_t desc = u32(&m[8]), n = u32(&m[32]), base = u32(&m[40]), shapes = u32(&m[48]); if (shapes < base || shapes > m.size()) return false;
    Bytes refs(m.begin() + l.at[6], m.begin() + l.at[6] + l.n[6] * 4), paths(m.begin() + l.at[21], m.begin() + l.at[21] + l.n[21] * 8); std::map<uint32_t, uint32_t> of; // whose a path is
    for (uint32_t i = 0; i < l.n[4]; i++) { const uint8_t *q = &m[l.at[4] + i * 16]; const uint32_t c = q[6], from = u16(q + 8); for (uint32_t k = 0; k < c && from + k < l.n[7]; k++) {
        uint8_t *x = &m[l.at[7] + (from + k) * 4]; const uint32_t t = u16(x + 2), who = from + k + 1; if (t >= l.n[6]) continue; const uint32_t w = u16(&refs[t * 4 + 2]); if (w >= l.n[21] || of.emplace(w, who).second || of[w] == who) continue;
        const uint16_t to[3] = { u16(&refs[t * 4]), (uint16_t)(paths.size() / 8), (uint16_t)(refs.size() / 4) }; const Bytes one(paths.begin() + w * 8, paths.begin() + w * 8 + 8); paths.insert(paths.end(), one.begin(), one.end()); refs.insert(refs.end(), (const uint8_t *)to, (const uint8_t *)to + 4); memcpy(x + 2, &to[2], 2); } }
    if (refs.size() == l.n[6] * 4u) return true; Bytes more; const uint32_t start = (shapes + 15) & ~15u; more.resize(start - shapes); // the longer lists go behind the others
    for (int t : { 6, 21 }) { const Bytes &b = t == 6 ? refs : paths; const uint32_t at = shapes + (uint32_t)more.size() - base; const uint16_t c = (uint16_t)(b.size() / (t == 6 ? 4 : 8)); for (uint32_t i = 0; i < n; i++) if (m[desc + i * 8] == t) { m[desc + i * 8 + 1] = 0; memcpy(&m[desc + i * 8 + 2], &c, 2); memcpy(&m[desc + i * 8 + 4], &at, 4); } more.insert(more.end(), b.begin(), b.end()); more.resize((more.size() + 15) & ~(size_t)15); }
    const uint32_t to = shapes + (uint32_t)more.size(), len = to - base; memcpy(&m[44], &len, 4); memcpy(&m[48], &to, 4); m.insert(m.begin() + shapes, more.begin(), more.end()); return true;
}
// The metals set more than the texture: the names come in two lists then, and four numbers say which kind of surface it is.
int colour_metal(Bytes &m, const Bytes &v)
{
    const Lists l = lists(m); const uint32_t n = v.size() > 40 ? v[34] : 0, paths = v.size() > 40 ? u16(&v[10]) : 0, np = v.size() > 40 ? u16(&v[14]) : 0, vecs = v.size() > 40 ? u16(&v[16]) : 0, nv = v.size() > 40 ? u16(&v[20]) : 0; int done = 0;
    if (!l.ok || !n || memcmp(&v[0], "FOV2", 4) || 40 + n * 12 > v.size() || paths + (uint64_t)np * 8 > v.size() || vecs + (uint64_t)nv * 16 > v.size()) return 0;
    const uint32_t two = u32(&m[8]) + u32(&m[32]) * 8, n2 = u32(&m[36]), shapes = u32(&m[48]); uint32_t at = 0, size = 0; if (two + (uint64_t)n2 * 12 > m.size()) return 0; for (uint32_t i = 0; i < n2; i++) if (!u32(&m[two + i * 12])) { at = shapes + u32(&m[two + i * 12 + 4]); size = u32(&m[two + i * 12 + 8]); } if (at + (uint64_t)size > m.size()) return 0;
    auto name = [&](uint32_t i) { return i < l.n[22] ? u32(&m[l.at[22] + i * 8]) : 0; };
    for (uint32_t t = 0; t < n; t++) { const uint32_t mat = u32(&v[40 + t * 4]), what = u32(&v[40 + n * 4 + t * 4]), pic = u16(&v[40 + n * 8 + t * 2]), vec = u16(&v[40 + n * 10 + t * 2]);
        for (uint32_t i = 0; i < l.n[4]; i++) { const uint8_t *q = &m[l.at[4] + i * 16]; if (name(u16(q)) != mat) continue;
            for (uint32_t k = 0; pic < np && k < q[6]; k++) { const uint32_t e = u16(q + 8) + k; if (e >= l.n[7]) break; const uint8_t *x = &m[l.at[7] + e * 4]; if (name(u16(x)) != what || u16(x + 2) >= l.n[6]) continue; const uint32_t w = u16(&m[l.at[6] + u16(x + 2) * 4 + 2]); if (w < l.n[21]) { memcpy(&m[l.at[21] + w * 8], &v[paths + pic * 8], 8); done++; } }
            for (uint32_t k = 0; vec < nv && k < q[7]; k++) { const uint32_t e = u16(q + 10) + k; if (e >= l.n[7]) break; const uint8_t *x = &m[l.at[7] + e * 4]; if (name(u16(x)) != what || u16(x + 2) * 16u + 16 > size) continue; float f; memcpy(&f, &v[vecs + vec * 16], 4); f = (float)surface_number((int)(f * 256 + .5f)); memcpy(&m[at + u16(x + 2) * 16], &f, 4); } } } // a model has the number of the surface, here it is a part of 256
    return done;
}
int colour_it(Bytes &m, const Bytes &v) // what a colour changes: which texture (its name) of which material gets which file
{
    const Lists l = lists(m); if (!l.ok || v.size() < 64 || memcmp(&v[0], "FOV2", 4)) return 0; const uint32_t paths = u16(&v[10]), np = u16(&v[14]), nt = v[34]; int done = 0; if (nt > 1) return colour_metal(m, v); if (paths + (uint64_t)np * 8 > v.size() || 40 + nt * 12u > paths) return 0;
    auto name = [&](uint32_t i) { return i < l.n[22] ? u32(&m[l.at[22] + i * 8]) : 0; };
    for (uint32_t t = 0; t < nt; t++) {
        const uint8_t *r = &v[40 + t * 12]; const uint32_t p = u16(r + 8); if (p >= np) continue;
        for (uint32_t i = 0; i < l.n[4]; i++) { const uint8_t *q = &m[l.at[4] + i * 16]; if (name(u16(q)) != u32(r)) continue;
            for (uint32_t k = 0; k < q[6]; k++) { const uint32_t e = u16(q + 8) + k; if (e >= l.n[7]) break; const uint8_t *x = &m[l.at[7] + e * 4]; if (name(u16(x)) != u32(r + 4) || u16(x + 2) >= l.n[6]) continue; const uint32_t w = u16(&m[l.at[6] + u16(x + 2) * 4 + 2]); if (w < l.n[21]) { memcpy(&m[l.at[21] + w * 8], &v[paths + p * 8], 8); done++; } } }
    }
    return done;
}
bool is_pics(const Bytes &t) { return t.size() >= 32 && !memcmp(&t[16], "TEXL", 4) && u32(&t[20]) + 16 == t.size(); }
void pics_add(Bytes &to, const Bytes &t, const std::vector<uint64_t> &want) // the wanted ones of a pack of textures, without its start
{
    if (!is_pics(t)) return;
    for (size_t at = 32; at + 20 <= t.size() && !memcmp(&t[at], "FTEX", 4); ) { const uint32_t z = u32(&t[at + 4]); if (z < 20 || at + z > t.size()) return; if (std::find(want.begin(), want.end(), u64(&t[at + 8])) != want.end()) to.insert(to.end(), t.begin() + at, t.begin() + at + z); at += z; }
}
// Metal Gear Online has only the loose ends of the bandana as a piece: the band is a part of its heads that is hidden otherwise. This game's heads
// have all of it, for the bandana it has as an item: with that on, the game shows it and starts the physics of its ends, and without it, it stops
// them. So the game is told that it is on (h_band), and here it only gets its colour. The haircuts have the hair that is where the band goes as a
// part of its own, which is left out.
#define BAND_GROUP 0x66d57980354eull
bool blank_mesh(Bytes &m, const Lists &l, uint32_t i) // one mesh of which nothing shows, at any distance: its triangles all have their three corners in one place
{
    if (i >= l.n[3] || l.n[14] != 3 || !l.n[17] || l.n[17] % l.n[3]) return false; const uint32_t desc = u32(&m[8]), n = u32(&m[32]), shapes = u32(&m[48]); if ((uint64_t)desc + n * 8 + 24 > m.size()) return false; const uint8_t *e = &m[desc + n * 8]; if (u32(e + 12) != 2) return false;
    const uint8_t *b = &m[l.at[14] + 32], *q = &m[l.at[3] + i * 48]; const uint64_t at = (uint64_t)shapes + u32(e + 16) + u32(b + 8), size = u32(b + 4), first = u32(q + 16); uint64_t end = 0; if (at + size > m.size()) return false;
    for (uint32_t k = 0; k < l.n[17] / l.n[3]; k++) { const uint64_t x = u32(q + 24) + (uint64_t)k; if (x >= l.n[17]) return false; const uint8_t *d = &m[l.at[17] + x * 8]; end = std::max(end, (uint64_t)u32(d) + u32(d + 4)); }
    if ((first + end) * 2 > size) return false; memset(&m[at + first * 2], 0, end * 2); return true;
}
const uint64_t UNDER[2] = { 0x71f7c0fb2835ull, 0x6acaf1570fa8ull }, CHIN[2] = { 0xefca5cab3a7ull, 0xefca5cab3a7ull }; // parts by their names: the hair where the band goes, and the beard. The neck is one too, see neck()
int blank_parts(Bytes &m, const uint64_t (&which)[2])
{
    const Lists l = lists(m); int done = 0; if (!l.ok) return 0;
    for (uint32_t p = 0; p < l.n[2]; p++) { const uint8_t *x = &m[l.at[2] + p * 32]; const uint32_t g = u16(x + 4); if (g >= l.n[1]) continue; const uint32_t w = u16(&m[l.at[1] + g * 8]); if (w >= l.n[22]) continue; const uint64_t name = u64(&m[l.at[22] + w * 8]) & 0xffffffffffffull;
        if (name == which[0] || name == which[1]) for (uint32_t i = u16(x + 8), c = u16(x + 6); c--; i++) done += blank_mesh(m, l, i); }
    return done;
}
bool blank_head(Bytes &m) // all but the neck, which is only shown with an outfit
{
    const Lists l = lists(m); int done = 0; if (!l.ok) return false;
    for (uint32_t p = 0; p < l.n[2]; p++) { const uint8_t *x = &m[l.at[2] + p * 32]; const uint32_t g = u16(x + 4), w = g < l.n[1] ? u16(&m[l.at[1] + g * 8]) : ~0u; if (w < l.n[22] && (u64(&m[l.at[22] + w * 8]) & 0xffffffffffffull) == 0xfbae1a8d59a0ull) continue; for (uint32_t i = u16(x + 8), c = u16(x + 6); c--; i++) done += blank_mesh(m, l, i); }
    return done > 0;
}
#define HEAD_BONE 0x1566c3a88a1bull // SKL_004_HEAD
const uint64_t CLOTH[] = { 0xf06b01ac0f52, 0x4f40e2be8163, 0xa4794a894a0b, 0xf7389faa2648, 0xddcebf72d0e7, 0x46433e1eea47, 0xe714cd92674e, 0x4199f5958c9b, 0xc62b83e5cbbf, 0x3c9da17c631f, 0x8da8c479d916, 0xcfa655741172, 0x384186770dea, 0x73e5065eed55 }; // the loose ones of the hoodies and the scarf, by their names
#define BASE_TEXTURE 0x7be81b61u // Base_Tex_SRGB
bool show_band(Bytes &m, uint64_t colour)
{
    const Lists l = lists(m); if (!l.ok || !l.n[0]) return false; auto name = [&](uint32_t i) { return i < l.n[22] ? u64(&m[l.at[22] + i * 8]) & 0xffffffffffffull : 0; };
    for (uint32_t g = 0; g < l.n[1]; g++) {
        uint8_t *q = &m[l.at[1] + g * 8]; if (name(u16(q)) != BAND_GROUP) continue;
        const uint16_t shown = 0; memcpy(q + 2, &shown, 2);
        for (uint32_t p = 0; colour && p < l.n[2]; p++) { const uint8_t *x = &m[l.at[2] + p * 32]; if (u16(x + 4) != g) continue;
            for (uint32_t i = u16(x + 8); i < u16(x + 8) + (uint32_t)u16(x + 6) && i < l.n[3]; i++) { const uint32_t t = u16(&m[l.at[3] + i * 48 + 4]); if (t >= l.n[4]) continue; const uint8_t *y = &m[l.at[4] + t * 16];
                for (uint32_t k = 0; k < y[6]; k++) { const uint32_t e = u16(y + 8) + k; if (e >= l.n[7]) break; const uint8_t *z = &m[l.at[7] + e * 4]; if ((uint32_t)name(u16(z)) != BASE_TEXTURE || u16(z + 2) >= l.n[6]) continue; const uint32_t w = u16(&m[l.at[6] + u16(z + 2) * 4 + 2]); if (w < l.n[21]) memcpy(&m[l.at[21] + w * 8], &colour, 8); } } }
        return true;
    }
    return false;
}
// What covers the eyes hangs on the bones of the eyeballs, for their place on the face, and another file takes the turning out again. That is
// not done here, so it would move with every look. The bones they hang on have the same place and don't turn, so those are used.
void calm_eyes(Bytes &m)
{
    static const uint64_t EYE[2][2] = { { 0x60521b294479ull, 0xecdb87c383c3ull }, { 0xc4d172ef161full, 0x9a1bcf9f1140ull } }; const Lists l = lists(m); if (!l.ok) return;
    for (uint32_t i = 0; i < l.n[22]; i++) for (auto &e : EYE) { uint8_t *p = &m[l.at[22] + i * 8]; const uint64_t was = u64(p); if ((was & 0xffffffffffffull) == e[0]) { const uint64_t now = (was & ~0xffffffffffffull) | e[1]; memcpy(p, &now, 8); } }
}
std::wstring mark() { return g_home + L"\\gear.tmp"; }
std::vector<std::pair<int, int>> loose_bones(const Bytes &m)
{
    std::vector<std::pair<int, int>> r; const Lists l = lists(m); if (!l.ok) return r; std::vector<bool> under(l.n[0]);
    for (uint32_t i = 0; i < l.n[0]; i++) { const uint8_t *b = &m[l.at[0] + i * 48]; const uint32_t w = u16(b), on = u16(b + 2); if (w >= l.n[22]) continue; if ((u64(&m[l.at[22] + w * 8]) & 0xffffffffffffull) == HEAD_BONE) under[i] = true; else if (std::find(std::begin(CLOTH), std::end(CLOTH), u64(&m[l.at[22] + w * 8]) & 0xffffffffffffull) != std::end(CLOTH)) { if (on < i) r.push_back({ (int)i, (int)on }); } else if (on < i && under[on]) { under[i] = true; r.push_back({ (int)i, (int)on }); } }
    return r;
}
// Most of these models are marked to throw no shadow. The ones of this game's own outfits do. What is see-through stays as it is
int with_shadow(Bytes &m) { const Lists l = lists(m); int c = 0; if (l.ok) for (uint32_t i = 0; i < l.n[3]; i++) { uint8_t *q = &m[l.at[3] + i * 48]; if (q[1] == 1 && (q[0] == 0 || q[0] == 0x20)) { q[1] = 0; c++; } } return c; }
// The parts with a second colour have other textures on some of her outfits, with their own files for the same three colours
std::string her_second(const std::string &c)
{
    static const struct { const char *his; int more; } A[] = { { "reb_c00", 3 }, { "reb_c01", 3 }, { "reb_c02", 3 }, { "inb_c00", 3 }, { "inb_c01", 3 }, { "inb_c02", 3 }, { "ins_c00", 6 }, { "ins_c01", 6 }, { "ins_c02", 6 }, { "tes_c00", 6 }, { "tes_c01", 6 }, { "tes_c02", 6 } };
    for (auto &a : A) if (c == a.his) { std::string r = c; r.back() = (char)(r.back() + a.more); return r; } return c;
}
std::string her(const std::string &id); const char LENT_TO[] = "cms_f01";
bool read_piece(Gear &o, int slot, const GearPiece &his)
{
    std::string own = o.her ? her(his.id) : his.id; if (own != his.id) { size_t c = 0; uint8_t *there = mgo_read(s_hash(("/Assets/mgo/pack/player/fova/" + own + ".fpk").c_str()), &c); if (!there) { put("gear: %s is not in Metal Gear Online's files, %s instead", own.c_str(), his.id); if (slot == 3) return false; own = his.id; } free(there); }
    GearPiece g = his; g.id = own.c_str();
    const std::string dir = "/Assets/mgo/pack/player/fova/"; Piece &p = o.piece[slot]; p.name = g.name; if (g.flags & NOTHING) return true;
    if (g.flags & BAND) {
        Files c = mgo_files(dir + g.colour + ".fpk"); const Bytes *w = file(c, ".fv2"); if (w && w->size() >= 72 && !memcmp(&(*w)[0], "FOV2", 4) && u16(&(*w)[10]) + 8u <= w->size()) o.band = u64(&(*w)[u16(&(*w)[10])]);
        const uint64_t pack = s_hash((dir + g.colour + ".pftxs").c_str()); size_t n = 0; if (uint8_t *t = o.band ? mgo_read(pack, &n) : nullptr) { pics_add(o.pics, Bytes(t, t + n), { o.band }); free(t); } if (o.band) mgo_pictures({ o.band }, o.files, pack);
        if (!o.files.count(o.band)) o.band = 0; put("gear: %s: the game's own, %s", g.name, o.band ? "in another colour" : "in its own colour"); return true;
    } Files f = mgo_files(dir + g.id + ".fpk"); const Bytes *m = file(f, ".fmdl", &p.model_name), *r = file(f, ".frdv", &p.frdv_name); if (!m) { put("! gear: %s is not in Metal Gear Online's files", g.id); return false; }
    const Bytes *v = file(f, ".fv2"); if (!v || v->size() < 64 || memcmp(&(*v)[0], "FOV2", 4) || (*v)[36] + (*v)[37] != 1) { put("! gear: the setup of %s is laid out in another way", g.id); return false; }
    p.bones = (*v)[36] == 1; p.ref[0] = p.ref[1] = p.ref[2] = 0;
    if (p.bones) { // which file is which, by the piece's own .fv2. The one about how loose parts swing is in the other pack
        const uint32_t at = u16(&(*v)[10]), n = u16(&(*v)[14]); for (int k = 0; k < 3; k++) { const uint32_t i = u16(&(*v)[40 + (k == 2 ? 8 : k * 2)]); if (i < n && at + i * 8 + 8 <= v->size()) p.ref[k] = u64(&(*v)[at + i * 8]); } if (!p.ref[0] || (p.ref[1] && !r)) return false;
        if (p.ref[2]) { Files d = mgo_files(dir + g.id + ".fpkd"); if (const Bytes *q = file(d, ".sim", &p.sim_name)) p.sim = *q; else { p.ref[2] = 0; put("! gear: how %s moves is not in Metal Gear Online's files", g.id); } }
    }
    p.model = *m; with_shadow(p.model); own_numbers(p.model); own_pictures(p.model); if (r) p.frdv = *r; if (o.her && slot == 3 && !p.ref[2] && g_set.more_physics && own == LENT_TO) { // its chest has the two bones that move in the suits, in the same places and with the same names, but no file that moves them. The one of a suit fits
        Files d = mgo_files(dir + "res_f02.fpkd"); if (const Bytes *q = file(d, ".sim", &p.sim_name)) { p.sim = *q; put("gear: %s gets the chest physics of the Goblin Suit, %u bytes", g.id, (unsigned)q->size()); } else put("! gear: the chest physics of the Goblin Suit are not in Metal Gear Online's files"); }
    if (p.ref[2]) { p.loose = loose_bones(p.model); const Lists l = lists(p.model); for (auto &b : p.loose) { float v[3]; memcpy(v, &p.model[l.at[0] + b.first * 48 + 16], 12); p.rest.push_back(sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])); } } if (slot == 1) { calm_eyes(p.model); p.ref[1] = 0; } int coloured = 0; std::vector<std::string> from = { dir + g.id };
    const std::string two = g.second ? o.her && slot == 3 ? her_second(g.second) : g.second : ""; for (auto k : { g.colour, g.second ? two.c_str() : nullptr }) if (k) { from.push_back(dir + k); Files c = mgo_files(from.back() + ".fpk"); if (const Bytes *w = file(c, ".fv2")) coloured += colour_it(p.model, *w); }
    if (g.flags & SKIN) { std::string b = std::string(g.id, 3) + (g.id[0] == 'c' && g.id[6] == '1' ? "0" : "1"); b = std::string("/Assets/mgo/pack/player/avatar/body/plfova_av") + (o.her ? "f0_" : "m0_") + b + "_skin0_c0" + std::to_string(g_set.skin); from.push_back(b); Files c = mgo_files(b + ".fpk"); const Bytes *w = file(c, ".fv2"); if (!w || !colour_it(p.model, *w)) put("! gear: the skin of %s could not be set", g.id); }
    const Lists l = lists(p.model); if (!l.ok) return false; std::vector<uint64_t> want; for (uint32_t i = 0; i < l.n[21]; i++) want.push_back(u64(&p.model[l.at[21] + i * 8])); const size_t was = o.pics.size(); int got = 0;
    for (auto &x : from) {
        const uint64_t pack = s_hash((x + ".pftxs").c_str()); size_t n = 0; if (uint8_t *t = mgo_read(pack, &n)) { put("gear: %s: textures of %u bytes, starts %08x %08x %08x %08x %08x", x.c_str(), (unsigned)n, n >= 36 ? u32(t) : 0, n >= 36 ? u32(t + 16) : 0, n >= 36 ? u32(t + 20) : 0, n >= 36 ? u32(t + 24) : 0, n >= 36 ? u32(t + 32) : 0); pics_add(o.pics, Bytes(t, t + n), want); free(t); } else put("gear: %s has no textures of its own", x.c_str());
        mgo_pictures(want, o.files, pack);
    }
    for (uint64_t w : want) if (!o.files.count(w)) for (uint64_t t : g_tex_type) { const uint64_t h = (w & 0x7ffffffffffffull) | t << 51; size_t n = 0; if (uint8_t *b = game_read(h, &n)) { o.files[h].assign(b, b + n); free(b); } else break; } // some patterns are this game's own
    for (uint64_t w : want) { got += o.files.count(w); if (!o.files.count(w)) put("gear: texture %016llx is not in Metal Gear Online's files", (unsigned long long)w); }
    put("gear: %s (%s): model of %u bytes, %d of %d textures, %u bytes of them for the pack, %d coloured%s", g.id, g.name, (unsigned)p.model.size(), got, (int)want.size(), (unsigned)(o.pics.size() - was), coloured, p.ref[2] ? ", with parts that swing" : ""); 
    if (slot == 3) { // it goes into a pack of its own
        Piece &over = o.piece[GEAR_SLOTS]; Bytes pics(o.pics.begin() + (over.on ? 0 : was), o.pics.end()); o.pics.resize(over.on ? 0 : was); over.on = false; // the shirt was the only one before it
        const DWORD t0 = GetTickCount(); if (const char *why = body_pack(p.model, over.model, p.sim, pics, o.body, o.her ? &s_her_lips : nullptr, &s_her_lip_data, o.her ? &o.head : nullptr)) { put("! gear: the outfit %s can't be put on: %s", g.name, why); return false; }
        o.dressed = true; put("gear: the outfit is ready, %u, %u and %u bytes, %lu ms", (unsigned)o.body[0].size(), (unsigned)o.body[1].size(), (unsigned)o.body[2].size(), GetTickCount() - t0); p.model.clear(); over.model.clear(); p.sim.clear(); p.loose.clear(); p.bones = false; return true;
    }
    return p.on = true;
}
// The avatar as a woman. Her heads are built like his: the same bones, 60 sliders, and textures that the game puts together from the skin and what is on
// it. So they come under the names of his (gear_pack), and h_names and h_shape do the rest.
std::string her(const std::string &id) // the piece that is made for her
{
    if (id == "inb_m01") return "inb_f00"; if (id == "teb_m02") return "teb_f00"; if (id == "cmc_m01") return "cmc_f02"; if (id == "cmc_m02") return "cmc_f01"; std::string r = id; if (r.size() > 4 && r[3] == '_' && r[4] == 'm') r[4] = 'f'; return r; // a few hats have only one version for both, then read_piece takes that
}
// The strands of hair get their textures from a list in the game, by haircut and colour: base, what is see-through and so on. These are Metal Gear
// Online's for the four haircuts of women, by the hashes of their names
const uint64_t HER_HAIR[4][5][4] = {
{ { 0x156ab80a9a5f7451ull, 0x156add5033183ba6ull, 0x156b72d5679653a4ull, 0x156a798e30159323ull }, { 0x1569e48e494f6d9bull, 0x156b3140f3c18b2eull, 0x156b72d5679653a4ull, 0x156a798e30159323ull }, { 0x156910c2b6f20c93ull, 0x1568555c023f4589ull, 0x156b72d5679653a4ull, 0x156a798e30159323ull }, { 0x156ba70148ae3318ull, 0x1569af687155b18bull, 0x156b72d5679653a4ull, 0x156a798e30159323ull }, { 0x1569b45946681f84ull, 0x15687c18be963880ull, 0x156b72d5679653a4ull, 0x156a798e30159323ull } },
    { { 0x156875f3ed1c8b9cull, 0x156a829d12033f55ull, 0x15699bff4fb94a61ull, 0x1568475251f284f2ull }, { 0x156b4e64a9eb9a5full, 0x156b06e4dc43b044ull, 0x15699bff4fb94a61ull, 0x1568475251f284f2ull }, { 0x156848288ec5b041ull, 0x1569ffd0ec36566cull, 0x15699bff4fb94a61ull, 0x1568475251f284f2ull }, { 0x1569b4d70ba6a6eaull, 0x156bb816461e5f17ull, 0x15699bff4fb94a61ull, 0x1568475251f284f2ull }, { 0x156a430505314badull, 0x156be48d76e46350ull, 0x15699bff4fb94a61ull, 0x1568475251f284f2ull } },
    { { 0x15691fbe0bafccdbull, 0x1568cc88a7f74f20ull, 0x156b5d64d4caab89ull, 0x156974f26f3cffebull }, { 0x156bd85993e49a3bull, 0x156bfc64a10ec1d8ull, 0x156b5d64d4caab89ull, 0x156974f26f3cffebull }, { 0x15684546e51ff802ull, 0x156be465a7729299ull, 0x156b5d64d4caab89ull, 0x156974f26f3cffebull }, { 0x156a933f8d411b55ull, 0x1569666d10f68882ull, 0x156b5d64d4caab89ull, 0x156974f26f3cffebull }, { 0x156ae643615d296cull, 0x1568c2c3863e618full, 0x156b5d64d4caab89ull, 0x156974f26f3cffebull } },
    { { 0x156ae66e009848f1ull, 0x15689c19279fad83ull, 0x156af6b6d6db5f88ull, 0x1568cf403e72c86eull }, { 0x1568c690d0175fd6ull, 0x156a779ac1ab716aull, 0x156af6b6d6db5f88ull, 0x1568cf403e72c86eull }, { 0x156a32d512333474ull, 0x156ad5a2748cd81cull, 0x156af6b6d6db5f88ull, 0x1568cf403e72c86eull }, { 0x156bc8bf33a1a8aeull, 0x156b2bc1148b7656ull, 0x156af6b6d6db5f88ull, 0x1568cf403e72c86eull }, { 0x15697d4af5b6277eull, 0x156991c161278c7bull, 0x156af6b6d6db5f88ull, 0x1568cf403e72c86eull } } };
// Metal Gear Online has 28 finished faces for women, and the game itself has 28 for men that nobody sees after the start: a text with a list for each part of the face. Which slider a number is for is in a list of the
// game, the same in both. The others stay in the middle. The text is locked: each 8 bytes with the ones before them, the first with its name.
struct HerFace { int type = 0, skin = 0, brow = 5, cut = 0, beard = -1, length = 0, hair = 0, pale = 0, eyes[4] = {}, mark[3] = { 255, 0, 0 }; float v[60]; }; std::vector<HerFace> s_faces_of[2], &s_her_faces = s_faces_of[1];
std::string open_text(const Bytes &b, const uint8_t *first) // first: what it starts with
{
    if (b.size() < 100 || b[0] != 0x1b) return std::string(b.begin(), b.end()); std::string t; uint8_t key[8]; for (int i = 0; i < 8; i++) key[i] = b[i + 1] ^ first[i]; for (size_t i = 1; i < b.size(); i++) { uint8_t &k = key[(i - 1) % 8]; k ^= b[i]; t += (char)k; } return t;
}
size_t list_at(const std::string &t, const char *name) // where the list of that name starts. The text can be all on one line
{
    const std::string n = std::string(name) + "={"; for (size_t at = 0; (at = t.find(n, at)) != std::string::npos; at++) if (!at || !(isalnum((uint8_t)t[at - 1]) || t[at - 1] == '_')) return at + n.size(); return std::string::npos;
}
bool all_faces(bool woman)
{
    auto &to = s_faces_of[woman]; if (!to.empty()) return true; size_t n = 0; Files f; if (uint8_t *p = mgo_read(0xed53e7ed0bfaec28ull, &n)) { if (fpk_check(p, n)) fpk_list({ p, n }, collect, &f); free(p); }
    Bytes own; const Bytes *b = file(f, woman ? "/avatar_presets_women.lua" : "/avatar_presets.lua"); const char *const who = woman ? "women" : "men";
    if (!woman) if (uint8_t *p = game_read(s_hash("/Assets/tpp/ui/Script/avatar_presets.lua"), &n)) { own.assign(p, p + n); free(p); if (n >= 100) b = &own; } if (!b || b->size() < 100) { put("! gear: the faces for %s were not found", who); return false; }
    std::string t; if (woman) { if ((*b)[0] == 0x1b) { uint8_t key[8] = { 0x1f, 0x75, 0xe0, 0x8c, 0xa4, 0xdd, 0xff, 0xff }; for (size_t i = 1; i < b->size(); i++) { uint8_t &k = key[(i - 1) % 8]; k ^= (*b)[i]; t += (char)k; } } else t.assign(b->begin(), b->end()); }
    else for (const char *first : { "--avatar", "local th", "local e=" }) for (const Bytes *x : { b, file(f, "/avatar_presets.lua") }) if (x && t.empty()) { std::string u = open_text(*x, (const uint8_t *)first); if (list_at(u, "base") != std::string::npos) t = u; } if (t.empty()) { put("! gear: the faces for %s can't be read, %u bytes, starts %08x %08x %08x", who, (unsigned)b->size(), u32(&(*b)[0]), u32(&(*b)[4]), u32(&(*b)[8])); return false; }
    static const struct { const char *name; int n; int8_t to[13]; } PART[] = { { "head", 7, { 46, 48, 41, 0, 30, 53, 13 } }, { "eye", 11, { -2, 56, 8, 38, 59, 37, 29, -9, -10, -11, -12 } }, { "nose", 11, { 33, 4, 23, 14, 54, 6, 10, 27, 32, 11, 25 } }, { "cheek", 6, { 44, 17, 26, 21, 50, 58 } },
        { "mouth", 7, { 9, 40, 15, 16, 2, 1, 7 } }, { "chin", 12, { 5, 43, 47, 12, 55, 34, 51, 31, 20, 49, 42, 57 } }, { "hair", 5, { -5, -4, -6, -7, -8 } }, { "base", 2, { -1, -3 } }, { "skincolor", 1, { -13 } }, { "deco", 3, { -14, -15, -16 } } }; // -2: the head, -3: its skin, -4: the eyebrows, -5: the haircut, -6: the beard, -7: how long, -8: the colour of the hair, -9 to -12: the eyes, -13: how dark, -14 to -16: scars and paint
    std::vector<HerFace> r(HER_FACES); for (auto &x : r) std::fill(x.v, x.v + 60, 5.f);
    for (auto &p : PART) {
        size_t at = list_at(t, p.name); if (at == std::string::npos) { put("! gear: the faces for %s have no %s", who, p.name); return false; }
        for (int k = 0; k < HER_FACES; k++) {
            const size_t a = t.find('{', at), e = t.find('}', at); if (a == std::string::npos || e == std::string::npos || e < a) { put("! gear: the faces for %s have %d of %s", who, k, p.name); return false; } at = e + 1;
            const char *q = t.c_str() + a + 1; char *z; const long id = strtol(q, &z, 10); q = z; for (int i = 0; i < p.n; i++) { while (*q == ',' || *q == ' ' || *q == '\t') q++; const long v = strtol(q, &z, 10); if (z == q || id != k) { put("! gear: the faces for %s are laid out in another way (%s, %d)", who, p.name, k); return false; } q = z;
                HerFace &h = r[k]; const int w = p.to[i]; if (w >= 0) h.v[w] = (float)std::max(0l, std::min(10l, v)); else if (w == -2) h.type = (int)(v & 7); else if (w == -3) h.skin = (int)(v & 7); else if (w == -4) h.brow = (int)std::max(0l, std::min(10l, v)); else if (w == -5) h.cut = v == 255 ? -1 : (int)(v & 3); else if (w == -6) h.beard = v == 255 ? -1 : (int)std::min(4l, v & 7); else if (w == -7) h.length = (int)std::min(2l, v & 3); else if (w == -8) h.hair = (int)std::min(4l, v & 7); else if (w == -13) h.pale = (int)std::min(4l, v & 7); else if (w <= -9 && w >= -12) h.eyes[-9 - w] = (int)(v & 7); else if (w <= -14) h.mark[-14 - w] = (int)(v & 255); } } }
    to.swap(r); put("gear: the %d faces for %s are read", HER_FACES, who); return true;
}
bool her_faces() { return all_faces(true); }
// What the game is told about the avatar's face while it is loaded: 17 choices and 60 sliders. Only what was picked here is changed in it, and nothing in the save.
void fill_look(Gear &o)
{
    const int f = o.her ? o.face : o.man - 1, *p = o.picks; auto set = [&](int i, int v) { o.look[i] = (uint8_t)v; o.looks |= 1u << i; };
    if (f >= 0 && f < HER_FACES && all_faces(o.her)) {
        const HerFace &h = s_faces_of[o.her][f]; set(3, h.pale); set(9, h.hair); for (int i = 0; i < 4; i++) set(5 + i, h.eyes[i]); set(16, h.mark[0]); set(14, h.mark[1]); set(15, h.mark[2]);
        if (!o.her) { set(0, 0); set(1, h.type); set(2, h.skin); set(4, h.cut < 0 ? 255 : h.cut); set(10, h.beard < 0 ? 255 : h.beard); set(11, h.length); set(12, h.brow); set(13, 0); for (int i = 0; i < 60; i++) o.slide[i] = (uint8_t)h.v[i]; o.looks |= 1u << 17; }
    }
    if (p[PICK_SKIN] >= 0) set(3, p[PICK_SKIN]); if (p[PICK_HAIR] >= 0) set(9, p[PICK_HAIR]); if (p[PICK_BROWS] >= 0) { if (o.her) o.brow = p[PICK_BROWS]; else set(12, p[PICK_BROWS]), set(13, 0); }
    if (const int e = p[PICK_EYES]; e >= 0) set(5, e / 2), set(6, e % 2), set(7, e / 2), set(8, e % 2); if (const int e = p[PICK_EYE2]; e >= 0) set(7, e / 2), set(8, e % 2);
    if (!o.her) { if (p[PICK_CUT] >= 0) set(4, p[PICK_CUT] > 2 ? 255 : p[PICK_CUT]); if (p[PICK_BEARD] >= 0) set(10, p[PICK_BEARD] > 4 ? 255 : p[PICK_BEARD]); if (p[PICK_LENGTH] >= 0) set(11, p[PICK_LENGTH]); }
    if (int m = p[PICK_MARK]; m >= 0) { set(14, 0); set(15, 0); if (!m) set(16, 255); else if (m <= 5) set(16, 0), set(14, m - 1); else if (m <= 25) set(16, 1), set(14, (m - 6) / 2), set(15, (m - 6) % 2); else set(16, 2), set(14, m - 26); }
    if (o.her) { for (int i = 0; i < 60; i++) o.slide[i] = (uint8_t)o.shaped[i]; o.looks |= 1u << 17; } // the game goes by its own to see whether a face has to be shaped again
    for (int i = 0; i < 60; i++) if (const int v = o.moved.v[i]; v >= 0) { o.slide[i] = (uint8_t)v; o.shaped[i] = (float)v; o.slid |= 1ull << i; }
}
static uint8_t s_own[60]; static volatile bool s_own_there; void own_face(const uint8_t *f) { memcpy(s_own, f + 17, 60); s_own_there = true; }
int face_slider(int i)
{
    const bool w = g_set.woman; const int f = w ? g_set.her_face : g_set.man_face - 1; if (i < 0 || i > 59) return 5; if (f < 0) return s_own_there ? std::min<int>(10, s_own[i]) : 5; if (f >= HER_FACES || (int)s_faces_of[w].size() != HER_FACES) return 5; return (int)s_faces_of[w][f].v[i];
}
std::string look_text() // what is picked of it, as one text
{
    const int *p = g_set.avatar_pick[g_set.woman]; std::string t; for (int i = 0; i < AVATAR_PICKS; i++) if (p[i] >= 0) t += " " + std::to_string(i) + ":" + std::to_string(p[i]); if (!g_set.woman && g_set.man_face) t += " man " + std::to_string(g_set.man_face); for (int i = 0; i < 60; i++) if (const int v = g_set.avatar_slide[g_set.woman].v[i]; v >= 0) t += " s" + std::to_string(i) + ":" + std::to_string(v); return t.empty() ? t : " look" + t;
}
// The movements of a face: Metal Gear Online has a set for women, and a table in its program that says which one is used instead of which one of his. There are a
// few less, so these show her usual face. A set: 32 bytes, 16 for each movement (its name, where it is, how long it is) in the order of the names, then the movements.
const uint64_t MOVES[][2] = { { 0xfc500e35bb692aecull, 0xfc51f3985a28207aull }, { 0xfc501797b00dfdd4ull, 0xfc5148dbb0a557aeull }, { 0xfc501d4db0f2c7c8ull, 0xfc539ccac9bfa3f3ull }, { 0xfc505ceb084b8ba0ull, 0xfc50fa249d6e7429ull }, { 0xfc50e8f3d4edb6c7ull, 0xfc50d29a75baa2a4ull }, { 0xfc50eb20feeb436full, 0xfc50de0c0d5b3a08ull }, { 0xfc50f2501760d11aull, 0xfc52e80e17adf5b1ull }, { 0xfc5102b0677d3967ull, 0xfc50b1fe8fe9aae1ull }, { 0xfc510df20a7a7d2aull, 0xfc50342a17c5413bull }, { 0xfc511b11b4bb0cf3ull, 0xfc5210156ff3aaa4ull }, { 0xfc5133d79b56d680ull, 0xfc528b9c0dc5ec32ull }, { 0xfc51a128a89987f2ull, 0xfc53bc168a517b92ull }, { 0xfc51a33ac677daaaull, 0xfc52e6ab05833677ull }, { 0xfc51bd3458928896ull, 0xfc536d7d42d8440cull }, { 0xfc51bdb1f035afc1ull, 0xfc52f92f8d600c46ull }, { 0xfc520e784732462aull, 0xfc50caa62733bc89ull }, { 0xfc521c2d8c376f41ull, 0xfc5265bd43ea00c1ull }, { 0xfc5234a87c774b95ull, 0xfc5317e67438011cull }, { 0xfc527e17bdabc5e9ull, 0xfc5035280d5f40f6ull }, { 0xfc52a683fd7208f4ull, 0xfc53aee1e150a525ull }, { 0xfc52de12dfac6d11ull, 0xfc534d6c72200821ull }, { 0xfc5358e52d19501eull, 0xfc52f5c252ae69e0ull }, { 0xfc53a1b8bdda0349ull, 0xfc5099b4762ec4e9ull }, { 0xfc53ee335e7f14f8ull, 0xfc51872591f9b5e7ull } };
Bytes her_moves(const Bytes &his, const Bytes &hers, int *missing)
{
    const uint64_t USUAL_FACE = 0xfc50caa62733bc89ull; const uint32_t n = hers.size() > 64 ? u32(&hers[4]) : 0, m = his.size() > 64 ? u32(&his[4]) : 0; *missing = 0;
    if (!n || !m || u32(&hers[0]) != 0x0c012b72 || u32(&his[0]) != 0x0c012b72 || n > 1000 || m > 1000 || 32 + n * 16ull > hers.size() || 32 + m * 16ull > his.size()) return {};
    for (int i = 0; i < 2; i++) if (u16(&hers[8 + i * 2]) > u16(&his[8 + i * 2]) + 4) return {}; // how many bones and tracks: the one that has more is not used
    std::map<uint64_t, std::pair<uint32_t, uint32_t>> l; for (uint32_t i = 0; i < n; i++) { const uint8_t *e = &hers[32 + i * 16]; const uint32_t at = u32(e + 8), size = u32(e + 12); if (at < 32 + n * 16 || at > hers.size() || size > hers.size() - at) return {}; l[u64(e)] = { at, size }; }
    if (!l.count(USUAL_FACE)) return {}; Bytes r(his.begin(), his.begin() + 32 + m * 16); std::map<uint64_t, uint32_t> put_at;
    for (uint32_t i = 0; i < m; i++) {
        uint64_t name = 0; for (auto &p : MOVES) if (p[0] == u64(&his[32 + i * 16])) name = p[1]; if (!l.count(name)) name = USUAL_FACE, ++*missing; const auto from = l[name];
        if (!put_at.count(name)) { r.resize((r.size() + 15) & ~(size_t)15); put_at[name] = (uint32_t)r.size(); r.insert(r.end(), hers.begin() + from.first, hers.begin() + from.first + from.second); }
        memcpy(&r[32 + i * 16 + 8], &put_at[name], 4); memcpy(&r[32 + i * 16 + 12], &from.second, 4);
    }
    return r;
}
void read_moves()
{
    if (s_her_moves.empty()) { Files f = mgo_files("/Assets/mgo/pack/player/motion/mgo_player_resident_motion.fpk"); if (const Bytes *b = file(f, "/player2_avf_facial.mtar")) s_her_moves = *b; else put("! gear: how women move their faces is not in Metal Gear Online's files"); }
    if (s_her_lip_data.empty()) { const std::string p = "/Assets/mgo/pack/player/parts/plparts_avatar_woman"; Files f = mgo_files(p + ".fpk"), d = mgo_files(p + ".fpkd"); const Bytes *l = file(f, "/avf.ladb"), *s = file(d, ".parts"); if (l && s) { s_her_lips = fox_name(*s, "/avf.ladb"); s_her_lip_data = *l; } put("%sgear: her lips: %s, %u bytes", s_her_lips.first ? "" : "! ", s_her_lips.second.c_str(), (unsigned)s_her_lip_data.size()); }
}
bool read_her(Gear &o)
{
    // most of the time only her clothes change, so the last head stays here
    static Gear last; static int was[2] = { -1, -1 }; if (was[0] == o.face && was[1] == o.cut) { o.cut = last.cut; o.type = last.type; o.skin = last.skin; o.brow = last.brow; memcpy(o.shaped, last.shaped, sizeof o.shaped); o.head = last.head; o.head_sim = last.head_sim; o.shape = last.shape; o.shapes = last.shapes; o.hair = last.hair; o.head_pics = last.head_pics; o.files = last.files; o.flags |= last.flags & BALD; return true; }
    const int asked[2] = { o.face, o.cut }; read_moves(); if (!her_faces()) return false; const HerFace &h = s_her_faces[std::max(0, std::min(HER_FACES - 1, o.face))]; o.type = h.type; o.skin = h.skin; o.brow = h.brow; memcpy(o.shaped, h.v, sizeof h.v); o.cut = o.cut ? o.cut - 1 : h.cut; if (o.cut < 0) { o.cut = 0; o.flags |= BALD; }
    const std::string dir = "/Assets/mgo/pack/player/avatar/", n = "avf0_type" + std::to_string(o.type) + "_v00", face = dir + "face/plfova_" + n, cut = dir + "hair/plfova_avf_hair_" + "abcd"[o.cut & 3] + "0_v00"; const DWORD t0 = GetTickCount();
    auto one = [&](const std::string &pack, const char *end, Bytes &to) { Files f = mgo_files(pack); if (const Bytes *b = file(f, end)) { to = *b; return true; } put("! gear: %s has no %s", pack.c_str(), end); return false; };
    if (!one(face + ".fpk", ".fmdl", o.head) || !one(face + ".fpkd", ".sim", o.head_sim) || !one(dir + "deform/pldfrm_" + n + ".fpk", ".dfrm", o.shape) || !one(dir + "deform/avm_dfrm_women_mtar.fpk", ".mtar", o.shapes) || !one(cut + ".fpk", ".fmdl", o.hair)) return false;
    with_shadow(o.head); with_shadow(o.hair); std::vector<uint64_t> want; for (const Bytes *m : { &o.head, &o.hair }) { const Lists l = lists(*m); if (!l.ok) return false; for (uint32_t i = 0; i < l.n[21]; i++) want.push_back(u64(&(*m)[l.at[21] + i * 8])); }
    for (auto &x : { face, cut }) { const uint64_t pack = s_hash((x + ".pftxs").c_str()); size_t c = 0; if (uint8_t *t = mgo_read(pack, &c)) { pics_add(o.head_pics, Bytes(t, t + c), want); free(t); } mgo_pictures(want, o.files, pack); }
    std::vector<uint64_t> skin = { s_her_srm, s_her_nrm[o.skin] }; for (uint64_t x : s_her_skin[o.skin]) skin.push_back(x); for (auto &c : HER_HAIR[o.cut & 3]) for (uint64_t x : c) if (std::find(skin.begin(), skin.end(), x) == skin.end()) skin.push_back(x); mgo_pictures(skin, o.files, s_hash((face + ".pftxs").c_str())); // these are loaded by name
    for (auto *l : { &want, &skin }) for (uint64_t w : *l) { if (!o.files.count(w)) for (uint64_t t : g_tex_type) { const uint64_t h = (w & 0x7ffffffffffffull) | t << 51; size_t c = 0; uint8_t *b = mgo_read(h, &c); if (!b) b = game_read(h, &c); if (b) { o.files[h].assign(b, b + c); free(b); } else break; } if (!o.files.count(w)) put("%sgear: texture %016llx of her is in neither game's files", l == &skin ? "! " : "", (unsigned long long)w); }
    put("gear: a woman, face %d (head %d, skin %d, eyebrows %d), hair %d: %u, %u, %u and %u bytes, %u of textures for the packs, %lu ms", o.face + 1, o.type, o.skin, o.brow, o.cut + 1, (unsigned)o.head.size(), (unsigned)o.shape.size(), (unsigned)o.shapes.size(), (unsigned)o.hair.size(), (unsigned)o.head_pics.size(), GetTickCount() - t0); last = o; memcpy(was, asked, sizeof was); return true;
}
std::vector<const char *> options(const GearPiece &g, int which)
{
    std::vector<const char *> v; if (!which) { if (g.colour) for (int i = 0; i < (g.flags & MANY ? (int)(sizeof COLOURS / sizeof *COLOURS) : USUAL); i++) v.push_back(COLOURS[i]); return v; }
    if (g.second && !strncmp(g.second, "com_", 4)) return { std::begin(COLOURS), std::end(COLOURS) }; // a shirt
    if (g.second) for (auto &t : SECOND) for (auto c : t) if (!strcmp(c, g.second)) return { t[0], t[1], t[2] }; return v;
}
const char *colour(const GearPiece &g, int which) // the chosen one
{
    const auto &m = g_set.gear_colour[which]; const auto f = m.find(g.id); if (f != m.end()) for (auto c : options(g, which)) if (f->second == c) return c; return which ? g.second : g.colour;
}
bool nothing(const std::string *s) { for (int i = 0; i < GEAR_SLOTS; i++) if (!s[i].empty()) return false; return true; }
std::string words(const std::string *s, const char *gap = " ") { std::string r; for (int i = 0; i < GEAR_SLOTS; i++) r += (i ? gap : "") + (s[i].empty() ? std::string("-") : s[i]); return r; }
// What goes together: all that does not go through something else. Metal Gear Online keeps more apart, by its classes and suits. Its vests are made for
// the outfits of a class, from the slim ones of the infiltrator (in) over the scout (re) to the bulky ones of the enforcer (te), where a slim vest would
// be inside of the outfit. Of the suits, most have straps and pouches of their own there. Only the collar of the Battle Dress goes through a hood.
bool one_of(const std::string &s, std::initializer_list<const char *> l) { for (auto x : l) if (s == x) return true; return false; }
// Every piece belongs to one of Metal Gear Online's three classes (the first letter of its name), or to all of them.
int class_of(const std::string &id) // 1 infiltrator, 2 scout, 4 enforcer, 0 all of them
{
    if (id.empty() || one_of(id, { "none", "inb_m03", "cms_m01", "cms_m02", "inh_m02", "reh_m01", "teh_m01", "inc_m05", "inc_m06", "inc_m07" })) return 0; return id[0] == 'i' ? 1 : id[0] == 'r' ? 2 : id[0] == 't' ? 4 : 0;
}
bool alone(const std::string &out) { for (auto &g : OUTFITS) if (out == g.id) return g.flags & ALONE; return false; }
bool shared_vest(const std::string &id) { return one_of(id, { "inc_m05", "inc_m06", "inc_m07" }); }
std::string size_for(const std::string &id, const std::string &out) // these three come in a size for each class, called rec_ and tec_ in the files. "": it does not go over that outfit
{
    if (!shared_vest(id)) return id; if (alone(out) && !g_set.free_gear) return ""; if (out == "cms_m01" || out == "cms_m02") return "tec" + id.substr(3); const int c = class_of(out); return (c == 2 ? "rec" : c == 4 ? "tec" : "inc") + id.substr(3);
}
// What goes together in Metal Gear Online. vest: the one that is worn, "" if none
bool fits(int slot, const std::string &id, const std::string &out, const std::string &vest = "")
{
    if (g_set.free_gear || id.empty() || slot == 3) return true; const int c = class_of(id); auto same = [&](const std::string &o) { const int k = class_of(o); return !c || !k || c == k; };
    if (slot == 2) return !alone(out) && same(out); if (slot != 0) return true;
    if (one_of(id, { "ins_m01", "res_m01", "tes_m01" })) return out == id.substr(0, 3) + "_m00"; // the masks belong to their suits
    if (!id.compare(0, 4, "hat_") || id == "none") return true; if (out == "cms_m01" || out == "cms_m02") return one_of(id, { "inh_m01", "inh_m02", "reh_m04", "teh_m01", "teh_m02", "teh_m04" });
    if (one_of(out, { "ins_m02", "res_m02", "tes_m02" })) return false; if (out == "ins_m00" || out == "res_m00") return id == "reh_m01" || id == "teh_m01"; if (out == "tes_m00") return id == "inh_m02" || id == "teh_m01";
    return same(out) && same(vest);
}
bool eyes_fit(const std::string &id, const std::string &hat) { if (g_set.free_gear || id.empty()) return true; for (auto &g : HATS) if (hat == g.id) return !(g.flags & NO_EYES); return true; }
std::string vest_on(const std::string &vest, const std::string &out) { return fits(2, vest, out) ? vest : ""; }
std::string pick_one(int slot);
std::string pick(int slot) { return pick_one(slot) + (slot < 3 && g_set.free_gear && !g_set.gear[slot].empty() ? " free" : "") + (slot == 3 && g_set.woman ? " woman " + std::to_string(g_set.her_face) + " " + std::to_string(g_set.her_hair) + (g_set.more_physics && g_set.gear[3] == "cms_m01" ? " swings" : "") : "") + (slot == 3 && g_set.avatar_voice >= 0 ? " voice " + std::to_string(g_set.avatar_voice) : "") + (slot == 3 ? look_text() : ""); } // all that is chosen, as one text
std::string pick_one(int slot)
{
    for (auto &g : gear_list(slot)) if (g_set.gear[slot] == g.id) { const char *a = colour(g, 0), *b = colour(g, 1); return g_set.gear[slot] + " " + (a ? a : "-") + " " + (b ? b : "-") + (g.flags & SKIN ? " " + std::to_string(g_set.skin) : ""); } return g_set.gear[slot];
}
bool asks(std::string *all = nullptr) { bool r = false; for (int i = 0; i < GEAR_SLOTS; i++) { const std::string p = pick(i); r |= p != s_asked[i]; if (all) all[i] = p; } return r; } // is something else picked now?
DWORD WINAPI read_thread(void *what)
{
    const DWORD t0 = GetTickCount(); Gear &o = *(Gear *)what;
    if (o.her && !read_her(o)) { o.her = false; o.failed = true; for (auto &w : o.want) w.clear(); } if (o.her) o.any = true, o.flags |= NO_HORN;
    fill_look(o); const bool shirt = o.want[3] == "cms_m02", top = o.her && o.want[3] == "cms_m01"; if (shirt || top) { GearPiece p = shirt ? SHIRT : TOP; if (!o.col[3][1].empty()) p.colour = o.col[3][1].c_str(); read_piece(o, GEAR_SLOTS, p); // goes into the outfit
        for (auto &v : gear_list(2)) if (o.want[2] == v.id && o.piece[GEAR_SLOTS].on && fits(2, v.id, o.want[3])) { const std::string size = size_for(v.id, o.want[3]), id = o.her ? her(size) : size; Files f = mgo_files("/Assets/mgo/pack/player/fova/" + id + ".fpk"); if (const Bytes *m = file(f, ".fmdl")) { const DWORD t = GetTickCount(); const int n = push_under(&o.piece[GEAR_SLOTS].model, *m); put(n < 0 ? "! gear: the shirt could not be put under %s" : "gear: the shirt under %s: %d points moved in, %lu ms", v.name, n, GetTickCount() - t); } } }
    for (int i : { 3, 0, 1, 2 }) for (auto &g : gear_list(i)) if (o.want[i] == g.id && fits(i, g.id, o.want[3], vest_on(o.want[2], o.want[3])) && !(i == 1 && o.piece[0].on && !eyes_fit(g.id, o.want[0]))) { GearPiece p = g; const std::string size = i == 2 ? size_for(g.id, o.want[3]) : ""; if (!size.empty()) p.id = size.c_str(); if (g.colour) p.colour = o.col[i][0].c_str(); if (g.second) p.second = shirt || top ? i == 3 ? nullptr : o.col[i][1].c_str() : o.col[i][1].c_str(); if (read_piece(o, i, p)) { o.any = true; o.flags |= g.flags; } }
    o.failed |= !o.any && !nothing(o.want); put("gear: read in %lu ms, %d textures", GetTickCount() - t0, (int)o.files.size());
    if (s_first) { s_now = &o; s_first = false; } else delete (Gear *)InterlockedExchangePointer((void *volatile *)&s_next, &o); // one that nobody has seen yet
    InterlockedExchange(&s_reading, 0); return 0;
}
void read_it()
{
    Gear *o = new Gear; o->voice = g_set.avatar_voice; o->man = g_set.man_face; memcpy(o->picks, g_set.avatar_pick[g_set.woman], sizeof o->picks); o->moved = g_set.avatar_slide[g_set.woman]; o->her = g_set.woman && gear_can_woman(); o->face = g_set.her_face; o->cut = g_set.her_hair; for (int i = 0; i < GEAR_SLOTS; i++) { o->want[i] = g_set.gear[i]; s_asked[i] = pick(i); for (auto &g : gear_list(i)) if (g_set.gear[i] == g.id) for (int k = 0; k < 2; k++) if (const char *c = colour(g, k)) o->col[i][k] = c; } s_reading = 1;
    if (HANDLE t = CreateThread(0, 0, read_thread, o, 0, 0)) CloseHandle(t); else { delete o; s_first = false; s_reading = 0; }
}
const Gear *ready() { static volatile LONG waited; while (s_first && waited < 8000) { Sleep(10); InterlockedExchangeAdd(&waited, 10); } const Gear *g = s_now; return g && g->any ? g : nullptr; }
Bytes fv2_with(const Bytes &v, const std::vector<const Piece *> &more) // the hair's, with more models. 40 bytes, 12 for each model, 0, then the files
{
    if (v.size() != 72 || memcmp(&v[0], "FOV2", 4) || v[36] != 1 || u16(&v[10]) != 64 || u16(&v[14]) != 1 || v[32] || v[33] || v[34] || v[37]) return {};
    Bytes o(v.begin(), v.begin() + 52); std::vector<uint64_t> refs = { u64(&v[64]) };
    for (auto p : more) { uint16_t line[6] = { (uint16_t)refs.size(), 0xffff, 0xffff, 0xffff, 0xffff, 0xffff }; refs.push_back(p->ref[0]); if (p->ref[1]) { line[1] = (uint16_t)refs.size(); refs.push_back(p->ref[1]); } if (p->ref[2]) { line[4] = (uint16_t)refs.size(); refs.push_back(p->ref[2]); } o.insert(o.end(), (uint8_t *)line, (uint8_t *)line + 12); }
    const uint16_t rest = (uint16_t)((o.size() + 4 + 7) & ~7u), at = (uint16_t)((rest + 15) & ~15u), n = (uint16_t)refs.size(); o.resize(at); memcpy(&o[8], &rest, 2); memcpy(&o[10], &at, 2); memcpy(&o[14], &n, 2); memcpy(&o[16], &at, 2); o[36] = (uint8_t)(1 + more.size());
    o.insert(o.end(), (uint8_t *)refs.data(), (uint8_t *)(refs.data() + refs.size())); return o;
}
bool blank(Bytes &m) // a model of which nothing shows: its triangles all have their three corners in one place
{
    const Lists l = lists(m); if (!l.ok || l.n[14] != 3) return false; const uint32_t desc = u32(&m[8]), n = u32(&m[32]), shapes = u32(&m[48]); if (desc + n * 8 + 24 > m.size()) return false; const uint8_t *e = &m[desc + n * 8]; if (u32(e + 12) != 2) return false;
    const uint8_t *q = &m[l.at[14] + 32]; const uint64_t at = (uint64_t)shapes + u32(e + 16) + u32(q + 8), size = u32(q + 4); if (at + size > m.size()) return false; memset(&m[at], 0, size); return true;
}
volatile DWORD s_marked; volatile LONG s_unmarking;
DWORD WINAPI unmark(void *) { while (GetTickCount() - s_marked < 30000) Sleep(500); DeleteFileW(mark().c_str()); s_unmarking = 0; return 0; }
void mark_it() // if the game closes within the next 30 seconds, it is off the next time
{
    s_marked = GetTickCount(); if (HANDLE t = CreateFileW(mark().c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0); t != INVALID_HANDLE_VALUE) CloseHandle(t);
    if (!InterlockedExchange(&s_unmarking, 1)) { if (HANDLE t = CreateThread(0, 0, unmark, 0, 0, 0)) CloseHandle(t); else s_unmarking = 0; }
}
}
bool gear_fits(int slot, const char *id) { const std::string x = id ? id : g_set.gear[slot]; const std::string v = vest_on(g_set.gear[2], g_set.gear[3]); return slot == 1 ? !fits(0, g_set.gear[0], g_set.gear[3], v) || eyes_fit(x, g_set.gear[0]) : fits(slot, x, g_set.gear[3], v); } // with what is picked now
const char *gear_why(int slot) { return slot == 1 ? "Not with this headgear" : slot == 0 && fits(0, g_set.gear[0], g_set.gear[3]) ? "Not with this vest" : "Not with this outfit"; } // when it does not fit
int gear_classes(int slot, const std::string &id) // which class a vest is from, or from which ones the vests fit over an outfit: 1 infiltrator, 2 scout, 4 enforcer
{
    if (id.empty()) return 0; if (slot == 2) return shared_vest(id) ? 7 : class_of(id); if (slot == 0) return g_set.free_gear ? 0 : class_of(id); int c = 0; if (slot == 3) for (auto &g : CHEST) if (!shared_vest(g.id) && fits(2, g.id, id)) c |= gear_classes(2, g.id); return c;
}
bool gear_body() { const Gear *g = s_now; return !s_first && g && g->dressed; }
void gear_wait() { ready(); }
const std::vector<uint8_t> *gear_body_pack(uint64_t h) // stays for a while after something else is worn
{
    static const uint64_t PACK[3] = { body_file(0), body_file(1), body_file(2) }; for (int i = 0; i < 3; i++) if (h && h == PACK[i]) { const Gear *g = ready(); if (!g || !g->dressed) return nullptr; if (!i) mark_it(); return &g->body[i]; } return nullptr;
}
void gear_seen(uint64_t h) // the game loads the skin of the avatar's body: which one is it?
{
    static uint64_t known[8][5]; static volatile LONG made; if (!s_hash || !h) return;
    if (made != 2) { if (InterlockedCompareExchange(&made, 1, 0)) return; int k = 0; for (auto b : { "sna0", "sna1", "sna8", "avm0", "dla0", "dla1", "dld0", "dlb0" }) { for (int i = 0; i < 5; i++) known[k][i] = s_hash((std::string("/Assets/tpp/pack/player/avatar/body/plfova_") + b + "_main0_skin0_c0" + std::to_string(i) + ".fpk").c_str()); k++; } made = 2; }
    for (auto &b : known) for (int i = 0; i < 5; i++) if (h == b[i] && g_set.skin != i) { g_set.skin = i; put("gear: the avatar's skin is number %d", i); }
}
void gear_exit() { if (s_hash) DeleteFileW(mark().c_str()); } // closed the normal way
std::vector<GearPiece> gear_list(int slot) { if (slot == 3 && g_set.woman) { std::vector<GearPiece> v(std::begin(OUTFITS), std::end(OUTFITS)); for (auto &g : v) if (!strcmp(g.id, "cms_m01")) g.second = TOP.colour; return v; } return slot == 3 ? std::vector<GearPiece>(std::begin(OUTFITS), std::end(OUTFITS)) : slot == 2 ? std::vector<GearPiece>(std::begin(CHEST), std::end(CHEST)) : slot ? std::vector<GearPiece>(std::begin(EYES), std::end(EYES)) : std::vector<GearPiece>(std::begin(HATS), std::end(HATS)); }
void gear_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; for (int i = 0; i < NHAIR; i++) for (int k = 0; k < 2; k++) s_pack[i][k] = hash((std::string("/Assets/tpp/pack/player/avatar/hair/plfova_avm_hair_") + HAIR[i] + (k ? ".pftxs" : ".fpk")).c_str());
    for (int i = 0; i < NHAIR; i++) s_moves[i] = hash((std::string("/Assets/tpp/pack/player/avatar/hair/plfova_avm_hair_") + HAIR[i] + ".fpkd").c_str());
    for (int i = 0; i < 16; i++) for (int k = 0; k < 2; k++) s_faces[i][k] = hash(("/Assets/tpp/pack/player/avatar/face/plfova_avm" + std::to_string(i / 8) + "_type" + std::to_string(i % 8) + "_v00" + (k ? ".pftxs" : ".fpk")).c_str());
    for (int i = 0; i < 16; i++) { const std::string n = "avm" + std::to_string(i / 8) + "_type" + std::to_string(i % 8) + "_v00", p = "/Assets/tpp/pack/player/avatar/"; s_head_sims[i] = hash((p + "face/plfova_" + n + ".fpkd").c_str()); s_shape[i] = hash((p + "deform/pldfrm_" + n + ".fpk").c_str()); }
    s_face_moves = hash("/Assets/tpp/pack/player/motion/player2_facial_snake.fpk"); s_shapes = hash("/Assets/tpp/pack/player/avatar/deform/avm_dfrm_men_mtar.fpk"); const std::string pic = "/Assets/mgo/chara/avm/Pictures/face/avf0_type0_v0"; s_her_srm = hash((pic + "0_def_srm.ftex").c_str());
    for (int i = 0; i < 8; i++) { s_her_nrm[i] = hash((pic + std::to_string(i) + "_def_nrm.ftex").c_str()); for (int k = 0; k < 5; k++) s_her_skin[i][k] = hash((pic + std::to_string(i) + "_c0" + std::to_string(k) + "_bsm.ftex").c_str()); }
    for (int i = 0; i < 3; i++) s_horns[i] = hash(("/Assets/tpp/pack/player/avatar/hone/plfova_avm_hone_v0" + std::to_string(i) + ".fpk").c_str());
    for (int i = 0; i < GEAR_SLOTS; i++) { bool there = false; for (auto &g : gear_list(i)) there |= g_set.gear[i] == g.id; if (!there) g_set.gear[i].clear(); }
    if (DeleteFileW(mark().c_str()) && !nothing(g_set.gear)) { put("! gear: the game closed right after loading %s, turned off", words(g_set.gear).c_str()); g_set.woman = false; for (auto &x : g_set.gear) x.clear(); s_closed = true; settings_save(); }
    if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; if (nothing(g_set.gear) && g_set.avatar_voice < 0 && look_text().empty()) return;
    s_first = true; read_it();
}
std::vector<const char *> gear_colours(const GearPiece &g, int which, const char **now) { *now = colour(g, which); return options(g, which); }
std::vector<std::string> gear_all_colours() { std::vector<std::string> v; for (auto &t : SECOND) v.insert(v.end(), t, t + 3); v.insert(v.end(), std::begin(COLOURS), std::end(COLOURS)); return v; }
uint64_t gear_colour_texture(const std::string &id, std::map<uint64_t, Bytes> &got)
{
    const std::string at = "/Assets/mgo/pack/player/fova/" + id; Files c = mgo_files(at + ".fpk"); const Bytes *w = file(c, ".fv2"); if (!w || w->size() < 64 || memcmp(&(*w)[0], "FOV2", 4) || u16(&(*w)[10]) + 8u > w->size()) return 0;
    const uint64_t name = u64(&(*w)[u16(&(*w)[10])]); mgo_pictures({ name }, got, s_hash((at + ".pftxs").c_str())); return got.count(name) ? name : 0;
}
void gear_poll() // every frame, on the thread that draws, which is also where things get picked
{
    if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; // this game has no clothes for her
    std::string p[GEAR_SLOTS]; if (!s_hash || s_first || s_reading || !asks(p)) return;
    static int skin = g_set.skin; if (skin != g_set.skin) { skin = g_set.skin; settings_save(); }
    s_closed = s_gave_up = false; put("gear: now %s", words(p, ", ").c_str()); read_it();
}
static void take(Gear *o)
{
    std::lock_guard<std::mutex> lk(s_mtx), lk2(s_olds_mtx); const DWORD now = GetTickCount(); if (Gear *was = (Gear *)InterlockedExchangePointer((void *volatile *)&s_now, o)) s_olds.push_back({ now, was });
    while (s_olds.size() > 3 && now - s_olds[0].first > 10000) { delete s_olds[0].second; s_olds.erase(s_olds.begin()); } InterlockedIncrement(&s_gen);
}
int gear_voice() { gear_wait(); const Gear *g = s_now; return g ? g->voice : -1; } // whose the sounds of the avatar are, while it is loaded
void gear_commit() { if (s_next) if (Gear *o = (Gear *)InterlockedExchangePointer((void *volatile *)&s_next, nullptr)) take(o); } // while no character is being loaded: its files belong together
long gear_gen() { return s_gen; } // changes with what is worn
void gear_proven() { s_proven = s_gen; }
bool gear_give_up() // the avatar does not come back with it
{
    const Gear *g = s_now; if (!g || !g->any || s_proven == s_gen) return false;
    put("! gear: the avatar did not load with %s, turned off", words(g->want).c_str()); if (std::equal(std::begin(g->want), std::end(g->want), g_set.gear)) { g_set.woman = false; for (int i = 0; i < GEAR_SLOTS; i++) { s_asked[i].clear(); g_set.gear[i].clear(); } settings_save(); }
    s_gave_up = true; take(new Gear); DeleteFileW(mark().c_str()); return true;
}
bool gear_uses(uint64_t h) { const Gear *g = s_now; if (s_first || (g && g->any)) { for (uint64_t x : s_moves) if (h == x) return true; for (auto &p : s_pack) if (h == p[0] || h == p[1]) return true; for (uint64_t x : s_horns) if (h == x) return true; if (s_first || g->her) { if (h == s_shapes || h == s_face_moves) return true; for (int i = 0; i < 16; i++) if (h == s_shape[i] || h == s_head_sims[i]) return true; } if (s_first || g->her || g->flags & (BAND | BEARD | HEAD)) for (auto &p : s_faces) if (h == p[0] || h == p[1]) return true; } return false; }
bool gear_pack(uint64_t h, const uint8_t *d, size_t n, Bytes *to)
{
    if (!ready()) return false; std::lock_guard<std::mutex> lk(s_mtx); const Gear *o = ready(); if (!o) return false; const int flags = o->flags | (o->bald ? BALD : 0); Bytes was(d, d + n); bool tex = false; for (int i = 0; i < NHAIR; i++) tex |= h == s_pack[i][1]; bool face = false; for (auto &p : s_faces) { tex |= h == p[1] && (o->her || flags & BAND); face |= h == p[0]; }
    if (h == s_face_moves) {
        Files f; std::vector<std::pair<std::string, Blob>> out; int c = 0, missing = 0; if (!o->her || !fpk_check(was.data(), n) || !fpk_list({ was.data(), n }, collect, &f)) return false;
        for (auto &i : f) if (ends(i.first, "/TppPlayer2Facial.mtar")) { Bytes b = her_moves(i.second, s_her_moves, &missing); if (b.empty()) { put("! gear: the movements of her face are laid out in another way (%u and %u bytes)", (unsigned)i.second.size(), (unsigned)s_her_moves.size()); return false; } i.second = b; c++; }
        if (!c) { put("! gear: the movements of the face are not where they should be"); for (auto &i : f) put("    %s", i.first.c_str()); return false; } static volatile LONG said; if (InterlockedIncrement(&said) <= 3) put("gear: she moves her face like a woman, %d of the movements are her usual face", missing);
        for (auto &i : f) out.push_back({ i.first, { i.second.data(), (uint32_t)i.second.size() } }); *to = pack_of(out, false); return !to->empty();
    }
    { bool shape = h == s_shapes, sims = false; for (int i = 0; i < 16; i++) { shape |= h == s_shape[i]; sims |= h == s_head_sims[i]; } // what belongs to her head, under the names of his
      if (shape || sims) { if (!o->her) return false; const char *end = h == s_shapes ? ".mtar" : sims ? ".sim" : ".dfrm"; const Bytes &with = h == s_shapes ? o->shapes : sims ? o->head_sim : o->shape;
        Files f; std::vector<std::pair<std::string, Blob>> out; int c = 0; if (with.empty() || !fpk_check(was.data(), n) || !fpk_list({ was.data(), n }, collect, &f)) return false; for (auto &i : f) if (ends(i.first, end)) { i.second = with; c++; }
        if (c != 1) { put("! gear: %016llx has %d of %s", (unsigned long long)h, c, end); return false; } for (auto &i : f) out.push_back({ i.first, { i.second.data(), (uint32_t)i.second.size() } }); *to = pack_of(out, sims); return !to->empty(); } }
    if (tex) {
        if (!is_pics(was)) { put("! gear: the hair's textures are laid out in another way (%u bytes)", (unsigned)n); return false; }
        std::vector<uint64_t> have; for (size_t at = 32; at + 20 <= was.size() && !memcmp(&was[at], "FTEX", 4); at += std::max(20u, u32(&was[at + 4]))) have.push_back(u64(&was[at + 8]));
        Bytes add = o->pics; add.insert(add.end(), o->head_pics.begin(), o->head_pics.end());
        uint32_t c = u32(&was[24]); for (size_t at = 0; at + 20 <= add.size() && !memcmp(&add[at], "FTEX", 4); ) { const uint32_t z = u32(&add[at + 4]); const uint64_t w = u64(&add[at + 8]); if (z < 20 || at + z > add.size()) break; if (std::find(have.begin(), have.end(), w) == have.end()) { was.insert(was.end(), add.begin() + at, add.begin() + at + z); have.push_back(w); c++; } at += z; }
        const uint32_t z = (uint32_t)was.size() - 16; memcpy(&was[20], &z, 4); memcpy(&was[24], &c, 4); *to = was; return true;
    }
    for (uint64_t x : s_moves) if (h == x) {
        Files f; std::vector<std::pair<std::string, Blob>> out; if (!fpk_check(was.data(), n) || !fpk_list({ was.data(), n }, collect, &f)) return false; const size_t had = f.size();
        for (auto &e : o->piece) if (e.on && e.ref[2]) f.push_back({ e.sim_name, e.sim }); if (f.size() == had) return false;
        for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 1) < fpk_rank(b.first.c_str(), 1); }); *to = pack_of(out, true); return !to->empty();
    }
    Files f; if (!fpk_check(was.data(), n) || !fpk_list({ was.data(), n }, collect, &f)) return false; bool any = false;
    std::vector<std::pair<std::string, Blob>> out; Files made; Bytes *hair = nullptr, *vary = nullptr; for (auto &i : f) { if (ends(i.first, ".fmdl")) hair = &i.second; if (ends(i.first, ".fv2")) vary = &i.second; } if (!hair || !vary) return false;
    for (uint64_t x : s_horns) if (h == x) { // under a hat
        if (!(flags & NO_HORN)) return false; if (!blank(*hair)) { put("! gear: the horn can't be hidden"); return false; }
        for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); *to = pack_of(out, false); return !to->empty();
    }
    if (face) {
        bool done = o->her; if (o->her) *hair = o->head; if (flags & BAND) { if (show_band(*hair, o->band)) done = true; else put("! gear: this head has no bandana"); }
        const bool say = !InterlockedExchange(&o->said[0], 1); if (flags & BEARD) { const int c = blank_parts(*hair, CHIN); done |= c > 0; if (say) put("gear: %d part(s) of the head are under it", c); }
        if (flags & HEAD) { if (blank_head(*hair)) done = true; else put("! gear: the head can't be hidden"); if (say) put("gear: it comes with a head of its own"); } if (!done) return false;
        for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); *to = pack_of(out, false); return !to->empty();
    }
    if (o->her) { *hair = o->hair; any = true; } if (flags & (BAND | STRIP)) { const int c = blank_parts(*hair, UNDER); any |= c > 0; if (!InterlockedExchange(&o->said[1], 1)) put("gear: %d part(s) of the hair are under it", c); }
    if (flags & BALD) { if (blank(*hair)) any = true; else put("! gear: the hair can't be hidden"); }
    if (const Piece &e = o->piece[0]; e.on && !e.bones) { Bytes m = with_hat({ hair->data(), hair->size() }, { e.model.data(), e.model.size() }, {}, HAT_AT); if (m.empty()) put("! gear: that hat can't be put on this hair"); else { *hair = m; any = true; } }
    std::vector<const Piece *> more; for (auto &e : o->piece) if (e.on && e.bones) more.push_back(&e);
    if (!more.empty()) { Bytes v = fv2_with(*vary, more); if (v.empty()) put("! gear: the hair's setup is laid out in another way"); else { *vary = v; any = true; for (auto e : more) { made.push_back({ e->model_name, e->model }); if (e->ref[1]) made.push_back({ e->frdv_name, e->frdv }); } } }
    if (!any) return false; for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); for (auto &i : made) out.push_back({ i.first, { i.second.data(), i.second.size() } });
    std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 0) < fpk_rank(b.first.c_str(), 0); }); *to = pack_of(out, false);
    if (to->empty()) return false; mark_it(); return true;
}
bool gear_picture(uint64_t h, Bytes *to) // the larger sizes of the textures are files of their own. Also those of what was worn before, it can still be there
{
    const Gear *g = s_now; if (s_first || !g) return false; std::lock_guard<std::mutex> lk(s_olds_mtx); g = s_now;
    auto in = [&](const Gear *x) { const auto i = x->files.find(h); if (i == x->files.end()) return false; if (to) *to = i->second; return true; };
    if (in(g)) return true; for (size_t i = s_olds.size(); i--;) if (in(s_olds[i].second)) return true; return false;
}
const char *gear_state(bool *bad)
{
    *bad = true; if (s_closed) return "The game closed right after loading the gear, so Cipher turned it off."; if (s_gave_up) return "Your avatar didn't load with that, so Cipher turned it off.";
    const Gear *g = s_now; const bool on = !nothing(g_set.gear) || !look_text().empty(), going = s_reading || s_next || asks();
    if (going && !g_player_ok) return "Restart the game to see the change.";
    if (!going && on && g && g->failed) return "Metal Gear Online's files could not be read. It has to be installed next to the game.";
    *bad = false; if (going || look_waiting()) return player_updated() ? "Changing... go back to the game if it takes long." : "It changes when your avatar is there.";
    return !on ? "Nothing picked, your avatar looks the way you made it." : look_wears() ? g_set.gear[0] == "none" && g_set.gear[1].empty() && g_set.gear[2].empty() && g_set.gear[3].empty() ? "The horn is hidden." : "Your avatar is wearing it." : "Ready. It shows when your avatar is there.";
}
// What the game does with a head and its hair when they are there, or when the bandana comes on or off: a (what holds the parts), the head's
// model and its physics, and which bandana. The physics of the loose parts of a piece should run by then. If not, they are started here.
typedef void (*BandFn)(uint8_t *, void *, uint8_t *, uint32_t); static BandFn o_band; static uint8_t *s_exe; static bool s_can_stop;
static void h_band(uint8_t *a, void *model, uint8_t *sim, uint32_t which)
{
    const Gear *g = s_now; const bool on = g && g->any, band = on && g->flags & BAND; o_band(a, model, sim, band && !which ? 1 : which); if (!on) return;
    const bool say = InterlockedIncrement(&g->times) <= 12; if (say && band) put("gear: the bandana is on (it was %u), its ends %s", which, sim ? sim[0x44] & 4 ? "swing" : "don't swing" : "have no physics");
    uint8_t *hair = *(uint8_t **)(a + 0x68); if (!hair || !*(uint8_t **)(a + 0x80)) return; const uint32_t n = std::min(8u, u32(hair + 0x20));
    for (uint32_t i = 1; i < n; i++) if (uint8_t *p = ((uint8_t *(*)(uint8_t *, uint32_t))(s_exe + 0x4e6e00))(hair, i)) { const uint8_t was = p[0x44]; if (!(was & 4)) ((uint8_t (*)(uint8_t *, float))(s_exe + 0x1d83ef0))(p, 0.f); if (say) put("gear: loose parts of piece %u: %02x, now %02x", i, was, p[0x44]); }
}
// How far the loose parts turn while playing, for the log: every frame, from where the game puts the bones of a piece.
typedef void (*FrameFn)(uint8_t *, float *, void *); static FrameFn o_frame;
static float turned(const float *a, const float *b) // between two bones, in degrees
{
    float t = 0, x = 0, y = 0; for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) { t += a[i * 4 + k] * b[i * 4 + k]; x += a[i * 4 + k] * a[i * 4 + k]; y += b[i * 4 + k] * b[i * 4 + k]; }
    const float s = sqrtf(x * y); return s > 0.01f ? acosf(std::max(-1.f, std::min(1.f, (t * 3 / s - 1) / 2))) * 57.29578f : 0.f;
}
// The physics leave loose parts behind when something carries the character fast, like the helicopter on its way in. Then they are off, and the
// piece is stiff, until it is calm again. Each time that this happens again soon, it takes longer.
static struct { bool off; DWORD at, on_at, wait, calm; float pos[3], most; int said; } s_rush[GEAR_SLOTS];
static float place(const float *m, int k) { return m[12] || m[13] || m[14] ? m[12 + k] : m[3 + k * 4]; } // where a bone is
// The scarf of the headset has a tail that hangs inside of a vest's collar, and swings right through it. So it hangs still there.
static bool tucked(const Gear *g) { return one_of(g->want[0], { "reh_m00" }) && g->piece[2].on && !one_of(g->want[2], { "rec_m04", "tec_m04" }); } // these two have no collar
static void rush(int s, const Piece &p, const float *b, uint8_t *sim, float dt)
{
    if (const Gear *g = s_now; !s && g && tucked(g)) { if (sim[0x44] & 4) { ((uint8_t (*)(uint8_t *))(s_exe + 0x1d83fc0))(sim); static int told; if (told++ < 6) put("gear: the loose parts of %s stay inside of the collar", p.name); } return; }
    auto &r = s_rush[s]; const DWORD now = GetTickCount(); const float *root = b + p.loose[0].second * 16; float gap = 0, v = 0; for (int k = 0; k < 3; k++) { const float d = place(root, k) - r.pos[k]; v += d * d; r.pos[k] = place(root, k); } v = dt > .0005f ? sqrtf(v) / dt : 0;
    if (!r.off) {
        if (!(sim[0x44] & 4)) return; for (size_t i = 0; i < p.loose.size() && i < p.rest.size(); i++) { const float *x = b + p.loose[i].first * 16, *y = b + p.loose[i].second * 16; float d = 0; for (int k = 0; k < 3; k++) { const float e = place(x, k) - place(y, k); d += e * e; } gap = std::max(gap, fabsf(sqrtf(d) - p.rest[i])); }
        if (gap > 1000 || gap != gap) return; r.most = std::max(r.most, gap); if (gap < .06f) return;
        r.wait = r.on_at && now - r.on_at < 5000 ? std::min<DWORD>(r.wait * 2, 16000) : 1000; r.off = true; r.at = r.calm = now; ((uint8_t (*)(uint8_t *))(s_exe + 0x1d83fc0))(sim);
        if (r.said++ < 12) put("gear: the loose parts of %s were %.0f cm away at %.1f m/s, stiff for now", p.name, gap * 100, v); return;
    }
    if (v > 8) r.calm = now; if (now - r.at < r.wait || now - r.calm < 1000) return;
    r.off = false; r.on_at = now; ((uint8_t (*)(uint8_t *, float))(s_exe + 0x1d83ef0))(sim, 0.f); if (r.said < 12) put("gear: the loose parts of %s swing again", p.name);
}
// The heads have a neck that does not show, because this game's outfits have one. Those of Metal Gear Online have none, so it is on with them. With
// some of the headgear it is off, which goes by the same rules as there.
static bool s_can_neck;
static void neck(uint8_t *a)
{
    static uint8_t *on; static int said; const Gear *g = s_now; uint8_t *parts = *(uint8_t **)(a + 0x60); if (!s_can_neck || !parts) return; const bool body = g && g->any && g->dressed && look_body(); if (!body && !on) return;
    uint8_t *m = ((uint8_t *(*)(uint8_t *, uint32_t))(s_exe + 0x4e6ba0))(parts, 0); if (!m) return; bool show = body;
    if (show) { const std::string hat = g->piece[0].on ? g->want[0].substr(0, 7) : "", out = g->want[3].substr(0, 7);
        if (!one_of(out, { "ins_m02", "res_m02", "tes_m02", "cms_m02" }) && (one_of(hat, { "reh_m00", "reh_m02", "res_m01", "teh_m00", "inh_m00", "inh_m04" }) || (hat == "inh_m02" && !one_of(out, { "inb_m03", "teb_m03", "reb_m03", "reb_m01", "cms_m01" })))) show = false; } // the first four are open at the neck, so there would be a hole
    if (show) { ((void (*)(uint8_t *, uint32_t))(s_exe + 0x1cece0))(m, 0x1a8d59a0); if (on != m && said++ < 12) put("gear: the neck is on"); on = m; }
    else if (on == m) { ((void (*)(uint8_t *, uint32_t))(s_exe + 0x1ccb60))(m, 0x1a8d59a0); on = nullptr; if (said++ < 12) put("gear: the neck is off"); }
    else if (!body) on = nullptr;
}
static void h_frame(uint8_t *a, float *dt, void *x)
{
    o_frame(a, dt, x); neck(a); const Gear *g = s_now; if (!g || !g->any) return; uint8_t *hair = *(uint8_t **)(a + 0x68); if (!hair || !*(uint8_t **)(a + 0x80)) return;
    static float low[GEAR_SLOTS][4], high[GEAR_SLOTS][4]; static uint32_t frames[GEAR_SLOTS]; static DWORD from[GEAR_SLOTS]; static int said[GEAR_SLOTS]; static const Gear *seen; static DWORD new_at; uint32_t at = 0;
    if (seen != g) { seen = g; new_at = GetTickCount(); memset(frames, 0, sizeof frames); memset(from, 0, sizeof from); memset(said, 0, sizeof said); memset(s_rush, 0, sizeof s_rush); } if (GetTickCount() - new_at < 2000) return; // the avatar is still the one from before
    for (int s = 0; s < GEAR_SLOTS; s++) { const Piece &p = g->piece[s]; if (!p.on || !p.bones) continue; if (++at >= u32(hair + 0x20)) return; if (p.loose.empty()) continue;
        uint8_t *m = ((uint8_t *(*)(uint8_t *, uint32_t))(s_exe + 0x4e6ba0))(hair, at); if (!m) continue; const float *b = *(const float **)(m + 0xe0); const int n = *(const int16_t *)(m + 0xf8); if (!b) continue;
        const int c = std::min<int>(4, (int)p.loose.size()); bool ok = true; for (auto &q : p.loose) ok &= q.first < n && q.second < n; if (!ok) continue; if (uint8_t *sim = s_can_stop ? ((uint8_t *(*)(uint8_t *, uint32_t))(s_exe + 0x4e6e00))(hair, at) : nullptr) rush(s, p, b, sim, *dt); if (said[s] >= 8) continue; const DWORD now = GetTickCount(); if (!from[s]) from[s] = now ? now : 1;
        for (int i = 0; i < c; i++) { const float d = turned(b + p.loose[i].first * 16, b + p.loose[i].second * 16); if (!frames[s] || d < low[s][i]) low[s][i] = d; if (!frames[s] || d > high[s][i]) high[s][i] = d; } frames[s]++;
        if (now - from[s] < 10000) continue; std::string t; char z[64]; for (int i = 0; i < c; i++) { snprintf(z, sizeof z, "%s%.1f to %.1f", i ? ", " : "", low[s][i], high[s][i]); t += z; }
        put("gear: the loose parts of %s turned (degrees, %u frames): %s, at most %.1f cm out of place", p.name, frames[s], t.c_str(), s_rush[s].most * 100); s_rush[s].most = 0; from[s] = now ? now : 1; frames[s] = 0; said[s]++; }
}
// The textures of a face are loaded by names that the game puts together: which face, which skin. Hers have other names. h_shape: what the sliders are
// set to. Those of the avatar are for his face, so hers come from the face that was picked.
typedef void *(*NamesFn)(uint64_t *, int, int, uint32_t); static NamesFn o_names; typedef void *(*ShapeFn)(void *, const float *, uint32_t); static ShapeFn o_shape;
static void *h_names(uint64_t *to, int face, int skin, uint32_t x)
{
    void *r = o_names(to, face, skin, x); const Gear *g = s_now; if (!g || !g->any || !g->her) return r; const int k = skin >= 0 && skin < 5 ? skin : 0; static volatile LONG said; if (!g->files.count(s_her_skin[g->skin][k]) || !g->files.count(s_her_nrm[g->skin]) || !g->files.count(s_her_srm)) { if (InterlockedIncrement(&said) <= 12) put("! gear: the textures of her face %d, skin %d are not there", g->face + 1, k); return r; }
    to[0] = s_her_skin[g->skin][k]; to[1] = s_her_nrm[g->skin]; to[2] = s_her_srm; if (InterlockedIncrement(&said) <= 12) put("gear: the textures of her face %d, skin %d", g->face + 1, k); return r;
}
static void *h_shape(void *a, const float *v, uint32_t n)
{
    const Gear *g = s_now; if (!g || !g->any || !g->her || n > 60) return o_shape(a, v, n); float mid[60]; memcpy(mid, g->shaped, sizeof mid); static volatile LONG said; if (InterlockedIncrement(&said) <= 12) put("gear: the shape of her face, %u values", n); return o_shape(a, mid, n);
}
// All of what is drawn on the face: what: the avatar's own choices. 10 is the beard, 12 the eyebrows
typedef void *(*DrawnFn)(void *, const uint8_t *); static DrawnFn o_drawn;
static void *h_drawn(void *to, const uint8_t *what) { const Gear *g = s_now; uint8_t w[0x20] = {}; if (g && g->bald) { memcpy(w, what, 0x11); w[4] = 0xff; return o_drawn(to, w); } if (!g || !g->any || !g->her) return o_drawn(to, what); memcpy(w, what, 0x11); w[10] = 0xff; w[12] = (uint8_t)g->brow; w[13] = 0; return o_drawn(to, w); }
typedef void *(*StrandsFn)(uint64_t *, uint32_t *, uint8_t); static StrandsFn o_strands;
static void *h_strands(uint64_t *to, uint32_t *what, uint8_t x) // what: which haircut, which colour
{
    const uint32_t colour = what[1] < 5 ? what[1] : 0; const bool none = what[0] == 0xff; void *r = o_strands(to, what, x); const Gear *g = s_now; if (none || !g || !g->any || !g->her) return r; const uint64_t *t = HER_HAIR[g->cut & 3][colour]; static volatile LONG said;
    for (int i = 0; i < 4; i++) if (!g->files.count(t[i])) { if (InterlockedIncrement(&said) <= 12) put("! gear: texture %016llx of her hair is not there", (unsigned long long)t[i]); return r; }
    to[0] = t[1]; to[1] = t[2]; to[2] = t[3]; to[3] = t[0]; if (InterlockedIncrement(&said) <= 12) put("gear: the textures of her hair %d, color %u", g->cut + 1, colour); return r;
}
int gear_slider(int i) { return face_slider(i); }
void gear_own(const uint8_t *face) { own_face(face); }
int gear_face() // whose head it is, and how it is painted: 0 for his own. Without the sliders: the game sees these itself, and then shapes the face again without painting it
{
    const Gear *g = s_now; if (!g) return 0; int h = g->any && g->her ? 1 + g->face * 8 + (g->cut & 3) : 0; if (!(g->looks & 0x1ffff) && !(h && g->picks[PICK_BROWS] >= 0)) return h; uint32_t x = 2166136261u + h; auto add = [&](uint32_t v) { x = (x ^ v) * 16777619u; }; add(g->looks & 0x1ffff); add(g->brow);
    for (int i = 0; i < 17; i++) add(g->look[i]); return (int)(x & 0x7fffffff) | 0x40000000;
}
bool gear_look(const uint8_t *was, uint8_t *to) // was: what the game says about a character that it is about to load, 87 bytes: 3 for the avatar, ..., from 7 the choices for the face, from 24 the sliders
{
    if (!was || IsBadReadPtr(was, 87) || was[0] != 3) return false; gear_wait(); const Gear *g = s_now; if (!g || !(g->looks || g->any || g->slid)) return false; memcpy(to, was, 87);
    for (int i = 0; i < 17; i++) if (g->looks >> i & 1) to[7 + i] = g->look[i]; if (g->looks >> 17 & 1) memcpy(to + 24, g->slide, 60); else for (int i = 0; i < 60; i++) if (g->slid >> i & 1) to[24 + i] = g->slide[i];
    if (to[11] == 0xff && g->any) { const bool on = g->piece[0].on || g->piece[1].on || g->piece[2].on; g->bald = !g->her && on; if (g->her || on) to[11] = 0; } else g->bald = false; // without hair the game leaves out its pack, and what is worn comes with that
    if (!memcmp(was, to, 87)) return false; static volatile LONG said; if (InterlockedIncrement(&said) <= 6) { std::string a, b; for (int i = 0; i < 17; i++) { char t[8]; snprintf(t, sizeof t, " %02x", was[7 + i]); a += t; snprintf(t, sizeof t, " %02x", to[7 + i]); b += t; } put("gear: the avatar's face,%s ->%s%s", a.c_str(), b.c_str(), g->looks >> 17 & 1 ? ", with other sliders" : ""); } return true;
}
bool gear_can_woman() { return o_names && o_shape && o_strands && o_drawn; }
void gear_hook(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    s_exe = base; if (((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage > 0x1d84000) {
        static const uint8_t H1[14] = { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0x6c, 0x24, 0xd8 }, H2[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 };
        static const uint8_t H4[14] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x57, 0x41, 0x56 };
        static const uint8_t H3[15] = { 0x41, 0x56, 0x48, 0x83, 0xec, 0x50, 0x48, 0xc7, 0x44, 0x24, 0x20, 0xfe, 0xff, 0xff, 0xff };
        if (!memcmp(base + 0xae5ec0, H1, 14) && !memcmp(base + 0xaeafd0, H2, 15) && !memcmp(base + 0xae6fb0, H3, 15) && !memcmp(base + 0xae84e0, H4, 14)) { o_drawn = (DrawnFn)hook(base + 0xae84e0, 14, (void *)h_drawn); o_strands = (StrandsFn)hook(base + 0xae6fb0, 15, (void *)h_strands); o_names = (NamesFn)hook(base + 0xae5ec0, 14, (void *)h_names); o_shape = (ShapeFn)hook(base + 0xaeafd0, 15, (void *)h_shape); } if (!gear_can_woman()) put("! gear: the avatar can't be a woman in this version"); }
    static const uint8_t A[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 }, B[9] = { 0x8b, 0xc2, 0x4c, 0x8b, 0xc1, 0x3b, 0x51, 0x20, 0x73 }, C[10] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x30, 0x0f, 0xb6, 0x41, 0x44 }; s_exe = base;
    const uint32_t size = ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    if (size < 0x1d84000 || memcmp(base + 0xae5290, A, 15) || memcmp(base + 0x4e6e00, B, 9) || memcmp(base + 0x1d83ef0, C, 10)) { put("! gear: the bandana and loose parts can't be made to move in this version"); return; }
    if (!(o_band = (BandFn)hook(base + 0xae5290, 15, (void *)h_band))) put("! gear: the bandana can't be put on");
    static const uint8_t S[13] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x0f, 0xb6, 0x41, 0x44, 0x48, 0x8b, 0xd9 }; s_can_stop = !memcmp(base + 0x1d83fc0, S, 13); if (!s_can_stop) put("! gear: loose parts can't be made stiff in this version");
    static const uint8_t N1[12] = { 0x48, 0x83, 0xec, 0x28, 0x45, 0x33, 0xc0, 0x4c, 0x8b, 0xd1, 0x0f, 0xb7 }, N2[12] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x0f, 0xb7, 0x89 }; s_can_neck = !memcmp(base + 0x1cece0, N1, 12) && !memcmp(base + 0x1ccb60, N2, 12); if (!s_can_neck) put("! gear: the neck of the outfits can't be shown in this version");
    static const uint8_t E[15] = { 0x40, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0xc7, 0x44, 0x24, 0x20, 0xfe, 0xff, 0xff, 0xff }, G[9] = { 0x8b, 0xc2, 0x4c, 0x8b, 0xc1, 0x3b, 0x51, 0x20, 0x73 };
    if (!memcmp(base + 0xae47a0, E, 15) && !memcmp(base + 0x4e6ba0, G, 9)) o_frame = (FrameFn)hook(base + 0xae47a0, 15, (void *)h_frame);
}
