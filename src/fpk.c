#include <math.h>
#include "fpk.h"
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
// Pack layout: 48 byte header, 48 bytes per file, 16 per reference, names, then the data. All padded to 16.
typedef struct { const char *name; uint32_t nlen; const uint8_t *data; uint32_t size; uint8_t md5[16]; char *key; int rank; } Ent;
typedef struct { Ent *e; int n; Blob ref[4096]; int nref; } Pack;

static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
int fpk_check(const uint8_t *d, size_t n) {
    if (n < 48 || memcmp(d, "foxfpk", 6) || memcmp(d + 7, "win", 3)) return 0;
    uint64_t c = u32(d + 36), r = u32(d + 40);
    return 48 + c * 48 + r * 16 <= n;
}
// The order the game's own packs use for file types. Files must keep it, or packs with scripts fail to load.
static const char *const FPK_ORDER[] = { "caar","fnt","atsh","frig","adm","frt","fpkl","fsm","ftdp","geobv","ftex","geoms","gimr","gpfp","grxla","grxoc","htre","lba","lpsh","mog","mtar","nav2","nta","rdf","ends","sand","mbl","tcvp","spch","trap","uigb","uilb","pcsp","tre2","fstb","twpf","fv2t","fmdl","geom","gskl","fcnp","frdv","fdes","fclo","uif","uia","subp","sani","ladb","frl","fv2","obr","lng2","mtard","obrb","dfrm",0 };
static const char *const FPKD_ORDER[] = { "fox2","evf","parts","vfxlb","vfx","vfxlf","veh","frld","des","bnd","tgt","phsd","ph","sim","clo","fsd","sdf","lua","lng",0 };

static char *key_of(const char *s, uint32_t n) { // plain name: no drive letter, no leading slash, back slashes
    const char *c = memchr(s, ':', n); if (c) { n -= (uint32_t)(c + 1 - s); s = c + 1; }
    while (n && (*s == '/' || *s == '\\')) { s++; n--; }
    char *k = malloc(n + 1); if (!k) return 0;
    for (uint32_t i = 0; i < n; i++) k[i] = s[i] == '/' ? '\\' : s[i];
    k[n] = 0; return k;
}
static int rank_of(const char *k, int d) {
    const char *x = strrchr(k, '.'); const char *const *o = d ? FPKD_ORDER : FPK_ORDER; int i = 0;
    for (; o[i]; i++) if (x && !strcmp(x + 1, o[i])) return i;
    return i;
}
int fpk_rank(const char *name, int d) { return rank_of(name, d); }
void md5_of(const uint8_t *d, size_t n, uint8_t *out) {
    static const uint8_t S[16] = { 7,12,17,22, 5,9,14,20, 4,11,16,23, 6,10,15,21 }; uint32_t K[64], s[4] = { 0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476 };
    for (int i = 0; i < 64; i++) K[i] = (uint32_t)floor(fabs(sin(i + 1.0)) * 4294967296.0);
    uint8_t end[128] = {0}; size_t whole = n / 64 * 64, rest = n - whole, more = rest + 9 > 64 ? 128 : 64; uint64_t bits = (uint64_t)n * 8; memcpy(end, d + whole, rest); end[rest] = 0x80; memcpy(end + more - 8, &bits, 8);
    for (size_t at = 0; at < whole + more; at += 64) {
        const uint8_t *m = at < whole ? d + at : end + (at - whole); uint32_t a = s[0], b = s[1], c = s[2], e = s[3];
        for (uint32_t i = 0; i < 64; i++) {
            uint32_t f, g; if (i < 16) { f = (b & c) | (~b & e); g = i; } else if (i < 32) { f = (e & b) | (~e & c); g = (5 * i + 1) % 16; } else if (i < 48) { f = b ^ c ^ e; g = (3 * i + 5) % 16; } else { f = c ^ (b | ~e); g = (7 * i) % 16; }
            f += a + K[i] + u32(m + g * 4); a = e; e = c; c = b; uint32_t r = S[i / 16 * 4 + i % 4]; b += f << r | f >> (32 - r);
        }
        s[0] += a; s[1] += b; s[2] += c; s[3] += e;
    }
    memcpy(out, s, 16);
}
void fpk_name_sum(const char *name, uint32_t n, uint8_t *out) { md5_of((const uint8_t *)name, n > 1000 ? 1000 : n, out); }
static int cmp_a(const void *a, const void *b) { const Ent *x = a, *y = b; return x->rank != y->rank ? x->rank - y->rank : strcmp(x->key, y->key); }
static int cmp_d(const void *a, const void *b) { const Ent *x = a, *y = b; return x->rank != y->rank ? x->rank - y->rank : strcmp(y->key, x->key); }

