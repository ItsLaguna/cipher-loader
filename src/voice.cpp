// The voices of Ocelot and Quiet. The game loads a pack with the voice of each character, but knows none for these two
// and gives them Snake's: they are only meant for FOBs, where the mission brings their sounds. For playing as them
// elsewhere there is a pack here for each, that is Snake's and asks for their sounds as well, the way a FOB does it.
#include "common.h"
#include "fpk.h"
#include "points.h"
#include "voices.h"
#define SNAKE "/Assets/tpp/pack/player/parts/plvoice_snake"
#define MINE "/Assets/tpp/pack/player/parts/plvoice_cg_"
static struct Voice { const char *name, *bank; const uint8_t *fox2, *sdf; uint32_t nfox2, nsdf; uint64_t hash[2]; std::vector<uint8_t> pack[2]; int st; } s_voice[2] = {
    { "ocelot", VOICE_BANK_OCELOT, VOICE_FOX2_OCELOT, VOICE_SDF_OCELOT, sizeof VOICE_FOX2_OCELOT, sizeof VOICE_SDF_OCELOT, {}, {}, 0 }, { "quiet", VOICE_BANK_QUIET, VOICE_FOX2_QUIET, VOICE_SDF_QUIET, sizeof VOICE_FOX2_QUIET, sizeof VOICE_SDF_QUIET, {}, {}, 0 } }; // st: 1 made, -1 could not be
static uint64_t s_snake[2]; static std::mutex s_mtx;
void voice_start(uint64_t (*hash)(const char *))
{
    s_snake[0] = hash(SNAKE ".fpk"); s_snake[1] = hash(SNAKE ".fpkd");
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
    v.st = -1; size_t n = 0; uint8_t *a = game_read(s_snake[0], &n), *b = nullptr, *m = nullptr; if (a && fpk_check(a, n)) v.pack[0].assign(a, a + n);
    b = game_read(s_snake[1], &n); auto own = pack_of({ { std::string("/Assets/tpp/level_asset/chara/player/game_object/plvoice_cg_") + v.name + ".fox2", { v.fox2, v.nfox2 } }, { std::string("/Assets/tpp/sound/package/") + v.bank + ".sdf", { v.sdf, v.nsdf } } }, true);
    Blob e = { own.data(), own.size() }; size_t size = 0; int rep = 0, add = 0; if (b && fpk_check(b, n) && (m = fpk_merge({ b, n }, &e, 1, 1, &size, &rep, &add)) && !rep && add == 2) v.pack[1].assign(m, m + size);
    free(a); free(b); free(m); if (!v.pack[0].empty() && !v.pack[1].empty()) v.st = 1;
    put(v.st > 0 ? "voice: %s ready (%u and %u bytes)" : "! voice: %s could not be made (%u and %u bytes), it stays Snake's", v.name, (unsigned)v.pack[0].size(), (unsigned)v.pack[1].size()); return v.st > 0;
}
uint64_t voice_for(uint32_t type) // 5 Ocelot, 6 Quiet. 0: leave it to the game
{
    if (type != 5 && type != 6) return 0;
    std::lock_guard<std::mutex> lk(s_mtx); return s_snake[0] && make(s_voice[type - 5]) ? s_voice[type - 5].hash[0] : 0;
}
const uint8_t *voice_pack(uint64_t h, size_t *size)
{
    for (auto &v : s_voice) for (int i = 0; i < 2; i++) if (h && h == v.hash[i]) { std::lock_guard<std::mutex> lk(s_mtx); if (!make(v)) return nullptr; *size = v.pack[i].size(); return v.pack[i].data(); }
    return nullptr;
}
