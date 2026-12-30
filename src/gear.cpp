// What the avatar wears from Metal Gear Online. A piece is a model there, with a small file (.fv2) that says how it goes on a character. This
// game puts the hair of the avatar on in the same way, out of a pack of its own for each haircut. So the pieces go into those packs, in memory:
// - what covers the eyes moves with the bones of the head: it is one more model in the pack, and one more line in the .fv2.
// - a hat hangs from a point of the head that this game's avatar does not have. It is put into the model of the hair, like Skull Face's (extra.cpp).
// Snake and the soldiers don't use these packs. Everything is read from the copy of Metal Gear Online that is installed.
#include "mgo_ui.h"
#include <cmath>
#include "common.h"
#include <set>
#include "fpk.h"
#include "points.h"
#include <algorithm>
#include <array>
#include <functional>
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
struct Gear { bool edit = false; /* for the game's own editor, with all heads and haircuts */ uint8_t own[77] = {}; /* the face that was made there */ mutable bool bald = false; /* no hair, but the pack with it is needed for the pieces */ uint8_t look[17] = {}, slide[60] = {}; uint32_t looks = 0; /* which of them are not the avatar's own. 1 << 17: the sliders */ uint64_t slid = 0; /* the ones that were moved */ Settings::Slides moved; int man = 0, picks[AVATAR_PICKS]; int voice = -1; bool her = false; int face = 0, cut = 0, type = 0, skin = 0, brow = 5; float shaped[60]; /* the sliders */ Bytes head, head_sim, shape, shapes, hair, head_pics; /* a woman: her model, how it moves, what the sliders do to it, her haircut */ bool dressed = false; Bytes body[3]; std::string col[GEAR_SLOTS][2]; /* the two colours of each */ Piece piece[GEAR_SLOTS + 1]; /* the last one: what belongs to the outfit */ Bytes pics; std::map<uint64_t, Bytes> files; uint64_t band = 0; int flags = 0; std::string want[GEAR_SLOTS]; bool any = false, failed = false; mutable volatile LONG said[3] = {}, times = 0; };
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
// Her haircuts come with other versions of their parts for under a hat, which are off. These are the rules of Metal Gear Online's own code: for each haircut
// its parts by their names, and which of them show with which hats, a bit each. All other headgear either leaves the hair as it is or hides all of it.
enum { H_HEADSET, H_BASEBALL, H_BERET, H_BUSKER, H_MAVERICK, H_POACHER, H_CROC, H_SKULL, H_HELMET, H_FISHY, H_EQUINE, H_RAY, H_BANDANA, H_NONE, H_ALL };
const struct { const char *id; int hat; } HER_HATS[] = { { "reh_m00", H_HEADSET }, { "hat_m00", H_BASEBALL }, { "hat_m02", H_BERET }, { "hat_m03", H_BUSKER }, { "hat_m15", H_MAVERICK }, { "hat_m16", H_POACHER }, { "hat_m04", H_CROC }, { "hat_m01", H_SKULL }, { "teh_m01", H_HELMET }, { "teh_m02", H_HELMET }, { "tes_m01", H_HELMET }, { "hat_m06", H_FISHY }, { "hat_m11", H_EQUINE }, { "hat_m13", H_RAY }, { "hat_m21", H_BANDANA } };
const struct { uint32_t part[6]; uint8_t show[H_ALL]; } HER_UNDER[4] = {
    //                                                                                headset, baseball, beret, busker, maverick, poacher, croc, skull, helmets, fishy, equine, ray, bandana, none
    { { 0x73130fc1, 0xd1a9006c, 0xcd833f7d, 0x2f7a476a, 0xdab43853, 0x7a230e39 }, { 0x04, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x10, 0x10, 0x32, 0x30, 0x34, 0x03, 0x03 } },
    { { 0x3a3e7cbc, 0xb4ab1ecc, 0x9aa82a66, 0xecb8a323, 0x905ad6f9 }, { 0x05, 0x14, 0x16, 0x16, 0x16, 0x16, 0x10, 0x00, 0x10, 0x1f, 0x1f, 0x1f, 0x03, 0x1f } },
    { { 0xb2a8e92a, 0xcd833f7d, 0x2f7a476a, 0xc0fb2835, 0x7980354e }, { 0x02, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x09, 0x09, 0x09, 0x01, 0x09 } },
    { { 0xb2a8e92a, 0xcd833f7d, 0x2f7a476a, 0xdab43853, 0xc0fb2835, 0x7980354e }, { 0x04, 0x02, 0x02, 0x02, 0x02, 0x02, 0x08, 0x08, 0x08, 0x11, 0x11, 0x11, 0x21, 0x11 } } };
