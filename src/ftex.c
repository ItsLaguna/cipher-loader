#include "ftex.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint32_t u16(const uint8_t *p) { return p[0] | p[1] << 8; }
int ftex_info(const uint8_t *d, size_t n, FtexInfo *i) {
    if (n < 64 || memcmp(d, "FTEX", 4)) return 0;
    i->format = u16(d + 8); i->width = u16(d + 10); i->height = u16(d + 12); i->depth = u16(d + 14); i->mips = d[16]; i->cube = (u32(d + 28) & 4) != 0;
    return i->mips && i->mips <= 15 && 64 + (size_t)i->mips * 16 <= n;
}
int ftex_part(const uint8_t *d, int mip) { return d[64 + mip * 16 + 13]; }
// Each size is a list of chunks (packed size, size, position), or plain pixels when it has none.
uint8_t *ftex_mip(const uint8_t *d, size_t n, int mip, const uint8_t *p, size_t pn, uint32_t *size) {
    (void)n; const uint8_t *m = d + 64 + mip * 16; uint32_t at = u32(m), full = u32(m + 4), count = u16(m + 14), done = 0; uint8_t *o;
    if (at > pn || full > 0x10000000 || at + (uint64_t)count * 8 > pn || !(o = malloc((size_t)full + 1))) return 0;
    if (!count) { if ((uint64_t)at + full > pn) goto bad; memcpy(o, p + at, full); done = full; }
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *c = p + at + i * 8; uint32_t packed = u16(c), plain = u16(c + 2); uint64_t from = (uint64_t)at + (u32(c + 4) & 0x7fffffff);
        if (!plain && packed) plain = 0x10000; // does not fit in 16 bits
        if (from + packed > pn || (uint64_t)done + plain > full) goto bad;
        uLongf got = plain; // the top bit says that it is not packed. A few are packed, but to the same size
        if (packed != plain) { if (uncompress(o + done, &got, p + from, packed) != Z_OK || got != plain) goto bad; }
        else if (u32(c + 4) >> 31 || uncompress(o + done, &got, p + from, packed) != Z_OK || got != plain) memcpy(o + done, p + from, plain);
        done += plain;
    }
    if (done == full) { *size = full; return o; }
bad: free(o); return 0;
}
