#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { const uint8_t *data; size_t size; } Blob;
int fpk_rank(const char *name, int is_fpkd); // where a file of this type goes in a pack: the game loads them in order
void md5_of(const uint8_t *d, size_t n, uint8_t *out);
void fpk_name_sum(const char *name, uint32_t n, uint8_t *out); // the 16 bytes that a pack has for each file: the MD5 of its name
int fpk_check(const uint8_t *d, size_t n); // is this one of the game's .fpk/.fpkd packs?
// Merges packs in order, later ones win. base may be empty. Returns malloc'd data, or 0.
uint8_t *fpk_merge(Blob base, const Blob *mods, int count, int is_fpkd, size_t *out, int *replaced, int *added);
// Calls each(arg, plain name, data, size) for every file in a pack. 0 if it is damaged.
int fpk_list(Blob b, void (*each)(void *, const char *, const uint8_t *, uint32_t), void *arg);
// Undoes the game's packing (encryption and compression). Returns malloc'd data, or 0.
uint8_t *unpack_game(const uint8_t *d, size_t n, size_t full, size_t *out);
#ifdef __cplusplus
}
#endif
