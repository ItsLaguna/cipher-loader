// The voices of Ocelot and Quiet. The game loads a pack with the voice of each character, but knows none for these two
// and gives them Snake's: they are only meant for FOBs, where the mission brings their sounds. For playing as them
// elsewhere there is a pack here for each, that is Snake's and asks for their sounds as well, the way a FOB does it.
#include "common.h"
#include "fpk.h"
#include "points.h"
#include "voices.h"
#define SNAKE "/Assets/tpp/pack/player/parts/plvoice_snake"
#define MINE "/Assets/tpp/pack/player/parts/plvoice_cg_"
static struct Voice { const char *name, *bank; const uint8_t *fox2, *sdf; uint32_t nfox2, nsdf; uint64_t hash[2]; std::vector<uint8_t> pack[2]; int st; bool radio; int dd; } s_voice[12] = {
    { "ocelot", VOICE_BANK_OCELOT, VOICE_FOX2_OCELOT, VOICE_SDF_OCELOT, sizeof VOICE_FOX2_OCELOT, sizeof VOICE_SDF_OCELOT, {}, {}, 0 }, { "quiet", VOICE_BANK_QUIET, VOICE_FOX2_QUIET, VOICE_SDF_QUIET, sizeof VOICE_FOX2_QUIET, sizeof VOICE_SDF_QUIET, {}, {}, 0 },
    { "radio", VOICE_BANK_RADIO, VOICE_FOX2_RADIO, VOICE_SDF_RADIO, sizeof VOICE_FOX2_RADIO, sizeof VOICE_SDF_RADIO, {}, {}, 0 }, { "ocelot_radio", VOICE_BANK_OCELOT, VOICE_FOX2_OCELOT, VOICE_SDF_OCELOT, sizeof VOICE_FOX2_OCELOT, sizeof VOICE_SDF_OCELOT, {}, {}, 0, true } }; // radio: Snake's, that the avatar has too, with the radio lines as well. The last one: Ocelot's with them. // st: 1 made, -1 could not be
static const char *const DD[8] = { "ddm_a", "ddm_b", "ddm_c", "ddm_d", "ddf_a", "ddf_b", "ddf_c", "ddf_d" }; static uint64_t s_dd[8][2]; // the eight voices that the game has for its soldiers. dd: which of them it is made from, with 1 for the first
static uint64_t s_snake[2]; static std::mutex s_mtx;
void voice_start(uint64_t (*hash)(const char *))
{
    s_snake[0] = hash(SNAKE ".fpk"); s_snake[1] = hash(SNAKE ".fpkd");
    for (int i = 0; i < 8; i++) { for (int k = 0; k < 2; k++) s_dd[i][k] = hash((std::string("/Assets/tpp/pack/player/parts/plvoice_") + DD[i] + (k ? ".fpkd" : ".fpk")).c_str()); Voice &v = s_voice[4 + i]; v.name = DD[i]; v.radio = true; v.dd = i + 1; }
    for (auto &v : s_voice) { v.hash[0] = hash((std::string(MINE) + v.name + ".fpk").c_str()); v.hash[1] = hash((std::string(MINE) + v.name + ".fpkd").c_str()); }
}
std::vector<uint8_t> pack_of(const std::vector<std::pair<std::string, Blob>> &files, bool fpkd)
{
    auto pad = [](size_t n) { return (n + 15) & ~(size_t)15; }; size_t c = files.size(), names = 48 + 48 * c, at = names, size; for (auto &f : files) at += f.first.size() + 1;
    size_t data = pad(at); size = data; for (auto &f : files) size += pad(f.second.size);
    std::vector<uint8_t> o(size); auto w = [&](size_t p, size_t v) { uint32_t x = (uint32_t)v; memcpy(&o[p], &x, 4); }; memcpy(&o[0], fpkd ? "foxfpkdwin" : "foxfpk\0win", 10); w(10, size); w(32, 2); w(36, c); at = names;
    for (size_t i = 0; i < c; i++) { size_t h = 48 + i * 48; auto &f = files[i]; w(h, data); w(h + 8, f.second.size); w(h + 16, at); w(h + 24, f.first.size()); fpk_name_sum(f.first.data(), (uint32_t)f.first.size(), &o[h + 32]); memcpy(&o[at], f.first.data(), f.first.size()); at += f.first.size() + 1; memcpy(&o[data], f.second.data, f.second.size); data += pad(f.second.size); }
    return o;
}
static bool make(Voice &v) // s_mtx held
{
    if (v.st) return v.st > 0;
    v.st = -1; const uint64_t *from = v.dd ? s_dd[v.dd - 1] : s_snake; size_t n = 0; uint8_t *a = game_read(from[0], &n), *b = nullptr, *m = nullptr; if (a && fpk_check(a, n)) v.pack[0].assign(a, a + n);
    b = game_read(from[1], &n); std::vector<std::pair<std::string, Blob>> of; if (!v.dd) of = { { std::string("/Assets/tpp/level_asset/chara/player/game_object/plvoice_cg_") + v.name + ".fox2", { v.fox2, v.nfox2 } }, { std::string("/Assets/tpp/sound/package/") + v.bank + ".sdf", { v.sdf, v.nsdf } } };
    if (v.radio) { of.push_back({ "/Assets/tpp/level_asset/chara/player/game_object/plvoice_cg_radio.fox2", { VOICE_FOX2_RADIO, sizeof VOICE_FOX2_RADIO } }); of.push_back({ "/Assets/tpp/sound/package/" VOICE_BANK_RADIO ".sdf", { VOICE_SDF_RADIO, sizeof VOICE_SDF_RADIO } }); } auto own = pack_of(of, true);
    Blob e = { own.data(), own.size() }; size_t size = 0; int rep = 0, add = 0; if (b && fpk_check(b, n) && (m = fpk_merge({ b, n }, &e, 1, 1, &size, &rep, &add)) && !rep && add == (int)of.size()) v.pack[1].assign(m, m + size);
    free(a); free(b); free(m); if (!v.pack[0].empty() && !v.pack[1].empty()) v.st = 1;
    put(v.st > 0 ? "voice: %s ready (%u and %u bytes)" : "! voice: %s could not be made (%u and %u bytes), %s", v.name, (unsigned)v.pack[0].size(), (unsigned)v.pack[1].size(), v.dd ? "without the radio lines then" : "it stays Snake's"); return v.st > 0;
}
uint64_t voice_for(uint32_t type) // 5 Ocelot, 6 Quiet, and with the radio lines 0 Snake and 3 the avatar. 0: leave it to the game
{
    const bool radio = (g_set.radio || g_edit_here) /* the editor plays them to choose a voice */ && radio_ready() && radio_has((int)type); if (const int d = type == 3 ? gear_voice() : -1; d >= 0) { std::lock_guard<std::mutex> lk(s_mtx); return s_dd[d][0] && radio && make(s_voice[4 + d]) ? s_voice[4 + d].hash[0] : s_dd[d][0]; } // one of the soldiers' for the avatar
    if (type != 5 && type != 6 && !radio) return 0; const int i = !radio ? type - 5 : type == 5 ? 3 : 2;
    std::lock_guard<std::mutex> lk(s_mtx); return s_snake[0] && make(s_voice[i]) ? s_voice[i].hash[0] : 0;
}
const uint8_t *voice_pack(uint64_t h, size_t *size)
{
    for (auto &v : s_voice) for (int i = 0; i < 2; i++) if (h && h == v.hash[i]) { std::lock_guard<std::mutex> lk(s_mtx); if (!make(v)) return nullptr; *size = v.pack[i].size(); return v.pack[i].data(); }
    return nullptr;
}

