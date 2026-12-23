#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
// The game's textures: a .ftex with the sizes, and the pixels in .1.ftexs and up.
typedef struct { int format, width, height, depth, mips, cube; } FtexInfo; // format: 0 RGBA, 1 grey, 2 BC1, 3 BC2, 4 BC3
int ftex_info(const uint8_t *d, size_t n, FtexInfo *i);
int ftex_part(const uint8_t *d, int mip); // which .ftexs holds this size, 0 is the .ftex itself
uint8_t *ftex_mip(const uint8_t *d, size_t n, int mip, const uint8_t *part, size_t pn, uint32_t *size); // malloc'd pixels, or 0
#ifdef __cplusplus
}
#endif
