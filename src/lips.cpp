// The avatar's mouth moves while it says one of the lines from Metal Gear Online. All of these recordings come with what a mouth does during
// them (radio.cpp keeps that). The game knows how to show it: each mouth gets a list of movements and how far it is, every frame. But the sound
// engine only does that for sounds that belong to a character, and these lines are heard like the radio, so nobody gets theirs. So it is done
// here: the game makes its kind of list out of the data, and the avatar's mouth gets it, through the function that the sound engine uses.
#include "common.h"
#define MOUTHS 0x2ba7858     // -> what holds what holds the mouths
#define MOUTHS_TYPE 0x2176538
#define GIVE_FN 0x4cdb10     // (the mouths, answer, list, number, ms): gives it to those with that number
#define LIST_FN 0x1d81b20    // (where to, data): makes the list
#define SET_FN 0x16090       // (where, what): and lets go of what was there
#define FACES_FN 0x9bec50    // makes the faces of the players, one for each. Called with what keeps them
#define FACE_TYPE 0x2555d58
#define MOUTH_TYPE 0x2179000
#define NUMBER 0x43697068u   // of the avatar's mouth, only while it is given something
#define LATE 60              // the sound starts a bit after it was asked for
typedef uint64_t (*FacesFn)(uint8_t *); static FacesFn o_faces; static uint8_t *s_exe, *volatile s_faces; static std::mutex s_mtx;
static const std::vector<uint8_t> *s_next; static uint64_t s_list; static DWORD s_from; static uint32_t s_long; static float s_most; static int s_given; // s_next: asked for, not started yet
template <class T> static bool get(const void *p, T *to) { if ((uintptr_t)p < 0x10000 || IsBadReadPtr(p, sizeof(T))) return false; memcpy(to, p, sizeof(T)); return true; }
static uint8_t *mouth(const char **why) // the avatar's
{
    uint8_t *w = s_faces, **list, *in, *m, *type; uint32_t first, n, i = look_me_index(); *why = "no faces yet"; if (!w) return nullptr;
    *why = "its face is not there"; if (!get(w + 0xc, &first) || !get(w + 8, &n) || !get(w + 0x5f8, &list) || !list || i < first || i - first >= n || n > 64 || !get(list + (i - first), &in) || !in || !get(in - 0x68, &type) || type != s_exe + FACE_TYPE) return nullptr;
    *why = "its mouth is not there"; if (!get(in - 0x68 + 0x80, &m) || !m || !get(m, &type) || type != s_exe + MOUTH_TYPE || IsBadWritePtr(m + 0x88, 12)) return nullptr;
    uint8_t *a, *b; *why = "its mouth has no shapes"; if (!get(m + 0x10, &a) || !a || !get(m + 0x18, &b) || !b) return nullptr;
    *why = ""; return m;
}
static uint8_t *mouths() { uint8_t *d, *m, *type; return get(s_exe + MOUTHS, &d) && d && get(d, &m) && m && get(m, &type) && type == s_exe + MOUTHS_TYPE ? m : nullptr; }
static void let_go() { if (s_list) ((void (*)(uint64_t *, uint64_t))(s_exe + SET_FN))(&s_list, 0); s_list = 0; }
void lips_line(const std::string &event) { const auto *d = radio_lips(event); std::lock_guard<std::mutex> lk(s_mtx); if (s_exe && d) s_next = d; }
static uint32_t length(const std::vector<uint8_t> &d) // how many, then where each one is, then when it starts (20 bits), for how long (12) and what the mouth does
{
    uint32_t n = 0, end = 0; if (d.size() < 8) return 0; memcpy(&n, &d[0], 4); if (n < 2 || n > 999 || 4 + n * 2 > d.size()) return 0;
    for (uint32_t i = 1; i < n; i++) { uint16_t at; uint32_t v; memcpy(&at, &d[4 + i * 2], 2); if (at + 16u > d.size()) return 0; memcpy(&v, &d[at], 4); end = std::max(end, (v & 0xfffff) + (v >> 20)); } return end;
}
void lips_frame() // every frame, where the game updates the player
{
    if (!s_next && !s_list) return; std::lock_guard<std::mutex> lk(s_mtx); const DWORD now = GetTickCount(); const char *why = ""; uint8_t *m = look_is_avatar() ? mouth(&why) : nullptr, *all = mouths(); static int lines; const bool say = lines < 60;
    if (s_next) { // a line starts, maybe during another one
        const auto *d = s_next; s_next = nullptr; let_go(); if (!look_is_avatar()) return; lines++; s_long = length(*d); if (!m || !all || !s_long) { if (say) put("! lips: %s", !m ? why : !all ? "the game has no list of mouths" : "the movements are laid out in another way"); return; }
        uint64_t made = 0; ((uint64_t *(*)(uint64_t *, const uint8_t *))(s_exe + LIST_FN))(&made, d->data()); if (!made) { if (say) put("! lips: the game made no list"); return; } s_list = made; s_from = now; s_most = 0; s_given = 0;
    }
    if (!s_list) return; const int32_t t = (int32_t)(now - s_from) - LATE; const bool over = t > (int32_t)s_long + 700; // the last one closes it
    if (m && all) {
        uint32_t was, mine = NUMBER, answer = 0; float shows; memcpy(&shows, m + 0x90, 4); if (s_given) s_most = std::max(s_most, shows);
        memcpy(&was, m + 0x88, 4); memcpy(m + 0x88, &mine, 4); ((void *(*)(uint8_t *, void *, uint64_t *, uint32_t, int32_t))(s_exe + GIVE_FN))(all, &answer, &s_list, NUMBER, over ? t + 100000 : std::max(0, t)); memcpy(m + 0x88, &was, 4); s_given++;
        if (over) { const float none = 0; memcpy(m + 0x90, &none, 4); }
    }
    if (over || !m) { if (say) put("lips: a line of %.1f s, given %d times, the mouth was moved by up to %.2f%s%s", s_long / 1000.0, s_given, s_most, m ? "" : ", then ", m ? "" : why); let_go(); }
}
static uint64_t h_faces(uint8_t *w) { s_faces = w; return o_faces(w); }
void lips_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t F[24] = { 0x48,0x8b,0xc4,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x68,0xa1,0x48,0x81,0xec,0xb0,0,0,0,0x48,0xc7,0x45,0x37,0xfe }, G[20] = { 0x48,0x8b,0xc4,0x4c,0x89,0x40,0x18,0x48,0x89,0x50,0x10,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56 }, L[15] = { 0x48,0x89,0x4c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x48,0xc7,0x44,0x24,0x28 };
    const uint32_t size = ((IMAGE_NT_HEADERS64 *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew))->OptionalHeader.SizeOfImage;
    if (size < 0x2ba8000 || memcmp(base + FACES_FN, F, sizeof F) || memcmp(base + GIVE_FN, G, sizeof G) || memcmp(base + LIST_FN, L, sizeof L)) { put("! lips: the mouth can't move with the lines in this version"); return; }
    if (!(o_faces = (FacesFn)hook(base + FACES_FN, 19, (void *)h_faces))) { put("! lips: no way to the faces"); return; } s_exe = base; put("lips: ready");
}
