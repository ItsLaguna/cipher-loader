// The animations say where a hand goes, and the arm follows. They are made for a man. A woman's shoulders are 4 cm further in, so when a man's
// arm is nearly straight, hers can't get there and sticks out stiffly. The game knows: in some cutscenes it moves her hands by those 4 cm. While
// you play it never does, so it's done here in the same way, but only as far as her arm would be too short.
#include "common.h"
#include <math.h>
struct V { float x, y, z, w; };
typedef void (*ArmFn)(const uint8_t *, uint8_t *, uint8_t *); static ArmFn o_arm; volatile bool g_armed; // a weapon is in use: both hands have to stay on it
enum { TWO_BONES = 8, UPPER = 6 }; static const float INWARDS = .04f;
static V rotate(const V &q, const V &v) { const float x = 2 * (q.y * v.z - q.z * v.y), y = 2 * (q.z * v.x - q.x * v.z), z = 2 * (q.x * v.y - q.y * v.x); return { v.x + q.w * x + q.y * z - q.z * y, v.y + q.w * y + q.z * x - q.x * z, v.z + q.w * z + q.x * y - q.y * x, 0 }; }
static float length(const V &v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }
static void h_arm(const uint8_t *unit, uint8_t *at, uint8_t *to) // to: +0x10 where the hand goes
{
    o_arm(unit, at, to); int16_t b[4], hand; memcpy(b, unit + 0x30, 8); memcpy(&hand, unit + 0x3c, 2); if (*(const int32_t *)unit != TWO_BONES || g_armed || (g_dress && gesture_stands())) return; /* in the editor she moves as in Metal Gear Online, and that is made for her already */ const int16_t *map = *(int16_t **)(at + 0x38);
    auto bone = [&](int i) { return i < 0 ? -1 : map ? map[i] : i; }; const int neck = bone(b[0]), upper = bone(b[1]), lower = bone(b[2]), h = bone(hand); if (!((neck == 5 && upper == UPPER) || (neck == 9 && upper == 10)) || lower != upper + 1 || h != upper + 2) return;
    const uint8_t *bones = *(uint8_t **)(at + 0x30); float mark; memcpy(&mark, bones + UPPER * 32 + 16, 4); if (mark != HER_ARM) return; // Cipher's own bodies for her, nobody else
    const int32_t from = *(int32_t *)(at + 0x68), up = *(const int32_t *)(bones + neck * 32); const V *turn = *(V **)(at + 0x50), *pos = *(V **)(at + 0x58); if (from > 0) return;
    const V &s = pos[upper - from], base = up >= 0 ? pos[up - from] : V{}; V goal; memcpy(&goal, to + 16, 16); V a, c; memcpy(&a, bones + lower * 32 + 16, 16); memcpy(&c, bones + h * 32 + 16, 16);
    const float whole = length(a) + length(c), reach = length({ base.x + goal.x - s.x, base.y + goal.y - s.y, base.z + goal.z - s.z, 0 }); float k = (reach / whole - .88f) / .12f; if (!(k > 0)) return; k = std::min(1.f, k); k *= k * (3 - 2 * k);
    const V out = rotate(turn[neck - from], { upper == UPPER ? INWARDS * k : -INWARDS * k, 0, 0, 0 }), was = goal; goal.x -= out.x; goal.y -= out.y; goal.z -= out.z; memcpy(to + 16, &goal, 12); o_arm(unit, at, to); memcpy(to + 16, &was, 12);
    static bool said; if (!said) { said = true; put("arms: her hands go where her arms can reach"); }
}
void arms_start(uint8_t *base, void *(*hook)(uint8_t *, int, const void *))
{
    static const uint8_t SIG[] = { 0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x6c,0x24,0x90,0x48,0x81,0xec,0x70,0x01,0,0 }; uint8_t *f = base + 0x1a8bfe0;
    if (!IsBadReadPtr(f, sizeof SIG) && !memcmp(f, SIG, sizeof SIG)) o_arm = (ArmFn)hook(f, 14, (void *)h_arm); if (!o_arm) put("! arms: hers stay stiff in this version");
}