// Knocking to lure someone sounds like metal for Snake and the avatar, and like knuckles for soldiers. It comes with the movement, twice each time. In
// an outfit from Metal Gear Online the avatar has no metal arm and knocks like a soldier, without the sparks too (body_pack in extra.cpp). The game's sound engine says 0 if it doesn't have a sound, then it is the usual one.
typedef uint32_t (*PostFn)(uint32_t, uint64_t, uint32_t, void *, void *, uint32_t, void *, uint32_t); static PostFn o_post;
static uint32_t h_post(uint32_t event, uint64_t who, uint32_t flags, void *back, void *cookie, uint32_t n, void *more, uint32_t id)
{
    if (event == 0x3eb838c4 && look_own_arms()) { const uint32_t r = o_post(0x5671d953, who, flags, back, cookie, n, more, id); static volatile LONG said; if (InterlockedIncrement(&said) <= 4) put("%svoice: the avatar knocks like a soldier%s", r ? "" : "! ", r ? "" : ": the game doesn't have that sound now"); if (r) return r; }
    return o_post(event, who, flags, back, cookie, n, more, id);
}
// The pitch of the voice, as in Metal Gear Online: up to two semitones up or down, in steps of a half. Its radio lines come with a curve that follows a
// parameter of its sound engine, which only these lines have here. The other sounds have none, and the soldiers use them too, so they stay as they are.
typedef uint32_t (*ParamFn)(uint32_t, float, uint64_t, uint32_t, uint32_t); static ParamFn s_param;
void voice_tune(int pitch) { if (s_param) s_param(0x415d4b34, std::max(-4, std::min(4, pitch)) * .5f, ~0ull, 0, 4); }
void knock_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t WAS[15] = { 0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18 };
    static const uint8_t PARAM[10] = { 0x48, 0x83, 0xec, 0x68, 0xf3, 0x0f, 0x11, 0x4c, 0x24, 0x2c }; if (memcmp(base + 0x33d090, PARAM, 10)) put("! voice: the pitch of the radio lines can't be changed in this version"); else s_param = (ParamFn)(base + 0x33d090);
    if (memcmp(base + 0x33c050, WAS, 15)) put("! voice: the knocking can't be changed in this version"); else o_post = (PostFn)hook(base + 0x33c050, 15, (void *)h_post);
}