static int take(Pack *p, Blob b, int d, int keep_refs, int *replaced, int *added) {
    uint32_t c = u32(b.data + 36), r = u32(b.data + 40);
    Ent *e = realloc(p->e, (p->n + c + 1) * sizeof(Ent)); if (!e) return 0;
    p->e = e; int old = p->n;
    for (uint32_t i = 0; i < c; i++) {
        const uint8_t *h = b.data + 48 + i * 48; uint32_t at = u32(h), size = u32(h + 8), nat = u32(h + 16), nlen = u32(h + 24);
        if ((uint64_t)at + size > b.size || (uint64_t)nat + nlen > b.size || nlen > 1024) return 0;
        Ent x = { (const char *)b.data + nat, nlen, b.data + at, size, {0}, 0, 0 }; memcpy(x.md5, h + 32, 16);
        if (!(x.key = key_of(x.name, nlen))) return 0;
        x.rank = rank_of(x.key, d); int f = -1;
        if (old) for (int k = 0; k < p->n && f < 0; k++) if (!strcmp(p->e[k].key, x.key)) f = k;
        if (f >= 0) { p->e[f].data = x.data; p->e[f].size = x.size; free(x.key); if (replaced) ++*replaced; }
        else { p->e[p->n++] = x; if (added) ++*added; }
    }
    if (keep_refs) for (uint32_t i = 0; i < r && p->nref < 4096; i++) {
        const uint8_t *h = b.data + 48 + c * 48 + i * 16; uint32_t nat = u32(h), nlen = u32(h + 8);
        if ((uint64_t)nat + nlen > b.size) return 0;
        p->ref[p->nref].data = b.data + nat; p->ref[p->nref++].size = nlen;
    }
    return 1;
}
#define PAD(x) (((x) + 15) & ~(uint64_t)15)
static void w32(uint8_t *p, uint64_t v) { uint32_t x = (uint32_t)v; memcpy(p, &x, 4); }
uint8_t *fpk_merge(Blob base, const Blob *mods, int count, int is_fpkd, size_t *out, int *replaced, int *added) {
    Pack *p = calloc(1, sizeof *p); uint8_t *o = 0; if (!p) return 0;
    *replaced = *added = 0; int ok = 1, first = 0;
    if (base.data) ok = fpk_check(base.data, base.size) && take(p, base, is_fpkd, 1, 0, 0);
    else if (count) { ok = fpk_check(mods[0].data, mods[0].size) && take(p, mods[0], is_fpkd, 1, 0, added); first = 1; }
    for (int i = first; ok && i < count; i++) ok = fpk_check(mods[i].data, mods[i].size) && take(p, mods[i], is_fpkd, 0, replaced, added);
    if (!ok) goto done;
    if (*added && (base.data || count > 1)) qsort(p->e, p->n, sizeof(Ent), is_fpkd ? cmp_d : cmp_a);
    uint64_t names = 48 + (uint64_t)p->n * 48 + (uint64_t)p->nref * 16, at = names, size;
    for (int i = 0; i < p->n; i++) at += p->e[i].nlen + 1;
    for (int i = 0; i < p->nref; i++) at += p->ref[i].size + 1;
    size = PAD(at); for (int i = 0; i < p->n; i++) size += PAD((uint64_t)p->e[i].size);
    if (size > 0x7fffffff || !(o = calloc(1, size))) goto done;
    memcpy(o, "foxfpk", 6); o[6] = is_fpkd ? 'd' : 0; memcpy(o + 7, "win", 3);
    w32(o + 10, size); w32(o + 32, 2); w32(o + 36, p->n); w32(o + 40, p->nref);
    uint64_t dat = PAD(at); at = names;
    for (int i = 0; i < p->n; i++) {
        uint8_t *h = o + 48 + i * 48; Ent *e = &p->e[i];
        w32(h, dat); w32(h + 8, e->size); w32(h + 16, at); w32(h + 24, e->nlen); memcpy(h + 32, e->md5, 16);
        memcpy(o + at, e->name, e->nlen); at += e->nlen + 1;
        memcpy(o + dat, e->data, e->size); dat += PAD((uint64_t)e->size);
    }
    for (int i = 0; i < p->nref; i++) {
        uint8_t *h = o + 48 + (uint64_t)p->n * 48 + i * 16; w32(h, at); w32(h + 8, p->ref[i].size);
        memcpy(o + at, p->ref[i].data, p->ref[i].size); at += p->ref[i].size + 1;
    }
    *out = size;
done:
    for (int i = 0; i < p->n; i++) free(p->e[i].key);
    free(p->e); free(p); return o;
}

static uint8_t *inflate_to(const uint8_t *d, size_t n, size_t full) {
    uint8_t *o = malloc(full + 1); uLongf got = (uLongf)full; if (!o) return 0;
    if (uncompress(o, &got, d, (uLong)n) != Z_OK || got != full) { free(o); return 0; }
    return o;
}
uint8_t *unpack_game(const uint8_t *d, size_t n, size_t full, size_t *out) {
    uint32_t m = n >= 8 ? u32(d) : 0; size_t skip = 0;
    if (m == 0xA0F8EFE6) skip = 8; else if (m == 0xE3F8EFE6 && n > 16) skip = 16;
    size_t len = n - skip; if (skip == 16) { size_t c = u32(d + 12); if (c <= len) len = c; full = u32(d + 8); } else if (skip && full == n) full = len;
    uint8_t *b = malloc(len + 1); if (!b) return 0;
    memcpy(b, d + skip, len);
    if (skip) {
        uint32_t k = u32(d + 4), c = k | ((k ^ 25974) << 16), a = 278 * k, v;
        for (size_t i = 0; i + 4 <= len; i += 4) { memcpy(&v, b + i, 4); v ^= c; memcpy(b + i, &v, 4); c = a + 48828125 * c; }
    }
    if (len != full) { uint8_t *z = full < 0x40000000 ? inflate_to(b, len, full) : 0; free(b); if (!z) return 0; b = z; len = full; }
    *out = len; return b;
}

int fpk_list(Blob b, void (*each)(void *, const char *, const uint8_t *, uint32_t), void *arg) {
    if (!b.data || !fpk_check(b.data, b.size)) return 0;
    uint32_t c = u32(b.data + 36);
    for (uint32_t i = 0; i < c; i++) {
        const uint8_t *h = b.data + 48 + i * 48; uint32_t at = u32(h), size = u32(h + 8), nat = u32(h + 16), nlen = u32(h + 24);
        if ((uint64_t)at + size > b.size || (uint64_t)nat + nlen > b.size || nlen > 1024) return 0;
        char *k = key_of((const char *)b.data + nat, nlen); if (!k) return 0;
        each(arg, k, b.data + at, size); free(k);
    }
    return 1;
}
