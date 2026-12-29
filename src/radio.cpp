// The radio lines of Metal Gear Online, for the avatar in one of eight voices, and for Snake and Ocelot in their own. They are read from its files, and nothing of them is in here. Its package of
// sounds has the lines of ten voices and much else, 31 MB. The game gets a small one instead, with the 64 lines of each of the ten, that is made here:
// the recordings as they are, what says how they are played, and an event for each, so that the game's scripts can play it by name.
#include "common.h"
#include "radio.h"
#include "voices.h"
#include "fpk.h"
#include <map>
#include <set>
static uint64_t s_bank, (*s_hash)(const char *); static std::mutex s_mtx; static std::vector<uint8_t> s_made; static volatile bool s_ready; static std::map<uint32_t, std::string> s_text;
typedef std::vector<uint8_t> Bytes;
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void w32(Bytes &b, uint32_t v) { const uint8_t *p = (const uint8_t *)&v; b.insert(b.end(), p, p + 4); }
static uint32_t name_of(const std::string &s) { uint32_t h = 0x811c9dc5; for (char c : s) h = (h * 0x1000193) ^ (uint8_t)tolower((unsigned char)c); return h; }
static uint32_t own(uint32_t id) { char t[32]; snprintf(t, sizeof t, "cipher_%08x", id); return name_of(t); } // the game may have the same ones loaded, with other things in them
namespace { struct Sound { uint8_t type; uint32_t id; const uint8_t *d; uint32_t n; }; } // for this file only: the linker mixes up types of the same name
static size_t parent_at(const Sound &i) // where it says what it belongs to, 0 if it is another kind
{
    size_t p = 0; if (i.type == 2) { if (i.n < 24 || u32(i.d + 4) != 1) return 0; p = 17; } else if (i.type != 7) return 0; // only sounds that are streamed
    if (p + 10 > i.n) return 0; const uint8_t fx = i.d[p + 1]; p += 2 + (fx ? 1 + fx * 7 : 0) + 4; return p + 4 <= i.n ? p : 0;
}
static volatile int s_who = 3; // who it is: 0 Snake, 3 the avatar, 5 Ocelot
void radio_who(int type) { s_who = type; }
bool radio_has(int type) { return type == 0 || type == 3 || type == 5; }
int radio_voice() { return s_who == 0 ? 8 : s_who == 5 ? 9 : std::max(0, std::min(7, g_set.radio_voice)); }
static std::string event(int voice, int line, bool loud) { char t[32]; snprintf(t, sizeof t, "cipher_radio_%d%c%02d", voice + 1, loud ? 'b' : 's', line + 1); return t; }
// The sound of a sent message (chat.cpp) goes in the same package. In Metal Gear Online one file says how it is played, a recording several
// times with other volumes, and another one has the recording. Here it is in the package itself, because it is that short.
namespace { struct Sent { Bytes event, sound, wave; std::vector<std::pair<uint32_t, Bytes>> acts; uint32_t bank = 0; }; }
static bool chunk_of(const Bytes &file, const char *name, const uint8_t **d, uint32_t *n, const uint8_t **bank = nullptr, uint32_t *size = nullptr)
{
    if (file.size() < 48 || memcmp(&file[0], "SBPL", 4) || memcmp(&file[8], "bnk", 4)) return false; const uint32_t at = u32(&file[12]), len = u32(&file[16]); if (at > file.size() || len > file.size() - at) return false; const uint8_t *b = &file[0] + at; if (bank) *bank = b, *size = len;
    for (uint32_t p = 0; p + 8 <= len;) { const uint32_t s = u32(b + p + 4); if (s > len - p - 8) break; if (!memcmp(b + p, name, 4)) { *d = b + p + 8; *n = s; return true; } p += 8 + s; } return false;
}
static bool sent_read(Sent &s, const Bytes &how, const Bytes &what)
{
    const uint8_t *h = nullptr, *d = nullptr, *b = nullptr; uint32_t nh = 0, n = 0, nb = 0; if (!chunk_of(how, "BKHD", &h, &nh) || nh < 8 || u32(h) != 88) return false; s.bank = u32(h + 4); if (!chunk_of(how, "HIRC", &h, &nh) || nh < 4) return false;
    std::map<uint32_t, Sound> at; for (uint32_t p = 4, k = u32(h); k && p + 9 <= nh; k--) { const uint32_t z = u32(h + p + 1); if (z < 4 || z > nh - p - 5) return false; at[u32(h + p + 5)] = { h[p], u32(h + p + 5), h + p + 9, z - 4 }; p += 5 + z; }
    const auto e = at.find(0xf40fa5ea); if (e == at.end() || e->second.type != 4) return false; const Sound &ev = e->second; const uint32_t c = ev.n < 4 ? 0 : u32(ev.d); if (!c || c > 64 || ev.n != 4 + c * 4) return false; uint32_t one = 0;
    for (uint32_t i = 0; i < c; i++) { const uint32_t id = u32(ev.d + 4 + i * 4); const auto a = at.find(id); if (a == at.end() || a->second.type != 3 || a->second.n < 14) return false; const uint32_t t = u32(a->second.d + 2); if (one && t != one) return false; one = t; s.acts.push_back({ id, Bytes(a->second.d, a->second.d + a->second.n) }); }
    const auto o = at.find(one); if (o == at.end() || o->second.type != 2 || o->second.n < 40 || u32(o->second.d + 4) != 0 || o->second.d[25] || o->second.d[26] || u32(o->second.d + 31)) return false; s.sound.assign(o->second.d, o->second.d + o->second.n); const uint32_t wave = u32(&s.sound[8]);
    if (!chunk_of(what, "DIDX", &d, &n, &b, &nb)) return false; const uint8_t *data = nullptr; uint32_t nd = 0; if (!chunk_of(what, "DATA", &data, &nd)) return false;
    for (uint32_t i = 0; i + 12 <= n; i += 12) if (u32(d + i) == wave) { const uint32_t from = u32(d + i + 4), z = u32(d + i + 8); if (from > nd || z > nd - from || z < 32 || z > 1u << 20 || memcmp(data + from, "RIFF", 4)) return false; s.wave.assign(data + from, data + from + z); return true; }
    return false;
}
static std::map<std::string, Bytes> s_lips; // for each event: what the mouth does. Made once
static Bytes make(const Bytes &in, std::string *why, const Sent *sent)
{
    static const char *const WHO[RADIO_VOICES] = { "DDMSoldierA", "DDMSoldierB", "DDMSoldierC", "DDMSoldierD", "DDFSoldierA", "DDFSoldierB", "DDFSoldierC", "DDFSoldierD", "SNAK", "OCELOT" };
    const uint8_t *d = in.data(); const size_t n = in.size(); auto bad = [&](const char *t) { *why = t; return Bytes(); };
    if (n < 48 || memcmp(d, "SBPL", 4)) return bad("not a package"); const uint8_t *part[3] = {}; uint32_t len[3] = {}; // bnk, sab, stp
    for (int i = 0; i < 3; i++) { const uint32_t at = u32(d + 12 + i * 12), s = u32(d + 16 + i * 12); if (memcmp(d + 8 + i * 12, i == 0 ? "bnk" : i == 1 ? "sab" : "stp", 4) || at > n || s > n - at || s < 16) return bad("other parts"); part[i] = d + at; len[i] = s; }
    const uint8_t *head = nullptr, *items = nullptr; uint32_t nhead = 0, nitems = 0; for (size_t p = 0; p + 8 <= len[0];) { const uint32_t s = u32(part[0] + p + 4); if (s > len[0] - p - 8) break; if (!memcmp(part[0] + p, "BKHD", 4)) head = part[0] + p + 8, nhead = s; if (!memcmp(part[0] + p, "HIRC", 4)) items = part[0] + p + 8, nitems = s; p += 8 + s; }
    if (!head || nhead < 8 || u32(head) != 88 || !items || nitems < 4) return bad("another version");
    std::vector<Sound> all; std::map<uint32_t, int> at; for (uint32_t p = 4, k = u32(items); k && p + 9 <= nitems; k--) { const uint32_t s = u32(items + p + 1); if (s < 4 || s > nitems - p - 5) return bad("broken"); at[u32(items + p + 5)] = (int)all.size(); all.push_back({ items[p], u32(items + p + 5), items + p + 9, s - 4 }); p += 5 + s; }
    // the table of who says what when: two steps, the voice and then the line
    const auto t = at.find(name_of("mgo_presetRadio")); if (t == at.end() || all[t->second].type != 15) return bad("no table"); const Sound &tab = all[t->second]; if (tab.n < 20 + 12 || u32(tab.d + 1) != 2) return bad("another table");
    const uint8_t *node = tab.d + 20; const uint32_t nodes = u32(tab.d + 15) / 12; if (nodes > (tab.n - 20) / 12) return bad("a broken table");
    auto child = [&](uint32_t of, uint32_t key) -> int { const uint32_t v = u32(node + of * 12 + 4), a = v & 0xffff, c = v >> 16; for (uint32_t i = a; i < a + c && i < nodes; i++) if (u32(node + i * 12) == key) return (int)i; return -1; };
    std::map<uint32_t, std::pair<uint32_t, uint32_t>> only; // these lists: their sound, and what they belong to
    auto up_from = [&](uint32_t v) { const auto o = only.find(v); return o == only.end() ? v : o->second.second; }; std::set<uint32_t> keep, files; uint32_t line[RADIO_VOICES][2][32];
    for (int v = 0; v < RADIO_VOICES; v++) for (int l = 0; l < 2; l++) for (int i = 0; i < 32; i++) {
        const int me = child(0, name_of(WHO[v])); if (me < 0) return bad("a voice is missing"); char s[24]; snprintf(s, sizeof s, "MGOPR_%c%02d0", l ? 'B' : 'S', i + 1); const int k = child(me, name_of(s)); if (k < 0) return bad("a line is missing"); uint32_t id = u32(node + k * 12 + 4);
        if (const auto f = at.find(id); f != at.end() && all[f->second].type == 5) { const Sound &c = all[f->second]; if (c.n < 40 || c.d[1] || u32(c.d + c.n - 18) != 1 || u32(c.d + c.n - 14) != u32(c.d + c.n - 8)) return bad("a line has more than one sound"); id = u32(c.d + c.n - 14); only[f->first] = { id, u32(c.d + 6) }; } // a list with one sound in it: the sound will do
        line[v][l][i] = id;
        for (int up = 0; id && up < 16; up++) { const auto f = at.find(id); const size_t p = f == at.end() ? 0 : parent_at(all[f->second]); if (!p) return bad("a line is made in another way"); const Sound &it = all[f->second]; if (it.type == 2) files.insert(u32(it.d + 12)); keep.insert(id); id = up_from(u32(it.d + p)); }
    }
    Bytes out; uint32_t count = 0; auto put_item = [&](uint8_t type, uint32_t id, const Bytes &b) { out.push_back(type); w32(out, (uint32_t)b.size() + 4); w32(out, id); out.insert(out.end(), b.begin(), b.end()); count++; };
    for (auto &i : all) {
        if (i.type == 14 || i.type == 18 || i.type == 19) { put_item(i.type, i.id, Bytes(i.d, i.d + i.n)); continue; } // effects and such
        if (!keep.count(i.id)) continue;
        Bytes b(i.d, i.d + i.n); const size_t p = parent_at(i); if (const uint32_t up = up_from(u32(&b[p]))) { const uint32_t v = own(up); memcpy(&b[p], &v, 4); }
        if (i.type == 7) { // it ends with a list of what belongs to it
            size_t q = p + 4; for (; q + 4 <= b.size(); q++) { const uint32_t c = u32(&b[q]); if (!c || c > 20000 || (size_t)c * 4 != b.size() - q - 4) continue; bool ok = true; for (uint32_t k = 0; k < c && ok; k++) ok = at.count(u32(&b[q + 4 + k * 4])) != 0; if (ok) break; }
            if (q + 4 > b.size()) return bad("a list is missing");
            Bytes l; uint32_t c = 0; for (uint32_t k = 0, m = u32(&b[q]); k < m; k++) { uint32_t v = u32(&b[q + 4 + k * 4]); if (const auto o = only.find(v); o != only.end()) v = o->second.first; if (keep.count(v)) { w32(l, own(v)); c++; } }
            b.resize(q); w32(b, c); b.insert(b.end(), l.begin(), l.end());
        }
        put_item(i.type, own(i.id), b);
    }
    const uint32_t bank = name_of(VOICE_BANK_RADIO);
    for (int v = 0; v < RADIO_VOICES; v++) for (int l = 0; l < 2; l++) for (int i = 0; i < 32; i++) {
        const std::string ev = event(v, i, l); const uint32_t act = name_of(ev + "_play"); Bytes a = { 0x03, 0x04 }; w32(a, own(line[v][l][i])); a.insert(a.end(), { 0, 0, 0, 4 }); w32(a, bank); put_item(3, act, a);
        Bytes e; w32(e, 1); w32(e, act); put_item(4, name_of(ev), e);
    }
    if (sent) {
        const uint32_t v[4] = { own(u32(&sent->sound[8])), bank, (8 + nhead + 28 + 15) & ~15u, (uint32_t)sent->wave.size() }; Bytes so = sent->sound; memcpy(&so[8], v, 16); put_item(2, own(u32(&sent->acts[0].second[2])), so); // v: the recording, and where it is in the package
        Bytes e; w32(e, (uint32_t)sent->acts.size()); for (auto &a : sent->acts) { Bytes b = a.second; const uint32_t to = own(u32(&b[2])); memcpy(&b[2], &to, 4); if (b[1] == 4) { if (u32(&b[b.size() - 4]) != sent->bank) return bad("the sent sound is played in another way"); memcpy(&b[b.size() - 4], &bank, 4); } put_item(3, own(a.first), b); w32(e, own(a.first)); }
        put_item(4, name_of(RADIO_SENT), e);
    }
    Bytes bnk; auto chunk = [&](const char *name, const Bytes &b) { bnk.insert(bnk.end(), name, name + 4); w32(bnk, (uint32_t)b.size()); bnk.insert(bnk.end(), b.begin(), b.end()); };
    Bytes h(head, head + nhead); memcpy(&h[4], &bank, 4); chunk("BKHD", h);
    if (sent) { // the recording, at a multiple of 16
        const uint32_t media = own(u32(&sent->sound[8])), at = ((uint32_t)bnk.size() + 28 + 15) & ~15u, pad = at - (uint32_t)bnk.size() - 28, z = (uint32_t)sent->wave.size(); Bytes l; w32(l, media); w32(l, pad); w32(l, z); chunk("DIDX", l); Bytes w(pad); w.insert(w.end(), sent->wave.begin(), sent->wave.end()); chunk("DATA", w);
    }
    Bytes hirc; w32(hirc, count); hirc.insert(hirc.end(), out.begin(), out.end()); chunk("HIRC", hirc);
    Bytes names; w32(names, 1); w32(names, 1); w32(names, bank); const char *own_name = VOICE_BANK_RADIO; names.push_back((uint8_t)strlen(own_name)); names.insert(names.end(), own_name, own_name + strlen(own_name)); chunk("STID", names);
    // the recordings: a list, then for each how the lips move, and the sound
    const uint8_t *st = part[2]; const uint32_t ns = u32(st + 4) & 0xffff; if (memcmp(st, "STPL", 4) || 8 + ns * 12 > len[2]) return bad("no recordings");
    std::vector<uint32_t> pick; for (uint32_t i = 0; i < ns; i++) if (files.count(u32(st + 8 + i * 12))) pick.push_back(i);
    if (pick.size() != files.size()) return bad("a recording is missing");
    std::map<uint32_t, Bytes> lips_of; Bytes stp; stp.insert(stp.end(), st, st + 8); const uint16_t np = (uint16_t)pick.size(); memcpy(&stp[4], &np, 2); stp.resize((8 + pick.size() * 12 + 15) & ~(size_t)15);
    for (size_t k = 0; k < pick.size(); k++) {
        const uint8_t *e = st + 8 + pick[k] * 12; const uint32_t snd = u32(e + 4), lips = u32(e + 8); if (lips > snd || snd + 8 > len[2] || memcmp(st + snd, "RIFF", 4)) return bad("a recording is broken"); const uint32_t s = u32(st + snd + 4) + 8; if (s > len[2] - snd) return bad("a recording is cut off");
        if (snd - lips > 8) lips_of[u32(e)] = Bytes(st + lips + 8, st + snd);
        const uint32_t to[3] = { u32(e), (uint32_t)stp.size() + snd - lips, (uint32_t)stp.size() }; memcpy(&stp[8 + k * 12], to, 12); stp.insert(stp.end(), st + lips, st + snd + s); stp.resize((stp.size() + 15) & ~(size_t)15);
    }
    s_lips.clear(); for (int v = 0; v < RADIO_VOICES; v++) for (int l = 0; l < 2; l++) for (int i = 0; i < 32; i++) { const Sound &it = all[at[line[v][l][i]]]; if (it.type == 2) if (const auto f = lips_of.find(u32(it.d + 12)); f != lips_of.end()) s_lips[event(v, i, l)] = f->second; }
    Bytes r(48); memcpy(&r[0], d, 48); const Bytes sab(part[1], part[1] + len[1]); int i = 0;
    const Bytes *const three[3] = { &bnk, &sab, &stp }; for (const Bytes *b : three) { r.resize((r.size() + 31) & ~(size_t)31); if (!i) r.resize(48); const uint32_t v[2] = { (uint32_t)r.size(), (uint32_t)b->size() }; memcpy(&r[12 + i++ * 12], v, 8); r.insert(r.end(), b->begin(), b->end()); }
    r.resize((r.size() + 15) & ~(size_t)15); return r;
}
typedef std::map<uint32_t, std::string> Texts; static std::mutex s_text_mtx; static Texts s_here; static uint64_t s_packs[9]; static volatile LONG s_lang = -1, s_lang_done = -2; // s_text: in English, for Cipher's window. s_here: in the language of the game, for the game's menu
static const char *const LANG[9] = { "eng", "fre", "ger", "ita", "jpn", "por", "rus", "spa", "ara" }; // Metal Gear Online has the first eight
static void every_text(void *to, const char *, const uint8_t *d, uint32_t n)
{
    if (n < 24 || memcmp(d, "LANG", 4) || memcmp(d + 8, "BE", 2)) return;
    const uint32_t c = be(d + 12), v = be(d + 16), k = be(d + 20); if (k > n || c > (n - k) / 8) return;
    for (uint32_t i = 0; i < c; i++) { const uint32_t at = v + be(d + k + i * 8 + 4) + 2; if (at >= n) continue; const uint8_t *e = (const uint8_t *)memchr(d + at, 0, n - at); if (e) (*(Texts *)to)[be(d + k + i * 8)] = std::string((const char *)d + at, (const char *)e); }
}
static void texts(void *to, const char *name, const uint8_t *d, uint32_t n) { if (strstr(name, "mgo_presetRadio") || strstr(name, "mgo_menu") || strstr(name, "mgo_gears") || strstr(name, "mgo_common") || strstr(name, "mgo_steam")) every_text(to, name, d, n); }
static std::mutex s_game_mtx; static Texts s_game;
void game_texts(const uint8_t *pack, size_t size) { Texts t; fpk_list({ pack, size }, every_text, &t); std::lock_guard<std::mutex> lk(s_game_mtx); if (!t.empty()) s_game.swap(t); }
std::string game_text(uint32_t id) { std::lock_guard<std::mutex> lk(s_game_mtx); auto f = s_game.find(id); return f == s_game.end() ? "" : f->second; }
static bool read_texts(int lang, Texts *to) { size_t n = 0; uint8_t *p = mgo_read(s_hash((std::string("/Assets/mgo/pack/ui/lang/lang_default_data_") + LANG[lang] + ".fpk").c_str()), &n); if (!p) return false; fpk_list({ p, n }, texts, to); free(p); return !to->empty(); }
static DWORD WINAPI lang_thread(void *)
{
    static std::mutex one; std::lock_guard<std::mutex> lk(one); const LONG l = s_lang; if (l == s_lang_done) return 0; Texts t; if (l < 0 || l > 7 || !read_texts(l, &t)) t.clear(); // then it is in English
    { std::lock_guard<std::mutex> lk2(s_text_mtx); s_here.swap(t); s_lang_done = l; put("radio: the game is in %s, %u texts", l < 0 ? "?" : LANG[l], (unsigned)s_here.size()); } return 0;
}
static void lang_read() { if (s_lang != s_lang_done) if (HANDLE t = CreateThread(0, 0, lang_thread, 0, 0, 0)) CloseHandle(t); }
void radio_first(uint64_t h) // each file that the game asks for: the pack with its texts says which language it is in
{
    for (int i = 0; i < 9; i++) if (h == s_packs[i] && h) { if (s_lang != i) { s_lang = i; if (s_ready) lang_read(); } return; }
}
static DWORD WINAPI read_thread(void *)
{
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); const DWORD t0 = GetTickCount(); size_t n = 0; std::lock_guard<std::mutex> lk(s_mtx);
    { Texts t; read_texts(0, &t); std::lock_guard<std::mutex> lk2(s_text_mtx); s_text.swap(t); }
    uint8_t *p = mgo_read(0xbae0f8fedeac6ae1, &n); if (!p) { put("radio: Metal Gear Online's lines were not found"); return 0; } // MGO_Preset_Radio_DD.sbp
    Bytes raw(p, p + n); free(p); std::string why; Sent sent; bool have = false; { size_t a = 0, b = 0; uint8_t *x = mgo_read(s_hash("/Assets/mgo/sound/asset/bgm_add_d90.sbp"), &a), *y = x ? mgo_read(s_hash("/Assets/mgo/sound/asset/system_SE_bank_01.sbp"), &b) : nullptr; have = x && y && sent_read(sent, Bytes(x, x + a), Bytes(y, y + b)); free(x); free(y); } put(have ? "radio: the sound of a sent message is there, %u bytes" : "! radio: the sound of a sent message was not found", (unsigned)sent.wave.size());
    s_made = make(raw, &why, have ? &sent : nullptr); if (s_made.empty() && have) { put("! radio: %s", why.c_str()); s_made = make(raw, &why, nullptr); } if (s_made.empty()) { put("! radio: the lines can't be used, %s", why.c_str()); return 0; }
    s_ready = true; lang_read(); put("radio: the 10 voices are ready, %u of %u bytes, %u texts, %u lines with lips, %lu ms", (unsigned)s_made.size(), (unsigned)n, (unsigned)s_text.size(), (unsigned)s_lips.size(), GetTickCount() - t0); return 0;
}
void radio_start(uint64_t (*hash)(const char *))
{
    s_hash = hash; for (int i = 0; i < 9; i++) s_packs[i] = hash((std::string("/Assets/tpp/pack/ui/lang/lang_default_data_") + LANG[i] + ".fpk").c_str());
    s_bank = hash("/Assets/tpp/sound/asset/" VOICE_BANK_RADIO ".sbp"); if (g_set.radio) radio_read();
}
void radio_read() { static volatile LONG once; if (s_bank && !InterlockedExchange(&once, 1)) if (HANDLE t = CreateThread(0, 0, read_thread, 0, 0, 0)) CloseHandle(t); }
bool radio_ready() { return s_ready; }
const Bytes *radio_lips(const std::string &event) { if (!s_ready) return nullptr; const auto f = s_lips.find(event); return f == s_lips.end() ? nullptr : &f->second; }
bool radio_file(uint64_t h, std::vector<uint8_t> *out) // the package, when the game asks for it. Without out: only if it is that one
{
    if (!h || h != s_bank || !s_ready) return false; if (!out) return true;
    std::lock_guard<std::mutex> lk(s_mtx); *out = s_made; put("radio: the game loads the lines, %u bytes", (unsigned)s_made.size()); return true;
}
size_t radio_size() { std::lock_guard<std::mutex> lk(s_mtx); return s_made.size(); }
std::string radio_event_of(int voice, int line, bool loud) { return event(voice, line, loud); }
std::string radio_event(int line, bool loud) { return event(radio_voice(), line, loud); }
std::string radio_text(int line, bool loud, bool here) { return radio_text_of(radio_voice(), line, loud, here); }
std::string radio_text_of(int voice, int line, bool loud, bool here)
{
    if (!s_ready || line < 0 || line > 31) return ""; const uint32_t id = RADIO_TEXT[std::max(0, std::min(RADIO_VOICES - 1, voice))][loud][line]; std::lock_guard<std::mutex> lk(s_text_mtx);
    if (here) { const auto f = s_here.find(id); if (f != s_here.end()) return f->second; }
    const auto f = s_text.find(id); if (f != s_text.end()) return f->second; char t[24]; snprintf(t, sizeof t, "Line %d", line + 1); return t;
}
std::string radio_label(uint32_t id)
{
    std::lock_guard<std::mutex> lk(s_text_mtx); for (const Texts *t : { &s_here, &s_text }) { const auto f = t->find(id); if (f != t->end()) return f->second; } return "";
}
int radio_lang() { return (int)s_lang_done; }
