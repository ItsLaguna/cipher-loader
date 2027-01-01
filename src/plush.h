#pragma once
#include <stdint.h>
enum { PLUSH_NOTICED = 1, PLUSH_LEFT = 2, PLUSH_SHOT = 4 };
bool plush_start(uint8_t *base); // once, false: not in this version
int plush_at(uint64_t key, const void *group, const float *place, const float *turn); // each frame it is there. The answer: what the guards did with it so far
void plush_pass(const void *group), plush_clear(); // after all of a group: those that were not named are gone. And all of them