int her_hat(const std::string &id) { for (auto &h : HER_HATS) if (id == h.id) return h.hat; return H_NONE; }
int hair_under(Bytes &m, int cut, int hat) // turns its parts on and off. How many of them show. The last two of the longer haircuts are inside the first one and go with it
{
    const Lists l = lists(m); if (!l.ok || cut < 0 || cut > 3) return -1; const auto &r = HER_UNDER[cut]; int on = 0, found = 0;
    for (uint32_t g = 0; g < l.n[1]; g++) { uint8_t *x = &m[l.at[1] + g * 8]; const uint32_t w = u16(x); if (w >= l.n[22]) continue; const uint32_t name = u32(&m[l.at[22] + w * 8]); for (int i = 0; i < 6; i++) if (r.part[i] && r.part[i] == name) { const bool show = r.show[hat] >> i & 1; const uint16_t off = !show; memcpy(x + 2, &off, 2); on += show; found++; } }
    return found ? on : -1;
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
bool show_band(Bytes &m, uint64_t colour, bool show = true)
{
    const Lists l = lists(m); if (!l.ok || !l.n[0]) return false; auto name = [&](uint32_t i) { return i < l.n[22] ? u64(&m[l.at[22] + i * 8]) & 0xffffffffffffull : 0; };
    for (uint32_t g = 0; g < l.n[1]; g++) {
        uint8_t *q = &m[l.at[1] + g * 8]; if (name(u16(q)) != BAND_GROUP) continue;
        const uint16_t shown = 0; if (show) memcpy(q + 2, &shown, 2);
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
void read_band(Gear &o, const char *c) // the bandana is a part of each head. In what colour?
{
    const std::string at = std::string("/Assets/mgo/pack/player/fova/") + c; Files f = mgo_files(at + ".fpk"); const Bytes *w = file(f, ".fv2"); if (w && w->size() >= 72 && !memcmp(&(*w)[0], "FOV2", 4) && u16(&(*w)[10]) + 8u <= w->size()) o.band = u64(&(*w)[u16(&(*w)[10])]);
    const uint64_t pack = s_hash((at + ".pftxs").c_str()); size_t n = 0; if (uint8_t *t = o.band ? mgo_read(pack, &n) : nullptr) { pics_add(o.pics, Bytes(t, t + n), { o.band }); free(t); } if (o.band) mgo_pictures({ o.band }, o.files, pack); if (!o.files.count(o.band)) o.band = 0;
}
bool read_piece(Gear &o, int slot, const GearPiece &his)
{
    std::string own = o.her ? her(his.id) : his.id; if (own != his.id) { size_t c = 0; uint8_t *there = mgo_read(s_hash(("/Assets/mgo/pack/player/fova/" + own + ".fpk").c_str()), &c); if (!there) { put("gear: %s is not in Metal Gear Online's files, %s instead", own.c_str(), his.id); if (slot == 3) return false; own = his.id; } free(there); }
    GearPiece g = his; g.id = own.c_str();
    const std::string dir = "/Assets/mgo/pack/player/fova/"; Piece &p = o.piece[slot]; p.name = g.name; if (g.flags & NOTHING) return true;
    if (g.flags & BAND) {
        read_band(o, g.colour); put("gear: %s: the game's own, %s", g.name, o.band ? "in another colour" : "in its own colour"); return true;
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
// For a woman, Metal Gear Online has its 60 sliders in another order: the first in its menus and lists is number 16 of what shapes her, and so on.
const uint8_t HER_ORDER[60] = { 16, 54, 40, 21, 6, 35, 33, 18, 20, 29, 34, 1, 39, 3, 57, 43, 27, 49, 23, 45, 8, 9, 4, 24, 14, 36, 15, 52, 47, 59, 22, 48, 10, 58, 19, 31, 51, 42, 17, 0, 12, 53, 7, 26, 13, 50, 28, 56, 38, 37, 41, 55, 2, 25, 44, 11, 32, 46, 5, 30 };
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
HerFace from_own(const uint8_t *b) // the one that was made in the game's editor: the 17 choices as the game has them, and the sliders as in the menus
{
    HerFace h; h.type = b[1] & 7; h.skin = b[2] & 7; h.pale = std::min<int>(4, b[3]); h.cut = b[4] == 255 ? -1 : b[4] & 3; h.beard = b[10] == 255 ? -1 : std::min<int>(4, b[10]); h.length = std::min<int>(2, b[11]); for (int i = 0; i < 4; i++) h.eyes[i] = b[5 + i] & (i & 1 ? 1 : 7); h.hair = std::min<int>(4, b[9]); h.brow = std::min<int>(10, b[12]); h.mark[1] = b[14]; h.mark[2] = b[15]; h.mark[0] = b[16];
    for (int i = 0; i < 60; i++) h.v[i] = (float)std::min<int>(10, b[17 + i]); return h;
}
// What the game is told about the avatar's face while it is loaded: 17 choices and 60 sliders. Only what was picked here is changed in it, and nothing in the save.
void fill_look(Gear &o)
{
    const int f = o.her ? o.face : o.man - 1, *p = o.picks; auto set = [&](int i, int v) { o.look[i] = (uint8_t)v; o.looks |= 1u << i; };
    if (f >= 0 && f <= HER_FACES && (f == HER_FACES || all_faces(o.her))) {
        const HerFace h = f == HER_FACES ? from_own(o.own) : s_faces_of[o.her][f]; set(3, h.pale); set(9, h.hair); for (int i = 0; i < 4; i++) set(5 + i, h.eyes[i]); set(16, h.mark[0]); set(14, h.mark[1]); set(15, h.mark[2]);
        if (!o.her) { set(0, 0); set(1, h.type); set(2, h.skin); set(4, h.cut < 0 ? 255 : h.cut); set(10, h.beard < 0 ? 255 : h.beard); set(11, h.length); set(12, h.brow); set(13, 0); for (int i = 0; i < 60; i++) o.slide[i] = (uint8_t)h.v[i]; o.looks |= 1u << 17; }
    }
    if (p[PICK_SKIN] >= 0) set(3, p[PICK_SKIN]); if (p[PICK_HAIR] >= 0) set(9, p[PICK_HAIR]); if (p[PICK_BROWS] >= 0) { if (o.her) o.brow = p[PICK_BROWS]; else set(12, p[PICK_BROWS]), set(13, 0); }
    if (const int e = p[PICK_EYES]; e >= 0) set(5, e / 2), set(6, e % 2), set(7, e / 2), set(8, e % 2); if (const int e = p[PICK_EYE2]; e >= 0) set(7, e / 2), set(8, e % 2);
    if (!o.her) { if (p[PICK_CUT] >= 0) set(4, p[PICK_CUT] > 2 ? 255 : p[PICK_CUT]); if (p[PICK_BEARD] >= 0) set(10, p[PICK_BEARD] > 4 ? 255 : p[PICK_BEARD]); if (p[PICK_LENGTH] >= 0) set(11, p[PICK_LENGTH]); }
    if (int m = p[PICK_MARK]; m >= 0) { set(14, 0); set(15, 0); if (!m) set(16, 255); else if (m <= 5) set(16, 0), set(14, m - 1); else if (m <= 25) set(16, 1), set(14, (m - 6) / 2), set(15, (m - 6) % 2); else set(16, 2), set(14, m - 26); }
    if (o.her) { for (int i = 0; i < 60; i++) o.slide[i] = (uint8_t)o.shaped[i]; o.looks |= 1u << 17; } // the game goes by its own to see whether a face has to be shaped again
    for (int i = 0; i < 60; i++) if (const int v = o.moved.v[i]; v >= 0) { const int k = o.her ? HER_ORDER[i] : i; o.slide[k] = (uint8_t)v; o.shaped[k] = (float)v; o.slid |= 1ull << k; }
    if (o.edit) { set(0, 0); set(1, o.type); set(2, o.skin); set(4, o.flags & BALD ? 255 : o.cut > 2 ? 0 : o.cut); set(10, 255); set(11, 0); set(12, o.brow); set(13, 0); } // then each file under his names has the one with the same number of hers
}
static uint8_t s_own[77]; static volatile bool s_own_there; void own_face(const uint8_t *f) { memcpy(s_own, f, 77); s_own_there = true; }
int face_slider(int i)
{
    const bool w = g_set.woman; const int f = w ? g_set.her_face : g_set.man_face - 1; if (i < 0 || i > 59) return 5; if (f < 0) return s_own_there ? std::min<int>(10, s_own[17 + i]) : 5; if (f == HER_FACES) return std::min<int>(10, (w ? g_set.her_own : g_set.man_own).b[17 + i]); if (f >= HER_FACES || (int)s_faces_of[w].size() != HER_FACES) return 5; return (int)s_faces_of[w][f].v[i];
}
std::string look_text() // what is picked of it, as one text
{
    const int *p = g_set.avatar_pick[g_set.woman]; std::string t; for (int i = 0; i < AVATAR_PICKS; i++) if (p[i] >= 0) t += " " + std::to_string(i) + ":" + std::to_string(p[i]); if (!g_set.woman && g_set.man_face) t += " man " + std::to_string(g_set.man_face) + (g_set.man_face > HER_FACES ? ":" + face_text(g_set.man_own) : ""); for (int i = 0; i < 60; i++) if (const int v = g_set.avatar_slide[g_set.woman].v[i]; v >= 0) t += " s" + std::to_string(i) + ":" + std::to_string(v); return t.empty() ? t : " look" + t;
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
    static Gear last; static int was[2] = { -1, -1 }; if (was[0] == o.face && was[1] == o.cut && (o.face < HER_FACES || !memcmp(o.own, last.own, sizeof o.own))) { o.cut = last.cut; o.type = last.type; o.skin = last.skin; o.brow = last.brow; memcpy(o.shaped, last.shaped, sizeof o.shaped); o.head = last.head; o.head_sim = last.head_sim; o.shape = last.shape; o.shapes = last.shapes; o.hair = last.hair; o.head_pics = last.head_pics; o.files = last.files; o.flags |= last.flags & BALD; return true; }
    const int asked[2] = { o.face, o.cut }; read_moves(); if (!her_faces()) return false; const HerFace h = o.face == HER_FACES ? from_own(o.own) : s_her_faces[std::max(0, std::min(HER_FACES - 1, o.face))]; o.type = h.type; o.skin = h.skin; o.brow = h.brow; for (int i = 0; i < 60; i++) o.shaped[HER_ORDER[i]] = h.v[i]; o.cut = o.cut ? o.cut - 1 : h.cut; if (o.cut < 0) { o.cut = 0; o.flags |= BALD; }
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
static bool bare() { return g_edit || !g_set.customize; } // nothing of it is worn
static bool own_clothes() { return g_set.no_gear && !g_dress && !g_edit_her; } // only what Metal Gear Online has to wear is off, except where it is chosen
std::string pick(int slot) { const bool off = own_clothes(); if (bare() || ((g_edit_her || off) && slot < 3)) return ""; return (g_edit_her ? "editor " : "") + (off ? std::string() : pick_one(slot)) + (slot < 3 && g_set.free_gear && !g_set.gear[slot].empty() ? " free" : "") + (slot == 3 && g_set.woman ? " woman " + std::to_string(g_set.her_face) + (g_set.her_face == HER_FACES ? ":" + face_text(g_set.her_own) : "") + " " + std::to_string(g_set.her_hair) + (g_set.more_physics && g_set.gear[3] == "cms_m01" ? " swings" : "") : "") + (slot == 3 && g_set.avatar_voice >= 0 ? " voice " + std::to_string(g_set.avatar_voice) : "") + (slot == 3 ? look_text() : ""); } // all that is chosen, as one text
std::string pick_one(int slot)
{
    for (auto &g : gear_list(slot)) if (g_set.gear[slot] == g.id) { const char *a = colour(g, 0), *b = colour(g, 1); return g_set.gear[slot] + " " + (a ? a : "-") + " " + (b ? b : "-") + (g.flags & SKIN ? " " + std::to_string(g_set.skin) : ""); } return g_set.gear[slot];
}
bool asks(std::string *all = nullptr) { bool r = false; for (int i = 0; i < GEAR_SLOTS; i++) { const std::string p = pick(i); r |= p != s_asked[i]; if (all) all[i] = p; } return r; } // is something else picked now?
// ---- The game's own editor for the avatar's face, for her ----
// It has all heads and haircuts there at once, under names with a number, and Metal Gear Online has the same number of heads for women. So each file of his
// has what the one of hers with the same number has. The fourth haircut comes along with the third. Its menus are lists (h_rows, h_choice, h_values).
struct Editor { Bytes head[8], sim[8], shape[8], face_pics[8], hair[4], fourth, hair_pics[4], body[3], body_pics, skin[5], skin_pics[5], menu_pics; std::string presets; std::map<uint64_t, Bytes> files; } s_ed; volatile bool s_ed_there; volatile LONG s_ed_said;
const char *const BODY_FILES[3] = { ".fmdl", ".fcnp", ".frdv" }; const char *const FOURTH[2] = { "/Assets/mgo/chara/avm/Scenes/avf_hair_d0_v0_cov.fmdl", "/Assets/mgo/fova/chara/avm/avf_hair_d0_v00.fv2" }; /* its model, and the setup with that in it, which is what the game asks for */ uint64_t s_fourth, s_menu[3], s_man[2], s_man_skin[5][2]; // s_menu: its pictures, the pack with the presets, and those on their own
const uint64_t HER_TYPE[8] = { 0x156aecde65571c22ull, 0x156b097be50e0195ull, 0x15682480e41d0c7full, 0x15689bf3ebcec03eull, 0x15695e5ec0a3ef5cull, 0x1569fc7b62b1abd6ull, 0x156a35b2a6823bfcull, 0x156a40dd3090f27eull };
const uint64_t HER_LINES[8] = { 0x156a6eeba055c46dull, 0x1569514f874b0228ull, 0x156b9ab37f386e2bull, 0x156bcc598f83571full, 0x156bfb833b932448ull, 0x156aaec74af55d79ull, 0x156a34e047b7ff39ull, 0x1569e33f05901668ull };
const uint64_t HER_CUTS[5] = { 0x156b0616936a7689ull, 0x1569953c25e957b2ull, 0x156942a7c867ebdcull, 0x156a671610157af1ull, 0x1568541f1a267092ull };
const uint64_t HER_BROWS[11] = { 0x156804f5630f6356ull, 0x1569115bb56e9b03ull, 0x1569a8cd59182953ull, 0x156a68899991bed7ull, 0x156baa26fc9421c8ull, 0x156866159ea929acull, 0x156a585b20205508ull, 0x156bd428bcd02e03ull, 0x156baeb82cf1cdb5ull, 0x156ba23ce5e63af5ull, 0x15688c19bed11b3cull };
const uint64_t HER_BASIC[28] = { 0x156b1e3ede0965d6ull, 0x1568765be429969aull, 0x15696286790133bbull, 0x156a10ab2b51b835ull, 0x1568514f13e8423full, 0x15690c16386ce46dull, 0x156833b536708442ull, 0x1568e8426134ee3aull, 0x156abcb5d287e678ull, 0x156bbbffb6b72da9ull, 0x15689a00a2f211edull, 0x1568e32d94f48332ull, 0x156bccb9cce1d8f0ull, 0x156bf6f1b788d244ull, 0x1569a922b9064e5dull, 0x156a1b6059912636ull, 0x156ab64dcc13b207ull, 0x156be2534aa3006eull, 0x156b3ef06bcaa8e0ull, 0x156ad92edcdd9a05ull, 0x156af488a70ac62full, 0x1568470bef5f1e29ull, 0x1568436596428192ull, 0x156b28b74489f72eull, 0x156a2e6709692e2eull, 0x15699818ca49d66eull, 0x1568042419d6e173ull, 0x156a45e27caff057ull };
const uint64_t HER_FEATURE[31] = { 0x15683c478e5e30ccull, 0x156b0105f3ac8dfdull, 0x156920535945dce1ull, 0x1568ab9e4f40f50bull, 0x156bcda271728ddaull, 0x15688502f06d38ecull, 0x156bf6f593e6a827ull, 0x15685294a7c16c6dull, 0x156acd6b89514054ull, 0x1568f009f24203c4ull, 0x1569b4e22629d1cbull, 0x15699155b663a4e8ull, 0x1569a500b32eee22ull, 0x156a52b9c8769f2aull, 0x1568c28d035f3818ull, 0x156965837d45b981ull, 0x15692aff6f1d87fdull, 0x156bedb24431cb02ull, 0x156b08390c49062aull, 0x156a5927a54d8542ull, 0x1568ceaa3d439fb3ull, 0x156b08bfeeae1d13ull, 0x156a0ad5ea8339eaull, 0x156b0b6f3108287eull, 0x1568d0fdf39336a0ull, 0x156ba7f4f67c5a96ull, 0x1569fa2834170e46ull, 0x156ad00f06bbd2d2ull, 0x156b94cf7de2dad9ull, 0x156bfc655abc0213ull, 0x156896781826342bull };
bool read_editor()
{
    static bool failed; if (s_ed_there || failed) return s_ed_there; failed = true; const DWORD t0 = GetTickCount(); Editor &e = s_ed; const std::string dir = "/Assets/mgo/pack/player/avatar/";
    auto one = [&](const std::string &pack, const char *end, Bytes &to) { Files f = mgo_files(pack); if (const Bytes *b = file(f, end)) { to = *b; return true; } put("! editor: %s has no %s", pack.c_str(), end); return false; };
    auto pictures = [&](const std::string &pack, Bytes &to, const std::vector<uint64_t> *only) { // what a pack has of them. The larger sizes are on their own
        size_t c = 0; uint8_t *t = mgo_read(s_hash(pack.c_str()), &c); if (!t) t = mgo_big(s_hash(pack.c_str()), &c); if (!t) return false; const Bytes b(t, t + c); free(t); if (!is_pics(b)) return false; std::vector<uint64_t> all; for (size_t at = 32; at + 20 <= b.size() && !memcmp(&b[at], "FTEX", 4); at += std::max(20u, u32(&b[at + 4]))) all.push_back(u64(&b[at + 8]));
        pics_add(to, b, only ? *only : all); mgo_pictures(only ? *only : all, e.files, s_hash(pack.c_str())); return true; };
    auto used = [&](const Bytes &m) { std::vector<uint64_t> w; const Lists l = lists(m); if (l.ok) for (uint32_t i = 0; i < l.n[21]; i++) w.push_back(u64(&m[l.at[21] + i * 8])); return w; };
    for (int i = 0; i < 8; i++) { const std::string n = "avf0_type" + std::to_string(i) + "_v00", face = dir + "face/plfova_" + n; if (!one(face + ".fpk", ".fmdl", e.head[i]) || !one(face + ".fpkd", ".sim", e.sim[i]) || !one(dir + "deform/pldfrm_" + n + ".fpk", ".dfrm", e.shape[i])) return false; with_shadow(e.head[i]); const auto w = used(e.head[i]); pictures(face + ".pftxs", e.face_pics[i], &w); }
    for (int i = 0; i < 4; i++) { const std::string cut = dir + "hair/plfova_avf_hair_" + "abcd"[i] + "0_v00"; if (!one(cut + ".fpk", ".fmdl", e.hair[i]) || (i == 3 && !one(cut + ".fpk", ".fv2", e.fourth))) return false; with_shadow(e.hair[i]); const auto w = used(e.hair[i]); pictures(cut + ".pftxs", e.hair_pics[i], &w); }
    const std::string body = "/Assets/mgo/pack/player/parts/plparts_avatar_woman"; for (int i = 0; i < 3; i++) if (!one(body + ".fpk", BODY_FILES[i], e.body[i])) return false; with_shadow(e.body[0]); pictures(body + ".pftxs", e.body_pics, nullptr);
    for (int i = 0; i < 5; i++) { const std::string n = dir + "body/plfova_avf0_main0_skin0_c0" + std::to_string(i); if (!one(n + ".fpk", ".fv2", e.skin[i])) return false; pictures(n + ".pftxs", e.skin_pics[i], nullptr); }
    if (!pictures("/Assets/mgo/pack/ui/ui_avatar_edit_women.pftxs", e.menu_pics, nullptr)) { put("! editor: the pictures for her menus are not there"); return false; }
    Files f = mgo_files("/Assets/mgo/pack/ui/ui_avatar_edit_women.fpkd"); const Bytes *b = file(f, "/avatar_presets_women.lua"); if (!b || b->size() < 100) { put("! editor: her presets are not there"); return false; }
    std::string t; if ((*b)[0] == 0x1b) { uint8_t key[8] = { 0x1f, 0x75, 0xe0, 0x8c, 0xa4, 0xdd, 0xff, 0xff }; for (size_t i = 1; i < b->size(); i++) { uint8_t &k = key[(i - 1) % 8]; k ^= (*b)[i]; t += (char)k; } } else t.assign(b->begin(), b->end()); if (list_at(t, "base") == std::string::npos) { put("! editor: her presets can't be read"); return false; }
    while (!t.empty() && !t.back()) t.pop_back(); // it ends with a zero, which the game only takes off a locked script
    for (size_t i = 0; i < t.size();) if (isdigit((uint8_t)t[i]) && !(i && (isalnum((uint8_t)t[i - 1]) || t[i - 1] == '_'))) { char *z; const long v = strtol(&t[i], &z, 10); size_t n = z - &t[i]; if (v >= 128 && v < 255) { const std::string x = std::to_string(v - 128); t.replace(i, n, x); n = x.size(); } i += n; } else i++; // it counts what is only for women from 128
    e.presets = t; std::vector<uint64_t> skin = { s_her_srm }; for (int i = 0; i < 8; i++) { skin.push_back(s_her_nrm[i]); for (uint64_t x : s_her_skin[i]) skin.push_back(x); } for (auto &c : HER_HAIR) for (auto &k : c) for (uint64_t x : k) if (std::find(skin.begin(), skin.end(), x) == skin.end()) skin.push_back(x);
    std::vector<uint64_t> left; for (uint64_t x : skin) { if (const auto i = e.files.find(x); i == e.files.end()) left.push_back(x); } if (!left.empty()) mgo_pictures(left, e.files, s_hash((dir + "face/plfova_avf0_type0_v00.pftxs").c_str())); int none = 0; for (uint64_t x : skin) { if (!e.files.count(x)) { size_t c = 0; uint8_t *p = mgo_read(x, &c); if (!p) p = game_read(x, &c); if (p) { e.files[x].assign(p, p + c); free(p); } } none += !e.files.count(x); }
    size_t size = 0; for (auto &i : e.files) size += i.second.size(); put("%seditor: all of hers is read, %d textures with %.1f MB, %d of %d by name are not there, %lu ms", none ? "! " : "", (int)e.files.size(), size / 1048576., none, (int)skin.size(), GetTickCount() - t0); s_ed_there = true; return true;
}
bool editor_uses(uint64_t h) { if (h == s_menu[0] || h == s_menu[1] || h == s_menu[2] || h == s_man[0] || h == s_man[1]) return true; for (auto &p : s_man_skin) if (h == p[0] || h == p[1]) return true; return false; }
bool editor_pack(uint64_t h, const Bytes &was, Bytes *to, bool *other) // *other: not one of these
{
    const Editor &e = s_ed; const Bytes *pics = nullptr, *more = nullptr; std::vector<std::pair<const char *, const Bytes *>> with; bool d = false; *other = false; const Bytes text(e.presets.begin(), e.presets.end());
    for (int i = 0; i < 16; i++) { if (h == s_faces[i][0]) with = { { ".fmdl", &e.head[i % 8] } }; if (h == s_faces[i][1]) pics = &e.face_pics[i % 8]; if (h == s_head_sims[i]) with = { { ".sim", &e.sim[i % 8] } }, d = true; if (h == s_shape[i]) with = { { ".dfrm", &e.shape[i % 8] } }; }
    for (int i = 0; i < NHAIR; i++) { if (h == s_pack[i][0]) with = { { ".fmdl", &e.hair[i / 2] } }; if (h == s_pack[i][1]) { pics = &e.hair_pics[i / 2]; if (i / 2 == 2) more = &e.hair_pics[3]; } if (h == s_moves[i]) return false; }
    const bool third = h == s_pack[4][0] || h == s_pack[5][0]; if (h == s_man[0]) for (int i = 0; i < 3; i++) with.push_back({ BODY_FILES[i], &e.body[i] }); if (h == s_man[1]) pics = &e.body_pics; for (int i = 0; i < 5; i++) { if (h == s_man_skin[i][0]) with = { { ".fv2", &e.skin[i] } }; if (h == s_man_skin[i][1]) pics = &e.skin_pics[i]; }
    if (h == s_menu[0]) pics = &e.menu_pics; if (h == s_menu[1]) with = { { "/avatar_presets.lua", &text } }, d = true; if (h == s_menu[2]) { *to = text; put("editor: her presets, on their own"); return true; }
    const bool say = InterlockedIncrement(&s_ed_said) <= 60;
    if (pics) {
        Bytes r = was; if (!is_pics(r)) { put("! editor: %016llx is not a pack of pictures (%u bytes)", (unsigned long long)h, (unsigned)r.size()); return false; } std::vector<uint64_t> have; for (size_t at = 32; at + 20 <= r.size() && !memcmp(&r[at], "FTEX", 4); at += std::max(20u, u32(&r[at + 4]))) have.push_back(u64(&r[at + 8]));
        uint32_t c = u32(&r[24]), was_c = c; for (const Bytes *p : { pics, more }) if (p) for (size_t at = 0; at + 20 <= p->size() && !memcmp(&(*p)[at], "FTEX", 4); ) { const uint32_t z = u32(&(*p)[at + 4]); const uint64_t w = u64(&(*p)[at + 8]); if (z < 20 || at + z > p->size()) break; if (std::find(have.begin(), have.end(), w) == have.end()) { r.insert(r.end(), p->begin() + at, p->begin() + at + z); have.push_back(w); c++; } at += z; }
        const uint32_t z = (uint32_t)r.size() - 16; memcpy(&r[20], &z, 4); memcpy(&r[24], &c, 4); *to = r; if (say) put("editor: %016llx, %u pictures and %u of hers", (unsigned long long)h, was_c, c - was_c); return true;
    }
    if (with.empty()) { *other = true; return false; }
    Files f; std::vector<std::pair<std::string, Blob>> out; int c = 0; if (!fpk_check(was.data(), was.size()) || !fpk_list({ was.data(), was.size() }, collect, &f)) return false; for (auto &i : f) for (auto &w : with) if (ends(i.first, w.first)) { i.second = *w.second; c++; }
    if (c != (int)with.size()) { put("! editor: %016llx has %d of %d files", (unsigned long long)h, c, (int)with.size()); for (auto &i : f) put("    %s", i.first.c_str()); return false; } if (third) f.push_back({ FOURTH[0], e.hair[3] }), f.push_back({ FOURTH[1], e.fourth });
    for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); if (third) std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 0) < fpk_rank(b.first.c_str(), 0); }); *to = pack_of(out, d); if (say) put("editor: %016llx, %d file(s) are hers", (unsigned long long)h, c + third * 2); return !to->empty();
}
DWORD WINAPI read_thread(void *what)
{
    const DWORD t0 = GetTickCount(); Gear &o = *(Gear *)what;
    if (o.her && !read_her(o)) { o.her = false; o.failed = true; for (auto &w : o.want) w.clear(); } if (o.her) o.any = true, o.flags |= NO_HORN; if (o.edit && !read_editor()) o.edit = false;
    fill_look(o); const bool shirt = o.want[3] == "cms_m02", top = o.her && o.want[3] == "cms_m01"; if (shirt || top) { GearPiece p = shirt ? SHIRT : TOP; if (!o.col[3][1].empty()) p.colour = o.col[3][1].c_str(); read_piece(o, GEAR_SLOTS, p); // goes into the outfit
        for (auto &v : gear_list(2)) if (o.want[2] == v.id && o.piece[GEAR_SLOTS].on && fits(2, v.id, o.want[3])) { const std::string size = size_for(v.id, o.want[3]), id = o.her ? her(size) : size; Files f = mgo_files("/Assets/mgo/pack/player/fova/" + id + ".fpk"); if (const Bytes *m = file(f, ".fmdl")) { const DWORD t = GetTickCount(); const int n = push_under(&o.piece[GEAR_SLOTS].model, *m); put(n < 0 ? "! gear: the shirt could not be put under %s" : "gear: the shirt under %s: %d points moved in, %lu ms", v.name, n, GetTickCount() - t); } } }
    for (int i : { 3, 0, 1, 2 }) for (auto &g : gear_list(i)) if (o.want[i] == g.id && fits(i, g.id, o.want[3], vest_on(o.want[2], o.want[3])) && !(i == 1 && o.piece[0].on && !eyes_fit(g.id, o.want[0]))) { GearPiece p = g; const std::string size = i == 2 ? size_for(g.id, o.want[3]) : ""; if (!size.empty()) p.id = size.c_str(); if (g.colour) p.colour = o.col[i][0].c_str(); if (g.second) p.second = shirt || top ? i == 3 ? nullptr : o.col[i][1].c_str() : o.col[i][1].c_str(); if (read_piece(o, i, p)) { o.any = true; o.flags |= o.her && i == 0 && her_hat(g.id) != H_NONE ? g.flags & ~BALD : g.flags; } }
    if (o.her && !o.edit && !(o.flags & BAND)) read_band(o, "com_c32"); // the one from the sortie preparation: hers would be white
    o.failed |= !o.any && !nothing(o.want); put("gear: read in %lu ms, %d textures", GetTickCount() - t0, (int)o.files.size());
    if (s_first) { s_now = &o; s_first = false; } else delete (Gear *)InterlockedExchangePointer((void *volatile *)&s_next, &o); // one that nobody has seen yet
    InterlockedExchange(&s_reading, 0); return 0;
}
void read_it()
{
    if (bare()) { Gear *o = new Gear; for (auto &a : s_asked) a.clear(); if (s_first) { s_now = o; s_first = false; } else delete (Gear *)InterlockedExchangePointer((void *volatile *)&s_next, o); return; }
    s_reading = 1; Gear *o = new Gear; o->voice = g_set.avatar_voice; o->man = g_set.man_face; memcpy(o->picks, g_set.avatar_pick[g_set.woman], sizeof o->picks); o->moved = g_set.avatar_slide[g_set.woman]; o->her = g_set.woman && gear_can_woman(); o->face = g_set.her_face; memcpy(o->own, (g_set.woman ? g_set.her_own : g_set.man_own).b, sizeof o->own); o->edit = g_edit_her && o->her; o->cut = g_set.her_hair; for (int i = 0; i < GEAR_SLOTS; i++) { o->want[i] = (o->edit && i < 3) || own_clothes() ? "" : g_set.gear[i]; s_asked[i] = pick(i); for (auto &g : gear_list(i)) if (g_set.gear[i] == g.id) for (int k = 0; k < 2; k++) if (const char *c = colour(g, k)) o->col[i][k] = c; }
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
bool gear_her_uniform() { const Gear *g = s_now; return !s_first && g && g->her && !g->dressed && !g->edit; } // a woman without anything of Metal Gear Online on
bool gear_woman() { return g_set.customize && g_set.woman && gear_can_woman(); }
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
static uint64_t s_ui_pack; std::vector<GearPiece> gear_list(int slot) { if (slot == 3 && g_set.woman) { std::vector<GearPiece> v(std::begin(OUTFITS), std::end(OUTFITS)); for (auto &g : v) if (!strcmp(g.id, "cms_m01")) g.second = TOP.colour; return v; } return slot == 3 ? std::vector<GearPiece>(std::begin(OUTFITS), std::end(OUTFITS)) : slot == 2 ? std::vector<GearPiece>(std::begin(CHEST), std::end(CHEST)) : slot ? std::vector<GearPiece>(std::begin(EYES), std::end(EYES)) : std::vector<GearPiece>(std::begin(HATS), std::end(HATS)); }
static uint64_t s_texts; static volatile bool s_texts_in; // the pack with the texts of the editor
void gear_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; for (int i = 0; i < NHAIR; i++) for (int k = 0; k < 2; k++) s_pack[i][k] = hash((std::string("/Assets/tpp/pack/player/avatar/hair/plfova_avm_hair_") + HAIR[i] + (k ? ".pftxs" : ".fpk")).c_str());
    for (int i = 0; i < NHAIR; i++) s_moves[i] = hash((std::string("/Assets/tpp/pack/player/avatar/hair/plfova_avm_hair_") + HAIR[i] + ".fpkd").c_str());
    for (int i = 0; i < 16; i++) for (int k = 0; k < 2; k++) s_faces[i][k] = hash(("/Assets/tpp/pack/player/avatar/face/plfova_avm" + std::to_string(i / 8) + "_type" + std::to_string(i % 8) + "_v00" + (k ? ".pftxs" : ".fpk")).c_str());
    for (int i = 0; i < 16; i++) { const std::string n = "avm" + std::to_string(i / 8) + "_type" + std::to_string(i % 8) + "_v00", p = "/Assets/tpp/pack/player/avatar/"; s_head_sims[i] = hash((p + "face/plfova_" + n + ".fpkd").c_str()); s_shape[i] = hash((p + "deform/pldfrm_" + n + ".fpk").c_str()); }
    s_texts = hash("/Assets/tpp/pack/mission2/common/mis_com_avatar_edit.fpkd"); s_ui_pack = hash("/Assets/tpp/pack/mission2/common/mis_com_avatar_edit.fpk"); s_menu[0] = hash("/Assets/tpp/pack/ui/ui_avatar_edit_men.pftxs"); s_menu[1] = hash("/Assets/tpp/pack/ui/ui_avatar_edit_men.fpkd"); s_menu[2] = hash("/Assets/tpp/ui/Script/avatar_presets.lua"); s_man[0] = hash("/Assets/tpp/pack/player/parts/plparts_avatar_man.fpk"); s_man[1] = hash("/Assets/tpp/pack/player/parts/plparts_avatar_man.pftxs"); s_fourth = hash(FOURTH[1]);
    for (int i = 0; i < 5; i++) for (int k = 0; k < 2; k++) s_man_skin[i][k] = hash(("/Assets/tpp/pack/player/avatar/body/plfova_avm0_main0_skin0_c0" + std::to_string(i) + (k ? ".pftxs" : ".fpk")).c_str());
    s_face_moves = hash("/Assets/tpp/pack/player/motion/player2_facial_snake.fpk"); s_shapes = hash("/Assets/tpp/pack/player/avatar/deform/avm_dfrm_men_mtar.fpk"); const std::string pic = "/Assets/mgo/chara/avm/Pictures/face/avf0_type0_v0"; s_her_srm = hash((pic + "0_def_srm.ftex").c_str());
    for (int i = 0; i < 8; i++) { s_her_nrm[i] = hash((pic + std::to_string(i) + "_def_nrm.ftex").c_str()); for (int k = 0; k < 5; k++) s_her_skin[i][k] = hash((pic + std::to_string(i) + "_c0" + std::to_string(k) + "_bsm.ftex").c_str()); }
    for (int i = 0; i < 3; i++) s_horns[i] = hash(("/Assets/tpp/pack/player/avatar/hone/plfova_avm_hone_v0" + std::to_string(i) + ".fpk").c_str());
    for (int i = 0; i < GEAR_SLOTS; i++) { bool there = false; for (auto &g : gear_list(i)) there |= g_set.gear[i] == g.id; if (!there) g_set.gear[i].clear(); }
    if (DeleteFileW(mark().c_str()) && !nothing(g_set.gear)) { put("! gear: the game closed right after loading %s, turned off", words(g_set.gear).c_str()); g_set.woman = false; for (auto &x : g_set.gear) x.clear(); s_closed = true; settings_save(); }
    if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; if (!g_set.customize) { put("gear: customizing the avatar is turned off"); return; } if (nothing(g_set.gear) && g_set.avatar_voice < 0 && look_text().empty()) return;
    s_first = true; read_it();
}
std::vector<const char *> gear_colours(const GearPiece &g, int which, const char **now) { *now = colour(g, which); return options(g, which); }
std::vector<std::string> gear_all_colours() { std::vector<std::string> v; for (auto &t : SECOND) v.insert(v.end(), t, t + 3); v.insert(v.end(), std::begin(COLOURS), std::end(COLOURS)); return v; }
uint64_t gear_colour_texture(const std::string &id, std::map<uint64_t, Bytes> &got)
{
    const std::string at = "/Assets/mgo/pack/player/fova/" + id; Files c = mgo_files(at + ".fpk"); const Bytes *w = file(c, ".fv2"); if (!w || w->size() < 64 || memcmp(&(*w)[0], "FOV2", 4) || u16(&(*w)[10]) + 8u > w->size()) return 0;
    const uint64_t name = u64(&(*w)[u16(&(*w)[10])]); mgo_pictures({ name }, got, s_hash((at + ".pftxs").c_str())); return got.count(name) ? name : 0;
}
// The game's own editor for the avatar's face (iDroid, Customize) works with his files, and closes the game if it gets hers under their names. So
// the avatar is his own, as the game knows him, while it is open. world.cpp holds the editor back until that is done.
volatile bool g_dress, g_dress_still; static bool taking(); bool gear_dress_ready() { return !s_first && !s_reading && !s_next && !taking() && !asks() && swatch_tiles_done(); } volatile bool g_edit, g_edit_her, g_edit_here; /* the last one: in the helicopter, not in the prologue */ bool gear_used() { if (g_edit) return true; for (int i = 0; i < GEAR_SLOTS; i++) if (!pick(i).empty()) return true; return false; }
bool gear_plain() { if (s_first || s_reading || s_next || asks()) return false; const Gear *g = s_now; return !g || (!g->any && !g->her && !g->looks && g->voice < 0 && !g->man); }
static void editor_take();
static void wear_poll();
void gear_poll() // every frame, on the thread that draws, which is also where things get picked
{
    if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; // this game has no clothes for her
    editor_take(); wear_poll();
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
// Two texts that the game doesn't have, for the line at the top of its editor. They go into its own list, which is sorted by number
enum : uint64_t { T_FACE = 0x00c1f0face01, T_VOICE, T_GEAR, T_SLOT, T_GESTURES = T_SLOT + GEAR_SLOTS, T_PRESETS, T_TYPE, T_COLOUR, T_SECOND, T_OVER, T_GENDER, T_SHADE, T_NONE = 0xb8a0bf169f98 }; // T_SLOT: and the three after it
static bool add_texts(Bytes &b)
{
    if (b.size() < 24 || memcmp(&b[0], "LANG", 4) || memcmp(&b[8], "LE", 2)) return false; const uint32_t c = u32(&b[12]), v = u32(&b[16]), k = u32(&b[20]); if (k > b.size() || c > (b.size() - k) / 8 || v > k) return false;
    std::map<uint32_t, uint32_t> all; for (uint32_t i = 0; i < c; i++) all[u32(&b[k + i * 8])] = u32(&b[k + i * 8 + 4]); Bytes o(b.begin(), b.begin() + k);
    static const struct { uint64_t id; const char *text; uint32_t mgo; } OWN[] = { { T_FACE, "FACE", 0 }, { T_VOICE, "VOICE", 0 }, { T_GEAR, "GEAR", 0x871280e7 }, { T_SLOT, "HEADGEAR", 0x363f43e0 }, { T_SLOT + 1, "ACCESSORY", 0x3ea42d70 }, { T_SLOT + 2, "CHEST GEAR", 0xb96e68af }, { T_SLOT + 3, "BASE", 0xf9c05fb7 }, { T_GESTURES, "GESTURES", 0 }, { T_PRESETS, "PRESETS", 0 }, { T_TYPE, "Type", 0 }, { T_COLOUR, "Color", 0 }, { T_SECOND, "Second Color", 0 }, { T_OVER, "OVERVIEW", 0x3cc7aafa }, { T_GENDER, "SELECT GENDER", 0xcbdaf82a }, { T_SHADE, "GEAR COLOR", 0x63ed9558 } }; // as Metal Gear Online says them, in the game's language
    for (auto &t : OWN) { std::string x = t.mgo ? radio_label(t.mgo) : ""; if (x.empty()) x = t.text; all[(uint32_t)t.id] = (uint32_t)o.size() - v; o.push_back(1); o.push_back(0); o.insert(o.end(), x.c_str(), x.c_str() + x.size() + 1); }
    while (o.size() % 4) o.push_back(0); const uint32_t n = (uint32_t)all.size(), at = (uint32_t)o.size(); memcpy(&o[12], &n, 4); memcpy(&o[20], &at, 4); for (auto &i : all) { const uint32_t e[2] = { i.first, i.second }; o.insert(o.end(), (const uint8_t *)e, (const uint8_t *)e + 8); } while (o.size() % 16) o.push_back(0); b.swap(o); return true;
}
// Metal Gear Online's own screens for its gear, read from the player's copy: the layouts and their models go into the editor's pack, their pictures into the
// one that has the colours, and the game's list of layouts to load gets four more. The editor's window then has two more layouts, see h_window
static std::map<std::string, Bytes> s_ui_files; static Bytes s_ui_pics; static volatile bool s_ui_there, s_ui_loaded[2];
static const char *const UI_AT = "/Assets/mgo/ui/LayoutAsset/id_customize_new/", *UI_NEW[9] = { "id_customize_pt2_layout.uilb", "id_customize_common_layout.uilb", "id_customize_pt3_layout.uilb", "id_customize_sel_record.uilb", "id_customize_pallet_record.uilb", "id_customize_pt1_layout.uilb" };
static const char *const UI_MORE = "id_customize_color_layout.uilb"; static volatile bool s_corners, s_menus; static int s_ui_n = 6; // see mgo_corners and mgo_main_read. A layout of Metal Gear Online's own that isn't used here gives its name
static std::map<std::string, uint64_t> s_ui_names; // how these files call each other: the number of a text goes with it in Metal Gear Online's own list
static size_t fox_texts(const Bytes &b, std::map<uint64_t, std::string> &m) // the texts at the end of such a file. Where they start, or 0
{
    if (b.size() < 64 || memcmp(&b[0], "\xf2\x62ox", 4)) return 0; const size_t at = u32(&b[12]); if (at < 32 || at >= b.size()) return 0;
    for (size_t p = at; p + 12 <= b.size();) { const uint64_t h = u64(&b[p]); const uint32_t n = u32(&b[p + 8]); if (!h) return at; if (p + 12 + n > b.size()) return 0; m[h] = std::string((const char *)&b[p + 12], n); p += 12 + n; } return 0;
}
// The stage of Metal Gear Online's customization screens: its floor and walls, which show a shadow and a reflection, and its lights. They go into the pack
// of the editor instead of the game's white room, with the place where the avatar stands at the same spot. The game has the same floor and the same
// kind of light for its own sortie preparation
static Files s_stage[2]; static volatile bool s_stage_there; volatile bool g_stage;
static bool fox_each(Bytes &b, const std::map<uint64_t, std::string> &m, const std::function<void(uint64_t, const std::string &, const std::string &, uint8_t *, uint32_t)> &each) // every property: whose it is, the kind of that, its name, its data and how many
{
    if (b.size() < 64) return false; const size_t texts = u32(&b[12]); size_t at = u32(&b[16]); const uint32_t n = u32(&b[8]); auto word = [&](uint64_t h) { const auto i = m.find(h); return i == m.end() ? std::string() : i->second; };
    for (uint32_t e = 0; e < n; e++) { if (at + 64 > texts) return false; const uint32_t head = u16(&b[at]), size = u32(&b[at + 0x30]), props = u16(&b[at + 0x24]); if (head != 64 || size < 64 || at + size > texts) return false; const uint64_t who = u64(&b[at + 10]); const std::string kind = word(u64(&b[at + 0x1c]) & 0xffffffffffffull);
        size_t p = at + 64; for (uint32_t k = 0; k < props; k++) { if (p + 32 > at + size) return false; const uint32_t from = u16(&b[p + 12]), z = u16(&b[p + 14]); if (z < 32 || p + z > at + size) return false; if (from >= 32 && from + 8 <= z) each(who, kind, word(u64(&b[p])), &b[p + from], u16(&b[p + 10])); p += z; }
        at += size; }
    return true;
}
static void fox_count(Bytes &b, const uint8_t *data, uint16_t n) { memcpy(&b[data - &b[0] - 32 + 10], &n, 2); }
static int fox_move(Bytes &b, const std::map<std::string, std::array<float, 3>> &by) // moves what is called so
{
    std::map<uint64_t, std::string> m; if (!fox_texts(b, m)) return 0; std::map<uint64_t, std::array<float, 3>> whose; int n = 0; if (!fox_each(b, m, [&](uint64_t who, const std::string &, const std::string &p, uint8_t *d, uint32_t) { if (p == "name") { const auto t = m.find(u64(d)); if (t != m.end()) { const auto i = by.find(t->second); if (i != by.end()) whose[who] = i->second; } } })) return 0;
    uint64_t owner = 0; fox_each(b, m, [&](uint64_t, const std::string &kind, const std::string &p, uint8_t *d, uint32_t) { if (kind != "TransformEntity") return; if (p == "owner") owner = u64(d); else if (p == "transform_translation") { const auto i = whose.find(owner); if (i != whose.end()) { for (int k = 0; k < 3; k++) { float f; memcpy(&f, d + k * 4, 4); f += i->second[k]; memcpy(d + k * 4, &f, 4); } n++; } } }); return n;
}
static int lights_move(Bytes &b, const float *by) // lights and what they reach
{
    int n = 0; if (b.size() < 64 || memcmp(&b[0], "FGxL", 4)) return 0; auto add = [&](size_t at) { if (at + 12 > b.size()) return; for (int k = 0; k < 3; k++) { float f; memcpy(&f, &b[at + k * 4], 4); f += by[k]; memcpy(&b[at + k * 4], &f, 4); } };
    for (size_t at = 0x10; at + 16 <= b.size();) { const uint32_t z = u32(&b[at + 4]); if (z < 16 || at + z > b.size()) break; if (!memcmp(&b[at], "SL03", 4) && z >= 0x34) { add(at + 0x24); if (const uint32_t a = u32(&b[at + 0x20])) add(at + 0x20 + a + 0x1c); n++; } else if (!memcmp(&b[at], "EP00", 4) && z >= 0x54) add(at + 0x48), n++; at += z; }
    return n;
}
static void mgo_stage_read(Bytes &pics)
{
    static const uint64_t PACK = 0xd969ace0c444ull; static const float BY[3] = { -9.739f, 152.134f, 9.862f }; // from where the player stands there to where the avatar stands here
    Files f, d; for (int k = 0; k < 2; k++) { size_t n = 0; if (uint8_t *p = mgo_read((k ? 0xed52ull : 0x522aull) << 48 | PACK, &n)) { if (fpk_check(p, n)) fpk_list({ p, n }, collect, k ? &d : &f); free(p); } }
    Files out[2]; int lights = 0, moved = 0; for (auto &i : f) { if (ends(i.first, ".grxla")) lights += lights_move(i.second, BY); if (i.first.find("/mtbs_flor011") != std::string::npos || i.first.find("/mgo_flor_common_lights") != std::string::npos) out[0].push_back(i); }
    for (auto &i : d) { if (ends(i.first, "/fx_tpp_chrfotlpb01_s0.vfx")) out[1].push_back(i); const bool own = ends(i.first, "/mgo_flor_common_lights.fox2"); if (!own && !ends(i.first, "/mgo_flor_common_asset.fox2")) continue;
        const std::array<float, 3> by = { BY[0], BY[1], BY[2] }, away = { 0, -5000, 0 }; if (own) moved += fox_move(i.second, { { "BoxShape0000", by }, { "BoxShape0002", away } }); else moved += fox_move(i.second, { { "master", by } }); // the second one is for what shines on metal, and would change it outside too
        std::map<uint64_t, std::string> m; if (fox_texts(i.second, m)) { std::vector<uint8_t *> none; fox_each(i.second, m, [&](uint64_t, const std::string &kind, const std::string &p, uint8_t *x, uint32_t) { if (kind == "StaticModel" && p == "flags") x[0] |= 1; /* its script shows the walls */ if (kind == "TppTextureLoader" && p == "textures") none.push_back(x); }); for (auto x : none) fox_count(i.second, x, 0); } out[1].push_back(i); }
    const std::vector<uint64_t> want = { 0x15683d9219b588fbull, 0x15695944c86c9a1cull, 0x156a7f1ec200dc2aull, 0x156bdf6b498ee1a3ull, 0x1568bebfc402a70eull }; Bytes p; { size_t n = 0; const uint64_t h = 0xb2faull << 48 | PACK; uint8_t *t = mgo_read(h, &n); if (!t) t = mgo_big(h, &n); if (t) pics_add(p, Bytes(t, t + n), want), free(t); } int got = 0; for (size_t at = 0; at + 20 <= p.size(); at += std::max(20u, u32(&p[at + 4]))) got++;
    const bool ok = out[0].size() == 7 && out[1].size() == 3 && lights == 7 && moved == 3 && got == 5; put("%seditor: Metal Gear Online's stage, %d and %d files, %d of 7 lights, %d of 3 places, %d of 5 pictures", ok ? "" : "! ", (int)out[0].size(), (int)out[1].size(), lights, moved, got); if (!ok) return; pics.insert(pics.end(), p.begin(), p.end()); s_stage[0].swap(out[0]); s_stage[1].swap(out[1]); s_stage_there = true;
}
static bool stage_away(Files &f, int kind) // the game's white room and its lights go far down
{
    static const float DOWN[3] = { 0, -300, 0 }; int n = 0; for (auto &i : f) if (!kind && i.first.find("/avr_stage") != std::string::npos && ends(i.first, ".grxla")) n += lights_move(i.second, DOWN); else if (kind && ends(i.first, "/avr_stage.fox2")) n += fox_move(i.second, { { "avr_stage_0000", { 0, -300, 0 } }, { "BoxShape0000", { 0, -5000, 0 } } });
    return n == (kind ? 2 : 3);
}
// Metal Gear Online has five gestures on its page, and the wheel here has nine. So the page is there a second time, without its list, and with the four around the
// middle moved to the corners: up to the upper left, right to the upper right, down to the lower right and left to the lower left
static bool mgo_corners(std::map<std::string, Bytes> &f)
{
    const std::string scenes = "/Assets/mgo/ui/ModelAsset/id_customize_new/Scenes/", model = scenes + "UI_ID_Customize_PT2_layout.uif", mine = scenes + "cipher_customize_corners.uif", list = std::string(UI_AT) + UI_NEW[0], more = std::string(UI_AT) + UI_MORE;
    if (!f.count(model) || !f.count(list) || !s_ui_names.count(more) || !f.count(scenes + "UI_ID_C_PT2_apl_def.uia") || !f.count(scenes + "UI_ID_C_PT2_ItmPool_1.uia")) return false; Bytes u = f[model], l = f[list], dim = f[scenes + "UI_ID_C_PT2_apl_def.uia"];
    size_t names = 0; for (size_t o = 0; o + 4 <= u.size() && !names; o += 4) if (u32(&u[o]) == (uint32_t)M_ID_Customize_PT2_layout) names = o; if (!names) return false; int moved = 0;
    static const struct { uint32_t part; float x, y; } BY[5] = { { 0x68b1d0a8, 2000, 0 }, { 0x8249354c, -15.5f, 0 }, { 0x673ef0f0, 15.5f, 0 }, { 0x7d9cf610, 0, -10 }, { 0xaf429c69, 0, 10 } }; // the middle one isn't seen
    for (size_t o = 0x38; o + 8 <= u.size(); o += 8) { const uint32_t k = u16(&u[o]), at = u32(&u[o + 4]); if (k == 0xffff || at + 0x48 > u.size() || names + 4 * k + 4 > u.size()) break; const uint32_t part = u32(&u[names + 4 * k]); float *p = (float *)&u[at]; for (auto &b : BY) if (b.part == part) p[10] += b.x, p[11] += b.y, moved++; if (part == 0x2098bbbb) p[17] = 0, moved++; } // and the list
    const uint64_t was = s_hash(model.c_str()), now = s_hash(mine.c_str()); int links = 0; for (size_t o = 0; o + 8 <= l.size(); o += 4) if (u64(&l[o]) == was) memcpy(&l[o], &now, 8), links++;
    int dims = 0; for (size_t o = 0; o + 12 <= dim.size(); o += 4) if (u32(&dim[o]) == 0x20000000 && u32(&dim[o + 4]) == 0x20002000 && u32(&dim[o + 8]) == 0x2000) { const uint32_t v = 0x1c00; memcpy(&dim[o + 8], &v, 4); dims++; } // all of them as those that aren't chosen
    if (moved != 6 || links != 1 || dims != 5) { put("! editor: the page for gestures can't have its corners (%d %d %d)", moved, links, dims); return false; } f[mine] = u; f[more] = l; f[scenes + "UI_ID_C_PT2_ItmPool_1.uia"] = dim; return true;
}
// The page with all that can be customized is Metal Gear Online's first one. It is on the same layout as its characters, classes and loadouts, and has four rows.
// So that layout is there twice more, with nothing but its rows: once with four and the description, and once with two below them. The rows can show six pictures here:
// those for a loadout, gear, the avatar and an action, and, in the place of the two locks, the dish and the helmet that are next to those in the same texture
static const struct { const char *file, *model; uint64_t name, number; } UI_MAIN[2] = { { "cipher_customize_menu.uilb", "cipher_customize_menu.uif", 0x59a675b7e901, 0xefffde744cbc }, { "cipher_customize_menu_more.uilb", "cipher_customize_menu_more.uif", 0x59a675b7e902, 0x4c31fa5e3de5 } };
static bool mgo_main_read(std::map<std::string, Bytes> &f)
{
    const std::string scenes = "/Assets/mgo/ui/ModelAsset/id_customize_new/Scenes/", model = scenes + "UI_ID_Customize_PT1_layout.uif", list = std::string(UI_AT) + UI_NEW[5], row = scenes + "UI_ID_C_LOMenu_"; for (auto &x : { model, list, row + "AscLock.uia", row + "AscUnlock.uia", row + "AscLock_s.uia", row + "AscUnlock_s.uia" }) if (!f.count(x)) return false;
    static const uint32_t NO[7] = { 0x77fa1fa1, 0xf857d2dc, 0xc24ee1ad, 0xdd9343f0, 0x1a29f1b1, 0x832af5b3, 0xfe62a9f5 }; Bytes u[2], l[2]; int done = 0; for (int k = 0; k < 2; k++) {
        u[k] = f[model]; l[k] = f[list]; Bytes &b = u[k]; size_t names = 0; for (size_t o = 0; o + 4 <= b.size() && !names; o += 4) if (u32(&b[o]) == (uint32_t)M_ID_Customize_PT1_layout) names = o; if (!names) return false;
        for (size_t o = 0x38; o + 8 <= b.size(); o += 8) { const uint32_t n = u16(&b[o]), at = u32(&b[o + 4]); if (n == 0xffff || at + 0x48 > b.size() || names + 4 * n + 4 > b.size()) break; const uint32_t part = u32(&b[names + 4 * n]); float *p = (float *)&b[at]; for (uint32_t x : NO) if (part == x) p[2] = p[3] = p[4] = .0001f, done++; if (k && part == 0xbfed94a7) p[2] = p[3] = p[4] = .0001f, done++; if (k && part == 0x304be4bb) p[11] -= 20, done++; }
        const uint64_t was = s_hash(model.c_str()), now = s_hash((scenes + UI_MAIN[k].model).c_str()); for (size_t o = 0; o + 8 <= l[k].size(); o += 4) if (u64(&l[k][o]) == was) memcpy(&l[k][o], &now, 8), done++; }
    Bytes dish = f[row + "AscLock_s.uia"], helmet = f[row + "AscUnlock_s.uia"]; auto place = [&](Bytes &b, uint32_t was, uint32_t now) { if (b.size() < 0x11c || u32(&b[0x118]) != was) return; memcpy(&b[0x118], &now, 4); done++; }; place(dish, 0x1800, 0); place(helmet, 0x1c00, 0x1e00);
    if (done != 20) { put("! editor: the first page can't be Metal Gear Online's (%d)", done); return false; } f[row + "AscLock.uia"] = f[row + "AscUnlock.uia"]; f[row + "AscLock_s.uia"] = dish; f[row + "AscUnlock_s.uia"] = helmet; for (int k = 0; k < 2; k++) { f[scenes + UI_MAIN[k].model] = u[k]; f[std::string(UI_AT) + UI_MAIN[k].file] = l[k]; s_ui_names[std::string(UI_AT) + UI_MAIN[k].file] = UI_MAIN[k].number; } return true;
}
void mgo_ui_read() // on the thread that reads the pictures
{
    if (s_ui_there) return; const DWORD t0 = GetTickCount(); std::map<std::string, Bytes> f; Bytes pics; int n = 0; for (auto name : { "MgoCustomizeUI_Common", "MgoCustomizeUI_Loadout", "MgoCustomizeUI_Info", "MgoCustomizeUI_Character" }) {
        const std::string at = std::string("/Assets/mgo/pack/ui/") + name; Files one = mgo_files(at + ".fpk"), d = mgo_files(at + ".fpkd"); for (auto &i : one) if (!i.first.compare(0, 12, "/Assets/mgo/")) f[i.first] = i.second;
        for (auto &i : d) if (ends(i.first, ".fox2")) { std::map<uint64_t, std::string> m; if (fox_texts(i.second, m)) for (auto &t : m) if (!t.second.compare(0, strlen(UI_AT), UI_AT)) s_ui_names[t.second] = t.first; }
        size_t z = 0; uint8_t *p = mgo_read(s_hash((at + ".pftxs").c_str()), &z); if (!p) p = mgo_big(s_hash((at + ".pftxs").c_str()), &z); if (p) { Bytes b(p, p + z); free(p); if (is_pics(b)) for (size_t g = 32; g + 20 <= b.size();) { const uint32_t c = u32(&b[g + 4]); if (memcmp(&b[g], "FTEX", 4) || c < 32 || g + c > b.size()) break; pics.insert(pics.end(), b.begin() + g, b.begin() + g + c); n++; g += c; } }
    }
    { // The pictures of the first page's rows: their largest size isn't in the pack, and this game doesn't know where to find it
        const uint64_t name = 0x156a2e233d4d25a4; std::map<uint64_t, Bytes> got; mgo_pictures({ name }, got, s_hash("/Assets/mgo/pack/ui/MgoCustomizeUI_Character.pftxs")); Bytes whole; if (got.size() > 2 && picture_group(name, got, whole)) {
            Bytes rest; for (size_t g = 0; g + 20 <= pics.size(); g += u32(&pics[g + 4])) if (u64(&pics[g + 8]) != name) rest.insert(rest.end(), pics.begin() + g, pics.begin() + g + u32(&pics[g + 4])); rest.insert(rest.end(), whole.begin(), whole.end()); pics.swap(rest); } put("%seditor: the pictures of the first page are in %d parts, %u bytes", whole.empty() ? "! " : "", (int)got.size(), (unsigned)whole.size()); }
    for (auto &i : f) if (ends(i.first, "/UI_ID_Customize_Common_layout.uif")) { // the bar with the points to buy gear with isn't seen
        Bytes &u = i.second; size_t names = 0; for (size_t o = 0; o + 4 <= u.size() && !names; o += 4) if (u32(&u[o]) == (uint32_t)M_ID_Customize_Common_layout) names = o; int off = 0; if (names) for (size_t o = 0x38; o + 8 <= u.size(); o += 8) { const uint32_t k = u16(&u[o]), at = u32(&u[o + 4]); if (k == 0xffff || at + 0x48 > u.size() || names + 4 * k + 4 > u.size()) break; for (uint32_t p : MGO_POINTS) if (u32(&u[names + 4 * k]) == p) memset(&u[at + 0x44], 0, 4), off++; }
        if (off != 4) put("! editor: %d of 4 parts of the bar with points were found", off); }
    // Each part has its size at +8, its place at +0x28 and its color at +0x38. The page for him or her is the one for characters, classes and loadouts too: those parts get no size, so they can't flash up
    auto parts = [](Bytes &u, uint32_t root, auto each) { size_t names = 0; for (size_t o = 0; o + 4 <= u.size() && !names; o += 4) if (u32(&u[o]) == root) names = o; if (names) for (size_t o = 0x38; o + 8 <= u.size(); o += 8) { const uint32_t k = u16(&u[o]), at = u32(&u[o + 4]); if (k == 0xffff || at + 0x48 > u.size() || names + 4 * k + 4 > u.size()) break; each(u32(&u[names + 4 * k]), (float *)&u[at]); } };
    const bool menus = mgo_main_read(f);
    for (auto &i : f) if (ends(i.first, "/UI_ID_Customize_PT1_layout.uif")) {
        int n = 0; parts(i.second, (uint32_t)M_ID_Customize_PT1_layout, [&](uint32_t name, float *p) { for (uint32_t x : MGO_SEX_NO) if (name == x) p[2] = p[3] = p[4] = .0001f, n++; for (uint32_t x : MGO_SEX_AT) if (name == x) p[10] += 2.5f, p[11] -= 5.5f, n++; }); // him and her: nearer to the middle
        if (n != 10) put("! editor: %d of 10 parts of the page for him or her were found", n); }
    const bool corners = mgo_corners(f); s_ui_n = 6; if (corners) UI_NEW[s_ui_n++] = UI_MORE; if (menus) for (auto &x : UI_MAIN) UI_NEW[s_ui_n++] = x.file; bool all = n > 0; for (int i = 0; i < s_ui_n; i++) all = all && f.count(std::string(UI_AT) + UI_NEW[i]) && s_ui_names.count(std::string(UI_AT) + UI_NEW[i]); size_t size = 0; for (auto &i : f) size += i.second.size();
    put("%seditor: Metal Gear Online's screens, %d files (%u bytes), %d pictures (%u bytes), %lu ms", all ? "" : "! ", (int)f.size(), (unsigned)size, n, (unsigned)pics.size(), GetTickCount() - t0); if (!all) return; s_corners = corners; s_menus = menus; s_ui_files.swap(f); s_ui_pics.swap(pics); mgo_stage_read(s_ui_pics); MemoryBarrier(); s_ui_there = true;
}
static bool ui_list(Bytes &b) // more entries for "rawFiles" of the game's UiGraphEntry
{
    std::map<uint64_t, std::string> m; const size_t texts = fox_texts(b, m); if (!texts) return false; size_t at = u32(&b[16]); const uint32_t n = u32(&b[8]); Bytes add; for (int i = 0; i < s_ui_n; i++) { const char *x = UI_NEW[i]; const uint64_t h = s_ui_names[std::string(UI_AT) + x]; add.insert(add.end(), (const uint8_t *)&h, (const uint8_t *)&h + 8); }
    for (uint32_t e = 0; e < n && at + 64 <= texts; e++) {
        const uint32_t head = u16(&b[at]), size = u32(&b[at + 0x30]), props = u16(&b[at + 0x24]); if (head != 64 || size < 64 || at + size > texts) return false;
        size_t p = at + 64; if (m[u64(&b[at + 0x1c]) & 0xffffffffffffull] == "UiGraphEntry") for (uint32_t k = 0; k < props && p + 32 <= at + size; k++) {
            const uint32_t c = u16(&b[p + 10]), from = u16(&b[p + 12]), z = u16(&b[p + 14]); if (z < 32 || p + z > at + size) return false;
            if (m[u64(&b[p])] == "rawFiles" && b[p + 8] == 20 && b[p + 9] == 1 && from == 32 && 32 + c * 8 <= z) {
                Bytes l(b.begin() + p + 32, b.begin() + p + 32 + c * 8); l.insert(l.end(), add.begin(), add.end()); const uint16_t count = (uint16_t)(l.size() / 8); while (l.size() % 16) l.push_back(0); const uint16_t now = (uint16_t)(32 + l.size()); const uint32_t more = now - z;
                Bytes o(b.begin(), b.begin() + p + 32); o.insert(o.end(), l.begin(), l.end()); o.insert(o.end(), b.begin() + p + z, b.begin() + texts); memcpy(&o[p + 10], &count, 2); memcpy(&o[p + 14], &now, 2); for (uint32_t w : { 0x2cu, 0x30u }) { const uint32_t v = u32(&o[at + w]) + more; memcpy(&o[at + w], &v, 4); }
                const uint32_t t = (uint32_t)o.size(); memcpy(&o[12], &t, 4); for (int i = 0; i < s_ui_n; i++) { const char *x = UI_NEW[i]; const std::string name = std::string(UI_AT) + x; const uint64_t h = s_ui_names[name]; const uint32_t len = (uint32_t)name.size(); if (m.count(h)) continue; o.insert(o.end(), (const uint8_t *)&h, (const uint8_t *)&h + 8); o.insert(o.end(), (const uint8_t *)&len, (const uint8_t *)&len + 4); o.insert(o.end(), name.begin(), name.end()); }
                o.insert(o.end(), b.begin() + texts, b.end()); b.swap(o); return true; }
            p += z; }
        at += size; }
    return false;
}
static bool s_stage_in; // the first of its two packs has it
static bool ui_pack(const Bytes &was, Bytes *to)
{
    Files f; s_ui_loaded[0] = false; if (!s_ui_there || !fpk_check(was.data(), was.size()) || !fpk_list({ was.data(), was.size() }, collect, &f)) return false; int n = 0; std::set<std::string> had; for (auto &i : f) had.insert(i.first); for (auto &i : s_ui_files) if (!had.count(i.first)) f.push_back({ i.first, i.second }), n++;
    g_stage = false; if (s_stage_there) { Files g = f; if (stage_away(g, 0)) { f.swap(g); for (auto &i : s_stage[0]) if (!had.count(i.first)) f.push_back(i); s_stage_in = true; } else s_stage_in = false; }
    std::vector<std::pair<std::string, Blob>> out; for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 0) < fpk_rank(b.first.c_str(), 0); }); *to = pack_of(out, false); s_ui_loaded[0] = !to->empty(); put("editor: %d files of Metal Gear Online's screens are in its pack, %u -> %u bytes", n, (unsigned)was.size(), (unsigned)to->size()); return s_ui_loaded[0];
}
static bool text_pack(const Bytes &was, Bytes *to)
{
    Files f; if (!fpk_check(was.data(), was.size()) || !fpk_list({ was.data(), was.size() }, collect, &f)) return false; std::vector<std::pair<std::string, Blob>> out; int n = 0; for (auto &i : f) if (i.first.find("/tpp_avatar.") != std::string::npos && ends(i.first, ".lng")) n += add_texts(i.second);
    s_ui_loaded[1] = false; if (s_ui_there && g_dress) for (auto &i : f) if (ends(i.first, "/uig_avatar_edit.fox2")) { s_ui_loaded[1] = ui_list(i.second); if (!s_ui_loaded[1]) put("! editor: its list of layouts is laid out in another way"); }
    g_stage = false; if (g_dress && s_stage_there && s_stage_in) { Files g = f; if (stage_away(g, 1)) { f.swap(g); for (auto &i : s_stage[1]) f.push_back(i); g_stage = true; put("editor: it is on Metal Gear Online's stage"); } else put("! editor: its room is laid out in another way"); }
    if (!n) { put("! editor: its texts are laid out in another way"); return false; } for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); std::stable_sort(out.begin(), out.end(), [](auto &a, auto &b) { return fpk_rank(a.first.c_str(), 1) < fpk_rank(b.first.c_str(), 1); }); *to = pack_of(out, true); s_texts_in = !to->empty(); put("editor: its texts, %d languages", n); return s_texts_in;
}
bool gear_uses(uint64_t h) { if (h && h == s_texts && g_edit_here) return true; if (h && h == s_ui_pack && g_dress) return s_ui_there; if (h && h == s_menu[0] && g_dress) return !swatch_pack().empty() || s_ui_there; const Gear *g = s_now; if (g && g->edit && editor_uses(h)) return true; if (s_first || (g && g->any)) { for (uint64_t x : s_moves) if (h == x) return true; for (auto &p : s_pack) if (h == p[0] || h == p[1]) return true; for (uint64_t x : s_horns) if (h == x) return true; if (s_first || g->her) { if (h == s_shapes || h == s_face_moves) return true; for (int i = 0; i < 16; i++) if (h == s_shape[i] || h == s_head_sims[i]) return true; } if (s_first || g->her || g->flags & (BAND | BEARD | HEAD)) for (auto &p : s_faces) if (h == p[0] || h == p[1]) return true; } return false; }
bool gear_pack(uint64_t h, const uint8_t *d, size_t n, Bytes *to)
{
    if (h == s_ui_pack && g_dress) return ui_pack(Bytes(d, d + n), to);
    if (h == s_texts) return text_pack(Bytes(d, d + n), to); if (h == s_menu[0] && g_dress) { Bytes r(d, d + n); Bytes p = swatch_pack(); if (s_ui_there && is_pics(r)) { std::set<uint64_t> had; for (const Bytes *q : { &r, &p }) for (size_t at = q == &r ? 32 : 0; at + 20 <= q->size() && !memcmp(&(*q)[at], "FTEX", 4); at += std::max(20u, u32(&(*q)[at + 4]))) had.insert(u64(&(*q)[at + 8])); const Bytes &x = s_ui_pics; for (size_t at = 0; at + 20 <= x.size(); at += u32(&x[at + 4])) if (had.insert(u64(&x[at + 8])).second) p.insert(p.end(), x.begin() + at, x.begin() + at + u32(&x[at + 4])); } if (!is_pics(r) || p.empty()) return false; uint32_t c = u32(&r[24]); for (size_t at = 0; at + 20 <= p.size(); at += u32(&p[at + 4])) c++; r.insert(r.end(), p.begin(), p.end()); const uint32_t z = (uint32_t)r.size() - 16; memcpy(&r[20], &z, 4); memcpy(&r[24], &c, 4); to->swap(r); return true; }
    if (!ready()) return false; std::lock_guard<std::mutex> lk(s_mtx); const Gear *o = ready(); if (!o) return false; const int flags = o->flags | (o->bald ? BALD : 0); Bytes was(d, d + n); if (o->edit) { bool other; if (editor_pack(h, was, to, &other)) return true; if (!other) return false; } bool tex = false; for (int i = 0; i < NHAIR; i++) tex |= h == s_pack[i][1]; bool face = false; for (auto &p : s_faces) { tex |= h == p[1] && (o->her || flags & BAND); face |= h == p[0]; }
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
        bool done = o->her; if (o->her) *hair = o->head; if (o->her && !(flags & BAND) && o->band) show_band(*hair, o->band, false); if (flags & BAND) { if (show_band(*hair, o->band)) done = true; else put("! gear: this head has no bandana"); }
        const bool say = !InterlockedExchange(&o->said[0], 1); if (flags & BEARD) { const int c = blank_parts(*hair, CHIN); done |= c > 0; if (say) put("gear: %d part(s) of the head are under it", c); }
        if (flags & HEAD) { if (blank_head(*hair)) done = true; else put("! gear: the head can't be hidden"); if (say) put("gear: it comes with a head of its own"); } if (!done) return false;
        for (auto &i : f) out.push_back({ i.first, { i.second.data(), i.second.size() } }); *to = pack_of(out, false); return !to->empty();
    }
    if (o->her) { *hair = o->hair; any = true; const int n = hair_under(*hair, o->cut & 3, o->piece[0].on || flags & BAND ? her_hat(o->want[0]) : H_NONE); if (!InterlockedExchange(&o->said[1], 1)) put(n < 0 ? "! gear: her hair is laid out in another way" : "gear: haircut %d under %s: %d part(s) show", (o->cut & 3) + 1, o->piece[0].on || flags & BAND ? o->want[0].c_str() : "no hat", n); } else if (flags & (BAND | STRIP)) { const int c = blank_parts(*hair, UNDER); any |= c > 0; if (!InterlockedExchange(&o->said[1], 1)) put("gear: %d part(s) of the hair are under it", c); }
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
    if (in(g)) return true; for (size_t i = s_olds.size(); i--;) if (in(s_olds[i].second)) return true; if (s_ed_there) if (const auto i = s_ed.files.find(h); i != s_ed.files.end()) { if (to) *to = i->second; return true; } return false;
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
    static uint8_t *on; static int said; const Gear *g = s_now; uint8_t *parts = *(uint8_t **)(a + 0x60); if (!s_can_neck || !parts) return; const bool body = g && g->any && ((g->dressed && look_body()) || look_neck()); if (!body && !on) return;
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
    void *r = o_names(to, face, skin, x); const Gear *g = s_now; if (!g || !g->any || !g->her) return r; const int k = skin >= 0 && skin < 5 ? skin : 0; if (g->edit) { to[0] = s_her_skin[face & 7][k]; to[1] = s_her_nrm[face & 7]; to[2] = s_her_srm; return r; } static volatile LONG said; if (!g->files.count(s_her_skin[g->skin][k]) || !g->files.count(s_her_nrm[g->skin]) || !g->files.count(s_her_srm)) { if (InterlockedIncrement(&said) <= 12) put("! gear: the textures of her face %d, skin %d are not there", g->face + 1, k); return r; }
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
    const uint32_t colour = what[1] < 5 ? what[1] : 0; const bool none = what[0] == 0xff; const int cut = (int)what[0]; void *r = o_strands(to, what, x); const Gear *g = s_now; if (none || !g || !g->any || !g->her) return r; const uint64_t *t = HER_HAIR[(g->edit ? cut : g->cut) & 3][colour]; static volatile LONG said;
    if (!g->edit) for (int i = 0; i < 4; i++) if (!g->files.count(t[i])) { if (InterlockedIncrement(&said) <= 12) put("! gear: texture %016llx of her hair is not there", (unsigned long long)t[i]); return r; }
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
    if (!was || IsBadReadPtr(was, 87)) return false; gear_wait(); const Gear *g = s_now; if (!g || !(g->looks || g->any || g->slid)) return false;
    // The editor has a character of its own, which counts as Snake. The game still looks at the face that it made for the avatar. If that seems to be
    // another one, it makes the avatar's again, with the avatar in the place of that character, and the editor loses the body that it works on
    if (was[0] != 3 && !((g->edit || g_dress) && was[0] == 0 && was[1] == 14)) return false; memcpy(to, was, 87);
    for (int i = 0; i < 17; i++) if (g->looks >> i & 1) to[7 + i] = g->look[i]; if (g->looks >> 17 & 1) memcpy(to + 24, g->slide, 60); else for (int i = 0; i < 60; i++) if (g->slid >> i & 1) to[24 + i] = g->slide[i];
    if (g->edit) g->bald = false; else if (to[11] == 0xff && g->any) { const bool on = g->piece[0].on || g->piece[1].on || g->piece[2].on; g->bald = !g->her && on; if (g->her || on) to[11] = 0; } else g->bald = false; // without hair the game leaves out its pack, and what is worn comes with that
    if (!memcmp(was, to, 87)) return false; static volatile LONG said; if (InterlockedIncrement(&said) <= 6) { std::string a, b; for (int i = 0; i < 17; i++) { char t[8]; snprintf(t, sizeof t, " %02x", was[7 + i]); a += t; snprintf(t, sizeof t, " %02x", to[7 + i]); b += t; } put("gear: the avatar's face%s,%s ->%s%s", was[0] == 3 ? "" : ", for the editor", a.c_str(), b.c_str(), g->looks >> 17 & 1 ? ", with other sliders" : ""); } return true;
}
// The editor itself. It has the choices at +0x448, four bytes each, and the 60 sliders at +0x48c. They come from the save when it opens (h_open) and go
// back there when the new face is taken (h_done): for her they come from Cipher, and the save keeps his. The menus only know his haircuts, and ask what
// is on a page (h_rows), which picture a choice has (h_choice), how many there are (h_count) and what each one stands for (h_values).
static bool s_ed_ok_(); static bool hers() { const Gear *g = s_now; return g_edit_her && g && g->edit; }
// For him it opens with the face that he has on now, which can be another one than in the save, or have changes on it. One of the finished faces, or one
// that was made here from it, stays in Cipher when it is done, so that his own in the save is never lost. Changes on his own go into the save with it.
static Gear s_his; static std::mutex s_his_mtx; static volatile bool s_his_on;
void gear_edit_his(bool on)
{
    s_his_on = false; if (!on || !s_ed_ok_()) return; std::lock_guard<std::mutex> lk(s_his_mtx); Gear &o = s_his; o.look[0] = 0; o.looks = 0; o.slid = 0; o.her = o.edit = false; o.man = g_set.man_face; memcpy(o.picks, g_set.avatar_pick[0], sizeof o.picks); o.moved = g_set.avatar_slide[0]; memcpy(o.own, g_set.man_own.b, sizeof o.own); fill_look(o); s_his_on = o.looks || o.slid;
}
typedef void (*EditFn)(uint8_t *); static EditFn o_open, o_done; static uint8_t *s_ed_exe; static HerOwn s_made; static volatile LONG s_made_new; static std::mutex s_made_mtx;
// The page that it starts with (h_menu) can change to the other body, which loads the editor again. What was made until then is a draft: it is there when
// that body comes back, and it only counts once the avatar is used.
static volatile LONG s_flip; static volatile bool s_sortie; bool gear_sortie() { return s_sortie; } static volatile DWORD s_flipped; bool gear_flipped(int ms) { return s_flipped && (int)(GetTickCount() - s_flipped) < ms; } static volatile bool s_sortie_any; bool gear_sortie_any() { return s_sortie_any; } bool gear_worn() { return g_set.customize && !g_set.no_gear; } void gear_flip() { if (s_sortie) InterlockedExchange(&s_flip, 1); }
struct Draft { bool there; uint8_t b[77]; }; static Draft s_draft[2], s_opened; static uint8_t *s_edits; static volatile LONG s_other, s_swap; static int s_body_was = -1; static bool s_kept; static HerOwn s_made_too; static volatile LONG s_made_too_new, s_voice_new = -9, s_pitch_new = -9;
static void values(const uint8_t *e, uint8_t *b) { for (int i = 0; i < 17; i++) b[i] = e[0x448 + i * 4]; memcpy(b + 17, e + 0x48c, 60); }
static void from_values(HerOwn &o, const uint8_t *b, bool her) { memcpy(o.b, b, 17); for (int i = 0; i < 60; i++) o.b[17 + i] = b[17 + (her ? HER_ORDER[i] : i)]; o.there = true; }
enum { I_VOICE = 0x40, I_PITCH, I_PIECE, I_COLOUR, I_SECOND, I_MOVE, I_SLOT = 0x58, I_ITEM = 0x60, I_LAST = I_ITEM + 63 }; // what a row of the menu is about, after the game's own
// The voice that was picked in it, -2 for none, 0 to 7, or -1 for Snake's, which he can have. The provider of the menu says and sets where a row stands
static int s_voiced[2] = { -2, -2 }, s_pitched[2] = { -9, -9 }; static int pitch_of(bool her) { return s_pitched[her] != -9 ? s_pitched[her] : g_set.voice_pitch; } static int voice_of(bool her) { const int v = s_voiced[her] != -2 ? s_voiced[her] : g_set.avatar_voice; return her ? v < 4 ? 4 : v : v > 3 ? -1 : v; }
static void say_line(bool her) { static int line; radio_read(); if (!radio_ready()) return; line = (line + 7) % 32; const int v = voice_of(her); voice_tune(v < 0 ? 0 : pitch_of(her)); world_radio(radio_event_of(v < 0 ? 8 : v, line, false)); }
// The pages for everything but the face. What can be picked is made on the thread that picks (gear_poll), and the menu, which is on the game's, only
// sees a copy and asks. All of it shows on the avatar at once. If the editor is left without using the avatar, everything is as it was before.
enum { W_PIECE, W_COLOUR, W_SECOND, W_NONE, W_BODY, W_VOICE, W_WEAR, W_SAVE, W_GESTURE, W_ITEM, W_NAME, W_FREE, W_SETTLE }; struct Ask { int slot, what, i; };
static std::mutex s_wear_mtx; struct Wear { std::vector<std::string> id[GEAR_SLOTS], name[GEAR_SLOTS], colour[GEAR_SLOTS][2], move, move_name; std::vector<int> many[GEAR_SLOTS]; int at[GEAR_SLOTS] = {}, shade[GEAR_SLOTS][2] = {}, own[GEAR_SLOTS][2] = { { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 } }, wheel[8] = {}, middle = 0; std::string label[4]; bool used[4] = {}, wheel_on = false, all = false; };
static Wear s_wear; static int s_slot = 3; static std::vector<Ask> s_wants; static volatile LONG s_worn, s_drawn, s_snap, s_back; /* how often something came on: the lines of the page follow */ static Settings s_was; static volatile bool s_was_own;
struct Item { std::string id, name; int many = 0; /* a bit for the first and the second colour, if there is a choice */ }; static std::vector<Item> s_items; static int s_item_on, s_item_shown, s_item_row; static DWORD s_item_since; static volatile LONG s_polls; // the pieces for one place, as the page shows them: what is equipped, and what is tried on
static const char *keep_text(const std::string &t) { static std::mutex m; static std::set<std::string> all; std::lock_guard<std::mutex> lk(m); return all.insert(t).first->c_str(); } // the game shows a text from where it was given, so it has to stay there
static void wear_back() // everything about the avatar as it was when the editor opened
{
    g_set.no_gear = s_was.no_gear; g_set.woman = s_was.woman; g_set.man_face = s_was.man_face; g_set.her_face = s_was.her_face; g_set.her_hair = s_was.her_hair; g_set.man_own = s_was.man_own; g_set.her_own = s_was.her_own; memcpy(g_set.avatar_pick, s_was.avatar_pick, sizeof g_set.avatar_pick); for (int b = 0; b < 2; b++) g_set.avatar_slide[b] = s_was.avatar_slide[b];
    g_set.avatar_voice = s_was.avatar_voice; g_set.radio_voice = s_was.radio_voice; g_set.voice_pitch = s_was.voice_pitch; for (int k = 0; k < GEAR_SLOTS; k++) g_set.gear[k] = s_was.gear[k]; for (int c = 0; c < 2; c++) g_set.gear_colour[c] = s_was.gear_colour[c]; for (int i = 0; i < 8; i++) g_set.wheel[i] = s_was.wheel[i]; g_set.gestures = s_was.gestures; for (int b = 0; b < 2; b++) g_set.fit[b] = s_was.fit[b]; settings_save(); put("editor: left without using the avatar, everything is as it was");
}
static std::mutex s_name_mtx; static std::string s_named;
// The name that was typed in the prologue. The game keeps it with the birthday, in what it saves about the person who plays, 64 bytes of it. Its page there
// writes it to the same place. A flag next to it says that this has to be saved, which the game does with the avatar, or the next time that it saves
static uint8_t *own_name_at()
{
    const uint8_t *e = s_ed_exe; if (!e || IsBadReadPtr(e + 0x1652c09, 7) || memcmp(e + 0x1652c09, "\x48\x8d\x8b\xec\x01\0\0", 7) || IsBadReadPtr(e + 0xbff050, 5) || memcmp(e + 0xbff050, "\x48\x83\xec\x28\xe8", 5)) return nullptr;
    auto at = [](const uint8_t *p, int o) { uint8_t *v = nullptr; if (p && !IsBadReadPtr(p + o, 8)) memcpy(&v, p + o, 8); return v; }; uint8_t *v = at(at(((const uint8_t *(*)())(e + 0xbff050))(), 0x98), 0x10); return v && !IsBadWritePtr(v + 0x1ec, 0x51f - 0x1ec + 1) ? v : nullptr;
}
static std::string own_name() { const uint8_t *v = own_name_at(); return v ? std::string((const char *)v + 0x1ec, strnlen((const char *)v + 0x1ec, 63)) : ""; }
static void own_name_set(std::string t)
{
    uint8_t *v = own_name_at(); if (!v || t.empty()) { put("%seditor: the name stays", v ? "" : "! "); return; } if (t.size() > 63) { size_t n = 63; while (n && (t[n] & 0xc0) == 0x80) n--; t.resize(n); } // whole letters
    memset(v + 0x1ec, 0, 64); memcpy(v + 0x1ec, t.data(), t.size()); v[0x51f] = 1; put("editor: the name is changed, %u bytes", (unsigned)t.size());
}
void gear_tidy() // a colour belongs to what is worn now. Something else comes in its own, and only presets remember one
{
    for (auto &m : g_set.gear_colour) for (auto i = m.begin(); i != m.end();) { bool on = false; for (auto &g : g_set.gear) on |= g == i->first; if (on) ++i; else i = m.erase(i); }
}
static bool wear_settle() // what doesn't go with the rest isn't worn, so it isn't picked either. With the bypass everything goes with everything
{
    const std::string &out = g_set.gear[3]; std::string gone; auto off = [&](int k) { for (auto &g : gear_list(k)) if (g_set.gear[k] == g.id) gone += std::string(gone.empty() ? "" : ", ") + g.name; g_set.gear[k].clear(); };
    if (!fits(2, g_set.gear[2], out)) off(2); if (!fits(0, g_set.gear[0], out, g_set.gear[2])) off(0); if (!eyes_fit(g_set.gear[1], g_set.gear[0])) off(1); if (!gone.empty()) put("editor: doesn't go with the rest and is taken off: %s", gone.c_str()); return !gone.empty();
}
static void wear_poll()
{
    if (InterlockedExchange(&s_snap, 0)) { s_was = g_set; s_was_own = !g_set.woman && !g_set.man_face; { std::lock_guard<std::mutex> lk(s_wear_mtx); s_wants.clear(); } if (g_dress) { wear_settle(); gear_tidy(); settings_save(); InterlockedIncrement(&s_worn); } } if (InterlockedExchange(&s_back, 0)) wear_back();
    if (!g_dress) return; std::vector<Ask> l; { std::lock_guard<std::mutex> lk(s_wear_mtx); l.swap(s_wants); } bool save = false;
    for (auto &a : l) { save = true; switch (a.what) {
        case W_NONE: for (int k = 0; k < GEAR_SLOTS; k++) g_set.gear[k].clear(); if (g_set.woman) g_set.gear[3] = "inb_m03"; gear_tidy(); break;
        case W_BODY: if (g_set.woman != (a.i != 0)) set_body(a.i != 0); break;
        case W_VOICE: if (g_voice_ok) { g_set.avatar_voice = a.i; if (a.i >= 0) g_set.radio_voice = a.i; } g_set.voice_pitch = a.slot; break;
        case W_WEAR: g_set.no_gear = false; preset_wear(a.i & 3); put("editor: preset %d for %s is put on", (a.i & 3) + 1, g_set.woman ? "her" : "him"); if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; wear_settle(); gear_tidy(); break;
        case W_SETTLE: wear_settle(); gear_tidy(); break;
        case W_FREE: g_set.free_gear = a.i != 0; g_set.free_told = true; put("editor: bypass limitations is %s", a.i ? "on" : "off"); wear_settle(); break;
        case W_NAME: { std::lock_guard<std::mutex> lk(s_name_mtx); if (a.i == 4) { own_name_set(s_named); break; } g_set.preset[a.slot & 1][a.i & 3].label = s_named; put("editor: preset %d for %s is called %s", (a.i & 3) + 1, a.slot & 1 ? "her" : "him", s_named.empty() ? "nothing" : s_named.c_str()); break; }
        case W_SAVE: preset_take(a.i & 3); put("editor: saved as preset %d for %s", (a.i & 3) + 1, g_set.woman ? "her" : "him"); break;
        case W_ITEM: { std::lock_guard<std::mutex> lk(s_wear_mtx); if (a.slot >= 0 && a.slot < GEAR_SLOTS && a.i >= 0 && a.i < (int)s_items.size()) g_set.gear[a.slot] = s_items[a.i].id, g_set.no_gear = false; break; }
        case W_GESTURE: if (a.slot == 8) g_set.gestures = a.i != 0; else { std::lock_guard<std::mutex> lk(s_wear_mtx); if (a.i >= 0 && a.i < (int)s_wear.move.size()) (a.slot == 9 ? g_set.neutral : g_set.wheel[a.slot & 7]) = s_wear.move[a.i]; } break;
        default: { std::string id; { std::lock_guard<std::mutex> lk(s_wear_mtx); if (a.slot < 0 || a.slot >= GEAR_SLOTS || a.i < 0) continue; const auto &v = a.what ? s_wear.colour[a.slot][a.what - 1] : s_wear.id[a.slot]; if (a.i >= (int)v.size()) continue; id = v[a.i]; }
            if (!a.what) g_set.no_gear = false, g_set.gear[a.slot] = id, gear_tidy(); else for (auto &g : gear_list(a.slot)) if (g_set.gear[a.slot] == g.id) { const char *own = a.what == W_SECOND ? g.second : g.colour; if (own && id == own) g_set.gear_colour[a.what - 1].erase(g.id); else g_set.gear_colour[a.what - 1][g.id] = id; } } } }
    if (save) { if (g_set.woman && g_set.gear[3].empty()) g_set.gear[3] = "inb_m03"; settings_save(); } Wear w; for (int k = 0; k < GEAR_SLOTS; k++) {
        if (!(k == 3 && g_set.woman)) { w.id[k].push_back(""); w.name[k].push_back("None"); w.many[k].push_back(0); }
        for (auto &g : gear_list(k)) { const bool on = g_set.gear[k] == g.id; if (!on && k != 3 && !gear_fits(k, g.id)) continue; if (on) { w.at[k] = (int)w.id[k].size(); for (int c = 0; c < 2; c++) { const char *now = nullptr; for (auto x : gear_colours(g, c, &now)) { if (now && !strcmp(x, now)) w.shade[k][c] = (int)w.colour[k][c].size(); if (const char *own = c ? g.second : g.colour; own && !strcmp(x, own)) w.own[k][c] = (int)w.colour[k][c].size(); w.colour[k][c].push_back(x); } } } w.id[k].push_back(g.id); w.name[k].push_back(g.name); { static std::map<std::string, int> had; const std::string key = std::string(g.id) + (g_set.woman ? "f" : "m") + (g_set.free_gear ? "1" : "0"); auto f = had.find(key); if (f == had.end()) f = had.emplace(key, (options(g, 0).size() > 1 ? 1 : 0) | (options(g, 1).size() > 1 ? 2 : 0)).first; w.many[k].push_back(f->second); } }
    }
    w.move.push_back("-"); w.move_name.push_back("None"); for (int i = 0; i < gesture_count(); i++) if (gesture_there(i)) { w.move.push_back(gesture_id(i)); w.move_name.push_back(gesture_name(i)); } for (int i = 0; i < 8; i++) for (size_t k = 0; k < w.move.size(); k++) if (w.move[k] == g_set.wheel[i]) w.wheel[i] = (int)k; for (size_t k = 0; k < w.move.size(); k++) if (w.move[k] == g_set.neutral) w.middle = (int)k; w.wheel_on = g_set.gestures;
    for (int i = 0; i < 4; i++) w.used[i] = g_set.preset[g_set.woman][i].used, w.label[i] = g_set.preset[g_set.woman][i].label; w.all = true; std::lock_guard<std::mutex> lk(s_wear_mtx); if (!s_wants.empty()) return;
    const Wear &o = s_wear; bool same = o.all && !memcmp(o.used, w.used, sizeof w.used) && !memcmp(o.wheel, w.wheel, sizeof w.wheel) && o.middle == w.middle && o.wheel_on == w.wheel_on && o.move == w.move && !memcmp(o.at, w.at, sizeof w.at) && !memcmp(o.shade, w.shade, sizeof w.shade); for (int k = 0; k < GEAR_SLOTS && same; k++) same = o.id[k] == w.id[k] && o.colour[k][0].size() == w.colour[k][0].size() && o.colour[k][1].size() == w.colour[k][1].size(); s_wear = w; if (!same || save) InterlockedIncrement(&s_worn); InterlockedIncrement(&s_polls);
}
static void wear_want(int what, int slot, int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); for (auto &a : s_wants) if (a.slot == slot && a.what == what && what != W_SAVE) { a.i = i; return; } s_wants.push_back({ slot, what, i }); }
static void items_take(int slot) { std::lock_guard<std::mutex> lk(s_wear_mtx); s_items.clear(); for (size_t i = 0; i < s_wear.id[slot].size() && i < 64; i++) s_items.push_back({ s_wear.id[slot][i], s_wear.name[slot][i], i < s_wear.many[slot].size() ? s_wear.many[slot][i] : 0 }); s_item_on = s_item_shown = std::min(s_wear.at[slot], std::max(0, (int)s_items.size() - 1)); s_item_row = -1; }
static Item item(int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); return i >= 0 && i < (int)s_items.size() ? s_items[i] : Item(); }
static bool wears(int slot, const std::string &id) { std::lock_guard<std::mutex> lk(s_wear_mtx); const int i = s_wear.at[slot]; return s_wants.empty() && s_wear.all && i < (int)s_wear.id[slot].size() && s_wear.id[slot][i] == id; }
static uint64_t picture_of(const std::string &id, bool her) { uint64_t p = 0; uint32_t c = 0; if (id.empty() || (her && swatch_tile("f:" + id, &p, &c) && p)) return p; return swatch_tile(id, &p, &c) ? p : 0; }
static bool is_gear(uint32_t id) { return id >= I_PIECE && id <= I_SECOND; } static bool is_move(uint32_t id) { return id >= I_MOVE && id <= I_MOVE + 8; } // the last one: whether there is a wheel
static int wear_colours() { std::lock_guard<std::mutex> lk(s_wear_mtx); return (s_wear.colour[s_slot][0].size() > 1 ? 1 : 0) | (s_wear.colour[s_slot][1].size() > 1 ? 2 : 0); }
static std::string wear_shade(uint32_t id, int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); const auto &v = s_wear.colour[s_slot][id - I_COLOUR]; return i >= 0 && i < (int)v.size() ? v[i] : ""; }
static int wear_own(uint32_t id) { std::lock_guard<std::mutex> lk(s_wear_mtx); return s_wear.own[s_slot][id - I_COLOUR]; } // the color that it comes with
static uint32_t wear_count(uint32_t id) { std::lock_guard<std::mutex> lk(s_wear_mtx); const size_t n = is_move(id) ? id == I_MOVE + 8 ? 2 : s_wear.move.size() : id == I_PIECE ? s_wear.id[s_slot].size() : s_wear.colour[s_slot][id - I_COLOUR].size(); return n ? (uint32_t)n : 1; }
static int wear_at(uint32_t id) { std::lock_guard<std::mutex> lk(s_wear_mtx); return is_move(id) ? id == I_MOVE + 8 ? s_wear.wheel_on : s_wear.wheel[id - I_MOVE] : id == I_PIECE ? s_wear.at[s_slot] : s_wear.shade[s_slot][id - I_COLOUR]; }
static void wear_ask(uint32_t id, int i)
{
    { std::lock_guard<std::mutex> lk(s_wear_mtx); if (is_move(id)) { if (id == I_MOVE + 8) s_wear.wheel_on = i != 0; else s_wear.wheel[id - I_MOVE] = i; } else (id == I_PIECE ? s_wear.at[s_slot] : s_wear.shade[s_slot][id - I_COLOUR]) = i; }
    if (is_move(id)) wear_want(W_GESTURE, id - I_MOVE, i); else wear_want(id - I_PIECE, s_slot, i);
}
static std::string wear_text(uint32_t id, int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); if (id == I_MOVE + 8) return i ? "On" : "Off"; const auto &v = is_move(id) ? s_wear.move_name : s_wear.name[s_slot]; return i >= 0 && i < (int)v.size() ? v[i] : ""; }
static std::string wear_id(int slot) { std::lock_guard<std::mutex> lk(s_wear_mtx); const int i = s_wear.at[slot]; return s_wear.all && i >= 0 && i < (int)s_wear.id[slot].size() ? s_wear.id[slot][i] : ""; }
static std::string wear_now(int slot) { std::lock_guard<std::mutex> lk(s_wear_mtx); const int i = s_wear.at[slot]; return s_wear.all && i >= 0 && i < (int)s_wear.name[slot].size() ? s_wear.name[slot][i] : ""; }
static std::string wear_label(int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); return s_wear.label[i & 3]; } static bool wear_used(int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); return s_wear.used[i & 3]; } static int wear_move(int row) { std::string id; { std::lock_guard<std::mutex> lk(s_wear_mtx); if (row < 0 || row > 7) return -1; const int i = s_wear.wheel[row]; if (i > 0 && i < (int)s_wear.move.size()) id = s_wear.move[i]; } return id.empty() ? -1 : gesture_find(id); }
typedef void (*SetFn)(void *, uint32_t, uint32_t, uint32_t); typedef void *(*GetFn)(void *, uint8_t *, uint32_t, uint32_t); typedef int (*IndexFn)(void *, uint32_t, uint32_t, uint8_t *); static SetFn o_set; static GetFn o_get; static IndexFn o_index;
static volatile bool s_she; static bool she() { return g_dress ? s_she : hers(); } // the body on the page
static void h_set(void *m, uint32_t id, uint32_t page, uint32_t i) { if (id >= I_SLOT && id <= I_LAST) return; if (is_gear(id) || is_move(id)) return wear_ask(id, (int)i); const bool her = she(); if (id == I_VOICE) s_voiced[her] = (int)i + (her ? 4 : -1); else if (id == I_PITCH) s_pitched[her] = (int)i - 4; else o_set(m, id, page, i); }
static void *h_get(void *m, uint8_t *to, uint32_t id, uint32_t page) { if (id < I_VOICE || id > I_LAST) return o_get(m, to, id, page); const bool her = she(); const uint32_t v = id >= I_SLOT ? 0 : id >= I_PIECE ? wear_at(id) : id == I_PITCH ? pitch_of(her) + 4 : voice_of(her) - (her ? 4 : -1); to[0] = 5; memcpy(to + 8, &v, 4); return to; }
static int h_index(void *m, uint32_t id, uint32_t page, uint8_t *v) { if (id < I_VOICE || id > I_LAST) return o_index(m, id, page, v); int i; memcpy(&i, v + 8, 4); return i; }
static void h_open_as(uint8_t *e); static void h_open(uint8_t *e)
{
    if (g_dress) { o_open(e); s_edits = e; return; } h_open_as(e); s_edits = e; const bool her = hers(); if (!her && !g_edit) return; std::lock_guard<std::mutex> lk(s_made_mtx); values(e, s_opened.b); s_opened.there = true;
    if (const Draft &d = s_draft[her]; d.there) { for (int i = 0; i < 17; i++) { const uint32_t v = d.b[i]; memcpy(e + 0x448 + i * 4, &v, 4); } memcpy(e + 0x48c, d.b + 17, 60); put("editor: with what was changed on %s before", her ? "her" : "him"); }
}
static void h_open_as(uint8_t *e)
{
    o_open(e); if (s_his_on && g_edit) {
        std::lock_guard<std::mutex> lk(s_his_mtx); const Gear &h = s_his; for (int i = 0; i < 17; i++) if (h.looks >> i & 1) { const uint32_t v = h.look[i]; memcpy(e + 0x448 + i * 4, &v, 4); } for (int i = 0; i < 60; i++) if (h.looks >> 17 & 1 || h.slid >> i & 1) e[0x48c + i] = h.slide[i]; put("editor: opens with his face %d", h.man); return; }
    if (!hers()) return; const Gear *g = s_now; for (int i = 0; i < 17; i++) { const uint32_t v = i == 4 ? g->flags & BALD ? 255u : (uint32_t)g->cut : g->look[i]; memcpy(e + 0x448 + i * 4, &v, 4); }
    for (int i = 0; i < 60; i++) e[0x48c + i] = (uint8_t)g->shaped[i]; put("editor: opens with her face %d (head %d, skin %d, haircut %d)", g->face + 1, g->look[1], g->look[2], g->cut + 1);
}
static volatile bool s_his_new; static volatile LONG s_into_save; static void h_done(uint8_t *e)
{
    if (g_dress) { // the avatar is used. A face that was made for his own one goes into the save, as with the game's own editor
        std::lock_guard<std::mutex> lk(s_made_mtx); s_kept = true; if (!s_was_own || !s_his_new || g_set.woman || g_set.man_face != HER_FACES + 1 || !g_set.man_own.there || g_set.avatar_pick[0][0] != -1) { put("editor: the avatar is used"); return; }
        const uint8_t *b = g_set.man_own.b; for (int i = 0; i < 17; i++) { const uint32_t v = b[i]; memcpy(e + 0x448 + i * 4, &v, 4); } memcpy(e + 0x48c, b + 17, 60); o_done(e); InterlockedExchange(&s_into_save, 1); put("editor: the avatar is used, his new face is in the save"); return; }
    const bool her = hers(), him = !her && s_his_on && g_edit; if (g_edit || her) { std::lock_guard<std::mutex> lk(s_made_mtx); s_kept = true; if (s_pitched[her] != -9) InterlockedExchange(&s_pitch_new, s_pitched[her]); if (s_voiced[her] != -2 || s_body_was >= 0) InterlockedExchange(&s_voice_new, voice_of(her)); // with another body, one that suits it
        if (const Draft &d = s_draft[!her]; d.there) { from_values(s_made_too, d.b, !her); InterlockedExchange(&s_made_too_new, her ? 2 : 1); } } if (!her && !him) return o_done(e); if (him && !s_his.man) { o_done(e); InterlockedExchange(&s_made_new, 3); put("editor: his new face is in the save"); return; } uint8_t *p = ((uint8_t *(*)())(s_ed_exe + 0x9aa930))(); uint8_t his[78]; memcpy(his, p + 0x18e, 78); o_done(e); memcpy(p + 0x18e, his, 78); // the last one: that it has changed
    { std::lock_guard<std::mutex> lk(s_made_mtx); uint8_t b[77]; values(e, b); from_values(s_made, b, her); } InterlockedExchange(&s_made_new, her ? 1 : 2); put("editor: %s new face is taken, his own is as it was in the save", her ? "her" : "his");
}
static bool taking() { return s_made_new || s_made_too_new || s_into_save; }
static void editor_take() // the face from the editor is a choice of its own, with nothing changed on it
{
    if (InterlockedExchange(&s_into_save, 0)) { g_set.man_face = 0; g_set.avatar_slide[0] = {}; for (int &p : g_set.avatar_pick[0]) p = -1; settings_save(); }
    for (int k = 0; k < 2; k++) {
        const LONG what = InterlockedExchange(k ? &s_made_new : &s_made_too_new, 0); if (!what) continue; const bool b = what == 1; if (what < 3) { std::lock_guard<std::mutex> lk(s_made_mtx); (b ? g_set.her_own : g_set.man_own) = k ? s_made : s_made_too; }
        if (b) g_set.her_face = HER_FACES, g_set.her_hair = 0; else if (what == 2) g_set.man_face = HER_FACES + 1; g_set.avatar_slide[b] = {}; for (int &p : g_set.avatar_pick[b]) p = -1; settings_save();
    }
    static_assert(sizeof s_voiced == 8, ""); if (const LONG v = InterlockedExchange(&s_pitch_new, -9); v != -9) { g_set.voice_pitch = v; settings_save(); } if (const LONG v = InterlockedExchange(&s_voice_new, -9); v != -9 && g_voice_ok) { g_set.avatar_voice = v; if (v >= 0) g_set.radio_voice = v; settings_save(); }
    if (InterlockedExchange(&s_flip, 0)) { const bool on = !gear_worn(); g_set.no_gear = !on; if (on) g_set.customize = true; s_flipped = GetTickCount() | 1; settings_save(); put("sortie: Metal Gear Online's gear is %s", on ? "on" : "off"); }
    if (const LONG to = InterlockedExchange(&s_swap, 0)) { if (g_set.woman != (to == 2)) { set_body(to == 2); settings_save(); } } // on this thread, like everything that is picked
}
static uint32_t h_slider(uint32_t i, uint32_t, uint32_t) { return i < 60 && hers() ? HER_ORDER[i] : i; }
typedef void *(*FileFn)(uint64_t *, uint32_t, uint32_t); static FileFn o_cut; static void *h_cut(uint64_t *to, uint32_t kind, uint32_t cut) { if (cut != 3 || !hers()) return o_cut(to, kind, cut); *to = s_fourth; return to; }
static uint32_t h_which(uint32_t cut, uint32_t, uint32_t) { return cut == 255 || cut < (hers() ? 4u : 3u) ? cut : 0; } // the haircut that the textures are for
struct Row { uint64_t text; uint32_t of, kind; uint64_t id; }; struct Rows { uint64_t text[5]; uint32_t n, x; Row row[20]; }; struct LongRows { uint64_t text[5]; uint32_t n, x; Row row[64]; }; static Rows *s_rows[10], s_her_rows; static LongRows s_item_rows;
static Rows s_start, s_voices, s_gear, s_piece, s_moves_page, s_presets; enum { START = 10, VOICES, GEAR, PIECE, P_MOVES, PRESETS, ITEMS, /* the pages that Cipher adds */ R_FACE = 0, R_VOICE, R_GEAR, R_MOVES, R_PRESETS, R_USE, R_ROWS, G_NONE = 4, G_ROWS, V_TYPE = 0, V_PITCH, V_ROWS };
static Rows *h_rows(int page) { if (page == START) return &s_start; if (page == VOICES) return &s_voices; if (page == GEAR) return &s_gear; if (page == PIECE) return &s_piece; if (page == P_MOVES) return &s_moves_page; if (page == PRESETS) return &s_presets; if (page == ITEMS) return (Rows *)&s_item_rows; Rows *r = page >= 0 && page < 10 ? s_rows[page] : nullptr; if (r != s_rows[0] || !r || !hers()) return r; return &s_her_rows; }
struct Choice { uint8_t kind; uint64_t v; }; typedef Choice *(*ChoiceFn)(void *, Choice *, uint32_t, uint32_t, uint32_t); static ChoiceFn o_choice;
static Choice *h_choice(void *m, Choice *to, uint32_t id, uint32_t page, uint32_t i)
{
    if (id >= I_SLOT && id <= I_LAST) { to->kind = 3; to->v = picture_of(id >= I_ITEM ? item((int)id - I_ITEM).id : wear_id((int)(id - I_SLOT) & 3), she()); if (!to->v) to->v = swatch_any(); return to; }
    if (id == I_COLOUR || id == I_SECOND) { uint64_t p = 0; uint32_t c = 0xff808080; swatch_tile(wear_shade(id, (int)i), &p, &c); to->kind = 2; to->v = c; return to; } if (id >= I_VOICE) { to->kind = 0; to->v = id == I_PITCH ? (uint32_t)((int)i - 4) : 0; return to; } if (hers()) { const uint64_t *l = nullptr; uint32_t n = 0; switch (id) { case 1: l = HER_TYPE; n = 8; break; case 2: l = HER_LINES; n = 8; break; case 4: l = HER_CUTS; n = 5; break; case 12: l = HER_BROWS; n = 11; break; case 0x12: if (page == 9) l = HER_BASIC, n = 28; break; case 0x13: l = HER_FEATURE; n = 31; }
        if (l) { to->kind = i < n ? 3 : 0; to->v = i < n ? l[i] : 0; return to; } if (id == 9 && i == 2) { to->kind = 2; to->v = 0xff2d3332; return to; } }
    return o_choice(m, to, id, page, i);
}
typedef uint32_t (*CountFn)(void *, uint32_t, uint32_t); static CountFn o_count; static uint32_t h_count(void *m, uint32_t id, uint32_t page) { return id >= I_SLOT && id <= I_LAST ? 1 : is_gear(id) || is_move(id) ? wear_count(id) : id == I_PITCH ? 9 : id == I_VOICE ? she() ? 4 : 5 : id == 4 && hers() ? 5 : o_count(m, id, page); }
typedef void (*ValuesFn)(uint8_t, const uint8_t **, uint32_t *); static ValuesFn o_values; static void h_values(uint8_t id, const uint8_t **to, uint32_t *n) { static const uint8_t CUT[5] = { 0, 1, 2, 3, 255 }; if (id == 4 && hers()) { *to = CUT; *n = 5; } else o_values(id, to, n); }
typedef void *(*UsualFn)(void *, uint8_t *, void *, void *); static UsualFn o_usual;
static void *h_usual(void *m, uint8_t *to, void *a, void *b) // where it starts over from
{
    static const uint8_t HER[77] = { 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 255, 0, 6, 0, 0, 0, 255, 4, 5, 1, 5, 4, 0, 5, 5, 3, 3, 5, 2, 5, 4, 7, 2, 5, 5, 3, 5, 5, 5, 5, 2, 5, 5, 5, 5, 5, 5, 5, 3, 1, 5, 5, 5, 5, 5, 5, 6, 5, 2, 5, 5, 5, 7, 5, 9, 8, 5, 10, 5, 10, 5, 6, 2, 5, 5, 5, 5 };
    if (!hers()) return o_usual(m, to, a, b); memcpy(to, HER, 77); return to;
}
static void poke(uint8_t *at, const void *with, size_t n) { DWORD was; if (VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &was)) { memcpy(at, with, n); VirtualProtect(at, n, was, &was); FlushInstructionCache(GetCurrentProcess(), at, n); } }
// The page that the editor starts with in the helicopter: a list like the game's own, next to the live avatar, with everything about him or her. From
// there it goes to the face, and OK or Back there comes back to it. The prologue has the game's own order. The menu's object is `m`, and its base is
// 0x20 before that: +0x70 which step it is in (5 the face with its points, 6 a list, 11 a question, 12 "Use this avatar?", 13 out, 2 on the way to
// +0x74), +0x78 where from, +0x84 1 in the prologue and 2 without a face yet, +0x7c0 the page, +0x44c and +0x450 the row.
typedef void (*MenuFn)(uint8_t *), (*RowFn)(uint8_t *, uint8_t), (*HeadFn)(uint8_t *, uint64_t *, uint64_t *); static MenuFn o_menu; static RowFn o_row; static HeadFn o_head; static volatile bool s_start_on; static DWORD s_other_at;
static int32_t &n32(uint8_t *m, uint32_t at) { return *(int32_t *)(m + at); } static uint64_t &n64(uint8_t *m, uint32_t at) { return *(uint64_t *)(m + at); }
template <class R, class... A> static R ask(uint64_t o, uint32_t slot, A... a) { return ((R (*)(uint64_t, A...))(*(uint64_t *)(*(uint64_t *)o + slot)))(o, a...); }
static void base_call(uint8_t *m, uint32_t f) { ((void (*)(uint8_t *))(s_ed_exe + f))(m - 0x20); }
static bool on_list(uint8_t *m, uint64_t what) { return (uint8_t)ask<uint64_t>(n64(m, 0x10), 0x1f8, n64(m, 0x50), what); }
static void on_page(uint8_t *m, int page, int row) { n32(m, 0x7c0) = page; n32(m, 0x44c) = row > 4 ? row - 4 : 0; n32(m, 0x450) = row > 4 ? 4 : row; n32(m, 0x454) = 0; }
static void go(uint8_t *m, int to) { n32(m, 0x78) = n32(m, 0x70); n32(m, 0x74) = to; n32(m, 0x70) = 2; if (to == 6) on_page(m, START, 0); }
static bool s_list_on; static void list_shut(uint8_t *m) // the game's own list goes at once, as the pages of Metal Gear Online do. What the game does (162c380) shows it once more to let it fade, even if it wasn't there
{
    if (!s_list_on) return; s_list_on = false; const uint64_t ui = n64(m, 0x10); ask<uint64_t>(ui, 0x6a8, n64(m, 0x100)); ask<uint64_t>(ui, 0x680, n64(m, 0x108), (uint8_t)1);
}
static void menu_sound(uint8_t *m, uint32_t which) { const uint64_t at = ask<uint64_t>(n64(m, 0x20), 0x28); ask<uint64_t>(n64(m, 0x18), 0x308, at, which); }
// A face at random, the way the game sets one of its presets: a basic face, then another one for each part of it, and hair and colours
static Draft s_before; static volatile LONG s_press; static volatile int s_hint; static volatile DWORD s_hint_at; static void hint(int what) { s_hint = what; s_hint_at = GetTickCount(); }
int gear_edit_hint() { return GetTickCount() - s_hint_at < 150 ? s_hint : 0; } void gear_edit_press(int what) { InterlockedOr(&s_press, what); }
static void anew(uint8_t *e) { e[0x444] = e[0x445] = 1; }
static void random_face(uint8_t *m)
{
    void *p = (void *)n64(m, 0x7a0); if (!p || !s_edits) return; static uint32_t seed; if (!seed) seed = GetTickCount() | 1; auto roll = [&](uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; };
    auto pick = [&](uint32_t id, uint32_t page) { const uint32_t n = ((CountFn)(*(uint64_t **)p)[1])(p, id, page); if (n) ((SetFn)(*(uint64_t **)p)[3])(p, id, page, roll(n)); return n; };
    if (!s_before.there) { values(s_edits, s_before.b); s_before.there = true; } const uint32_t n = pick(0x12, 9); for (uint32_t part = 1; part <= 6; part++) if (roll(3)) pick(0x12, part);
    pick(4, 0); pick(9, 0); pick(12, 0); const uint32_t eyes = ((CountFn)(*(uint64_t **)p)[1])(p, 5, 0), c = eyes ? roll(eyes) : 0; if (eyes) for (uint32_t id : { 5u, 7u }) ((SetFn)(*(uint64_t **)p)[3])(p, id, 0, c); if (!hers()) { pick(10, 0); pick(11, 0); }
    anew(s_edits); static int said; if (said++ < 20) put("editor: a face at random, from %u", n);
}
static void random_undo()
{
    if (!s_edits || !s_before.there) return; for (int i = 0; i < 17; i++) { const uint32_t v = s_before.b[i]; memcpy(s_edits + 0x448 + i * 4, &v, 4); } memcpy(s_edits + 0x48c, s_before.b + 17, 60); anew(s_edits); s_before.there = false;
}
static std::string mgo_say(uint32_t id, const char *english); static int s_hint_row;
// A preset that is there is only replaced after the game's popup with YES and NO said so (world.cpp), and the same for what lets all gear go together, the first time. The menu below it doesn't move until then, nor until the button is let go
static volatile LONG s_asking, s_asked_yes; static int s_ask_row; /* -1: about the gear */ static DWORD s_ask_at; static std::string s_ask_text;
static void ask_start(int row, const std::string &t) { { std::lock_guard<std::mutex> lk(s_name_mtx); s_ask_text = t; s_ask_row = row; } s_asked_yes = 0; s_ask_at = GetTickCount(); InterlockedExchange(&s_asking, 1); }
std::string ask_popup() { std::lock_guard<std::mutex> lk(s_name_mtx); return s_asking == 1 ? s_ask_text : ""; }
void ask_answer(bool yes) { if (s_asking != 1) return; s_asked_yes = yes; s_ask_at = GetTickCount(); InterlockedExchange(&s_asking, 2); put("editor: %s to %s", yes ? "yes" : "no", s_ask_row < 0 ? "bypass limitations" : "replacing the preset"); }
static bool asking() { if (s_asking == 2 && GetTickCount() - s_ask_at > 250) { const bool yes = InterlockedExchange(&s_asked_yes, 0); if (s_ask_row < 0) wear_want(W_FREE, 0, yes); else if (yes) wear_want(W_SAVE, 0, s_ask_row); InterlockedExchange(&s_asking, 0); } return s_asking != 0; }
// Metal Gear Online names a character in the game's popup without buttons: "Enter character name." and below it what was typed so far, up to 24
// letters. This game has the same popup, and takes over another text while it shows (world.cpp)
volatile LONG g_typing; static std::wstring s_typed; static std::string s_name_title, s_name_word; static int s_name_row, s_name_body; static DWORD s_name_at;
static void name_start(int row) // 4: the name from the prologue
{
    if (g_typing || row < 0 || row > 4) return; const bool who = row == 4; const std::string was = who ? own_name() : wear_label(row), title = who ? mgo_say(0x5252d624, "Enter character name.") : "Enter preset name."; wchar_t b[64] = {}; const int n = MultiByteToWideChar(CP_UTF8, 0, was.c_str(), (int)was.size(), b, 63);
    { std::lock_guard<std::mutex> lk(s_name_mtx); s_typed.assign(b, n > 0 ? n : 0); s_name_title = title; s_name_row = row; s_name_body = she(); s_name_at = GetTickCount(); } InterlockedExchange(&g_typing, 1);
}
void name_char(wchar_t c, bool again)
{
    std::lock_guard<std::mutex> lk(s_name_mtx); if (g_typing != 1) return; const DWORD t = GetTickCount() - s_name_at; if ((c == 'r' || c == 'R') && (t < 150 || (again && s_typed.empty()))) return; // the key that opened it
    if (c == 8) { if (!s_typed.empty()) s_typed.pop_back(); return; } if (c < 32 || c == 127 || c == '<' || c == '>' || (c >= 0xd800 && c < 0xe000) || s_typed.size() >= 24) return; s_typed += c; // < and > are for pictures in the game's texts
}
void name_end(bool keep)
{
    { std::lock_guard<std::mutex> lk(s_name_mtx); if (g_typing != 1) return; while (!s_typed.empty() && s_typed.back() == ' ') s_typed.pop_back(); while (!s_typed.empty() && s_typed.front() == ' ') s_typed.erase(0, 1); if (keep) s_named = narrow(s_typed); s_name_at = GetTickCount(); InterlockedExchange(&g_typing, 2); } if (keep) wear_want(W_NAME, s_name_body, s_name_row);
}
void name_let_go(bool held) { if (g_typing == 2 && !held && GetTickCount() - s_name_at > 150) InterlockedExchange(&g_typing, 0); }
std::string name_popup() { std::lock_guard<std::mutex> lk(s_name_mtx); return g_typing != 1 ? "" : s_name_title + "\n" + narrow(s_typed) + (GetTickCount() / 500 & 1 ? "_" : " "); }
std::string name_word() { std::lock_guard<std::mutex> lk(s_name_mtx); return s_name_word; }
static volatile LONG s_show = -1;
void gear_sortie_poll() // every frame of the player. The game says which page is open with the texts that it shows: "SORTIE PREP > SELECT CHARACTER", and what one is to do
{
    static int n; if (++n % 6) return; bool there = false; uint64_t a = 0, b = 0, c = 0; auto at = [](const uint8_t *p, int o) { uint64_t v = 0; if (p && !IsBadReadPtr(p + o, 8)) memcpy(&v, p + o, 8); return v; };
    if (s_ed_exe && !g_edit_here && !memcmp(s_ed_exe + 0xbff050, "\x48\x83\xec\x28\xe8", 5)) { const uint8_t *all = ((const uint8_t *(*)())(s_ed_exe + 0xbff050))(), *line = (const uint8_t *)at((const uint8_t *)at((const uint8_t *)at(all, 0x98), 0x40), 0x28); if (line && at(line, 0) == (uint64_t)(s_ed_exe + 0x227c790)) { const uint64_t low = 0xffffffffffffull; a = at(line, 0x10) & low; b = at(line, 0x18) & low; c = at(line, 8) & low; there = a == 0x14c6958f9a00ull && b == 0xae802926174cull && (c == 0x649afefeccefull || c == 0x4dda7a509a3cull || c == 0x97a685ef70e4ull); } }
    static uint64_t was[2]; static int said; if (a == 0x14c6958f9a00ull && (was[0] != b || was[1] != c) && said < 30) { was[0] = b; was[1] = c; said++; put("sortie: page %012llx, %012llx", (unsigned long long)b, (unsigned long long)c); }
    s_sortie_any = a == 0x14c6958f9a00ull; s_sortie = there && look_is_avatar() && (gear_can_woman() || look_can_face());
}
static void preset_save(int row) { if (row < 0 || row > 3) return; if (wear_used(row)) { const std::string l = wear_label(row); ask_start(row, "This will replace " + (l.empty() ? "Preset " + std::to_string(row + 1) : "\"" + l + "\"") + ".\n" + mgo_say(0x76b47e9f, "Are you sure?")); } else wear_want(W_SAVE, 0, row); }
static void hints(uint8_t *m, int what) // as in Metal Gear Online: they are buttons of their own, and not in the lists
{
    if (what & 2048 && name_word().empty()) { std::string t = mgo_say(0xda4bcc38, "Rename"); if (const size_t at = t.rfind('>'); at != std::string::npos) t.erase(0, at + 1); while (!t.empty() && t[0] == ' ') t.erase(0, 1); std::lock_guard<std::mutex> lk(s_name_mtx); s_name_word = t.empty() ? "Rename" : t; }
    const LONG p = InterlockedExchange(&s_press, 0) & what; if (p & 2048) { name_start(n32(m, 0x7c0) == START ? 4 : s_hint_row); menu_sound(m, 9); } else if (p & 1) random_face(m), menu_sound(m, 9); else if (p & 2) random_undo(), menu_sound(m, 10); else if (p & 4) say_line(she()); else if (p & 8) { if (s_hint_row >= 0 && s_hint_row < 4) preset_save(s_hint_row), menu_sound(m, 9); } else if (p & 16) { const int g = wear_move(s_hint_row - 1); if (g >= 0) { if (g_dress && gesture_stands()) InterlockedExchange(&s_show, g); else world_gesture(g); } else menu_sound(m, 10); } hint(what & ~2 | (s_before.there ? what & 2 : 0));
}
static bool framed_top();
static void at_top(uint8_t *m, int to) // where one is, in the line at the top: the face is a step of its own now, and its parts come after it
{
    if (to == 6 && framed_top()) return; const int page = n32(m, 0x7c0); if (s_texts_in && to == 6 && (page == PIECE || page == ITEMS)) { ask<uint64_t>(n64(m, 0x28), 0x38, 0xd083109cf141ull, 0xb3d914b01420ull, (uint64_t)T_GEAR, (uint64_t)T_SLOT + s_slot, (uint64_t)T_NONE); return; } if (!s_texts_in || (to != 5 && to != 6 && !(to == 7 && page == 8)) || (to != 5 && (page < 0 || page > 8))) return; const Rows *r = h_rows(page); const uint64_t part = to == 5 || !r ? (uint64_t)T_NONE : r->text[3];
    ask<uint64_t>(n64(m, 0x28), 0x38, 0xd083109cf141ull, 0xb3d914b01420ull, (uint64_t)T_FACE, part, (uint64_t)T_NONE);
}
static void h_menu_in(uint8_t *m); static void h_menu(uint8_t *m) { const int step = n32(m, 0x70), to = n32(m, 0x74); { static DWORD last; static int said; const DWORD now = GetTickCount(); if (g_dress && s_start_on && last && now - last > 400 && now - last < 20000 && said++ < 40) put("editor: the menu stood still for %lu ms, in step %d on page %d", now - last, step, n32(m, 0x7c0)); last = now; } h_menu_in(m); if (step == 2 && n32(m, 0x70) == 3 && s_start_on) at_top(m, to); }
static volatile LONG s_to_dress, s_again; int gear_edit_to() { return s_to_dress; } // 1 to the clothes, 2 to the face
static const int WEAR_ORDER[4] = { 3, 0, 1, 2 }; // as in the Tweaks tab: the outfit first
static void leave_to(uint8_t *m, int to) { InterlockedExchange(&s_to_dress, to); n32(m, 0x428) &= ~2; n32(m, 0x218) &= ~2; hint(0); s_other_at = GetTickCount(); InterlockedExchange(&s_other, 1); put("editor: to the %s", to == 1 ? "clothes" : "face"); }
static bool leaving(uint8_t *m) // the editor closes to open again. True while it is on the way
{
    if (s_other == 2) { InterlockedExchange(&s_other, 0); base_call(m, 0x16299a0); m[0x8a] = 0; n32(m, 0x70) = 13; return true; } if (!s_other) return false; if (GetTickCount() - s_other_at < 3000) return true;
    InterlockedExchange(&s_other, 0); InterlockedExchange(&s_to_dress, 0); n32(m, n32(m, 0x70) == 5 ? 0x218 : 0x428) |= 2; put("! editor: the other side can't be loaded, the scripts don't answer"); return false;
}
static bool mgo_open_first(uint8_t *m, int row); static void to_page(uint8_t *m, int page, int row) { if (page == START && mgo_open_first(m, row)) return; if (s_list_on) base_call(m, 0x162c380), s_list_on = false; go(m, 6); on_page(m, page, row); }
static void piece_rows() // as many colours as it has
{
    const int c = wear_colours(); s_piece.n = 0; if (c & 1) s_piece.row[s_piece.n++] = { T_COLOUR, 0xbf169f98, 1, I_COLOUR }; if (c & 2) s_piece.row[s_piece.n++] = { T_SECOND, 0xbf169f98, 1, I_SECOND };
}
static void wear_lines(uint8_t *m, int page) // other choices came with what was picked, such as the colours of another piece
{
    const LONG n = s_worn; if (n == s_drawn) return; s_drawn = n; if (page == PIECE) { const uint32_t had = s_piece.n; piece_rows(); if (!s_piece.n) s_piece.n = had; }
    for (int i = 0; i < 5; i++) { uint8_t *r = *(uint8_t **)(m - 0x20 + 0x4a8 + i * 8); if (!r || n32(r, 0x170) != page || n32(r, 0x174) < 0 || n32(r, 0x174) != n32(r, 8) || n32(r, 8) >= (int)h_rows(page)->n) continue; if (page == PIECE || page == P_MOVES) ((void (*)(uint8_t *))(s_ed_exe + 0x1629b60))(r); ((void (*)(uint8_t *, uint8_t))(s_ed_exe + 0x1628da0))(r, 0); }
}
static bool mgo_open(uint8_t *m, int slot);
static void items_open(uint8_t *m, int slot) // without them: every piece that goes with the rest, one below the other with its picture. The one under the cursor is tried on
{
    if (mgo_open(m, slot)) return; s_slot = slot; items_take(slot); s_item_rows.n = 0; memcpy(s_item_rows.text, s_gear.text, sizeof s_item_rows.text); s_item_rows.x = s_gear.x; const uint64_t any = swatch_any(); const int n = (int)s_items.size(); // only the game's thread changes how many there are
    for (int i = 0; i < n; i++) { Row &r = s_item_rows.row[i]; r = s_gear.row[G_NONE]; if (any) r.kind = 2, r.id = I_ITEM + i; } s_item_rows.n = n; s_drawn = s_worn; to_page(m, ITEMS, s_item_on);
}
static void item_try(int i) { if (i != s_item_shown) { s_item_shown = i; wear_want(W_ITEM, s_slot, i); } }
// ---- Metal Gear Online's screens for gear, as its scripts CharacterModGearEdit, ColorPallet, ColorNavigation and Navigation_New run them ----
// Each has a model with parts that are found by name. Its animations switch them: one is played, and the opposite one stopped.
struct Layout { const char *path; uint64_t name, group; uint32_t order; uint8_t flag, no[3]; }; struct Window { uint64_t name, parent; const Layout *layouts; const void *a, *b; uint16_t flags; uint8_t n_layouts, n_a; uint32_t n_b; }; static_assert(sizeof(Layout) == 32 && sizeof(Window) == 48, "");
enum : uint64_t { LAYOUT_ITEMS = 0x0421af42b511, LAYOUT_COMMON = 0x187c5124f87a, LAYOUT_VIEW = 0xc69dec37e2bb, LAYOUT_SEX = 0x59a675b7e9f7, LAYOUT_CORNERS = 0x0421af42b5c4, BAR_TOP = 0x41221835cecd, BAR_END = 0x8e46ad849670, BAR_FROM = 0xc93161aab520, BAR_TO = 0x01982508d3f9, PICTURE = 0xcafb3bbf9889 };
typedef void *(*WindowFn)(void *, Window *, uint32_t, uint32_t); static WindowFn o_window; static volatile bool s_ui_window;
static void *h_window(void *factory, Window *w, uint32_t c, uint32_t d)
{
    if (w && w->layouts && w->n_layouts && w->n_layouts < 24) for (int i = 0; i < w->n_layouts; i++) if (w->layouts[i].name == SCOPE_ROWS) { // the Int-Scope's: its rows once more, for the marker
        static Layout l[25]; static int n; const Layout *was = w->layouts; const uint8_t had = w->n_layouts; for (int k = 0; k < had; k++) l[k] = was[k]; l[had] = was[i]; l[had].name = SCOPE_ROWS_MINE; w->layouts = l; w->n_layouts = (uint8_t)(had + 1); void *r = o_window(factory, w, c, d); w->layouts = was; w->n_layouts = had; if (n++ < 3) put("scope: its window has a row for markers"); return r;
    }
    if (!w || w->name != 0xd36e7efb1eb5ull) return o_window(factory, w, c, d); s_ui_window = false; if (!g_dress || !s_ui_loaded[0] || !s_ui_loaded[1] || w->n_layouts != 2 || !w->layouts) return o_window(factory, w, c, d);
    static std::string at[7]; static Layout l[9]; const Layout *was = w->layouts; int n = 0; for (int i = 0; i < 9; i++) l[i] = was[i < 2 ? i : 0]; auto add = [&](const char *file, uint64_t name) { at[n] = std::string(UI_AT) + file; l[2 + n].path = at[n].c_str(); l[2 + n].name = name; n++; }; add(UI_NEW[0], LAYOUT_ITEMS); add(UI_NEW[1], LAYOUT_COMMON); add(UI_NEW[2], LAYOUT_VIEW); add(UI_NEW[5], LAYOUT_SEX); if (s_corners) add(UI_MORE, LAYOUT_CORNERS); if (s_ui_n > 6 + s_corners) for (auto &x : UI_MAIN) add(x.file, x.name);
    w->layouts = l; w->n_layouts = (uint8_t)(2 + n); void *r = o_window(factory, w, c, d); w->layouts = was; w->n_layouts = 2; s_ui_window = r != nullptr; put("editor: its window has Metal Gear Online's layouts"); return r;
}
struct Part { uint64_t ui = 0, layout = 0, model = 0; std::map<uint64_t, uint64_t> found;
    uint64_t get(uint32_t slot, uint64_t name) { if (!model) return 0; const auto i = found.find(name); if (i != found.end()) return i->second; const uint64_t r = ask<uint64_t>(ui, slot, model, name); if (!r) { static int said; if (said++ < 12) put("! editor: Metal Gear Online's screen has no %012llx", (unsigned long long)name); } return found[name] = r; }
    void play(uint64_t name) { if (const uint64_t a = get(0x250, name)) ask<uint64_t>(ui, 0x678, a); }
    void loop(uint64_t name) { if (const uint64_t a = get(0x250, name)) ask<uint64_t>(ui, 0x688, a); }
    void stop(uint64_t name) { if (const uint64_t a = get(0x250, name)) ask<uint64_t>(ui, 0x6a8, a); }
    void set(uint64_t name) { if (const uint64_t a = get(0x250, name)) ask<uint64_t>(ui, 0x680, a, (uint8_t)1); } // the way it is when that animation is over, without seeing it
    // Each of these fades or moves from the other one, so playing it again shows the other one for a moment. That is only done when something changes
    enum How { CHANGE, OPEN, NOW }; std::map<uint64_t, int> state; void turn(bool on, uint64_t yes, uint64_t no, How how = CHANGE) // OPEN: the page was not to be seen until now, so what comes on is seen coming. NOW: nothing is
    {
        int &s = state[yes]; const int was = s; s = on ? 2 : 1; if (was == s && how == CHANGE) return; stop(on ? no : yes); if (how == NOW || (!on && (how == OPEN || !was))) set(on ? yes : no); else play(on ? yes : no);
    }
    void text(uint64_t name, uint64_t font, const std::string &t) { if (const uint64_t n = get(0x280, name)) ask<uint64_t>(ui, 0x708, n, font, keep_text(t), (uint8_t)1); }
    void icons(uint64_t name, uint64_t &room, int n, const std::string &t) { const uint64_t x = get(0x280, name); if (!x) return; if (!room) ask<uint64_t>(ui, 0x6f8, &room, n); if (room) ask<uint64_t>(ui, 0x738, x, room, n, keep_text(t), (uint8_t)0, (uint8_t)1); } // with pictures of buttons, which needs room for its pieces
    void wrap(uint64_t name, uint64_t &room, uint64_t font, const std::string &t) // as many lines as it takes, each as wide as its place. The game's own descriptions have 12 pieces too
    {
        const uint64_t x = get(0x280, name); if (!x) return; if (t.empty()) { text(name, font, t); return; } if (!room) ask<uint64_t>(ui, 0x6f8, &room, 12); if (room) ask<uint64_t>(ui, 0x738, x, room, 12, keep_text(t), (uint8_t)1, (uint8_t)1); else text(name, font, t);
    }
    void picture(uint64_t name, uint64_t tex) { const uint64_t n = get(0x290, name); if (!n) return; ask<uint64_t>(ui, 0x2a8, n, (uint8_t)(tex != 0)); if (tex) ask<uint64_t>(ui, 0x518, n, tex, (uint64_t)PICTURE); }
};
struct Mgo { bool ok = false, both = false, small[4] = {}; uint64_t font = 0; Part items, common, view, page, sex[2], item[7], tile[40], tab[9], swatch[4], piece[4], help[4], sub[5], more, main[2], row[6]; bool moves = false, first = false; }; static Mgo s_mgo; static int s_mgo_on; /* 1 the pieces, 2 the colours, 3 all four kinds, 4 him or her, 5 the gestures, 6 where on the wheel, 7 the first page, 10 only the lines, around the game's own presets, voice and question */ static int s_m_top, s_m_at, s_m_which, s_m_kinds, s_m_had[2]; static LONG s_m_drawn; static int s_m_help = -1; static uint8_t *s_mgo_menu;
static Part part_of(uint64_t ui, uint64_t in, uint64_t name, uint64_t model) { Part p; p.ui = ui; p.layout = ask<uint64_t>(ui, 0x220, in, name); if (p.layout) p.model = ask<uint64_t>(ui, 0x248, p.layout, model); return p; }
static void mgo_find(uint8_t *m) // when the editor is open. What isn't wanted now is put away
{
    s_mgo = Mgo(); s_mgo_on = 0; s_mgo_menu = m; if (!s_ui_window) return; Mgo &g = s_mgo; const uint64_t ui = n64(m, 0x10), root = ask<uint64_t>(n64(m, 8), 0xb0); if (!root) return; g.font = n64(m, 0x58);
    g.items = part_of(ui, root, LAYOUT_ITEMS, M_ID_Customize_PT2_layout); g.common = part_of(ui, root, LAYOUT_COMMON, M_ID_Customize_Common_layout); g.view = part_of(ui, root, LAYOUT_VIEW, M_ID_Customize_PT3_layout); int miss = !g.items.model + !g.common.model + !g.view.model; if (!miss) {
        for (int i = 0; i < 4; i++) miss += !(g.piece[i] = part_of(ui, g.view.layout, MGO_VIEW[i], M_ID_C_GearOV_record)).model + !(g.help[i] = part_of(ui, g.common.layout, MGO_CONTROL[i], M_ID_Customize_Control)).model;
        for (int i = 0; i < 7; i++) miss += !(g.item[i] = part_of(ui, g.items.layout, MGO_ITEM[i], M_ID_C_ItmList_record)).model; for (int i = 0; i < 40; i++) miss += !(g.tile[i] = part_of(ui, g.common.layout, MGO_TILE[i], M_ID_C_Pallet_record)).model;
        for (int i = 0; i < 9; i++) miss += !(g.tab[i] = part_of(ui, g.common.layout, MGO_TAB[i], M_ID_C_SelectorIcon_record)).model; for (int i = 0; i < 4; i++) miss += !(g.swatch[i] = part_of(ui, g.common.layout, MGO_SWATCH[i], M_ID_C_SelectorIcon_record)).model; }
    if (!miss) { // no text that they were made with
        for (uint64_t n : MGO_NO_COMMON) g.common.text(n, g.font, ""); for (uint64_t n : MGO_NO_ITEMS) g.items.text(n, g.font, ""); for (auto &r : g.item) for (uint64_t n : MGO_NO_ITEM) r.text(n, g.font, "");
        for (auto &t : g.tab) t.text(M_ID_C_SelectiorIcon_txt, g.font, ""); for (auto &t : g.swatch) t.text(M_ID_C_SelectiorIcon_txt, g.font, ""); }
    g.page = part_of(ui, root, LAYOUT_SEX, M_ID_Customize_PT1_layout); if (g.page.model) for (int i = 0; i < 2; i++) g.sex[i] = part_of(ui, g.page.layout, MGO_SEX[i], M_ID_C_Gender_record); g.both = g.page.model && g.sex[0].model && g.sex[1].model; if (g.both) { for (uint64_t n : MGO_NO_SEX) g.page.text(n, g.font, ""); for (uint64_t n : MGO_NOT_SEX) if (const uint64_t l = ask<uint64_t>(ui, 0x220, g.page.layout, n)) ask<uint64_t>(ui, 0x2b0, l, (uint8_t)0); } else put("! editor: the page to choose him or her isn't there");
    g.moves = !miss; for (int i = 0; i < 5 && !miss; i++) g.moves &= (g.sub[i] = part_of(ui, g.items.layout, MGO_SUB[i], M_SUB_record)).model != 0; if (!miss && !g.moves) put("! editor: the page for gestures isn't there");
    if (g.moves && s_corners && (g.more = part_of(ui, root, LAYOUT_CORNERS, M_ID_Customize_PT2_layout)).model) { // only its four boxes
        for (uint64_t n : MGO_NO_ITEMS) g.more.text(n, g.font, ""); for (auto *l : { MGO_ITEM, MGO_SUB }) for (int i = 0; i < (l == MGO_ITEM ? 7 : 5); i++) if (const uint64_t r = ask<uint64_t>(ui, 0x220, g.more.layout, l[i])) ask<uint64_t>(ui, 0x2b0, r, (uint8_t)0); } else if (g.moves) put("! editor: the page for gestures has no corners");
    if (!miss && s_menus) { g.first = true; for (int k = 0; k < 2; k++) { Part &p = g.main[k] = part_of(ui, root, UI_MAIN[k].name, M_ID_Customize_PT1_layout); if (!p.model) { g.first = false; continue; } for (uint64_t n : MGO_NO_SEX) p.text(n, g.font, ""); auto none = [&](uint64_t n) { if (const uint64_t l = ask<uint64_t>(ui, 0x220, p.layout, n)) ask<uint64_t>(ui, 0x2b0, l, (uint8_t)0); }; for (int i = 0; i < 27; i++) if (i >= 4 && i < (k ? 6 : 8)) g.first &= (g.row[k * 4 + i - 4] = part_of(ui, p.layout, MGO_NOT_SEX[i], M_LOMenu_record)).model != 0; else none(MGO_NOT_SEX[i]); for (uint64_t n : MGO_SEX) none(n); } if (!g.first) put("! editor: Metal Gear Online's first page isn't there"); }
    for (auto *p : { &g.items, &g.common, &g.view, &g.page, &g.more, &g.main[0], &g.main[1] }) if (p->layout) ask<uint64_t>(ui, 0x2b0, p->layout, (uint8_t)0); g.ok = !miss; int texts = 0; for (auto &t : MGO_INFO) texts += !radio_label(t.info).empty(); put("%seditor: Metal Gear Online's screens are open, %d parts missing, %d of %d descriptions", miss ? "! " : "", miss, texts, (int)(sizeof MGO_INFO / sizeof *MGO_INFO));
}
static void mgo_bar(Part &p, int first, int shown, int total) // the bar goes from one marked place to the other, and shows which part of the list one sees
{
    const uint64_t bar = p.get(0x290, M_ID_C_ItmLst_Slider), a = p.get(0x270, BAR_TOP), b = p.get(0x270, BAR_END); if (!bar || !a || !b || total < 1) return; alignas(16) float at[2][4] = {}, from[4] = {}, to[4] = {}, none[2][4] = {};
    ask<uint64_t>(p.ui, 0x330, &at[0][0], a); ask<uint64_t>(p.ui, 0x330, &at[1][0], b); const float x = (float)first / total, y = std::min(1.f, (float)(first + std::min(shown, total)) / total); for (int i = 0; i < 4; i++) { const float d = at[1][i] - at[0][i]; from[i] = d * x; to[i] = d * y; }
    ask<uint64_t>(p.ui, 0x5d0, bar, (uint64_t)BAR_FROM, &from[0], &none[0][0]); ask<uint64_t>(p.ui, 0x5d0, bar, (uint64_t)BAR_TO, &to[0], &none[1][0]);
}
static uint64_t s_room[20]; // for texts with pictures of buttons
// The game draws a button in a text where it has <I=G=name>, from a list of names that has a picture for controllers and one for keys. Which one it takes is
// decided when the text is set. Its own names are for what a button does, and that can be changed in the options. So these two get names of their own
static bool mgo_buttons()
{
    static int can = -1; if (!can || !s_ed_exe) return false; uint8_t *b = s_ed_exe; if (can < 0) { can = !memcmp(b + 0x913740, "\x41\x0f\xb6\xc0\x4c\x8b\xd1\x83", 8) && !memcmp(b + 0x912610, "\xff\xc9\x83\xf9\x6b\x0f\x87", 7) && !memcmp(b + 0x1dd62c0, "\x48\x89\x5c\x24\x10\x48\x89\x74", 8) && !memcmp(b + 0x1dd5c60, "\x41\x56\x48\x83\xec\x30\x48\xc7", 8); if (!can) { put("! editor: the pictures of buttons are not as expected"); return false; } }
    void *fonts = *(void **)(b + 0x2c8fab8); if (!fonts) return false; static void *had; if (fonts == had) return true; static const struct { uint32_t name, pad, key; } B[4] = { { 0x67b8baa5, 0, 'C' + 3 }, { 0xac45a3af, 11, 'R' + 3 }, { 0x718c4fa9, 3, 'R' + 3 }, { 0xc4756736, 3, 'V' + 3 } }; // CIPHER_X, CIPHER_R3, and CIPHER_Y and CIPHER_YV with another key. Buttons are X, A, B, Y, LT, RT, LB, RB, start, back, L3, R3. Keys are counted from A at 0x44
    for (auto &i : B) { float x[4] = {}; if (((uint32_t (*)(void *, uint32_t, float *, float *))(b + 0x1dd5c60))(fonts, i.name, x, x + 1) != 0xbf169f98) continue; if (!((bool (*)(float *, float *, uint8_t, uint32_t))(b + 0x913740))(x, x + 1, 0, i.pad) || !((bool (*)(uint32_t, float *, float *))(b + 0x912610))(i.key, x + 2, x + 3)) { put("! editor: no picture for button %u", i.pad); return false; }
        ((void (*)(void *, uint32_t, uint32_t, float, float, float, float))(b + 0x1dd62c0))(fonts, i.name, 0x01798cbf, x[0], x[1], x[2], x[3]); }
    had = fonts; put("editor: the pictures of its buttons are there"); return true;
}
static std::string mgo_say(uint32_t id, const char *english) // as Metal Gear Online says it, in the game's language
{
    std::string t = radio_label(id); if (t.empty()) t = english; const bool there = mgo_buttons(); const int pad = pad_kind();
    for (auto &k : { std::make_pair("<I=G=PAD_X>", there ? "<I=G=CIPHER_X>" : pad ? "[X]" : "[C]"), std::make_pair("<I=G=PAD_R3>", there ? "<I=G=CIPHER_R3>" : pad == 2 ? "[R3]" : pad ? "[RS]" : "[R]"), std::make_pair("<I=G=PAD_Y>", there ? "<I=G=CIPHER_Y>" : pad ? "[Y]" : "[R]"), std::make_pair("<I=G=PAD_YV>", there ? "<I=G=CIPHER_YV>" : pad ? "[Y]" : "[V]") }) if (const size_t at = t.find(k.first); at != std::string::npos) t.replace(at, strlen(k.first), k.second); return t;
}
enum { H_OFF = 1, H_COLOURS = 2, H_RESET = 4, H_FREE = 8, H_BOUND = 16, H_LOOK = 32, H_WHEEL = 64, H_NO_WHEEL = 128, H_NAME = 256, H_SAVE = 512, H_NAME_Y = 1024, H_VOICE = 2048 };
static void mgo_help(const std::string &line, int what) // what one is to do, and the buttons, as CharacterModControls has them
{
    Mgo &g = s_mgo; std::string T[4]; int n = 0; if (what & H_OFF) T[n++] = mgo_say(0xcdfffff1, "<I=G=PAD_R3> Unequip all"); if (what & H_RESET) T[n++] = mgo_say(0xe7bcefe7, "<I=G=PAD_R3> Reset color"); if (what & H_COLOURS) T[n++] = mgo_say(0xc5dae2f0, "<I=G=PAD_X> Colors"); if (what & (H_FREE | H_BOUND)) T[n++] = mgo_say(0, what & H_FREE ? "<I=G=PAD_X> Enable bypass limitations" : "<I=G=PAD_X> Disable bypass limitations"); if (what & H_LOOK) T[n++] = mgo_say(0, "<I=G=PAD_X> Preview Action"); if (what & (H_WHEEL | H_NO_WHEEL)) T[n++] = mgo_say(0, what & H_WHEEL ? "<I=G=PAD_R3> Enable Gesture Wheel" : "<I=G=PAD_R3> Disable Gesture Wheel"); if (what & H_NAME) T[n++] = mgo_say(0xda4bcc38, "<I=G=PAD_X> Rename"); if (what & H_SAVE) T[n++] = mgo_say(0, "<I=G=PAD_X> Save avatar here"); if (what & H_NAME_Y) T[n++] = mgo_say(0, "<I=G=PAD_Y> Rename"); if (what & H_VOICE) T[n++] = mgo_say(0, "<I=G=PAD_YV> Preview voice");
    for (uint64_t n : { (uint64_t)M_ID_C_ControlHelp_txt, (uint64_t)M_ID_C_ControlHelp_sdw_txt }) g.common.text(n, g.font, line); for (int i = 0; i < 4; i++) { Part &h = g.help[i]; h.turn(!T[i].empty(), M_mb_cmn_keyhelp_on, M_mb_cmn_keyhelp_off); h.icons(M_keyhelp_txt, s_room[8 + i], 6, T[i]); if (const bool small = T[i].find("ypass") != std::string::npos || T[i].find("Wheel") != std::string::npos; small != g.small[i]) if (const uint64_t x = h.get(0x280, M_keyhelp_txt)) { g.small[i] = small; const float k = small ? .82f : 1; alignas(16) const float size[4] = { 188.45f * k, 24 * k, 1, 1 }; ask<uint64_t>(h.ui, 0x410, x, &size[0]); } } // the longest one is wider than its button
}
static std::string mgo_kind(int slot) { static const MgoText T[5] = { { "HEADGEAR", 0x363f43e0 }, { "ACCESSORY", 0x3ea42d70 }, { "CHEST GEAR", 0xb96e68af }, { "BASE", 0xf9c05fb7 }, { "OVERVIEW", 0x3cc7aafa } }; return mgo_say(T[slot].info, T[slot].id); }
static std::string mgo_line(int slot) { static const MgoText T[5] = { { "Select your head gear.", 0x0fe17483 }, { "Select your accessory.", 0xfb0f85f7 }, { "Select your chest gear.", 0xcbddd611 }, { "Select your base gear.", 0x7dff05de }, { "Overview of currently equipped gear.", 0x85e36a24 } }; return mgo_say(T[slot].info, T[slot].id); }
static void mgo_sides(Part &a, Part &b, int room) { for (int i = 0; i < 2; i++) { Part &t = i ? b : a; int k = 0; for (uint64_t n : { (uint64_t)M_ID_C_Button_txt, (uint64_t)M_ID_C_Button_ref_txt }) t.icons(n, s_room[room + i * 2 + k++], 2, i ? "<I=G=UI_RB>" : "<I=G=UI_LB>"); } }
static void mgo_tabs() // the kinds of gear at the top, after the page with all of them
{
    Mgo &g = s_mgo; static const uint64_t PIC[9] = { M_ID_C_Sel_ButtonTxts, M_ID_C_Selector_OV, M_ID_C_Sel_Headgear, M_ID_C_Sel_Protector, M_ID_C_Sel_Shirt, M_ID_C_Selector_Acc, M_ID_C_Sel_ButtonTxts, 0, 0 }; static const int SLOT[9] = { -1, 4, 0, 2, 3, 1, -1, -1, -1 };
    for (int i = 0; i < 9; i++) { Part &t = g.tab[i]; t.set(M_ID_C_Selector_New_Off); if (!PIC[i]) { t.set(M_ID_C_SelectorIcon_Off); continue; } t.stop(M_ID_C_SelectorIcon_Off); t.set(PIC[i]);
        const bool on = SLOT[i] == (s_mgo_on == 3 ? 4 : s_slot); t.turn(on, M_ID_C_SelectorIcon_Focus, M_ID_C_SelectorIcon_FocusOut); if (on) t.loop(M_ID_C_SelectorIcon_Noise); else t.stop(M_ID_C_SelectorIcon_Noise); }
    mgo_sides(g.tab[0], g.tab[6], 0); g.common.text(M_ID_C_SelIcon_txt, g.font, mgo_kind(s_mgo_on == 3 ? 4 : s_slot & 3));
}
static std::string about(const std::string &id) { for (auto &t : MGO_INFO) if (id == t.id) return radio_label(t.info); return ""; } // what Metal Gear Online says about it, in the game's language
// The line at the top is the game's own, which types itself. Metal Gear Online has the same one, at the place that it has everywhere but in this editor
// It belongs to a window of the game's own, which can be closed and made anew at any time. So this is done in that window's function for each frame, and nothing of it is kept
struct Line { uint64_t ui, layout, model, moves[4], text, help; }; static_assert(sizeof(Line) == 0x48, "as the game has it"); static volatile DWORD s_line_at; typedef void (*LineFn)(uint8_t *); static LineFn o_line;
static void crumb_place(bool there) { s_line_at = there ? GetTickCount() | 1 : 0; }
static void h_line(uint8_t *me) // This editor shows everything a bit smaller, around the middle of the screen. So the text has to be larger by that, and further out
{
    o_line(me); const Line *l = (const Line *)(me + 0x2d8); const uint64_t ui = l->ui, text = l->text; if (!ui || !text) return; const DWORD at_ = s_line_at; const bool there = at_ && (int)(GetTickCount() - at_) < 400; static int said;
    alignas(16) static const float OWN[2][4] = { { -52, 28, 0, 0 }, { 1000, 24, 1, 1 } }, MGO[2][4] = { { -54.57f, 29.4f, 0, 0 }, { 1049.3f, 25.18f, 1, 1 } }; const auto &to = there ? MGO : OWN; alignas(16) float now[4] = {}; ask<uint64_t>(ui, 0x330, &now[0], text);
    auto at = [&](const float *p) { return fabsf(now[0] - p[0]) < .5f && fabsf(now[1] - p[1]) < .5f; }; if (at(to[0]) || !(at(OWN[0]) || at(MGO[0]))) { if (there && !at(to[0]) && said < 6) { said++; put("! editor: the line at the top is at %.1f %.1f", now[0], now[1]); } return; }
    ask<uint64_t>(ui, 0x340, text, &to[0][0]); ask<uint64_t>(ui, 0x410, text, &to[1][0]); if (said < 6) { said++; put("editor: the line at the top is %s", there ? "where Metal Gear Online has it" : "back"); }
}
typedef void (*MotionFn)(uint8_t *, uint32_t, uint32_t, void *); static MotionFn o_motion; static volatile LONG s_cut; static void h_motion(uint8_t *me, uint32_t who, uint32_t when, void *x) // 1199330: the game takes nothing new while one of them is on that was asked for in between (8), until it is over. Here it does
{
    if (when == 10 && who == 0 && s_cut) { const uint8_t *all = (const uint8_t *)n64(me, 0x38); uint8_t *its = (uint8_t *)n64(me, 0x68); if (InterlockedExchange(&s_cut, 0) && all && its) its[(size_t)(who - (uint32_t)n32((uint8_t *)all, 0x24)) * 0x250 + 0x248] &= ~8; } o_motion(me, who, when, x);
}
void line_start(uint8_t *b, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t MOTION[15] = { 0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20 }; if (memcmp(b + 0x1199330, MOTION, sizeof MOTION) || !(o_motion = (MotionFn)hook(b + 0x1199330, 15, (void *)h_motion))) put("! editor: what the avatar does can't be cut short in this version");
    static const uint8_t WAS[22] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0xf1, 0x48, 0x8b, 0x89, 0xa8 }; if (memcmp(b + 0xc0b4f0, WAS, sizeof WAS) || !(o_line = (LineFn)hook(b + 0xc0b4f0, 15, (void *)h_line))) put("! editor: the line at the top stays where it is in this version");
}
static void mgo_where()
{
    if (!s_texts_in || !s_mgo_menu) return; const uint64_t C = 0xd083109cf141ull, N = T_NONE; const uint64_t top = n64(s_mgo_menu, 0x28); if (s_mgo_on == 7 || s_mgo_on == 10) { const int page = n32(s_mgo_menu, 0x7c0); ask<uint64_t>(top, 0x38, C, s_mgo_on == 7 ? N : page == PRESETS ? (uint64_t)T_PRESETS : page == VOICES ? (uint64_t)T_VOICE : N, N, N, N); return; } if (s_mgo_on == 4 || s_mgo_on > 4) { ask<uint64_t>(top, 0x38, C, s_mgo_on == 4 ? (uint64_t)T_GENDER : (uint64_t)T_GESTURES, N, N, N); return; }
    ask<uint64_t>(top, 0x38, C, (uint64_t)T_GEAR, s_mgo_on == 3 ? (uint64_t)T_OVER : (uint64_t)T_SLOT + (s_slot & 3), s_mgo_on == 2 ? (uint64_t)T_SHADE : N, N);
}
static std::string upper(std::string t) { for (char &c : t) if (c >= 'a' && c <= 'z') c -= 32; return t; }
static void mgo_items(bool all) // the seven that one sees
{
    Mgo &g = s_mgo; const int n = (int)s_items.size(); static int was_at = -1; for (int i = 0; i < 7; i++) {
        Part &r = g.item[i]; const int k = s_m_top + i; const bool hot = k == s_m_at; if (all) {
            for (uint64_t x : { M_ID_C_ItmLst_Edge_Off, M_ID_C_ItmLst_New_Off, M_ID_C_ItmLst_None, M_ID_C_ItmLst_Lvl_Off, M_ID_C_ItmLst_Lock_off, M_ID_C_IL_type_none, M_ID_C_IL_wpcat_pri_none, M_ID_C_IL_wppm_num_none, M_ID_C_IL_wppm_wgt_off }) r.set(x); r.turn(k < n, M_ID_C_ItmLst_On, M_ID_C_ItmLst_Off, Part::NOW); ask<uint64_t>(r.ui, 0x2b0, r.layout, (uint8_t)(k < n)); if (k >= n) { r.turn(false, M_ID_C_ItmLst_Focus, M_ID_C_ItmLst_Focus_Out, Part::NOW); r.text(M_ID_C_ItmLst_ItmName_txt, g.font, ""); r.text(M_mark_eqp_txt, g.font, ""); r.picture(M_ID_C_ItmLst_ItmIcon, 0); r.turn(false, M_ID_C_ItmLst_EQ_On, M_ID_C_ItmLst_EQ_Off, Part::NOW); r.stop(M_ID_C_ItmLst_Cursor_Noise); continue; } // it still has what was there before
            const Item it = item(k); r.turn(true, M_ID_C_ItmLst_Full, M_ID_C_ItmLst_Dim, Part::NOW); r.text(M_ID_C_ItmLst_ItmName_txt, g.font, upper(it.name)); r.picture(M_ID_C_ItmLst_ItmIcon, picture_of(it.id, she())); r.text(M_mark_eqp_txt, g.font, "EQP"); r.turn(k == s_item_on, M_ID_C_ItmLst_EQ_On, M_ID_C_ItmLst_EQ_Off, Part::NOW); }
        if (k < n && (all || hot || k == was_at)) { r.turn(hot, M_ID_C_ItmLst_Focus, M_ID_C_ItmLst_Focus_Out, all ? Part::NOW : Part::CHANGE); if (hot) r.loop(M_ID_C_ItmLst_Cursor_Noise); else r.stop(M_ID_C_ItmLst_Cursor_Noise); }
    }
    was_at = s_m_at; { const std::string t = about(item(s_m_at).id); g.items.wrap(M_ID_C_ItmLst_Help_txt, s_room[12], g.font, t); g.items.wrap(M_ID_C_ItmLst_Help_sdw_txt, s_room[13], g.font, t); } if (all) { g.items.text(M_ID_C_ItmLst_Num_txt, g.font, "[" + std::to_string(n) + "]"); mgo_bar(g.items, s_m_top, 7, n); }
}
// The gestures, as in Metal Gear Online: the list on the left, and on the right what is in the middle, up, down, left and right. The wheel has four more places, which are in the list of places
struct Move { std::string id, name; }; static const int PLACE[9] = { 9, 0, 1, 2, 3, 4, 5, 6, 7 }, SHOWN[9] = { 9, 0, 4, 6, 2, 7, 3, 5, 1 }; static const char *const PLACES[9] = { "NEUTRAL", "UP", "UP RIGHT", "RIGHT", "DOWN RIGHT", "DOWN", "DOWN LEFT", "LEFT", "UP LEFT" };
static int s_v_at, s_v_list, s_v_first; // the place that is chosen; and where the list was
static int moves_n() { std::lock_guard<std::mutex> lk(s_wear_mtx); return (int)s_wear.move.size(); } static Move move_at(int i) { std::lock_guard<std::mutex> lk(s_wear_mtx); return i >= 0 && i < (int)s_wear.move.size() ? Move{ s_wear.move[i], s_wear.move_name[i] } : Move(); }
static int move_on(int place) { std::lock_guard<std::mutex> lk(s_wear_mtx); return place == 9 ? s_wear.middle : s_wear.wheel[place & 7]; } static bool wheel_on() { std::lock_guard<std::mutex> lk(s_wear_mtx); return s_wear.wheel_on; }
static void mgo_places() // the five on the right, and the four in the corners
{
    Mgo &g = s_mgo; int hot = -1; for (int i = 0; i < 5; i++) { const Move v = move_at(move_on(SHOWN[i])); g.items.text(MGO_APL_TXT[i], g.font, i == 0 ? "NEUTRAL" : i == 1 ? "UP" : i == 2 ? "DOWN" : i == 3 ? "LEFT" : "RIGHT"); g.items.picture(MGO_APL_ICON[i], picture_of("a:" + v.id, false)); if (SHOWN[i] == PLACE[s_v_at]) hot = i; }
    static const char *const CORNER[4] = { "UP LEFT", "DOWN RIGHT", "DOWN LEFT", "UP RIGHT" }; if (g.more.model) for (int i = 1; i < 5; i++) { const int p = SHOWN[4 + i]; g.more.text(MGO_APL_TXT[i], g.font, CORNER[i - 1]); g.more.picture(MGO_APL_ICON[i], picture_of("a:" + move_at(move_on(p)).id, false)); if (p == PLACE[s_v_at]) hot = 4 + i; }
    auto light = [&](Part &p, int which) { const uint64_t on = which < 0 ? (uint64_t)M_PT2_apl_dim : MGO_APL_ON[which]; if (int &s = p.state[M_PT2_apl_dim]; s == which + 2) return; else s = which + 2; for (uint64_t x : MGO_APL_ON) if (x != on) p.stop(x); for (uint64_t x : { (uint64_t)M_ID_C_PT2_apl_def, (uint64_t)M_PT2_apl_dim }) if (x != on) p.stop(x); p.play(on); };
    light(g.items, hot < 5 && (g.more.model || hot >= 0) ? hot : -1); if (g.more.model) light(g.more, hot > 4 ? hot - 4 : -1);
}
static void mgo_moves(bool all)
{
    Mgo &g = s_mgo; const int n = moves_n(); static int was_at = -1; for (int i = 0; i < 7; i++) {
        Part &r = g.item[i]; const int k = s_m_top + i; const bool hot = k == s_m_at; if (all) {
            for (uint64_t x : { M_ID_C_ItmLst_Edge_Off, M_ID_C_ItmLst_New_Off, M_ID_C_ItmLst_None, M_ID_C_ItmLst_Lvl_Off, M_ID_C_ItmLst_Lock_off, M_ID_C_IL_type_none, M_ID_C_IL_wpcat_pri_none, M_ID_C_IL_wppm_num_none, M_ID_C_IL_wppm_wgt_off }) r.set(x); r.turn(k < n, M_ID_C_ItmLst_On, M_ID_C_ItmLst_Off, Part::NOW); ask<uint64_t>(r.ui, 0x2b0, r.layout, (uint8_t)(k < n)); if (k >= n) { r.picture(M_ID_C_ItmLst_ItmIcon, 0); continue; }
            const Move v = move_at(k); bool on = false; if (k) for (int p : PLACE) on |= move_on(p) == k; r.turn(true, M_ID_C_ItmLst_Full, M_ID_C_ItmLst_Dim, Part::NOW); r.text(M_ID_C_ItmLst_ItmName_txt, g.font, upper(v.name)); r.picture(M_ID_C_ItmLst_ItmIcon, picture_of("a:" + v.id, false)); r.text(M_mark_eqp_txt, g.font, "EQP"); r.turn(on, M_ID_C_ItmLst_EQ_On, M_ID_C_ItmLst_EQ_Off, Part::NOW); }
        if (k < n && (all || hot || k == was_at)) { r.turn(hot, M_ID_C_ItmLst_Focus, M_ID_C_ItmLst_Focus_Out, all ? Part::NOW : Part::CHANGE); if (hot) r.loop(M_ID_C_ItmLst_Cursor_Noise); else r.stop(M_ID_C_ItmLst_Cursor_Noise); }
    }
    was_at = s_m_at; if (all) { g.items.text(M_ID_C_ItmLst_Num_txt, g.font, "[" + std::to_string(n) + "]"); mgo_bar(g.items, s_m_top, 7, n); for (uint64_t x : { (uint64_t)M_ID_C_ItmLst_Help_txt, (uint64_t)M_ID_C_ItmLst_Help_sdw_txt }) g.items.text(x, g.font, ""); mgo_places(); }
}
static void mgo_choose() { mgo_places(); } // which place: the box that is lit
static uint32_t shade_id() { return s_m_which ? I_SECOND : I_COLOUR; }
static void mgo_tiles(bool all) // the forty that one sees, five next to each other
{
    Mgo &g = s_mgo; const uint32_t id = shade_id(); const int n = (int)wear_count(id), on = s_m_had[s_m_which]; static int was_at = -1; for (int i = 0; i < 40; i++) {
        Part &t = g.tile[i]; const int k = s_m_top * 5 + i; const bool hot = k == s_m_at; if (all) {
            for (uint64_t x : { M_ID_C_Pallet_Edge_Off, M_ID_C_Pallet_New_Off }) t.set(x); t.turn(k < n, M_ID_C_Pallet_On, M_ID_C_Pallet_Off, Part::NOW); ask<uint64_t>(t.ui, 0x2b0, t.layout, (uint8_t)(k < n)); if (k >= n) { t.turn(false, M_ID_C_Pallet_Focus, M_ID_C_Pallet_FocusOut, Part::NOW); t.picture(M_ID_C_PalletIcon, 0); t.turn(false, M_ID_C_Pallet_EQ_On, M_ID_C_Pallet_EQ_Off, Part::NOW); continue; }
            uint64_t p = 0; uint32_t c = 0; swatch_tile(wear_shade(id, k), &p, &c); t.set(M_ID_C_Pallet_Full); t.turn(p != 0, M_ID_C_Pallet_Pallet, M_ID_C_Pallet_None, Part::NOW); t.picture(M_ID_C_PalletIcon, p); t.turn(k == on, M_ID_C_Pallet_EQ_On, M_ID_C_Pallet_EQ_Off, Part::NOW); }
        if (k < n && (all || hot || k == was_at)) { t.turn(hot, M_ID_C_Pallet_Focus, M_ID_C_Pallet_FocusOut, all ? Part::NOW : Part::CHANGE); if (hot) t.loop(M_ID_C_Pallet_Cursor_Noise); else t.stop(M_ID_C_Pallet_Cursor_Noise); }
    }
    was_at = s_m_at; if (all) mgo_bar(g.common, s_m_top, 8, (n + 4) / 5);
}
static void mgo_swatches() // the first and the second colour
{
    Mgo &g = s_mgo; const bool both = s_m_kinds == 3; g.common.turn(both, M_ID_C_SwatchMenu_On, M_ID_C_SwatchMenu_Off); if (!both) return; static const uint64_t PIC[4] = { M_ID_C_Sel_ButtonTxts, M_ID_C_Sel_CP1, M_ID_C_Sel_CP2, M_ID_C_Sel_ButtonTxts };
    for (int i = 0; i < 4; i++) { Part &t = g.swatch[i]; t.set(M_ID_C_Selector_New_Off); t.stop(M_ID_C_SelectorIcon_Off); t.set(PIC[i]); t.set(M_ID_C_SelectorIcon_Full); const bool on = i == 1 + s_m_which; t.turn(on, M_ID_C_SelectorIcon_Focus, M_ID_C_SelectorIcon_FocusOut); } mgo_sides(g.swatch[0], g.swatch[3], 4);
}
static const int MGO_ORDER[4] = { 0, 2, 3, 1 }; // as its tabs are
static void mgo_view(bool all) // the page with all four kinds, and what is on: CharacterModGearOverview
{
    Mgo &g = s_mgo; static const uint64_t KIND[4] = { M_ID_C_GearOV_HG, M_ID_C_GearOV_VE, M_ID_C_GearOV_SU, M_ID_C_GearOV_ACC }; for (int i = 0; i < 4; i++) {
        Part &r = g.piece[i]; const int slot = MGO_ORDER[i]; const bool hot = i == s_m_at; if (all) { const uint64_t p = picture_of(wear_id(slot), she()); r.set(KIND[i]); r.set(M_ID_C_GearOV_NEW_Off); r.set(M_ID_C_GearOV_Full); r.turn(p != 0, M_ID_C_GearOV_Gear, M_ID_C_GearOV_None, Part::NOW); r.picture(M_ID_C_GearOV_Icon, p); r.picture(M_ID_C_GearOV_Icon_ref, p); const std::string n = upper(wear_now(slot)); for (uint64_t x : { (uint64_t)M_ID_C_GearOV_txt, (uint64_t)M_ID_C_GearOV_sdw_txt }) r.text(x, g.font, n.empty() ? "NONE" : n); }
        r.turn(hot, M_ID_C_GearOV_FocusIn, M_ID_C_GearOV_FocusOut, all ? Part::NOW : Part::CHANGE); if (hot) r.loop(M_ID_GearOV_Cursor_Noise); else r.stop(M_ID_GearOV_Cursor_Noise); }
    const std::string t = about(wear_id(MGO_ORDER[s_m_at & 3])); g.view.wrap(M_C_GearOV_Desc_txt, s_room[14], g.font, t); g.view.wrap(M_C_GearOV_Desc_sdw_txt, s_room[15], g.font, t);
}
static void mgo_sex(bool all) // him or her: CharacterModGenderEdit. The sign and the word of each are set there, too
{
    Mgo &g = s_mgo; if (all) { for (uint64_t x : { M_ID_C_PT1_On, M_ID_C_PT1_Chr_Bracket_Off, M_ID_C_PT1_Chr_Hide, M_ID_C_PT1_ChrDesc_Off, M_ID_C_PT1_Class_Hide, M_ID_C_PT1_LO_Hide, M_ID_C_PT1_Menu_Hide, M_ID_C_PT1_NONE, M_ID_C_PT1_LND_Off }) g.page.set(x); g.page.turn(true, M_ID_C_PT1_Gender_On, M_ID_C_PT1_Gender_Off, Part::OPEN); }
    for (int i = 0; i < 2; i++) { Part &r = g.sex[i]; if (all) { r.set(i ? M_ID_C_Gender_Female : M_ID_C_Gender_Male); const std::string t = i ? mgo_say(0x915dd5a1, "FEMALE") : mgo_say(0xfdf355b1, "MALE"); for (uint64_t x : { (uint64_t)M_ID_C_Gender_txt, (uint64_t)M_ID_C_Gender_sdw_txt }) r.text(x, g.font, t); } r.turn(i == s_m_at, M_ID_C_Gender_Focus, M_ID_C_Gender_FocusOut, all ? Part::NOW : Part::CHANGE); }
}
static void mgo_sign(Part &r, uint64_t pic) { static const uint64_t ALL[6] = { M_LOMenu_Avatar, M_LOMenu_AscLock, M_LOMenu_Gear, M_LOMenu_appeal, M_LOMenu_LO, M_LOMenu_AscUnlock }; for (uint64_t x : ALL) if (x != pic) r.stop(x); r.set(pic); }
static void mgo_main(bool all) // the first page: the kind of picture that each row has, its name, and what is said about it
{
    Mgo &g = s_mgo; static const struct { uint64_t pic; MgoText name, about; } R[6] = { { M_LOMenu_Avatar, { "FACE", 0 }, { "Edit your avatar's face.", 0xbde380a6 } }, { M_LOMenu_AscLock, { "VOICE", 0x6b5e2bb3 }, { "Choose your avatar's voice and its pitch.", 0 } }, { M_LOMenu_Gear, { "GEAR", 0x871280e7 }, { "Edit the appearance of your character and gear.", 0x9937fbf1 } }, { M_LOMenu_appeal, { "GESTURES", 0 }, { "Choose your gestures, and where they are on the wheel.", 0 } }, { M_LOMenu_LO, { "PRESETS", 0x7df1a3a0 }, { "Keep whole avatars, and change between them.", 0 } }, { M_LOMenu_AscUnlock, { "USE THIS AVATAR", 0 }, { "Go out as this avatar.", 0 } } };
    if (all) for (int k = 0; k < 2; k++) { Part &p = g.main[k]; for (uint64_t x : { M_ID_C_PT1_On, /* not Chr_Bracket_Off, which moves the description and makes it go */ M_ID_C_PT1_Chr_Hide, M_ID_C_PT1_Class_Hide, M_ID_C_PT1_LO_Hide, M_ID_C_PT1_NONE, M_ID_C_PT1_LND_Off, M_ID_C_PT1_Gender_Off }) p.set(x); p.turn(true, M_PT1_Menu_Show, M_ID_C_PT1_Menu_Hide, Part::OPEN); p.turn(!k, M_PT1_ChrDesc_On, M_ID_C_PT1_ChrDesc_Off, Part::OPEN); }
    for (int i = 0; i < 6; i++) { Part &r = g.row[i]; const bool hot = i == s_m_at; if (all) { ask<uint64_t>(r.ui, 0x2b0, r.layout, (uint8_t)1); r.turn(true, M_LOMenu_On, M_LOMenu_Off, Part::NOW); mgo_sign(r, R[i].pic); r.text(M_LOMenu_txt, g.font, mgo_say(R[i].name.info, R[i].name.id)); } r.turn(hot, M_LOMenu_Focus, M_LOMenu_Focus_Out, all ? Part::NOW : Part::CHANGE); if (hot) r.loop(M_LOMenu_Noise); else r.stop(M_LOMenu_Noise); }
    const std::string t = mgo_say(R[s_m_at].about.info, R[s_m_at].about.id); g.main[0].wrap(M_Chr_Desc_txt, s_room[16], g.font, t); g.main[0].wrap(M_Chr_Desc_sdw_txt, s_room[17], g.font, t);
}
static void mgo_show(int what) // 0 nothing of it, 1 the pieces, 2 the colours, 3 all four kinds
{
    Mgo &g = s_mgo; if (!g.ok) return; const int was = s_mgo_on; s_mgo_on = what; const uint64_t ui = g.items.ui; auto see = [&](Part &p, bool on) { ask<uint64_t>(ui, 0x2b0, p.layout, (uint8_t)on); }; see(g.common, what != 0); const bool moves = what == 5 || what == 6; see(g.items, what == 1 || moves); if (g.more.layout) see(g.more, moves); if (g.main[0].layout) see(g.main[0], what == 7); if (g.main[1].layout) see(g.main[1], what == 7); see(g.view, what == 3); see(g.page, what == 4); const Part::How bar = was ? Part::CHANGE : Part::OPEN, list = was == 1 || was == 5 || was == 6 ? Part::CHANGE : Part::OPEN; if ((was != 0) != (what != 0)) crumb_place(what != 0); if (!what) return;
    if (!was) { for (uint64_t x : { M_ID_C_PT2_ItmPool_Hide, M_ID_C_PT2_GearPrm_hide, M_ID_C_PT2_GPrm_col_def }) g.items.set(x); for (uint64_t x : { M_ID_C_PT3_On, M_ID_C_PT3_WepParams_Hide, M_ID_C_PT3_WepStack_Hide, M_ID_C_PT3_LOStack_Hide, M_ID_C_PT3_Ammo_off, M_ID_C_PT3_color_off, M_ID_C_PT3_option_off }) g.view.set(x);
        for (uint64_t x : { M_ID_C_On, M_ID_C_mode_def, M_ID_C_charainfo_off, M_ID_C_PopUp_Off, M_ID_C_Version_Off, M_ID_C_CTXT1_Off, M_ID_C_CTXT2_Off, M_ID_C_CHlp_On, M_ID_C_Params_On, M_ID_C_Params_Weight_Off, M_ID_C_Directry_On, M_ID_C_ClassIcon_Off }) g.common.set(x); g.common.play(M_ID_C_setin); }
    if (what != 2) { g.common.turn(false, M_ID_CC_Pallet_On, M_ID_CC_Pallet_Off, bar); g.common.turn(false, M_ID_C_SwatchMenu_On, M_ID_C_SwatchMenu_Off, bar); g.common.turn(false, M_ID_C_Slider_on, M_ID_C_Slider_off, bar); g.common.turn(what < 4, M_ID_C_Selector_Show, M_ID_C_Selector_Hide, bar); if (what < 4) mgo_tabs(); }
    if (what == 4) mgo_sex(true); if (what == 7) mgo_main(true); 
    if (moves && g.more.model) { for (uint64_t x : { M_ID_C_PT2_On, M_ID_C_PT2_ItmPool_Hide, M_ID_C_PT2_GearPrm_hide, M_ID_C_PT2_GPrm_col_def, M_ID_C_PT2_ItmLst_Hide, M_ID_C_PT2_sublist_off }) g.more.set(x); g.more.turn(true, M_PT2_apl_info_on, M_ID_C_PT2_apl_info_off, was == 5 || was == 6 ? Part::CHANGE : Part::OPEN); }
    if (moves) { g.items.set(M_ID_C_PT2_On); g.items.turn(true, M_PT2_apl_info_on, M_ID_C_PT2_apl_info_off, list); g.items.turn(true, M_ID_C_PT2_ItmLst_Show, M_ID_C_PT2_ItmLst_Hide, list); g.items.turn(what == 5, M_ID_C_PT2_ItmLstLoc_Setin, M_ID_C_PT2_ItmLstLoc_Setout, list); /* the second one is what is seen moving */ g.items.turn(false, M_PT2_sublist_on, M_ID_C_PT2_sublist_off, list); if (what == 5) mgo_moves(true); else mgo_choose(); }
    if (what == 1) { g.items.turn(false, M_PT2_apl_info_on, M_ID_C_PT2_apl_info_off, list); g.items.turn(false, M_PT2_sublist_on, M_ID_C_PT2_sublist_off, list); g.items.set(M_ID_C_PT2_On); g.items.turn(true, M_ID_C_PT2_ItmLst_Show, M_ID_C_PT2_ItmLst_Hide, list); g.items.turn(true, M_ID_C_PT2_ItmLstLoc_Setin, M_ID_C_PT2_ItmLstLoc_Setout, list); mgo_items(true); }
    if (what == 3) { g.view.turn(true, M_ID_C_PT3_GearOV_Show, M_ID_C_PT3_GearOV_Hide, was == 3 ? Part::CHANGE : Part::OPEN); g.view.turn(true, M_ID_C_PT3_GearOV_Loc_Setin, M_ID_C_PT3_GearOV_Loc_Setout, was == 3 ? Part::CHANGE : Part::OPEN); mgo_view(true); }
    if (what == 2) { g.common.turn(false, M_ID_C_Selector_Show, M_ID_C_Selector_Hide, bar); g.common.turn(true, M_ID_CC_Pallet_On, M_ID_CC_Pallet_Off, was == 2 ? Part::CHANGE : Part::OPEN); g.common.turn(true, M_ID_C_Pallet_Setin, M_ID_C_Pallet_Setout, was == 2 ? Part::CHANGE : Part::OPEN); g.common.turn(true, M_ID_C_Slider_on, M_ID_C_Slider_off); for (uint64_t n : { (uint64_t)M_ID_C_Pallet_txt, (uint64_t)M_ID_C_Pallet_txt_sdw }) g.common.text(n, g.font, ""); mgo_swatches(); mgo_tiles(true); }
    s_m_help = -1; mgo_where();
}
static bool framed(int page) { return s_mgo.ok && s_mgo.first && (page == VOICES || page == PRESETS); } // the game's own list, with Metal Gear Online's lines and buttons around it
static bool framed_top() { if (s_mgo_on != 10) return false; mgo_where(); return true; }
static bool pressed(uint8_t *m, uint64_t what) { return (uint8_t)ask<uint64_t>(n64(m, 0x10), 0x30, what); }
int gear_held(); static int stepped(uint8_t *m) // 1 up, 2 down, 3 left, 4 right. Again and again while it is held
{
    static const uint64_t E[4] = { 0x73d6d044f980ull, 0xbe0a2539f04dull, 0x6fef43d6b862ull, 0x586ebb2a56c4ull }; static int held; static DWORD next; const DWORD now = GetTickCount(); for (int i = 0; i < 4; i++) if (pressed(m, E[i])) { held = i + 1; next = now + 400; return i + 1; }
    if (!held || !(gear_held() & 1 << (held - 1))) { held = 0; return 0; } if ((LONG)(now - next) < 0) return 0; next = now + 110; return held;
}
enum { MGO_STEP = 0x20 }; // a step that the game's menu doesn't know: it only goes on with what it does in all of them, such as turning the avatar
static void mgo_top(uint8_t *) { mgo_where(); }
static bool mgo_open(uint8_t *m, int slot)
{
     if (!s_mgo.ok) return false; s_slot = slot; items_take(slot); s_drawn = s_worn; const int n = (int)s_items.size(); s_m_at = s_item_on; s_m_top = std::max(0, std::min(s_item_on - 3, n - 7)); s_item_row = s_item_on; s_item_since = GetTickCount(); list_shut(m); if (!s_mgo_on) put("editor: Metal Gear Online's list is open, %d pieces", n);
    n32(m, 0x70) = MGO_STEP; n32(m, 0x7c0) = ITEMS; mgo_show(1); mgo_top(m); return true;
}
static bool mgo_open_moves(uint8_t *m)
{
    if (!s_mgo.ok || !s_mgo.moves || moves_n() < 2) return false; list_shut(m); if (!s_mgo_on) put("editor: Metal Gear Online's gestures are open, %d", moves_n()); s_m_at = std::max(1, std::min(s_v_list, moves_n() - 1)); s_m_top = std::max(0, std::min(s_v_first, moves_n() - 7)); if (s_m_at < s_m_top || s_m_at > s_m_top + 6) s_m_top = std::max(0, std::min(s_m_at - 3, moves_n() - 7)); s_drawn = s_worn; n32(m, 0x70) = MGO_STEP; n32(m, 0x7c0) = ITEMS; mgo_show(6); mgo_top(m); return true;
}
static bool mgo_open_view(uint8_t *m, int row) // all four kinds
{
    if (!s_mgo.ok) return false; list_shut(m); if (!s_mgo_on) put("editor: Metal Gear Online's overview is open"); s_m_at = row; s_slot = MGO_ORDER[row]; s_drawn = s_worn; n32(m, 0x70) = MGO_STEP; n32(m, 0x7c0) = ITEMS; mgo_show(3); mgo_top(m); return true;
}
static bool mgo_open_first(uint8_t *m, int row); static bool s_listed, s_sex_next, s_sex_left, s_first_left; static int s_first_row = -1; /* where the cursor was when something was asked */ // the game's list was open once; the page for him or her comes first; it was left, and that may be asked about
static bool mgo_open_first(uint8_t *m, int row) // what can be customized
{
    if (!s_mgo.ok || !s_mgo.first) return false; list_shut(m); s_m_at = row >= 0 && row < 6 ? row : 0; s_first_left = false; s_first_row = -1; s_drawn = s_worn; n32(m, 0x70) = MGO_STEP; n32(m, 0x7c0) = ITEMS; mgo_show(7); mgo_top(m); return true;
}
static void mgo_leave(uint8_t *m, int page, int row) { mgo_show(framed(page) ? 10 : 0); hint(0); n32(m, 0x70) = 6; go(m, 6); on_page(m, page, row); if (!s_listed) n32(m, 0x78) = 5; s_listed = true; } // to a page of the game's own kind
static void mgo_close(uint8_t *m, int row = R_GEAR) { if (mgo_open_first(m, row)) return; mgo_show(0); hint(0); n32(m, 0x70) = 6; go(m, 6); on_page(m, START, row); if (!s_listed) n32(m, 0x78) = 5; s_listed = true; }
static bool mgo_open_sex(uint8_t *m) // whom to customize, before everything else
{
    if (!s_mgo.ok || !s_mgo.both || !gear_can_woman()) return false; list_shut(m); s_m_at = s_she; s_item_since = GetTickCount(); n32(m, 0x70) = MGO_STEP; n32(m, 0x7c0) = ITEMS; mgo_show(4); mgo_top(m); put("editor: him or her is asked, it is %s", s_she ? "her" : "him"); return true;
}
static int s_next_slot = -1; static LONG s_next_after; int gear_edit_tab() { for (int i = 0; i < 4; i++) if (WEAR_ORDER[i] == s_slot) return i; return 0; }
static void items_menu(uint8_t *m, int row, bool ok, bool back) // true as in Metal Gear Online: OK equips, and leaving takes off what was only tried on
{
    const DWORD now = GetTickCount(); const int n = (int)s_item_rows.n; if (s_next_slot >= 0) { if (s_polls - s_next_after < 2) return; const int to = s_next_slot; s_next_slot = -1; items_open(m, to); return; }
    if (row < 0 || row >= n) return; if (row != s_item_row) s_item_row = row, s_item_since = now; else if (now - s_item_since > 300) item_try(row);
    const Item it = item(row); const bool there = row == s_item_shown && wears(s_slot, it.id), shades = there && wear_colours(); const LONG p = InterlockedExchange(&s_press, 0); hint((shades ? 32 : 0) | 64);
    auto equip = [&] { item_try(row); if (s_item_on != row) { s_item_on = row; InterlockedIncrement(&s_worn); wear_want(W_SETTLE, 0, 0); put("editor: %s is equipped", it.name.c_str()); } };
    if (p & 192) { item_try(s_item_on); int at = gear_edit_tab(); at = (at + (p & 128 ? 1 : 3)) & 3; s_next_after = s_polls; s_next_slot = WEAR_ORDER[at]; menu_sound(m, 8); return; }
    if (p & 32 && shades) { equip(); piece_rows(); if (s_piece.n) { s_drawn = s_worn; s_piece.text[3] = T_SLOT + s_slot; menu_sound(m, 9); to_page(m, PIECE, 0); return; } }
    if (ok) { equip(); menu_sound(m, 9); return; } if (back) { item_try(s_item_on); to_page(m, GEAR, gear_edit_tab()); }
}
static void use_this(uint8_t *m) { n32((uint8_t *)n64(m, 0x48), 0x50) = 1; ((void (*)(uint8_t *, float, float, float))(s_ed_exe + 0x1629710))(m - 0x20, 0, 0, 0); go(m, 12); n32(m, 0x7c0) = START; }
static int s_own_page = START, s_own_row; // where to go on after the face
static void mgo_colours(int which) { s_m_which = which; const int n = (int)wear_count(shade_id()); s_m_at = s_m_had[which]; s_m_top = std::max(0, std::min(s_m_at / 5 - 3, (n + 4) / 5 - 8)); s_item_since = GetTickCount(); s_item_row = s_m_at; s_m_drawn = s_worn; mgo_show(2); }
static void mgo_redraw() { s_m_help = -1; if (s_mgo_on >= 4) return; if (s_mgo_on != 2) mgo_sides(s_mgo.tab[0], s_mgo.tab[6], 0); else if (s_m_kinds == 3) mgo_sides(s_mgo.swatch[0], s_mgo.swatch[3], 4); }
static void mgo_menu(uint8_t *m) // OK equips, and leaving takes off what was only tried on
{
    if (!s_other && InterlockedExchange(&s_again, 0)) { s_sex_next = s_mgo_on == 4; s_own_page = START; s_own_row = s_sex_next ? 0 : s_mgo_on == 7 ? s_m_at : s_mgo_on > 4 ? R_MOVES : R_GEAR; mgo_show(0); leave_to(m, 1); } if (leaving(m)) return; if (!s_mgo_on || s_mgo_on == 10) { mgo_close(m, s_first_row >= 0 ? s_first_row : R_GEAR); return; } // such as after a no to going out: it goes back to the step it came from
    if (s_next_slot >= 0) { if (s_polls - s_next_after < 2) return; const int to = s_next_slot; s_next_slot = -1; if (to < 4) mgo_open(m, to); else mgo_open_view(m, to - 4); return; } if (asking()) { InterlockedExchange(&s_press, 0); hint(256); return; }
    const DWORD now = GetTickCount(); const bool ok = pressed(m, 0x31443165e927ull), back = !ok && pressed(m, 0x26b0735eeae0ull); LONG p = InterlockedExchange(&s_press, 0); const int to = stepped(m);
    static DWORD side; if (pressed(m, 0xd973f4bc8728ull)) p |= 64; if (pressed(m, 0xb420cfb11a5bull)) p |= 128; if (p & 192) { if (now - side < 200) p &= ~192; else side = now; } // the game's own LB and RB, and those that Cipher sees: the same press counts once
    auto next = [&](int slot) { s_next_after = s_polls; s_next_slot = slot; }; auto help = [&](int page, const std::string &line, int what) { page = page * 4096 + what; if (page != s_m_help) s_m_help = page, mgo_help(line, what); };
    static int kind = -1, again; static DWORD since; if (const int k = pad_kind(); k != kind) kind = k, again = 3, since = now, mgo_redraw(); else if (again && now - since > 250) again--, since = now, mgo_redraw(); // keys or buttons: the game notices it by itself, and can be a little later
    if (s_mgo_on == 4) { // the one under the cursor comes, as there
        hint(256); help(3, mgo_say(0xe1cba1cf, "Select your gender."), 0); auto be = [&] { const bool her = s_m_at == 1; if (s_she == her) return; s_she = her; s_voiced[her] = -2; wear_want(W_BODY, 0, her); put("editor: the other body, %s", her ? "her" : "him"); };
        if (to == 1 || to == 2) { s_m_at ^= 1; s_item_since = now; menu_sound(m, 8); mgo_sex(false); } else if (now - s_item_since > 400) be();
        if (ok) { be(); menu_sound(m, 9); mgo_close(m, R_FACE); } else if (back) { menu_sound(m, 10); mgo_show(0); hint(0); s_sex_left = true; n32(m, 0x70) = ((int (*)(uint8_t *, int))(s_ed_exe + 0x1628b30))(m - 0x20, 6); } return;
    }
    if (s_mgo_on == 7) {
        const bool named = own_name_at() != nullptr; hint(256 | (named ? 32 : 0)); help(6, "", named ? H_NAME : 0); if (g_typing) return; if (p & 32 && named) { name_start(4); menu_sound(m, 9); return; }
        if (to == 1 || to == 2) { s_m_at = (s_m_at + (to == 2 ? 1 : 5)) % 6; menu_sound(m, 8); mgo_main(false); } const int row = s_m_at;
        if (back) { menu_sound(m, 10); if (mgo_open_sex(m)) return; mgo_show(0); hint(0); s_first_left = true; s_first_row = row; n32(m, 0x428) &= ~2; n32(m, 0x70) = ((int (*)(uint8_t *, int))(s_ed_exe + 0x1628b30))(m - 0x20, 6); return; } if (!ok) return; menu_sound(m, 9);
        if (row == R_FACE) { s_own_page = START; s_own_row = R_FACE; mgo_show(0); leave_to(m, 2); } else if (row == R_VOICE) mgo_leave(m, VOICES, 0); else if (row == R_GEAR) mgo_open_view(m, 0); else if (row == R_MOVES) { if (!mgo_open_moves(m)) mgo_leave(m, P_MOVES, 0); } else if (row == R_PRESETS) mgo_leave(m, PRESETS, 0);
        else { mgo_show(10); help(7, "", 0); hint(0); use_this(m); s_first_row = R_USE; } return;
    }
    if (s_mgo_on == 5) {
        const int n = moves_n(); const bool there = wheel_on(); hint(32 | 256 | 512); help(4, mgo_say(0, "Select an action."), (s_m_at ? H_LOOK : 0) | (there ? H_NO_WHEEL : H_WHEEL)); if (s_drawn != s_worn) { s_drawn = s_worn; mgo_moves(true); }
        if (to == 1 || to == 2) { const int top = s_m_top; s_m_at = (s_m_at + (to == 2 ? 1 : n - 1)) % n; if (s_m_at < s_m_top) s_m_top = s_m_at; if (s_m_at > s_m_top + 6) s_m_top = s_m_at - 6; menu_sound(m, 8); mgo_moves(top != s_m_top); s_v_list = s_m_at; s_v_first = s_m_top; }
        if (p & 512) { wear_want(W_GESTURE, 8, !there); menu_sound(m, 9); return; } if (p & 32) { const int g = gesture_find(move_at(s_m_at).id); if (g >= 0 && s_m_at) { if (gesture_stands()) InterlockedExchange(&s_show, g); else world_gesture(g); menu_sound(m, 9); } return; }
        if (ok) { wear_want(W_GESTURE, PLACE[s_v_at], s_m_at); menu_sound(m, 9); put("editor: gesture %s goes %s", move_at(s_m_at).id.c_str(), PLACES[s_v_at]); } else if (back) menu_sound(m, 10); if (ok || back) mgo_show(6); return;
    }
    if (s_mgo_on == 6) { // where first, and then which one, as in Metal Gear Online
        const bool there = wheel_on(); const int has = move_on(PLACE[s_v_at]); hint(32 | 256 | 512); help(5, mgo_say(0, "Select a slot."), (has ? H_LOOK : 0) | (there ? H_NO_WHEEL : H_WHEEL)); if (s_drawn != s_worn) { s_drawn = s_worn; mgo_choose(); }
        if (to) { static const int G[3][3] = { { 8, 1, 2 }, { 7, 0, 3 }, { 6, 5, 4 } }; int y = 1, x = 1; for (int i = 0; i < 9; i++) if (G[i / 3][i % 3] == s_v_at) y = i / 3, x = i % 3; const int ny = std::max(0, std::min(2, y + (to == 1 ? -1 : to == 2 ? 1 : 0))), nx = std::max(0, std::min(2, x + (to == 3 ? -1 : to == 4 ? 1 : 0))); if (G[ny][nx] != s_v_at) { s_v_at = G[ny][nx]; menu_sound(m, 8); mgo_choose(); } }
        if (p & 512) { wear_want(W_GESTURE, 8, !there); menu_sound(m, 9); return; } if (p & 32) { const int g = gesture_find(move_at(has).id); if (g >= 0 && has) { if (gesture_stands()) InterlockedExchange(&s_show, g); else world_gesture(g); menu_sound(m, 9); } return; }
        if (ok) { const int n = moves_n(); s_m_at = std::max(0, std::min(has, n - 1)); s_m_top = std::max(0, std::min(s_m_at - 3, n - 7)); menu_sound(m, 9); mgo_show(5); } else if (back) { menu_sound(m, 10); mgo_close(m, R_MOVES); } return;
    }
    auto turn = [&](int at) { at = (at + (p & 128 ? 1 : 4)) % 5; menu_sound(m, 8); next(at ? MGO_ORDER[at - 1] : 4); }; // the overview comes first, then the four kinds
    if (s_mgo_on == 3) {
        hint(32 | 64 | 256); help(1, mgo_line(4), g_set.free_gear ? H_BOUND : H_FREE); if (p & 32) { // everything with everything. What that does is explained once
            menu_sound(m, 9); if (g_set.free_gear || g_set.free_told) wear_want(W_FREE, 0, !g_set.free_gear); else ask_start(-1, "Bypass limitations (experimental)\n\nGear goes together as in Metal Gear Online. With this on,\neverything can be worn with everything, but pieces can\nclip into each other or look wrong.\n\nDo you want to turn it on?"); return; }
        if (s_drawn != s_worn) { s_drawn = s_worn; mgo_view(true); }
        if (p & 192) { turn(0); return; } if (to == 1 || to == 2) { s_m_at = (s_m_at + (to == 2 ? 1 : 3)) & 3; s_slot = MGO_ORDER[s_m_at]; menu_sound(m, 8); mgo_view(false); }
        if (ok) { menu_sound(m, 9); next(MGO_ORDER[s_m_at]); } else if (back) { menu_sound(m, 10); mgo_close(m); } return;
    }
    if (s_mgo_on == 1) {
        const int n = (int)s_items.size(); int at = 0; while (at < 3 && MGO_ORDER[at] != s_slot) at++; if (n < 1) { mgo_close(m); return; }
        if (to == 1 || to == 2) { const int top = s_m_top; s_m_at = (s_m_at + (to == 2 ? 1 : n - 1)) % n; if (s_m_at < s_m_top) s_m_top = s_m_at; if (s_m_at > s_m_top + 6) s_m_top = s_m_at - 6; s_item_row = s_m_at; s_item_since = now; menu_sound(m, 8); mgo_items(top != s_m_top); } else if (now - s_item_since > 300) item_try(s_m_at);
        const Item it = item(s_m_at); const bool there = s_m_at == s_item_shown && wears(s_slot, it.id); const int shades = there ? wear_colours() : 0; static int waits = -1; if (waits != s_m_at) waits = -1; /* its colours were asked for before it was on */ hint((it.many ? 32 : 0) | 64 | 256 | 512); help(8 + s_slot, mgo_line(s_slot & 3), H_OFF | (it.many ? H_COLOURS : 0));
        auto equip = [&] { item_try(s_m_at); if (s_item_on != s_m_at) { s_item_on = s_m_at; InterlockedIncrement(&s_worn); mgo_items(true); wear_want(W_SETTLE, 0, 0); put("editor: %s is equipped", it.name.c_str()); } };
        if (p & 512) { wear_want(W_NONE, 0, 0); menu_sound(m, 9); next(s_slot); return; } if (p & 192) { item_try(s_item_on); turn(at + 1); return; }
        if (p & 32 && it.many && !shades) { equip(); waits = s_m_at; menu_sound(m, 9); return; } if ((p & 32 || waits >= 0) && shades) { waits = -1; equip(); s_m_kinds = shades; for (int i = 0; i < 2; i++) s_m_had[i] = shades >> i & 1 ? wear_at(I_COLOUR + i) : 0; menu_sound(m, 9); mgo_colours(shades & 1 ? 0 : 1); return; }
        if (ok) { equip(); menu_sound(m, 9); } else if (back) { item_try(s_item_on); menu_sound(m, 10); next(4 + at); } return;
    }
    const uint32_t id = shade_id(); const int n = (int)wear_count(id); const int first = wear_own(id); hint((s_m_kinds == 3 ? 64 : 0) | 256 | (first >= 0 ? 512 : 0)); help(2, mgo_say(0x1c208604, "Customize the color of your gear."), first >= 0 ? H_RESET : 0); auto shade = [&](int i) { if (i < n && wear_at(id) != i) wear_ask(id, i); };
    if (to) { const int top = s_m_top, k = s_m_at + (to == 1 ? -5 : to == 2 ? 5 : to == 3 ? -1 : 1); if (k >= 0 && k < n) s_m_at = k; else if (to == 2 && s_m_at / 5 < (n - 1) / 5) s_m_at = n - 1; const int line = s_m_at / 5; if (line < s_m_top) s_m_top = line; if (line > s_m_top + 7) s_m_top = line - 7; s_item_since = now; menu_sound(m, 8); mgo_tiles(top != s_m_top); } else if (now - s_item_since > 300) shade(s_m_at);
    if (p & 512 && first >= 0) { shade(first); s_m_had[s_m_which] = s_m_at = first; s_m_top = std::max(0, std::min(first / 5 - 3, (n + 4) / 5 - 8)); s_item_since = now; menu_sound(m, 9); mgo_tiles(true); put("editor: its own color again"); return; } // the one that it comes with
    if (p & 192 && s_m_kinds == 3) { shade(s_m_had[s_m_which]); menu_sound(m, 8); mgo_colours(!s_m_which); return; }
    if (ok) { shade(s_m_at); s_m_had[s_m_which] = s_m_at; menu_sound(m, 9); mgo_tiles(true); } else if (back) { shade(s_m_had[s_m_which]); menu_sound(m, 10); s_item_since = now; s_m_at = s_item_on; s_m_top = std::max(0, std::min(s_item_on - 3, (int)s_items.size() - 7)); mgo_show(1); }
}
static void frame_help(int what) // the buttons under the line, for the game's own lists
{
    static int kind = -1, again; static DWORD since; const DWORD now = GetTickCount(); if (const int k = pad_kind(); k != kind) kind = k, again = 3, since = now, s_m_help = -1; else if (again && now - since > 250) again--, since = now, s_m_help = -1; const int key = 8 * 4096 + what; if (key != s_m_help) s_m_help = key, mgo_help("", what);
}
static int page_now(uint8_t *m) { return n32(m, 0x7c0); } static int row_now(uint8_t *m) { return n32(m, 0x44c) + n32(m, 0x450); }
static void dress_menu(uint8_t *m) // the side with the avatar as it is: at full height, in its clothes
{
    const int step = n32(m, 0x70), page = n32(m, 0x7c0); if (step == 4 && n32(m, 0x74) == 6) s_list_on = true; if (step == 1) { s_list_on = s_start_on = false; o_menu(m); if (n32(m, 0x70) == 2 && n32(m, 0x74) == 5) { s_she = g_set.woman && gear_can_woman(); s_press = 0; go(m, 6); on_page(m, s_own_page, s_own_row); n32(m, 0x78) = 5; s_own_page = START; s_own_row = 0; s_start_on = true; put("editor: its own page is open, for %s", s_she ? "her" : "him"); mgo_find(m); s_listed = s_sex_left = s_first_left = false; s_first_row = -1; const bool first = s_sex_next; s_sex_next = false; if (!(first && mgo_open_sex(m)) && !(page_now(m) == START && mgo_open_first(m, row_now(m)))) s_listed = true; } return; }
    if (s_start_on) { const float *a = (const float *)(m + 0xa0); const int k = page == ITEMS && s_mgo_on == 7 ? 1 : page == ITEMS && s_mgo_on > 4 ? 10 : page == ITEMS && s_mgo_on == 4 ? 9 : page == ITEMS && s_mgo_on == 3 ? 4 + (s_m_at & 3) : page == VOICES ? 2 : (page != PIECE && page != ITEMS) || s_slot == 3 ? 1 : s_slot == 2 ? 3 : s_slot == 1 ? 8 : 2; cam_stage({ k, a[0], a[1] }); }
    if (step == 2 && s_start_on && n32(m, 0x74) == 6 && page == START && !s_other && !asking() && !s_sex_left && mgo_open_first(m, s_first_row >= 0 ? s_first_row : row_now(m))) return; // without the game's list in between
    if (s_sex_left && step == 6) { s_sex_left = false; if (mgo_open_sex(m)) return; } // no, it isn't left
    if (step == 6 && (s_first_left || (page == START && !s_other && !asking())) && mgo_open_first(m, s_first_row >= 0 ? s_first_row : row_now(m))) return; // it isn't left, or something was asked
    if (step == 6 && !s_mgo_on && framed(page) && !s_other) mgo_show(10);
    if (s_mgo_on == 10 && step != MGO_STEP) { if (step == 0 || step == 1 || step == 13) mgo_show(0); else crumb_place(true); } // the question is on
    if (step == MGO_STEP) { crumb_place(true); mgo_menu(m); if (n32(m, 0x70) == MGO_STEP) o_menu(m); return; }
    if (step == 6 && page >= START && page <= ITEMS) {
        n32(m, 0x428) |= 2; if (!s_other && InterlockedExchange(&s_again, 0)) { s_own_page = page == PIECE || page == ITEMS ? GEAR : page; leave_to(m, 1); } if (leaving(m)) return; if (asking()) { hint(0); return; } const int row = n32(m, 0x44c) + n32(m, 0x450); s_hint_row = row; if (s_mgo_on == 10 && framed(page)) frame_help(page == VOICES ? H_VOICE : H_SAVE | (wear_used(row) ? H_NAME_Y : 0)); if (page != ITEMS) hints(m, (s_mgo_on == 10 ? 256 : 0) | (page == START ? own_name_at() ? 2048 : 0 : page == VOICES ? 4 : page == PRESETS ? 8 | (wear_used(row) ? 2048 : 0) : page == P_MOVES && row > 0 ? 16 : 0)); wear_lines(m, page); if (n32(m, 0x70) != 6) return;
        const bool ok = on_list(m, 0xc340b1c864d4ull), back = !ok && on_list(m, 0xfc664c0c2666ull); const bool her = s_she;
        if (page == START && ok) {
            if (row == R_FACE) { s_own_page = START; s_own_row = R_FACE; leave_to(m, 2); }
            else if (row == R_VOICE) to_page(m, VOICES, 0); else if (row == R_GEAR && mgo_open_view(m, 0)) return; else if (row == R_GEAR) { for (int i = 0; i < 4; i++) { s_gear.row[i] = s_gear.row[G_NONE]; if (swatch_any()) s_gear.row[i].kind = 2, s_gear.row[i].id = I_SLOT + WEAR_ORDER[i]; } to_page(m, GEAR, 0); } else if (row == R_MOVES && mgo_open_moves(m)) return; else if (row == R_MOVES) to_page(m, P_MOVES, 0); else if (row == R_PRESETS) to_page(m, PRESETS, 0);
            else if (row == R_USE) { list_shut(m); use_this(m); }
            return;
        }
        if (page == START && back && mgo_open_sex(m)) { menu_sound(m, 10); n32(m, 0x428) &= ~2; hint(0); return; }
        if (page == START && back) { n32(m, 0x428) &= ~2; n32(m, 0x70) = ((int (*)(uint8_t *, int))(s_ed_exe + 0x1628b30))(m - 0x20, 6); return; }
        if (page == VOICES) { if (ok) return; if (back) { if (s_voiced[her] != -2 || s_pitched[her] != -9) wear_want(W_VOICE, pitch_of(her), voice_of(her)); to_page(m, START, R_VOICE); return; } }
        if (page == GEAR) {
            if (ok) { if (row >= 0 && row < 4) items_open(m, WEAR_ORDER[row]); else if (row == G_NONE) wear_want(W_NONE, 0, 0); return; }
            if (back) { to_page(m, START, R_GEAR); return; } }
        if (page == ITEMS) { items_menu(m, row, ok, back); if (ok || back || n32(m, 0x70) != 6) return; }
        if (page == PIECE) { if (ok && row >= (int)s_piece.n) return; if (back) { items_open(m, s_slot); return; } } // a colour: the game opens its grid
        if (page == P_MOVES) { if (back) { to_page(m, START, R_MOVES); return; } if (ok) return; }
        if (page == PRESETS) { if (back) { to_page(m, START, R_PRESETS); return; } if (ok) { if (row >= 0 && row < 4 && wear_used(row)) { wear_want(W_WEAR, 0, row); s_his_new = false; s_voiced[her] = -2; s_pitched[her] = -9; menu_sound(m, 9); } else menu_sound(m, 10); return; } }
    } else hint(0);
    o_menu(m); if (!n32(m, 0x70)) s_start_on = false;
}
static void face_back(uint8_t *m) // from the face to the rest, with what was made
{
    if (uint8_t *e = s_edits) { uint8_t b[77]; values(e, b); if (!s_opened.there || memcmp(b, s_opened.b, 77)) { const bool her = hers(); { std::lock_guard<std::mutex> lk(s_made_mtx); from_values(s_made, b, her); } InterlockedExchange(&s_made_new, her ? 1 : 2); if (!her) s_his_new = true; put("editor: %s face was changed", her ? "her" : "his"); } } leave_to(m, 1);
}
static void h_menu_in(uint8_t *m)
{
    if (g_dress && !(m[0x84] & 1)) return dress_menu(m);
    const int step = n32(m, 0x70); if (m[0x84] & 1 || !(g_edit || hers()) || !gear_dress_can()) { s_start_on = false; return o_menu(m); }
    if (step == 1) { s_start_on = false; o_menu(m); if (n32(m, 0x70) == 2 && n32(m, 0x74) == 5) { s_before.there = false; s_press = 0; s_start_on = true; put("editor: the face is open, for %s", hers() ? "her" : "him"); } return; }
    if (!s_start_on) { o_menu(m); if (step == 7 && n32(m, 0x70) == 2 && n32(m, 0x74) == 5) s_start_on = true; return; } // a first face was chosen
    if (step == 5) {
        if (leaving(m)) return; if (!m[0x8d]) hints(m, 1 | 2);
        if (!m[0x8d] && (ask<uint64_t>(n64(m, 0x10), 0x30, 0x26b0735eeae0ull) & 0xff || (!m[0x88] && !n32(m, 0x98) && ask<uint64_t>(n64(m, 0x10), 0x30, 0x31443165e927ull) & 0xff))) { menu_sound(m, 10); face_back(m); return; }
        o_menu(m); if (n32(m, 0x70) == 2 && n32(m, 0x74) == 12) { n32((uint8_t *)n64(m, 0x48), 0x50) = 0; n32(m, 0x74) = 5; } return;
    }
    o_menu(m); if (!n32(m, 0x70)) s_start_on = false;
}
static void write_on(uint64_t ui, uint64_t node, uint64_t font, const char *t) { ask<uint64_t>(ui, 0x708, node, font, t, (uint8_t)1); }
static void h_row(uint8_t *r, uint8_t how)
{
    o_row(r, how); const int page = n32(r, 0x170), i = n32(r, 0x174); if (i < 0 || page < START || page > ITEMS || i >= (int)h_rows(page)->n) return; const uint64_t ui = n64(r, 0x38), font = n64(r, 0x58), at = n64(r, 0x158); const Row &row = h_rows(page)->row[i]; const int k = at ? *(int *)(at + 0x18) + *(int *)(at + 0x14) : 0;
    auto big = [&](const std::string &t) { write_on(ui, n64(r, 0x98), font, keep_text(t)); ask<uint64_t>(ui, 0x2e8, n64(r, 0x98), 0xffffffffu); }; // white
    auto name = [&](const char *t) { ask<uint64_t>(ui, 0x718, r, n64(r, 0x68), font, t, (uint8_t)1, (uint8_t)0); }; auto value = [&](const std::string &t) { write_on(ui, n64(r, 0xa0), font, keep_text(t)); };
    if (page == START) { const char *const T[] = { "Edit Face", "Voice", "Gear", "Gestures", "Presets", "Use This Avatar" }; big(T[i]); }
    auto pictured = [&](const std::string &id, const std::string &t, const std::string &under) { name(keep_text(t)); write_on(ui, n64(r, 0x88), font, keep_text(under)); ask<uint64_t>(ui, 0x2e8, n64(r, 0x90), picture_of(id, she()) ? 0xffffffffu : 0x00ffffffu); }; // nothing to show: the picture is see-through
    if (page == GEAR) { static const char *const T[] = { "Outfit", "Headgear", "Eyewear", "Chest", "Take Everything Off" }; const std::string n = i < 4 ? wear_now(WEAR_ORDER[i]) : ""; if (row.kind == 2) pictured(wear_id(WEAR_ORDER[i]), T[i], n); else big(n.empty() || n == "None" ? T[i] : std::string(T[i]) + ": " + n); }
    if (page == ITEMS) { const Item it = item(i); if (row.kind == 2) pictured(it.id, it.name, i == s_item_on ? "Equipped" : ""); else big(it.name + (i == s_item_on ? " (Equipped)" : "")); }
    if (page == PRESETS) { const std::string l = wear_label(i); big(wear_used(i) && !l.empty() ? l : "Preset " + std::to_string(i + 1) + (wear_used(i) ? "" : " (Empty)")); }
    if (page == PIECE) name(row.id == I_COLOUR ? "Color" : "Second Color");
    if (page == P_MOVES) { static const char *const T[] = { "Gesture Wheel", "Up", "Up Right", "Right", "Down Right", "Down", "Down Left", "Left", "Up Left" }; name(T[i]); value(wear_text((uint32_t)row.id, k)); }
    if (page == VOICES && i == V_PITCH) name("Voice Pitch");
    if (page == VOICES && i == V_TYPE) { name("Voice Type"); if (!she()) { static const char *const T[5] = { "Snake", "Type 1", "Type 2", "Type 3", "Type 4" }; if (k >= 0 && k < 5) value(T[k]); } } // he can have Snake's too
}
static void h_head(uint8_t *me, uint64_t *title, uint64_t *under)
{
    o_head(me, title, under); const int page = n32(me, 0x7e0); if (page < START || page > ITEMS) return; static const char *const SLOT[GEAR_SLOTS] = { "Headgear", "Eyewear", "Chest", "Outfit" };
    const char *t = page == VOICES ? "Voice" : page == GEAR ? "Gear" : page == PIECE || page == ITEMS ? SLOT[s_slot] : page == P_MOVES ? "Gestures" : page == PRESETS ? "Presets" : she() ? "Avatar (Female)" : "Avatar (Male)";
    const char *u = page == START ? "Change the avatar's body, face, voice and gear." : page == GEAR ? "Choose what the avatar wears." : page == ITEMS ? s_slot == 3 ? "Select your outfit." : s_slot == 0 ? "Select your headgear." : s_slot == 1 ? "Select your eyewear." : "Select your chest gear." : page == PIECE ? "Customize the color of your gear." : page == P_MOVES ? "Choose the gestures for the wheel." : page == PRESETS ? "Keep whole avatars and change between them." : nullptr;
    for (int i = 0; i < 2; i++) { write_on(n64(me, 0x30), title[i], n64(me, 0x78), t); if (u) write_on(n64(me, 0x30), under[i], n64(me, 0x78), u); }
}
// A field in the game's grid of colours: with the picture of the colour, instead of a plain one
typedef void (*TileFn)(uint8_t *); static TileFn o_tile;
static void h_tile(uint8_t *t)
{
    o_tile(t); const uint32_t id = n32(t, 0x78); if (id != I_COLOUR && id != I_SECOND) return; const int i = (n32(t, 0x20) + n32(t, 0x1c)) * n32(t, 0xc) + n32(t, 0x14) + n32(t, 0x10); uint64_t p = 0; uint32_t c = 0; if (!swatch_tile(wear_shade(id, i), &p, &c) || !p) p = 0;
    const bool on = i == wear_at(id); ask<uint64_t>(n64(t, 0x30), 0x2a8, n64(t, 0x60), (uint8_t)on); ask<uint64_t>(n64(t, 0x30), 0x2a8, n64(t, 0x68), (uint8_t)on); if (on) write_on(n64(t, 0x30), n64(t, 0x68), n64(t, 0x48), "E"); /* no numbers, only the one that is on has a mark */ if (!p || i >= (int)wear_count(id)) return;
    ask<uint64_t>(n64(t, 0x30), 0x2e8, n64(t, 0x58), 0xffffffffu); ask<uint64_t>(n64(t, 0x30), 0x518, n64(t, 0x58), p, 0xcafb3bbf9889ull);
}
// Its side for clothes has the avatar as he or she is dressed, and the face editor leaves that one alone: it doesn't take hold of the model, and says that it did
static EditFn o_begin; static uint8_t *s_begin; static DWORD s_begin_at; static bool packs_quiet() { const DWORD now = GetTickCount(); const int st = player_state(); return now - g_pack_read >= 300 && (st != 2 || now - g_pack_read >= 1500); } typedef uint8_t (*BegunFn)(uint8_t *); static BegunFn o_begun; static void h_begin(uint8_t *e) { s_begin = nullptr; if (g_dress) { static int said; if (said++ < 5) put("editor: the face editor waits"); return; } s_begin_at = GetTickCount(); if (packs_quiet()) o_begin(e); else s_begin = e, put("editor: the avatar is still being loaded, it waits"); }
// It takes its models out of the avatar's packs. When those are just being read again, they are not there: it crashed
static uint8_t h_begun(uint8_t *e) { if (g_dress) return 1; if (s_begin == e) { if (!packs_quiet() && GetTickCount() - s_begin_at < 5000) return 0; s_begin = nullptr; put("editor: it goes on after %lu ms", GetTickCount() - s_begin_at); o_begin(e); return 0; } return o_begun(e); }
static bool s_pages_ok; bool gear_dress_can() { return g_set.customize && s_pages_ok && gear_can_woman() && look_can_face() && mgo_there(); }
static void start_hook(uint8_t *b, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t M[14] = { 0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x57, 0x41, 0x55, 0x49, 0x8d, 0x6b, 0xc8, 0x48, 0x81 }, R[14] = { 0x40, 0x53, 0x41, 0x54, 0x41, 0x56, 0x48, 0x81, 0xec, 0x80, 0, 0, 0, 0x8b }, H[17] = { 0x48, 0x89, 0x74, 0x24, 0x18, 0x4c, 0x89, 0x74, 0x24, 0x20, 0x41, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48 };
    static const struct { uint32_t at; uint8_t is[6]; } IS[] = { { 0x162c440, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20 } }, { 0x162c380, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20 } }, { 0x16299a0, { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20 } }, { 0x1629710, { 0x0f, 0x57, 0xc0, 0x0f, 0x2f, 0xd8 } }, { 0x1628b30, { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x57 } } };
    for (auto &i : IS) if (memcmp(b + i.at, i.is, 6)) { put("! editor: it can't have its own page in this version (%x)", i.at); return; } const uint64_t was = (uint64_t)b + 0x162c520; if (memcmp(b + 0x162c520, M, 14) || memcmp(b + 0x1628da0, R, 14) || memcmp(b + 0x1629860, H, 17) || *(uint64_t *)(b + 0x2432f80) != was || *(uint64_t *)(b + 0x2433000) != was) { put("! editor: it can't have its own page in this version"); return; }
    memcpy(&s_start, s_rows[7], sizeof s_start); s_start.text[3] = T_NONE; s_start.text[4] = 0xbf169f98; s_start.n = R_ROWS; for (int i = 0; i < R_ROWS; i++) s_start.row[i] = { s_rows[3]->row[0].text, 0xbf169f98, 4, s_rows[3]->row[0].id }; if (s_rows[3]->row[0].kind != 4) return;
    s_voices = s_start; s_voices.n = V_ROWS; s_voices.text[3] = T_VOICE; s_voices.row[V_TYPE] = { s_rows[0]->row[3].text, 0xbf169f98, 3, I_VOICE }; s_voices.row[V_PITCH] = { s_rows[3]->row[1].text, 0xbf169f98, 0, I_PITCH }; s_gear = s_start; s_gear.n = G_ROWS; s_gear.text[3] = T_GEAR; s_presets = s_start; s_presets.n = 4; s_presets.text[3] = T_PRESETS; s_piece = s_voices; s_piece.n = 1; s_piece.row[0] = s_voices.row[V_TYPE]; s_piece.row[0].id = I_PIECE; s_piece.row[0].text = T_TYPE;
    s_moves_page = s_voices; s_moves_page.n = 9; s_moves_page.text[3] = T_GESTURES; for (int i = 0; i < 9; i++) { s_moves_page.row[i] = s_voices.row[V_TYPE]; s_moves_page.row[i].id = i ? I_MOVE + i - 1 : I_MOVE + 8; }
    const uint64_t B = (uint64_t)b; { const uint64_t E = B + 0x22dbe20; if (*(uint64_t *)(E + 16) != B + 0xac6e00 || *(uint64_t *)(E + 51 * 8) != B + 0xac62b0) { put("! editor: it can't show clothes in this version"); return; } o_begin = (EditFn)(b + 0xac6e00); o_begun = (BegunFn)(b + 0xac62b0); uint64_t x = (uint64_t)h_begin; poke(b + 0x22dbe20 + 16, &x, 8); x = (uint64_t)h_begun; poke(b + 0x22dbe20 + 51 * 8, &x, 8); } if (*(uint64_t *)(b + 0x2433918) != B + 0x1630980 || *(uint64_t *)(b + 0x2433920) != B + 0x162fbe0 || *(uint64_t *)(b + 0x2433928) != B + 0x162f3a0) { put("! editor: it can't have its own page in this version (values)"); return; }
    o_set = (SetFn)(b + 0x1630980); o_get = (GetFn)(b + 0x162fbe0); o_index = (IndexFn)(b + 0x162f3a0); uint64_t v = (uint64_t)h_set; poke(b + 0x2433918, &v, 8); v = (uint64_t)h_get; poke(b + 0x2433920, &v, 8); v = (uint64_t)h_index; poke(b + 0x2433928, &v, 8);
    static const uint8_t TILE[16] = { 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x40, 0x8b, 0x71, 0x20, 0x48, 0x8b, 0xf9 }; if (memcmp(b + 0x1628c20, TILE, 16) || !(o_tile = (TileFn)hook(b + 0x1628c20, 16, (void *)h_tile))) put("! editor: the pictures of the colours can't be shown"); o_row = (RowFn)hook(b + 0x1628da0, 19, (void *)h_row); o_head = (HeadFn)hook(b + 0x1629860, 16, (void *)h_head); if (!o_row || !o_head) return; { static const uint8_t W[20] = { 0x48, 0x83, 0xec, 0x38, 0x44, 0x89, 0x4c, 0x24, 0x28, 0x44, 0x89, 0x44, 0x24, 0x20, 0x45, 0x33, 0xc0, 0x45, 0x33, 0xc9 }; if (memcmp(b + 0x1dabd50, W, 20) || !(o_window = (WindowFn)hook(b + 0x1dabd50, 14, (void *)h_window))) put("! editor: it can't have Metal Gear Online's screens in this version"); } s_pages_ok = true; o_menu = (MenuFn)(b + 0x162c520); const uint64_t f = (uint64_t)h_menu; poke(b + 0x2432f80, &f, 8); poke(b + 0x2433000, &f, 8);
}
// In the helicopter's mission the player sits. The game's scripts can play up to eight animations in a row. One with "hold" goes round until something else is asked
// for, and it is possible to go to another one of them, and from there to a third when it is over. So the avatar stands, and moves about now and then like in Metal Gear
// Online. The player's place is its middle, which is lower while sitting, so it has to be let go once to stand on the floor. It would crouch then, if not told to stand.
// Nothing of that is to be seen. An empty request waits for the end of the animation that is on, and sitting is 16 seconds long.
// Player.HeliSpaceToPrepareSpace is of no use here: after that, the game doesn't load any character until it is over
// As in Metal Gear Online, the avatar is first seen crouching, and gets up: when the editor opens, and after changing between him and her
enum { RISE_NO, RISE_DUE, RISE_CROUCH, RISE_UP }; static int s_rise; static bool s_rise_first, s_rise_gone, s_rise_off; static DWORD s_rise_at;
const char *gear_rise_clip() { const char *g = gesture_rise(); return s_rise_off ? nullptr : g ? g : "/Assets/tpp/motion/SI_game/fani/bodies/snap/snapnon/snapnon_q_idl_q2s_l.gani"; } // or the player's own
static bool s_stood; static bool stands_there() { return s_stood && (s_rise == RISE_NO || s_rise >= RISE_UP || (s_rise == RISE_DUE && !s_rise_gone)); } // the old one is there until the new one is being loaded
static DWORD s_there_since; static bool s_arms_on; int gear_seen() // for the picture: -1 not in the editor, 0 the avatar isn't there yet, 1 it is, 2 it is and gets up, 3 and that for the first time
{
    if (!g_edit_here || !g_dress) return -1; const int st = player_state(); return (st == 1 || st == 3) && stands_there() ? s_rise < RISE_UP ? 1 : s_rise_first ? 3 : 2 : 0;
}
int gear_arms(bool there) { return !s_arms_on ? -1 : stands_there() && there; } // without the avatar, its weapons would hang in the air
static bool move_go(int which) // what RequestToInterruptDirectMotion does: to that animation now, then to the first one
{
    static int can = -1; uint8_t *b = s_ed_exe; if (!b) return false; if (can < 0) { can = !memcmp(b + 0x9db4c0, "\x80\x0d\xe1\x0d\x24\x02\x08\x33\xc0\xc3", 10) && !memcmp(b + 0x11993f4, "\xf6\x85\x88\x03\x00\x00\x20\x0f", 8); if (!can) put("! editor: the animations of the player are not as expected"); } if (!can) return false;
    uint8_t *ask = b + 0x2c1bf20; const uint32_t who = 0; memcpy(ask + 0x150, &who, 4); ask[0x154] = (uint8_t)which; ask[0x155] = 0; ask[0x388] |= 0x20; InterlockedExchange(&s_cut, 1); return true;
}
// A gesture to look at, s_show. One animation has to be over before the game takes another, so the standing stops for it
static bool s_show_cut; static const char *show_step(int move, DWORD now) // null and s_show < 0: it is over
{
    enum { PLAYS = 5, FREE = 0x44 }; static int step, shown = -1; static DWORD at, stop; const int g = s_show; if (s_show_cut && (g != shown || step == 0)) { s_show = shown = -1; return nullptr; } if (g != shown) { shown = g; step = 0; at = now; stop = 0; }
    if (step == 0) { if (move == PLAYS) { if (now - at > 3000) { put("! editor: the standing doesn't stop for the gesture"); s_show = shown = -1; return nullptr; } if (stop && now - stop < 200) return nullptr; stop = mark(now); return "stop"; } step = 1; at = now; }
    if (step == 1) { if (move == PLAYS) { step = 2; at = now; return nullptr; } if (now - at > 1500) { put("! editor: the gesture didn't start (move %x)", move); s_show = shown = -1; return nullptr; } if (!stop || now - stop > 250) { stop = mark(now); world_gesture(g); } return move == FREE ? "up" : nullptr; }
    if (move == PLAYS && s_show_cut) { if (stop && now - stop < 200) return nullptr; stop = mark(now); return "stop"; } if (move == PLAYS && now - at < 15000) return nullptr; static int said; if (said++ < 12) put("editor: gesture %s took %.1f s", gesture_id(g), (now - at) / 1000.f); s_show = shown = -1; return nullptr;
}
static bool rise(int move, bool plays, DWORD now) // whether it is on. It is the last animation of what the script asked for
{
    if (!s_rise || !s_stood) return false; auto over = [&](const char *why) { if (why) put("! editor: the avatar doesn't get up: %s", why); s_rise = RISE_NO; cam_stage_hide(false); return false; }; const int crouch = 1 + (int)std::min<size_t>(gesture_idles().size(), 5); const DWORD t = now - s_rise_at;
    if (s_rise == RISE_DUE) { if (s_rise_off) return over(nullptr); if (!s_rise_gone) return t < 4000 ? false : over(nullptr); if (!plays) return t < 6000 ? false : over("it doesn't stand"); if (!move_go(crouch)) return over("the animations are not as expected"); s_rise = RISE_CROUCH; s_rise_at = now; return true; }
    if (move != 5) { s_rise_off = true; return over("the animation is over"); }
    if (s_rise == RISE_CROUCH && t >= 100 + (DWORD)(gesture_rise_from() * 1000)) { s_rise = RISE_UP; cam_stage_hide(false); static int n; if (n++ < 12) put("editor: the avatar gets up, %lu ms", t); } // until then it goes over from standing
    if (s_rise == RISE_UP && t >= 700 + (DWORD)(std::max(.6f, gesture_rise_takes()) * 1000)) { s_rise = RISE_NO; return false; } return true; // one after the other in one request: asking for another one in between waits for the end of the one that is on
}
const char *gear_stand(bool on) // what the script is to do now: "play", "stop", "up", or null
{
    enum { WAIT, ASKED, PLAYS }; enum { M_PLAYS = 5, M_FREE = 0x44 }; static int step, tries, falls, turn; static DWORD at, from, other, next, freed, begun, busy; static int body = -1; static int said; const DWORD now = GetTickCount(); if (g_dress) gesture_base(); // as in Metal Gear Online: 8 seconds, the first move, 12 seconds, the second one, and again
    if (!on) { step = WAIT; tries = falls = 0; s_there_since = other = freed = begun = 0; s_stood = s_arms_on = false; s_rise = RISE_NO; s_show = -1; if (g_dress) cam_stage_hide(true); return nullptr; } if (!begun) begun = mark(now); if (!s_stood && now - begun > 7000) { s_stood = true; put("! editor: the avatar doesn't stand yet"); } cam_stage_hide(!stands_there());
    const int st = player_state(), move = player_move(); if (st != 1 && st != 3) { s_there_since = 0; if (s_rise) s_rise = RISE_DUE, s_rise_gone = true, s_rise_at = now; return nullptr; } s_arms_on = true; { static DWORD told; const float up = cam_person_up(); if (!s_stood && now - begun < 3000 && now - told > 60) { told = now; static int n; if (n++ < 60) put("editor: at the start, %lu ms, move %x, its middle at %.2f m, %s", now - begun, move, up, "not seen"); } } if (!s_there_since || body != g_set.woman) { if (s_stood && body >= 0 && body != g_set.woman) { s_rise_gone = !s_there_since; s_rise = RISE_DUE; s_rise_first = false; s_rise_at = now; cam_stage_hide(!stands_there()); } s_there_since = mark(now); next = now + 8000; turn = 0; if (s_show >= 0) s_show_cut = true; else if (busy && (int)(busy - now) > 0) move_go(0); busy = 0; body = g_set.woman; } /* another model starts with standing, and not in the middle of what the last one did */ if (now - s_there_since < 30) return nullptr; const float high = cam_person_up(); const auto &moves = gesture_idles();
    if (s_show < 0) s_show_cut = false; if (s_show < 0 && s_stood && rise(move, move == M_PLAYS && step == PLAYS && (!s_rise_first || now - begun >= 1200), now)) { next = now + 8000; return nullptr; }
    if (s_show >= 0 && s_stood) { const char *r = show_step(move, now); if (s_show >= 0) return r; step = WAIT; tries = 0; other = 0; at = now; next = now + 8000; return nullptr; }
    if (move == M_PLAYS) {
        if (step == WAIT) { if (s_stood) step = PLAYS, from = now; else { if (!other) other = mark(now); if (now - other < 1000) return nullptr; other = mark(now); if (said++ < 40) put("editor: another animation is on, it is stopped"); return "stop"; } }
        if (step == ASKED) { step = PLAYS; from = now; next = now + 8000; if (said++ < 40) put("editor: the avatar stands, after %d tries, its middle at %.2f m", tries + 1, high); }
        if (now - from > 1000) tries = 0; if (!s_stood) { if (high < .6f && falls < 2) { if (now - from < 60) return nullptr; falls++; step = WAIT; at = now; other = 0; return "stop"; } if (now - from > 250) { s_stood = true; if (!s_rise_off) s_rise = RISE_DUE, s_rise_first = s_rise_gone = true, s_rise_at = now; cam_stage_hide(!stands_there()); } return nullptr; }
        if ((int)(now - next) >= 0) { next = now + 8000; int of[2], n = 0; for (int i = 0; i < (int)moves.size() && i < 5 && n < 2; i++) if (moves[i].her == g_set.woman) of[n++] = i; if (n) { const int k = of[turn % n]; next = now + (turn++ & 1 ? 8000 : 12000) + (DWORD)(moves[k].seconds * 1000); busy = mark(now + (DWORD)(moves[k].seconds * 1000)); if (move_go(k + 1) && said++ < 40) put("editor: way %d to stand around, %.1f s", k, moves[k].seconds); } } return nullptr;
    }
    other = 0; if (step == PLAYS) { step = WAIT; if (said++ < 40) put("editor: the animation is over after %.1f s (move %x)", (now - from) / 1000.f, move); if (now - from < 1000) tries++; at = now; }
    if (step == ASKED) { if (now - at < 600) return nullptr; step = WAIT; if (said++ < 40) put("editor: the animation didn't start (move %x)", move); if (++tries == 2 && !s_rise_off) s_rise_off = true, put("! editor: without the way the avatar gets up"); if (tries == 4) gesture_base_off(); at = now; }
    if (!gesture_base() && now - begun < 3000) return nullptr; if (tries > 8 && now - at < 3000) return nullptr; if (move == M_FREE && !s_stood) { if (!freed) freed = mark(now); if (now - freed < 700) return "up"; } step = ASKED; at = now; return "play";
}
int gear_edit_other() { return s_other; } void gear_edit_go() { InterlockedCompareExchange(&s_other, 2, 1); } static LONG s_to;
void gear_edit_swap() { if (const LONG d = InterlockedExchange(&s_to_dress, 0)) { g_dress = d == 1; s_to = g_set.woman ? 2 : 1; return; } g_dress = false; s_to = g_set.woman ? 1 : 2; InterlockedExchange(&s_swap, s_to); } bool gear_edit_swapped() { return !s_swap && g_set.woman == (s_to == 2); }
static bool s_dressed; // the one that is open has its own pages
void gear_fell() // the script put the avatar back on the stage
{
    static int n; static DWORD first; const DWORD now = GetTickCount(); if (now - first > 15000) n = 0, first = now; put("editor: the avatar fell off the stage, it is put back"); if (++n < 4 || g_dress_still) return; n = 0; g_dress_still = true; put("! editor: the avatar doesn't stand there, so the editor's own character wears its clothes"); InterlockedExchange(&s_again, 1);
}
void gear_edit_shut(bool open) // the editor is over, or about to open. Without its result, everything is as it was
{
    name_end(false); InterlockedExchange(&s_asking, 0);
    std::lock_guard<std::mutex> lk(s_made_mtx); if (!open && !s_kept && s_body_was >= 0 && g_set.woman != (s_body_was != 0)) { InterlockedExchange(&s_swap, s_body_was ? 2 : 1); put("editor: left without saving, the body is as it was"); }
    s_draft[0] = s_draft[1] = s_opened = {}; s_voiced[0] = s_voiced[1] = -2; s_pitched[0] = s_pitched[1] = -9; if (open) { radio_read(); InterlockedExchange(&s_snap, 1); s_his_new = false; s_own_page = START; s_own_row = 0; s_sex_next = true; } else { cam_stage_over(); if (s_dressed && !s_kept) InterlockedExchange(&s_back, 1); } s_dressed = open && g_dress; s_edits = nullptr; s_body_was = -1; s_kept = false; InterlockedExchange(&s_other, 0);
}
static bool s_ed_ok; bool gear_can_edit() { return s_ed_ok; } static bool s_ed_ok_() { return s_ed_ok; }
static void editor_hook(uint8_t *b, uint32_t size, void *(*hook)(uint8_t *, int, const void *))
{
    static const struct { uint32_t at; int n; uint8_t is[16]; } IS[] = { { 0xac65d0, 15, { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 } }, { 0xac6820, 15, { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 } }, { 0xae7f30, 16, { 0x8b, 0xc1, 0xc3, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc, 0xcc } }, { 0xae59f0, 16, { 0x81, 0xf9, 0xff, 0, 0, 0, 0x74, 0x08, 0x83, 0xf9, 0x03, 0x72, 0x03, 0x33, 0xc0, 0xc3 } }, { 0xae82b0, 16, { 0x48, 0x89, 0x4c, 0x24, 0x08, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0xc7, 0x44, 0x24, 0x28, 0xfe } },
        { 0x1628550, 8, { 0x83, 0xf9, 0x09, 0x77, 0x66, 0x48, 0x8d, 0x15 } }, { 0x162fd00, 14, { 0x33, 0xc0, 0x48, 0x89, 0x02, 0x41, 0x89, 0x00, 0x0f, 0xb6, 0xc1, 0x83, 0xf8, 0x11 } }, { 0xac5de1, 4, { 0x41, 0x83, 0xfe, 0x03 } } };
    if (size < 0x24339d0) return; for (auto &i : IS) if (memcmp(b + i.at, i.is, i.n)) { put("! editor: it can't be hers in this version (%x)", i.at); return; }
    const uint64_t base = (uint64_t)b; auto is = [&](uint32_t slot, uint32_t f) { return *(uint64_t *)(b + slot) == base + f; }; if (!is(0x2433908, 0x162f800) || !is(0x2433910, 0x162f570) || !is(0x24339c8, 0x162f490) || !is(0x2433a68, 0x162f490)) { put("! editor: its lists are not where they should be"); return; }
    for (int i = 0; i < 10; i++) { const uint32_t at = u32(b + 0x16285c0 + i * 4); if (at < 0x1628550 || at > 0x16285c0 || memcmp(b + at, "\x48\x8d\x05", 3)) return; const uint32_t r = at + 7 + u32(b + at + 3); if (r + sizeof(Rows) > size) return; s_rows[i] = (Rows *)(b + r); }
    memcpy(&s_her_rows, s_rows[0], sizeof s_her_rows); s_her_rows.n = 0; if (s_rows[0]->n != 5) return; for (uint32_t i = 0; i < 5; i++) { const uint8_t id = (uint8_t)s_rows[0]->row[i].id; if (id == 4 || id == 12 || id == 9) s_her_rows.row[s_her_rows.n++] = s_rows[0]->row[i]; } if (s_her_rows.n != 3) return;
    s_ed_exe = b; o_choice = (ChoiceFn)(b + 0x162f570); o_count = (CountFn)(b + 0x162f800); o_usual = (UsualFn)(b + 0x162f490);
    o_open = (EditFn)hook(b + 0xac65d0, 15, (void *)h_open); o_done = (EditFn)hook(b + 0xac6820, 15, (void *)h_done); o_cut = (FileFn)hook(b + 0xae82b0, 19, (void *)h_cut); o_values = (ValuesFn)hook(b + 0x162fd00, 14, (void *)h_values); if (!o_open || !o_done || !o_cut || !o_values || !hook(b + 0xae7f30, 16, (void *)h_slider) || !hook(b + 0xae59f0, 16, (void *)h_which) || !hook(b + 0x1628550, 14, (void *)h_rows)) { put("! editor: it can't be hers"); return; }
    uint64_t f = (uint64_t)h_count; poke(b + 0x2433908, &f, 8); f = (uint64_t)h_choice; poke(b + 0x2433910, &f, 8); f = (uint64_t)h_usual; poke(b + 0x24339c8, &f, 8); poke(b + 0x2433a68, &f, 8); s_ed_ok = true; start_hook(b, hook);
}
void gear_edit_her(bool on) // one more haircut to get ready
{
    if (!s_ed_ok) return; const uint8_t n = on ? 4 : 3; if (s_ed_exe[0xac5de4] != n) poke(s_ed_exe + 0xac5de4, &n, 1); g_edit_her = on;
}
bool gear_edit_ready(bool *failed) { *failed = !s_reading && s_now && !s_next && !asks() && !s_now->edit; const Gear *g = s_now; return !s_first && !s_reading && !s_next && !asks() && g && g->edit; }
bool gear_can_woman() { return o_names && o_shape && o_strands && o_drawn; }
void gear_hook(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    s_exe = base; if (((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage > 0x1d84000) {
        static const uint8_t H1[14] = { 0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0x6c, 0x24, 0xd8 }, H2[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 };
        static const uint8_t H4[14] = { 0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x57, 0x41, 0x56 };
        static const uint8_t H3[15] = { 0x41, 0x56, 0x48, 0x83, 0xec, 0x50, 0x48, 0xc7, 0x44, 0x24, 0x20, 0xfe, 0xff, 0xff, 0xff };
        if (!memcmp(base + 0xae5ec0, H1, 14) && !memcmp(base + 0xaeafd0, H2, 15) && !memcmp(base + 0xae6fb0, H3, 15) && !memcmp(base + 0xae84e0, H4, 14)) { o_drawn = (DrawnFn)hook(base + 0xae84e0, 14, (void *)h_drawn); o_strands = (StrandsFn)hook(base + 0xae6fb0, 15, (void *)h_strands); o_names = (NamesFn)hook(base + 0xae5ec0, 14, (void *)h_names); o_shape = (ShapeFn)hook(base + 0xaeafd0, 15, (void *)h_shape); } if (!gear_can_woman()) put("! gear: the avatar can't be a woman in this version"); else editor_hook(base, ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage, hook); }
    static const uint8_t A[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20 }, B[9] = { 0x8b, 0xc2, 0x4c, 0x8b, 0xc1, 0x3b, 0x51, 0x20, 0x73 }, C[10] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x30, 0x0f, 0xb6, 0x41, 0x44 }; s_exe = base;
    const uint32_t size = ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    if (size < 0x1d84000 || memcmp(base + 0xae5290, A, 15) || memcmp(base + 0x4e6e00, B, 9) || memcmp(base + 0x1d83ef0, C, 10)) { put("! gear: the bandana and loose parts can't be made to move in this version"); return; }
    if (!(o_band = (BandFn)hook(base + 0xae5290, 15, (void *)h_band))) put("! gear: the bandana can't be put on");
    static const uint8_t S[13] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x0f, 0xb6, 0x41, 0x44, 0x48, 0x8b, 0xd9 }; s_can_stop = !memcmp(base + 0x1d83fc0, S, 13); if (!s_can_stop) put("! gear: loose parts can't be made stiff in this version");
    static const uint8_t N1[12] = { 0x48, 0x83, 0xec, 0x28, 0x45, 0x33, 0xc0, 0x4c, 0x8b, 0xd1, 0x0f, 0xb7 }, N2[12] = { 0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x0f, 0xb7, 0x89 }; s_can_neck = !memcmp(base + 0x1cece0, N1, 12) && !memcmp(base + 0x1ccb60, N2, 12); if (!s_can_neck) put("! gear: the neck of the outfits can't be shown in this version");
    static const uint8_t E[15] = { 0x40, 0x57, 0x48, 0x83, 0xec, 0x30, 0x48, 0xc7, 0x44, 0x24, 0x20, 0xfe, 0xff, 0xff, 0xff }, G[9] = { 0x8b, 0xc2, 0x4c, 0x8b, 0xc1, 0x3b, 0x51, 0x20, 0x73 };
    if (!memcmp(base + 0xae47a0, E, 15) && !memcmp(base + 0x4e6ba0, G, 9)) o_frame = (FrameFn)hook(base + 0xae47a0, 15, (void *)h_frame);
}
