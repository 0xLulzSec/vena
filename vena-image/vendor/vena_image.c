/* vena_image shim over stb single-header libraries (public domain).
   One transform entry point keeps the Blood FFI surface tiny.

   Formats: 0 png, 1 jpeg, 2 bmp (stb_image_write), 3 webp (own VP8L
   lossless encoder below), 4 avif (own AVIF container mux around an
   AV1 bitstream from a runtime-loaded system libaom; fail-closed
   NULL when libaom is absent or its ABI/layout does not match the
   sanity checks -- no link-time dependency).

   EXIF orientation (JPEG APP1 / PNG eXIf, TIFF IFD0 tag 0x0112) is
   applied to decoded pixels before resize/convert, so every output
   format is display-oriented. Malformed EXIF is ignored (treated as
   orientation 1), never trusted for sizes or offsets.

   Fail-closed caps, checked before allocation where the header
   allows: input <= 64 MiB, source and output <= 16384 per axis and
   <= 64 Mpix, WebP/AVIF encode <= 16 Mpix (token/plane buffers). */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "stb_image_write.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "stb_image_resize.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define VENA_IMG_MAX_INPUT (64u * 1024u * 1024u)
#define VENA_IMG_MAX_AXIS 16384
#define VENA_IMG_MAX_PIXELS (64u * 1024u * 1024u)
#define VENA_IMG_MAX_ENCODE_PIXELS (16u * 1024u * 1024u)

int vena_img_info(const unsigned char *data, int len, int *w, int *h, int *comp) {
    if (!data || len <= 0 || (unsigned)len > VENA_IMG_MAX_INPUT) return 0;
    return stbi_info_from_memory(data, len, w, h, comp);
}

/* ---------------- EXIF orientation ---------------- */

static uint16_t rd16(const unsigned char *p, int big_endian) {
    return big_endian ? (uint16_t)((p[0] << 8) | p[1])
                      : (uint16_t)(p[0] | (p[1] << 8));
}
static uint32_t rd32(const unsigned char *p, int big_endian) {
    return big_endian
        ? ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]
        : (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* TIFF payload -> orientation 1..8, or 0 when absent/malformed. */
static int tiff_orientation(const unsigned char *t, size_t len) {
    if (len < 8) return 0;
    int be;
    if (t[0] == 'I' && t[1] == 'I') be = 0;
    else if (t[0] == 'M' && t[1] == 'M') be = 1;
    else return 0;
    if (rd16(t + 2, be) != 42) return 0;
    uint32_t ifd = rd32(t + 4, be);
    if ((uint64_t)ifd + 2 > len) return 0;
    unsigned count = rd16(t + ifd, be);
    if (count > 512) return 0;
    if ((uint64_t)ifd + 2 + (uint64_t)count * 12 > len) return 0;
    for (unsigned i = 0; i < count; i++) {
        const unsigned char *e = t + ifd + 2 + i * 12;
        if (rd16(e, be) != 0x0112) continue;
        if (rd16(e + 2, be) != 3) return 0;       /* SHORT only */
        if (rd32(e + 4, be) != 1) return 0;       /* exactly one value */
        unsigned v = rd16(e + 8, be);
        return (v >= 1 && v <= 8) ? (int)v : 0;
    }
    return 0;
}

int vena_img_orientation(const unsigned char *data, int len) {
    if (!data || len <= 0 || (unsigned)len > VENA_IMG_MAX_INPUT) return 0;
    size_t n = (size_t)len;
    /* JPEG: walk segments until SOS/EOI, look for APP1 "Exif\0\0". */
    if (n >= 4 && data[0] == 0xFF && data[1] == 0xD8) {
        size_t pos = 2;
        while (pos + 4 <= n) {
            if (data[pos] != 0xFF) return 0;
            unsigned marker = data[pos + 1];
            if (marker == 0xDA || marker == 0xD9) return 0;  /* SOS / EOI */
            if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD8)) {
                pos += 2;
                continue;
            }
            unsigned seg = (data[pos + 2] << 8) | data[pos + 3];
            if (seg < 2 || pos + 2 + seg > n) return 0;
            if (marker == 0xE1 && seg >= 8 &&
                memcmp(data + pos + 4, "Exif\0\0", 6) == 0) {
                return tiff_orientation(data + pos + 10, seg - 8);
            }
            pos += 2 + seg;
        }
        return 0;
    }
    /* PNG: walk chunks, eXIf payload is a bare TIFF stream. */
    static const unsigned char png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (n >= 8 && memcmp(data, png_sig, 8) == 0) {
        size_t pos = 8;
        int chunks = 0;
        while (pos + 12 <= n && chunks++ < 4096) {
            uint32_t clen = ((uint32_t)data[pos] << 24) | ((uint32_t)data[pos + 1] << 16) |
                            ((uint32_t)data[pos + 2] << 8) | data[pos + 3];
            if ((uint64_t)pos + 12 + clen > n) return 0;
            if (memcmp(data + pos + 4, "eXIf", 4) == 0)
                return tiff_orientation(data + pos + 8, clen);
            if (memcmp(data + pos + 4, "IEND", 4) == 0) return 0;
            pos += 12 + clen;
        }
        return 0;
    }
    return 0;
}

/* Apply orientation 2..8 to RGBA pixels. Returns malloc'd buffer and
   display dimensions, or NULL on allocation failure. Orientation 1/0
   is handled by the caller (no copy). */
static unsigned char *apply_orientation(const unsigned char *px, int w, int h,
                                        int orientation, int *ow, int *oh) {
    int dw = (orientation >= 5) ? h : w;
    int dh = (orientation >= 5) ? w : h;
    unsigned char *out = (unsigned char *)malloc((size_t)dw * dh * 4);
    if (!out) return NULL;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int dx, dy;
            switch (orientation) {
                case 2: dx = w - 1 - x; dy = y; break;
                case 3: dx = w - 1 - x; dy = h - 1 - y; break;
                case 4: dx = x; dy = h - 1 - y; break;
                case 5: dx = y; dy = x; break;
                case 6: dx = h - 1 - y; dy = x; break;
                case 7: dx = h - 1 - y; dy = w - 1 - x; break;
                case 8: dx = y; dy = w - 1 - x; break;
                default: dx = x; dy = y; break;
            }
            memcpy(out + ((size_t)dy * dw + dx) * 4,
                   px + ((size_t)y * w + x) * 4, 4);
        }
    }
    *ow = dw; *oh = dh;
    return out;
}

/* ---------------- growable byte buffer ---------------- */

typedef struct { unsigned char *buf; size_t len; size_t cap; int fail; } vbuf;

static void vbuf_put(vbuf *b, const void *data, size_t n) {
    if (b->fail) return;
    if (b->len + n > b->cap) {
        size_t ncap = b->cap ? b->cap : 65536;
        while (ncap < b->len + n) {
            if (ncap > (size_t)1 << 30) { b->fail = 1; return; }
            ncap *= 2;
        }
        unsigned char *nb = (unsigned char *)realloc(b->buf, ncap);
        if (!nb) { b->fail = 1; return; }
        b->buf = nb; b->cap = ncap;
    }
    memcpy(b->buf + b->len, data, n);
    b->len += n;
}
static void vbuf_byte(vbuf *b, unsigned v) {
    unsigned char c = (unsigned char)v;
    vbuf_put(b, &c, 1);
}
static void vbuf_u32le(vbuf *b, uint32_t v) {
    unsigned char t[4] = {(unsigned char)v, (unsigned char)(v >> 8),
                          (unsigned char)(v >> 16), (unsigned char)(v >> 24)};
    vbuf_put(b, t, 4);
}
static void vbuf_u32be(vbuf *b, uint32_t v) {
    unsigned char t[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16),
                          (unsigned char)(v >> 8), (unsigned char)v};
    vbuf_put(b, t, 4);
}

/* stb_image_write callback context: same layout prefix as vbuf. */
static void grow(void *ctx, void *data, int size) {
    vbuf *b = (vbuf *)ctx;
    if (size < 0) { b->fail = 1; return; }
    vbuf_put(b, data, (size_t)size);
}

/* ---------------- WebP lossless (VP8L) encoder ----------------
   Own encoder: subtract-green transform, one Huffman group,
   length-limited canonical Huffman codes built from real symbol
   frequencies, LZ77 backward references (hash chains). No color
   cache, no predictor/color transforms. Lossless for every quality
   value; quality is accepted for API symmetry and ignored.
   Bitstream layout follows the VP8L specification (RFC 9649):
   signature, 14-bit dims, transforms, meta-Huffman bit, color-cache
   bit, five prefix codes, then literals / backward references. */

typedef struct { vbuf out; uint32_t acc; int nbits; } bitw;

static void bw_bit(bitw *bw, int bit) {
    bw->acc |= (uint32_t)(bit & 1) << bw->nbits;
    if (++bw->nbits == 8) {
        vbuf_byte(&bw->out, bw->acc);
        bw->acc = 0; bw->nbits = 0;
    }
}
static void bw_bits(bitw *bw, uint32_t value, int n) {  /* LSB first */
    for (int i = 0; i < n; i++) bw_bit(bw, (value >> i) & 1);
}
static void bw_huff(bitw *bw, uint32_t code, int len) {  /* MSB first */
    for (int i = len - 1; i >= 0; i--) bw_bit(bw, (code >> i) & 1);
}
static void bw_flush(bitw *bw) {
    if (bw->nbits) { vbuf_byte(&bw->out, bw->acc); bw->acc = 0; bw->nbits = 0; }
}

/* Length-limited Huffman code lengths via package-merge.
   freq[s] > 0 symbols get lengths in [1..limit]; others 0.
   Returns 0 on failure. n <= 280, limit <= 15. */
typedef struct { uint64_t weight; uint16_t count[280]; } pm_item;

static int pm_cmp(const void *a, const void *b) {
    uint64_t x = ((const pm_item *)a)->weight, y = ((const pm_item *)b)->weight;
    return (x > y) - (x < y);
}

static int huffman_lengths(const uint32_t *freq, int n, int limit, uint8_t *lengths) {
    memset(lengths, 0, (size_t)n);
    int used = 0, only = -1;
    for (int i = 0; i < n; i++) if (freq[i]) { used++; only = i; }
    if (used == 0) return 0;
    if (used == 1) { lengths[only] = 1; return 1; }
    if (used == 2) {
        for (int i = 0; i < n; i++) if (freq[i]) lengths[i] = 1;
        return 1;
    }
    /* Leaves sorted by weight. */
    pm_item *leaves = (pm_item *)calloc((size_t)used, sizeof(pm_item));
    pm_item *list = (pm_item *)calloc((size_t)2 * used, sizeof(pm_item));
    pm_item *next = (pm_item *)calloc((size_t)2 * used, sizeof(pm_item));
    if (!leaves || !list || !next) { free(leaves); free(list); free(next); return 0; }
    int li = 0;
    for (int i = 0; i < n; i++) if (freq[i]) {
        leaves[li].weight = freq[i];
        leaves[li].count[i] = 1;
        li++;
    }
    qsort(leaves, (size_t)used, sizeof(pm_item), pm_cmp);
    memcpy(list, leaves, (size_t)used * sizeof(pm_item));
    int list_n = used;
    for (int depth = 1; depth < limit; depth++) {
        /* Package consecutive pairs of the current list. */
        int pkg_n = list_n / 2;
        /* Merge packages with leaves, both sorted by weight. */
        int a = 0, b = 0, out_n = 0;
        while (a < used || b < pkg_n) {
            uint64_t pkg_w = 0;
            if (b < pkg_n) pkg_w = list[2 * b].weight + list[2 * b + 1].weight;
            if (b >= pkg_n || (a < used && leaves[a].weight <= pkg_w)) {
                next[out_n++] = leaves[a++];
            } else {
                pm_item merged;
                merged.weight = pkg_w;
                for (int s = 0; s < n; s++)
                    merged.count[s] = (uint16_t)(list[2 * b].count[s] + list[2 * b + 1].count[s]);
                next[out_n++] = merged;
                b++;
            }
        }
        memcpy(list, next, (size_t)out_n * sizeof(pm_item));
        list_n = out_n;
    }
    /* First 2*used-2 items: symbol counts are the code lengths. */
    int take = 2 * used - 2;
    if (take > list_n) take = list_n;
    for (int i = 0; i < take; i++)
        for (int s = 0; s < n; s++)
            lengths[s] = (uint8_t)(lengths[s] + list[i].count[s]);
    free(leaves); free(list); free(next);
    /* Validate: every used symbol has a length, Kraft sum == 1. */
    uint64_t kraft = 0;
    for (int i = 0; i < n; i++) {
        if (freq[i] && (lengths[i] == 0 || lengths[i] > limit)) return 0;
        if (lengths[i]) kraft += (uint64_t)1 << (limit - lengths[i]);
    }
    return kraft == ((uint64_t)1 << limit);
}

/* Canonical codes from lengths. Single-symbol code is zero bits. */
static void canonical_codes(const uint8_t *lengths, int n, uint32_t *codes) {
    int bl_count[16] = {0};
    for (int i = 0; i < n; i++) if (lengths[i]) bl_count[lengths[i]]++;
    uint32_t next_code[16] = {0};
    uint32_t code = 0;
    for (int bits = 1; bits < 16; bits++) {
        code = (code + (uint32_t)bl_count[bits - 1]) << 1;
        next_code[bits] = code;
    }
    for (int i = 0; i < n; i++)
        codes[i] = lengths[i] ? next_code[lengths[i]]++ : 0;
}

/* Write one prefix code (simple when 1-2 symbols <= 255, else normal
   with code-length-code + repeat tokens). */
static int vp8l_write_code(bitw *bw, const uint8_t *lengths, int n) {
    int used = 0, first = -1, second = -1;
    for (int i = 0; i < n; i++) if (lengths[i]) {
        if (first < 0) first = i; else second = i;
        used++;
    }
    if (used == 0) return 0;
    if (used <= 2 && first <= 255 && (second < 0 || second <= 255)) {
        bw_bits(bw, 1, 1);                 /* simple code */
        bw_bits(bw, used - 1, 1);
        if (used == 1 && first <= 1) {
            bw_bits(bw, 0, 1);             /* 1-bit first symbol */
            bw_bits(bw, (uint32_t)first, 1);
        } else {
            bw_bits(bw, 1, 1);             /* 8-bit first symbol */
            bw_bits(bw, (uint32_t)first, 8);
            if (used == 2) bw_bits(bw, (uint32_t)second, 8);
        }
        return 1;
    }
    /* Tokenize the length array with repeat codes 16/17/18. */
    typedef struct { uint8_t sym; uint16_t extra; } cl_token;
    cl_token *tokens = (cl_token *)malloc(sizeof(cl_token) * (size_t)(n + 8));
    if (!tokens) return 0;
    int tn = 0;
    for (int i = 0; i < n;) {
        if (lengths[i] == 0) {
            int run = 0;
            while (i + run < n && lengths[i + run] == 0) run++;
            int left = run;
            while (left >= 11) {
                int chunk = left > 138 ? 138 : left;
                if (left - chunk == 1 || left - chunk == 2) chunk -= 3 - (left - chunk);
                tokens[tn].sym = 18; tokens[tn].extra = (uint16_t)(chunk - 11); tn++;
                left -= chunk;
            }
            if (left >= 3) {
                tokens[tn].sym = 17; tokens[tn].extra = (uint16_t)(left - 3); tn++;
                left = 0;
            }
            while (left-- > 0) { tokens[tn].sym = 0; tokens[tn].extra = 0; tn++; }
            i += run;
        } else {
            int run = 0;
            while (i + run < n && lengths[i + run] == lengths[i]) run++;
            tokens[tn].sym = lengths[i]; tokens[tn].extra = 0; tn++;
            int left = run - 1;
            while (left >= 3) {
                int chunk = left > 6 ? 6 : left;
                if (left - chunk == 1 || left - chunk == 2) chunk -= 3 - (left - chunk);
                if (chunk < 3) break;
                tokens[tn].sym = 16; tokens[tn].extra = (uint16_t)(chunk - 3); tn++;
                left -= chunk;
            }
            while (left-- > 0) { tokens[tn].sym = lengths[i]; tokens[tn].extra = 0; tn++; }
            i += run;
        }
    }
    uint32_t cl_freq[19] = {0};
    for (int i = 0; i < tn; i++) cl_freq[tokens[i].sym]++;
    uint8_t cl_lengths[19];
    if (!huffman_lengths(cl_freq, 19, 7, cl_lengths)) { free(tokens); return 0; }
    {   /* A one-symbol CLC tree would consume zero bits per token in
           the decoder; pad with a dummy symbol to keep it explicit. */
        int cl_used = 0;
        for (int i = 0; i < 19; i++) if (cl_lengths[i]) cl_used++;
        if (cl_used == 1) {
            for (int i = 0; i < 19; i++) if (!cl_lengths[i]) { cl_lengths[i] = 1; break; }
        }
    }
    uint32_t cl_codes[19];
    canonical_codes(cl_lengths, 19, cl_codes);
    static const int order[19] = {17,18,0,1,2,3,4,5,16,6,7,8,9,10,11,12,13,14,15};
    int num = 4;
    for (int i = 0; i < 19; i++) if (cl_lengths[order[i]] && i + 1 > num) num = i + 1;
    bw_bits(bw, 0, 1);                     /* normal code */
    bw_bits(bw, (uint32_t)(num - 4), 4);
    for (int i = 0; i < num; i++) bw_bits(bw, cl_lengths[order[i]], 3);
    bw_bits(bw, 0, 1);                     /* no length truncation */
    for (int i = 0; i < tn; i++) {
        int sym = tokens[i].sym;
        bw_huff(bw, cl_codes[sym], cl_lengths[sym]);
        if (sym == 16) bw_bits(bw, tokens[i].extra, 2);
        else if (sym == 17) bw_bits(bw, tokens[i].extra, 3);
        else if (sym == 18) bw_bits(bw, tokens[i].extra, 7);
    }
    free(tokens);
    return !bw->out.fail;
}

/* Length/distance prefix coding: value -> prefix + extra bits. */
static void prefix_encode(int value, int *prefix, int *extra_bits, int *extra) {
    if (value <= 4) { *prefix = value - 1; *extra_bits = 0; *extra = 0; return; }
    for (int p = 4; p < 40; p++) {
        int eb = (p - 2) >> 1;
        int offset = (2 + (p & 1)) << eb;
        int lo = offset + 1, hi = offset + (1 << eb);
        if (value >= lo && value <= hi) {
            *prefix = p; *extra_bits = eb; *extra = value - lo;
            return;
        }
    }
    *prefix = 39; *extra_bits = 18; *extra = 0;
}

/* Distance-code neighbourhood table (code 1..120 -> dx, dy). */
static const int8_t kDistMap[120][2] = {
    {0,1},{1,0},{1,1},{-1,1},{0,2},{2,0},{1,2},{-1,2},{2,1},{-2,1},
    {2,2},{-2,2},{0,3},{3,0},{1,3},{-1,3},{3,1},{-3,1},{2,3},{-2,3},
    {3,2},{-3,2},{0,4},{4,0},{1,4},{-1,4},{4,1},{-4,1},{3,3},{-3,3},
    {2,4},{-2,4},{4,2},{-4,2},{0,5},{3,4},{-3,4},{4,3},{-4,3},{5,0},
    {1,5},{-1,5},{5,1},{-5,1},{2,5},{-2,5},{5,2},{-5,2},{4,4},{-4,4},
    {3,5},{-3,5},{5,3},{-5,3},{0,6},{6,0},{1,6},{-1,6},{6,1},{-6,1},
    {2,6},{-2,6},{6,2},{-6,2},{4,5},{-4,5},{5,4},{-5,4},{3,6},{-3,6},
    {6,3},{-6,3},{0,7},{7,0},{1,7},{-1,7},{5,5},{-5,5},{7,1},{-7,1},
    {4,6},{-4,6},{6,4},{-6,4},{2,7},{-2,7},{7,2},{-7,2},{3,7},{-3,7},
    {7,3},{-7,3},{5,6},{-5,6},{6,5},{-6,5},{8,0},{4,7},{-4,7},{7,4},
    {-7,4},{8,1},{8,2},{6,6},{-6,6},{8,3},{5,7},{-5,7},{7,5},{-7,5},
    {8,4},{6,7},{-6,7},{7,6},{-7,6},{8,5},{7,7},{-7,7},{8,6},{8,7}
};

typedef struct { int is_match; int len; int dist_code; uint32_t pixel; } vp8l_token;

static unsigned char *encode_webp(const unsigned char *rgba, int w, int h, int *out_len) {
    size_t npix = (size_t)w * (size_t)h;
    if (npix == 0 || npix > VENA_IMG_MAX_ENCODE_PIXELS) return NULL;
    /* Subtract-green transformed pixels: A<<24 | (R-G)<<16 | G<<8 | (B-G). */
    uint32_t *px = (uint32_t *)malloc(npix * sizeof(uint32_t));
    vp8l_token *tokens = (vp8l_token *)malloc(npix * sizeof(vp8l_token));
    int32_t *prev = (int32_t *)malloc(npix * sizeof(int32_t));
    size_t hash_size = 1024;
    while (hash_size < npix * 2 && hash_size < (size_t)1 << 20) hash_size *= 2;
    int32_t *head = (int32_t *)malloc(hash_size * sizeof(int32_t));
    if (!px || !tokens || !prev || !head) {
        free(px); free(tokens); free(prev); free(head);
        return NULL;
    }
    int alpha_used = 0;
    for (size_t i = 0; i < npix; i++) {
        unsigned r = rgba[i * 4], g = rgba[i * 4 + 1], b = rgba[i * 4 + 2], a = rgba[i * 4 + 3];
        if (a != 255) alpha_used = 1;
        px[i] = ((uint32_t)a << 24) | (((r - g) & 255) << 16) | (g << 8) | ((b - g) & 255);
    }
    for (size_t i = 0; i < hash_size; i++) head[i] = -1;
    /* Reverse distance map: (dx+8) + dy*17 -> code, dy 0..7, dx -8..8. */
    int dist_rev[8 * 17];
    for (int i = 0; i < 8 * 17; i++) dist_rev[i] = 0;
    for (int i = 0; i < 120; i++)
        dist_rev[kDistMap[i][1] * 17 + (kDistMap[i][0] + 8)] = i + 1;

    size_t tn = 0;
    size_t i = 0;
    while (i < npix) {
        int best_len = 0, best_code = 0;
        uint32_t hash = (px[i] * 0x1e35a7bdu) >> (32 - 20);
        size_t slot = hash & (hash_size - 1);
        int cand = head[slot];
        int tries = 0;
        while (cand >= 0 && tries++ < 32) {
            size_t p = (size_t)cand;
            if (p < i && px[p] == px[i]) {
                size_t max_len = npix - i;
                if (max_len > 4096) max_len = 4096;
                size_t len = 0;
                while (len < max_len && px[p + len] == px[i + len]) len++;
                if (len >= 3 && (int)len > best_len) {
                    int dx = (int)(i % (size_t)w) - (int)(p % (size_t)w);
                    int dy = (int)(i / (size_t)w) - (int)(p / (size_t)w);
                    int code = 0;
                    if (dy >= 0 && dy < 8 && dx >= -8 && dx <= 8)
                        code = dist_rev[dy * 17 + dx + 8];
                    if (!code && i - p > 120 && i - p + 120 <= 1048576)
                        code = (int)(i - p + 120);
                    if (code) { best_len = (int)len; best_code = code; }
                }
            }
            cand = prev[cand];
        }
        if (best_len >= 3) {
            tokens[tn].is_match = 1;
            tokens[tn].len = best_len;
            tokens[tn].dist_code = best_code;
            tokens[tn].pixel = 0;
            tn++;
            for (int k = 0; k < best_len; k++) {
                size_t pos = i + (size_t)k;
                uint32_t hh = (px[pos] * 0x1e35a7bdu) >> (32 - 20);
                size_t s = hh & (hash_size - 1);
                prev[pos] = head[s];
                head[s] = (int32_t)pos;
            }
            i += (size_t)best_len;
        } else {
            tokens[tn].is_match = 0;
            tokens[tn].len = 1;
            tokens[tn].dist_code = 0;
            tokens[tn].pixel = px[i];
            tn++;
            prev[i] = head[slot];
            head[slot] = (int32_t)i;
            i++;
        }
    }
    free(px); free(prev); free(head);

    uint32_t freq[5][280];
    memset(freq, 0, sizeof(freq));
    for (size_t t = 0; t < tn; t++) {
        if (tokens[t].is_match) {
            int prefix, eb, extra;
            prefix_encode(tokens[t].len, &prefix, &eb, &extra);
            freq[0][256 + prefix]++;
            prefix_encode(tokens[t].dist_code, &prefix, &eb, &extra);
            freq[4][prefix]++;
        } else {
            uint32_t p = tokens[t].pixel;
            freq[0][(p >> 8) & 255]++;
            freq[1][(p >> 16) & 255]++;
            freq[2][p & 255]++;
            freq[3][(p >> 24) & 255]++;
        }
    }
    if (!freq[4][0] && tn > 0) {
        int any = 0;
        for (int s = 0; s < 40; s++) if (freq[4][s]) any = 1;
        if (!any) freq[4][0] = 1;  /* empty distance code as symbol 0 */
    }
    static const int alphabet[5] = {280, 256, 256, 256, 40};
    uint8_t lengths[5][280];
    uint32_t codes[5][280];
    int used[5];
    for (int c = 0; c < 5; c++) {
        if (!huffman_lengths(freq[c], alphabet[c], 15, lengths[c])) {
            free(tokens);
            return NULL;
        }
        canonical_codes(lengths[c], alphabet[c], codes[c]);
        used[c] = 0;
        for (int s = 0; s < alphabet[c]; s++) if (lengths[c][s]) used[c]++;
    }

    bitw bw;
    memset(&bw, 0, sizeof(bw));
    bw_bits(&bw, 0x2f, 8);
    bw_bits(&bw, (uint32_t)(w - 1), 14);
    bw_bits(&bw, (uint32_t)(h - 1), 14);
    bw_bits(&bw, alpha_used ? 1 : 0, 1);
    bw_bits(&bw, 0, 3);                    /* version */
    bw_bits(&bw, 1, 1);                    /* transform present */
    bw_bits(&bw, 2, 2);                    /* subtract-green */
    bw_bits(&bw, 0, 1);                    /* no more transforms */
    bw_bits(&bw, 0, 1);                    /* one Huffman group */
    bw_bits(&bw, 0, 1);                    /* no color cache */
    for (int c = 0; c < 5; c++) {
        if (!vp8l_write_code(&bw, lengths[c], alphabet[c])) {
            free(tokens); free(bw.out.buf);
            return NULL;
        }
    }
    for (size_t t = 0; t < tn; t++) {
        if (tokens[t].is_match) {
            int prefix, eb, extra;
            prefix_encode(tokens[t].len, &prefix, &eb, &extra);
            bw_huff(&bw, codes[0][256 + prefix], lengths[0][256 + prefix]);
            if (eb) bw_bits(&bw, (uint32_t)extra, eb);
            prefix_encode(tokens[t].dist_code, &prefix, &eb, &extra);
            if (used[4] > 1) bw_huff(&bw, codes[4][prefix], lengths[4][prefix]);
            if (eb) bw_bits(&bw, (uint32_t)extra, eb);
        } else {
            uint32_t p = tokens[t].pixel;
            int sym[4] = {(int)((p >> 8) & 255), (int)((p >> 16) & 255),
                          (int)(p & 255), (int)((p >> 24) & 255)};
            for (int c = 0; c < 4; c++) {
                if (used[c] == 1) continue;  /* single symbol: zero bits */
                bw_huff(&bw, codes[c][sym[c]], lengths[c][sym[c]]);
            }
        }
    }
    bw_flush(&bw);
    free(tokens);
    if (bw.out.fail) { free(bw.out.buf); return NULL; }

    vbuf riff = {0};
    vbuf_put(&riff, "RIFF", 4);
    vbuf_u32le(&riff, (uint32_t)(4 + 8 + bw.out.len + (bw.out.len & 1)));
    vbuf_put(&riff, "WEBP", 4);
    vbuf_put(&riff, "VP8L", 4);
    vbuf_u32le(&riff, (uint32_t)bw.out.len);
    vbuf_put(&riff, bw.out.buf, bw.out.len);
    if (bw.out.len & 1) vbuf_byte(&riff, 0);
    free(bw.out.buf);
    if (riff.fail) { free(riff.buf); return NULL; }
    *out_len = (int)riff.len;
    return riff.buf;
}

/* ---------------- AVIF encode via runtime-loaded libaom ----------------
   The AV1 bitstream comes from the system libaom (dlopen, no
   link-time dependency); the AVIF (HEIF) container is muxed here.
   When libaom is absent, or its encoder-config layout does not match
   the sanity-checked defaults, encoding fails closed (NULL) rather
   than guessing struct offsets. Colour is identity-matrix GBR
   (4:4:4, profile 1) so quality 100 is lossless; alpha, when not
   fully opaque, is a second monochrome AV1 item referenced as an
   auxiliary alpha image. */

#if defined(__linux__) || defined(__APPLE__)
#define VENA_HAVE_DLOPEN 1
#include <dlfcn.h>
#endif

#ifdef VENA_HAVE_DLOPEN
typedef struct {
    void *handle;
    void *(*av1_cx)(void);
    int (*enc_config_default)(void *, void *, unsigned);
    int (*enc_init_ver)(void *, void *, void *, long, int);
    int (*encode)(void *, void *, long long, unsigned long, int);
    void *(*get_cx_data)(void *, void **);
    int (*destroy)(void *);
    void *(*img_alloc)(void *, int, unsigned, unsigned, unsigned);
    void (*img_free)(void *);
    int (*control)(void *, int, int);
} aom_api;

static int aom_load(aom_api *api) {
    static const char *names[] = {
        "libaom.so.3", "libaom.so", "libaom.dylib", NULL
    };
    memset(api, 0, sizeof(*api));
    for (int i = 0; names[i] && !api->handle; i++)
        api->handle = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (!api->handle) return 0;
    api->av1_cx = (void *(*)(void))dlsym(api->handle, "aom_codec_av1_cx");
    api->enc_config_default = (int (*)(void *, void *, unsigned))dlsym(api->handle, "aom_codec_enc_config_default");
    api->enc_init_ver = (int (*)(void *, void *, void *, long, int))dlsym(api->handle, "aom_codec_enc_init_ver");
    api->encode = (int (*)(void *, void *, long long, unsigned long, int))dlsym(api->handle, "aom_codec_encode");
    api->get_cx_data = (void *(*)(void *, void **))dlsym(api->handle, "aom_codec_get_cx_data");
    api->destroy = (int (*)(void *))dlsym(api->handle, "aom_codec_destroy");
    api->img_alloc = (void *(*)(void *, int, unsigned, unsigned, unsigned))dlsym(api->handle, "aom_img_alloc");
    api->img_free = (void (*)(void *))dlsym(api->handle, "aom_img_free");
    api->control = (int (*)(void *, int, int))dlsym(api->handle, "aom_codec_control");
    return api->av1_cx && api->enc_config_default && api->enc_init_ver &&
           api->encode && api->get_cx_data && api->destroy &&
           api->img_alloc && api->img_free && api->control;
}

/* aom_codec_enc_cfg_t field offsets (libaom 3.x layout). Verified
   against config-default values before any field is written; a
   mismatch fails closed. */
#define AOM_CFG_PROFILE 8
#define AOM_CFG_W 12
#define AOM_CFG_H 16
#define AOM_CFG_BIT_DEPTH 32
#define AOM_CFG_TIMEBASE_NUM 40
#define AOM_CFG_TIMEBASE_DEN 44
#define AOM_CFG_LAG 56
#define AOM_CFG_END_USAGE 96
#define AOM_CFG_TARGET_BITRATE 136
#define AOM_CFG_MIN_Q 140
#define AOM_CFG_MAX_Q 144
#define AOM_CFG_MONOCHROME 208

static int cfg_int(const unsigned char *cfg, int off) {
    int v; memcpy(&v, cfg + off, sizeof(v)); return v;
}
static void cfg_set(unsigned char *cfg, int off, int v) {
    memcpy(cfg + off, &v, sizeof(v));
}

/* Encode one AV1 still frame. planes_src: for colour, RGBA pixels;
   for alpha (monochrome=1), the alpha channel of RGBA pixels.
   Returns malloc'd OBU stream or NULL. */
static unsigned char *aom_encode_frame(aom_api *api, const unsigned char *rgba,
                                       int w, int h, int quality, int monochrome,
                                       int *out_len) {
    unsigned char cfg[8192];
    unsigned char ctx[1024];
    memset(cfg, 0, sizeof(cfg));
    if (api->enc_config_default(api->av1_cx(), cfg, 0) != 0) return NULL;
    /* Layout sanity: defaults documented in aom_encoder.h. */
    if (cfg_int(cfg, AOM_CFG_W) != 320 || cfg_int(cfg, AOM_CFG_H) != 240 ||
        cfg_int(cfg, AOM_CFG_BIT_DEPTH) != 8 ||
        cfg_int(cfg, AOM_CFG_TIMEBASE_NUM) != 1 ||
        cfg_int(cfg, AOM_CFG_TIMEBASE_DEN) != 30 ||
        cfg_int(cfg, AOM_CFG_TARGET_BITRATE) != 256 ||
        cfg_int(cfg, AOM_CFG_MAX_Q) != 63)
        return NULL;
    cfg_set(cfg, AOM_CFG_PROFILE, monochrome ? 0 : 1);
    cfg_set(cfg, AOM_CFG_W, w);
    cfg_set(cfg, AOM_CFG_H, h);
    cfg_set(cfg, AOM_CFG_LAG, 0);
    cfg_set(cfg, AOM_CFG_END_USAGE, 3);            /* AOM_Q */
    int quant = quality >= 100 ? 0 : (100 - quality) * 63 / 99;
    if (quant < 0) quant = 0;
    if (quant > 63) quant = 63;
    cfg_set(cfg, AOM_CFG_MIN_Q, quant);
    cfg_set(cfg, AOM_CFG_MAX_Q, quant);
    if (monochrome) cfg_set(cfg, AOM_CFG_MONOCHROME, 1);

    int rc = -1;
    for (int abi = 16; abi < 40; abi++) {
        memset(ctx, 0, sizeof(ctx));
        rc = api->enc_init_ver(ctx, api->av1_cx(), cfg, 0, abi);
        if (rc == 0) break;
        if (rc != 3) break;                        /* not ABI mismatch */
    }
    if (rc != 0) return NULL;

    api->control(ctx, 13, 8);                      /* AOME_SET_CPUUSED */
    if (quality >= 100) api->control(ctx, 31, 1);  /* AV1E_SET_LOSSLESS */
    if (!monochrome) {
        api->control(ctx, 45, 1);                  /* color primaries BT.709 */
        api->control(ctx, 46, 13);                 /* transfer sRGB */
        api->control(ctx, 47, 0);                  /* matrix identity (GBR) */
        api->control(ctx, 52, 1);                  /* full range */
    }

    /* AOM_IMG_FMT_I444 = 0x106, AOM_IMG_FMT_I420 = 0x102. */
    void *img = api->img_alloc(NULL, monochrome ? 0x102 : 0x106,
                               (unsigned)w, (unsigned)h, 1);
    if (!img) { api->destroy(ctx); return NULL; }
    unsigned char *planes[3];
    int strides[3];
    for (int p = 0; p < 3; p++) {
        memcpy(&planes[p], (char *)img + 64 + p * (int)sizeof(void *), sizeof(void *));
        memcpy(&strides[p], (char *)img + 88 + p * 4, sizeof(int));
    }
    if (!planes[0] || (!monochrome && (!planes[1] || !planes[2]))) {
        api->img_free(img); api->destroy(ctx);
        return NULL;
    }
    if (monochrome) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                planes[0][y * strides[0] + x] = rgba[((size_t)y * w + x) * 4 + 3];
    } else {
        /* Identity matrix plane order is G, B, R. */
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                const unsigned char *px = rgba + ((size_t)y * w + x) * 4;
                planes[0][y * strides[0] + x] = px[1];
                planes[1][y * strides[1] + x] = px[2];
                planes[2][y * strides[2] + x] = px[0];
            }
        }
    }

    vbuf out = {0};
    int ok = api->encode(ctx, img, 0, 1, 0) == 0;
    for (int flush = 0; ok && flush < 5 && out.len == 0; flush++) {
        if (flush > 0) {
            if (api->encode(ctx, NULL, flush, 1, 0) != 0) ok = 0;
        }
        void *iter = NULL;
        void *pkt;
        while (ok && (pkt = api->get_cx_data(ctx, &iter)) != NULL) {
            int kind; void *buf; size_t sz;
            memcpy(&kind, pkt, sizeof(kind));
            memcpy(&buf, (char *)pkt + 8, sizeof(buf));
            memcpy(&sz, (char *)pkt + 16, sizeof(sz));
            if (kind == 0 && buf && sz > 0) vbuf_put(&out, buf, sz);
        }
    }
    api->img_free(img);
    api->destroy(ctx);
    if (!ok || out.fail || out.len == 0) { free(out.buf); return NULL; }
    *out_len = (int)out.len;
    return out.buf;
}

/* Extract the sequence-header OBU (with header + size) from an OBU
   stream, and its profile/level for the av1C box. */
static int av1_seq_header(const unsigned char *obu, size_t len,
                          const unsigned char **seq, size_t *seq_len,
                          int *profile, int *level, int *tier) {
    size_t pos = 0;
    while (pos < len) {
        unsigned header = obu[pos];
        if (header & 0x80) return 0;               /* forbidden bit */
        int type = (header >> 3) & 15;
        int has_ext = (header >> 2) & 1;
        int has_size = (header >> 1) & 1;
        size_t p = pos + 1 + (has_ext ? 1 : 0);
        if (p > len) return 0;
        size_t payload = len - p;
        if (has_size) {
            uint64_t size = 0;
            int shift = 0, done = 0;
            while (p < len && shift < 56) {
                unsigned byte = obu[p++];
                size |= (uint64_t)(byte & 0x7f) << shift;
                shift += 7;
                if (!(byte & 0x80)) { done = 1; break; }
            }
            if (!done || size > len - p) return 0;
            payload = (size_t)size;
        }
        if (type == 1) {                           /* sequence header */
            if (payload < 2) return 0;
            const unsigned char *s = obu + p;
            /* MSB-first bits: profile(3) still(1) reduced(1) ... */
            *profile = s[0] >> 5;
            int reduced = (s[0] >> 3) & 1;
            *level = 0; *tier = 0;
            if (reduced) {
                *level = ((s[0] & 7) << 2) | (s[1] >> 6);
                if (*level > 7) *tier = (s[1] >> 5) & 1;
            } else {
                /* timing(1) [timing info] initial_delay_present(1)
                   [delay(4)] op_count(5) op_idc(12) level(5)...;
                   only the no-timing/no-delay shape libaom emits for
                   stills is parsed; anything else reports level 0
                   and the av1C box still carries the full OBU. */
                int timing = (s[0] >> 2) & 1;
                int delay_present = (s[0] >> 1) & 1;
                if (!timing && !delay_present && payload >= 4) {
                    /* bits: profile3 still1 reduced1 timing1 delay1
                       opcount5 opidc12 level5 */
                    uint32_t bits = ((uint32_t)s[0] << 24) | ((uint32_t)s[1] << 16) |
                                    ((uint32_t)s[2] << 8) | s[3];
                    *level = (int)((bits >> 2) & 31);
                    if (*level > 7) *tier = (int)((bits >> 1) & 1);
                }
            }
            *seq = obu + pos;
            *seq_len = (p - pos) + payload;
            return 1;
        }
        pos = p + payload;
    }
    return 0;
}

static void box_header(vbuf *b, const char *type, size_t content_len) {
    vbuf_u32be(b, (uint32_t)(8 + content_len));
    vbuf_put(b, type, 4);
}

static unsigned char *encode_avif(const unsigned char *rgba, int w, int h,
                                  int quality, int *out_len) {
    size_t npix = (size_t)w * (size_t)h;
    if (npix == 0 || npix > VENA_IMG_MAX_ENCODE_PIXELS) return NULL;
    int has_alpha = 0;
    for (size_t i = 0; i < npix; i++)
        if (rgba[i * 4 + 3] != 255) { has_alpha = 1; break; }

    aom_api api;
    if (!aom_load(&api)) return NULL;
    int color_len = 0, alpha_len = 0;
    unsigned char *color = aom_encode_frame(&api, rgba, w, h, quality, 0, &color_len);
    if (!color) { dlclose(api.handle); return NULL; }
    unsigned char *alpha = NULL;
    if (has_alpha) {
        alpha = aom_encode_frame(&api, rgba, w, h, quality, 1, &alpha_len);
        if (!alpha) { free(color); dlclose(api.handle); return NULL; }
    }
    dlclose(api.handle);

    const unsigned char *seq = NULL, *aseq = NULL;
    size_t seq_len = 0, aseq_len = 0;
    int profile = 1, level = 0, tier = 0, aprofile = 0, alevel = 0, atier = 0;
    if (!av1_seq_header(color, (size_t)color_len, &seq, &seq_len, &profile, &level, &tier) ||
        (has_alpha && !av1_seq_header(alpha, (size_t)alpha_len, &aseq, &aseq_len,
                                      &aprofile, &alevel, &atier))) {
        free(color); free(alpha);
        return NULL;
    }

    /* ftyp */
    vbuf file = {0};
    box_header(&file, "ftyp", 4 + 4 + 12);
    vbuf_put(&file, "avif", 4);
    vbuf_u32be(&file, 0);
    vbuf_put(&file, "avifmif1miaf", 12);

    /* meta (iloc offsets patched after its size is known) */
    vbuf meta = {0};
    vbuf_u32be(&meta, 0);                          /* version/flags */
    /* hdlr */
    box_header(&meta, "hdlr", 4 + 4 + 4 + 12 + 5);
    vbuf_u32be(&meta, 0);
    vbuf_u32be(&meta, 0);
    vbuf_put(&meta, "pict", 4);
    vbuf_u32be(&meta, 0); vbuf_u32be(&meta, 0); vbuf_u32be(&meta, 0);
    vbuf_put(&meta, "vena\0", 5);
    /* pitm */
    box_header(&meta, "pitm", 4 + 2);
    vbuf_u32be(&meta, 0);
    vbuf_byte(&meta, 0); vbuf_byte(&meta, 1);
    /* iinf + infe(s) */
    int items = has_alpha ? 2 : 1;
    box_header(&meta, "iinf", 4 + 2 + (size_t)items * (8 + 4 + 2 + 2 + 4 + 1));
    vbuf_u32be(&meta, 0);
    vbuf_byte(&meta, 0); vbuf_byte(&meta, items);
    for (int id = 1; id <= items; id++) {
        box_header(&meta, "infe", 4 + 2 + 2 + 4 + 1);
        vbuf_u32be(&meta, 2 << 24);                /* version 2 */
        vbuf_byte(&meta, 0); vbuf_byte(&meta, id);
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 0);
        vbuf_put(&meta, "av01", 4);
        vbuf_byte(&meta, 0);
    }
    /* iloc */
    size_t iloc_patch[2] = {0, 0};
    box_header(&meta, "iloc", 4 + 2 + 2 + (size_t)items * (2 + 2 + 2 + 4 + 4));
    vbuf_u32be(&meta, 0);
    vbuf_byte(&meta, 0x44);                        /* offset/length size 4 */
    vbuf_byte(&meta, 0x00);                        /* base/index size 0 */
    vbuf_byte(&meta, 0); vbuf_byte(&meta, items);
    for (int id = 1; id <= items; id++) {
        vbuf_byte(&meta, 0); vbuf_byte(&meta, id);
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 0);  /* data reference */
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 1);  /* extent count */
        iloc_patch[id - 1] = meta.len;
        vbuf_u32be(&meta, 0);                      /* extent offset (patch) */
        vbuf_u32be(&meta, (uint32_t)(id == 1 ? color_len : alpha_len));
    }
    /* iref: alpha item -> primary (auxl) */
    if (has_alpha) {
        box_header(&meta, "iref", 4 + 8 + 2 + 2 + 2);
        vbuf_u32be(&meta, 0);
        box_header(&meta, "auxl", 2 + 2 + 2);
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 2);
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 1);
        vbuf_byte(&meta, 0); vbuf_byte(&meta, 1);
    }
    /* iprp: ipco + ipma */
    vbuf ipco = {0};
    box_header(&ipco, "ispe", 4 + 4 + 4);          /* 1 */
    vbuf_u32be(&ipco, 0);
    vbuf_u32be(&ipco, (uint32_t)w);
    vbuf_u32be(&ipco, (uint32_t)h);
    box_header(&ipco, "av1C", 4 + seq_len);        /* 2 */
    vbuf_byte(&ipco, 0x81);
    vbuf_byte(&ipco, (profile << 5) | (level & 31));
    vbuf_byte(&ipco, tier << 7);                   /* 8-bit, 4:4:4 */
    vbuf_byte(&ipco, 0);
    vbuf_put(&ipco, seq, seq_len);
    box_header(&ipco, "pixi", 4 + 1 + 3);          /* 3 */
    vbuf_u32be(&ipco, 0);
    vbuf_byte(&ipco, 3);
    vbuf_byte(&ipco, 8); vbuf_byte(&ipco, 8); vbuf_byte(&ipco, 8);
    box_header(&ipco, "colr", 4 + 2 + 2 + 2 + 1);  /* 4 */
    vbuf_put(&ipco, "nclx", 4);
    vbuf_byte(&ipco, 0); vbuf_byte(&ipco, 1);      /* BT.709 primaries */
    vbuf_byte(&ipco, 0); vbuf_byte(&ipco, 13);     /* sRGB transfer */
    vbuf_byte(&ipco, 0); vbuf_byte(&ipco, 0);      /* identity matrix */
    vbuf_byte(&ipco, 0x80);                        /* full range */
    if (has_alpha) {
        box_header(&ipco, "av1C", 4 + aseq_len);   /* 5 */
        vbuf_byte(&ipco, 0x81);
        vbuf_byte(&ipco, (aprofile << 5) | (alevel & 31));
        vbuf_byte(&ipco, (atier << 7) | (1 << 4) | (1 << 3) | (1 << 2));
        vbuf_byte(&ipco, 0);
        vbuf_put(&ipco, aseq, aseq_len);
        static const char aux_urn[] = "urn:mpeg:mpegB:cicp:systems:auxiliary:alpha";
        box_header(&ipco, "auxC", 4 + sizeof(aux_urn));  /* 6 */
        vbuf_u32be(&ipco, 0);
        vbuf_put(&ipco, aux_urn, sizeof(aux_urn));
    }
    vbuf ipma = {0};
    box_header(&ipma, "ipma", 4 + 4 + (size_t)items * (2 + 1 + 4));
    vbuf_u32be(&ipma, 0);
    vbuf_u32be(&ipma, (uint32_t)items);
    vbuf_byte(&ipma, 0); vbuf_byte(&ipma, 1);
    vbuf_byte(&ipma, 4);
    vbuf_byte(&ipma, 1); vbuf_byte(&ipma, 0x80 | 2);
    vbuf_byte(&ipma, 3); vbuf_byte(&ipma, 4);
    if (has_alpha) {
        vbuf_byte(&ipma, 0); vbuf_byte(&ipma, 2);
        vbuf_byte(&ipma, 3);
        vbuf_byte(&ipma, 1); vbuf_byte(&ipma, 0x80 | 5);
        vbuf_byte(&ipma, 0x80 | 6);
    }
    /* ipma content is variable; rebuild header with real length. */
    {
        size_t content = ipma.len - 8;
        ipma.buf[0] = (unsigned char)((content + 8) >> 24);
        ipma.buf[1] = (unsigned char)((content + 8) >> 16);
        ipma.buf[2] = (unsigned char)((content + 8) >> 8);
        ipma.buf[3] = (unsigned char)(content + 8);
    }
    box_header(&meta, "iprp", (8 + ipco.len) + ipma.len);
    box_header(&meta, "ipco", ipco.len);
    vbuf_put(&meta, ipco.buf, ipco.len);
    vbuf_put(&meta, ipma.buf, ipma.len);
    free(ipco.buf); free(ipma.buf);

    if (meta.fail || file.fail) {
        free(meta.buf); free(file.buf); free(color); free(alpha);
        return NULL;
    }
    size_t meta_total = 8 + meta.len;
    size_t mdat_data = file.len + meta_total + 8;
    /* Patch iloc extent offsets (absolute file offsets). */
    uint32_t off1 = (uint32_t)mdat_data;
    uint32_t off2 = (uint32_t)(mdat_data + (size_t)color_len);
    for (int k = 0; k < items; k++) {
        uint32_t v = k == 0 ? off1 : off2;
        size_t at = iloc_patch[k];
        meta.buf[at] = (unsigned char)(v >> 24);
        meta.buf[at + 1] = (unsigned char)(v >> 16);
        meta.buf[at + 2] = (unsigned char)(v >> 8);
        meta.buf[at + 3] = (unsigned char)v;
    }
    box_header(&file, "meta", meta.len);
    vbuf_put(&file, meta.buf, meta.len);
    free(meta.buf);
    box_header(&file, "mdat", (size_t)color_len + (size_t)alpha_len);
    vbuf_put(&file, color, (size_t)color_len);
    if (has_alpha) vbuf_put(&file, alpha, (size_t)alpha_len);
    free(color); free(alpha);
    if (file.fail) { free(file.buf); return NULL; }
    *out_len = (int)file.len;
    return file.buf;
}
#else
static unsigned char *encode_avif(const unsigned char *rgba, int w, int h,
                                  int quality, int *out_len) {
    (void)rgba; (void)w; (void)h; (void)quality; (void)out_len;
    return NULL;
}
#endif

/* ---------------- transform dispatch ---------------- */

/* mode: 0 resize exact w x h, 1 fit width w (keep aspect), 2 thumbnail
   crop-fill w x h, 3 convert only. format: 0 png, 1 jpeg, 2 bmp,
   3 webp (lossless), 4 avif. Returns malloc'd encoded bytes or NULL;
   *out_len set on success. EXIF orientation is applied first. */
unsigned char *vena_img_transform(const unsigned char *data, int len, int mode,
                                  int tw, int th, int quality, int format,
                                  int *out_len) {
    if (!data || len <= 0 || (unsigned)len > VENA_IMG_MAX_INPUT) return NULL;
    if (mode < 0 || mode > 3 || format < 0 || format > 4) return NULL;
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    int w = 0, h = 0, comp = 0;
    if (!stbi_info_from_memory(data, len, &w, &h, &comp)) return NULL;
    if (w < 1 || h < 1 || w > VENA_IMG_MAX_AXIS || h > VENA_IMG_MAX_AXIS ||
        (uint64_t)w * (uint64_t)h > VENA_IMG_MAX_PIXELS)
        return NULL;
    unsigned char *px = stbi_load_from_memory(data, len, &w, &h, &comp, 4);
    if (!px) return NULL;

    int orientation = vena_img_orientation(data, len);
    if (orientation >= 2) {
        int ow = w, oh = h;
        unsigned char *oriented = apply_orientation(px, w, h, orientation, &ow, &oh);
        stbi_image_free(px);
        if (!oriented) return NULL;
        px = oriented; w = ow; h = oh;
    }

    int ow = w, oh = h;
    if (mode == 0 || mode == 2) { ow = tw; oh = th; }
    else if (mode == 1) {
        ow = tw;
        oh = (int)((long long)h * tw / w);
        if (oh < 1) oh = 1;
    }
    if (ow < 1 || oh < 1 || ow > VENA_IMG_MAX_AXIS || oh > VENA_IMG_MAX_AXIS ||
        (uint64_t)ow * (uint64_t)oh > VENA_IMG_MAX_PIXELS) {
        free(px);
        return NULL;
    }

    unsigned char *src = px; int sw = w, sh = h;
    unsigned char *cropped = NULL;
    if (mode == 2) { /* center-crop to target aspect first */
        long long lhs = (long long)w * th, rhs = (long long)h * tw;
        int cw = w, ch = h;
        if (lhs > rhs) cw = (int)((long long)h * tw / th);
        else ch = (int)((long long)w * th / tw);
        if (cw < 1) cw = 1; if (ch < 1) ch = 1;
        int x0 = (w - cw) / 2, y0 = (h - ch) / 2;
        cropped = (unsigned char *)malloc((size_t)cw * ch * 4);
        if (!cropped) { free(px); return NULL; }
        for (int y = 0; y < ch; y++)
            memcpy(cropped + (size_t)y * cw * 4, px + ((size_t)(y + y0) * w + x0) * 4, (size_t)cw * 4);
        src = cropped; sw = cw; sh = ch;
    }

    unsigned char *resized = NULL;
    if (ow != sw || oh != sh) {
        resized = (unsigned char *)malloc((size_t)ow * oh * 4);
        if (!resized || !stbir_resize_uint8(src, sw, sh, 0, resized, ow, oh, 0, 4)) {
            free(resized); free(cropped); free(px);
            return NULL;
        }
        src = resized;
    }

    unsigned char *result = NULL;
    int result_len = 0;
    if (format == 3) {
        result = encode_webp(src, ow, oh, &result_len);
    } else if (format == 4) {
        result = encode_avif(src, ow, oh, quality, &result_len);
    } else {
        vbuf out = {0};
        int ok = 0;
        if (format == 1) ok = stbi_write_jpg_to_func(grow, &out, ow, oh, 4, src, quality);
        else if (format == 2) ok = stbi_write_bmp_to_func(grow, &out, ow, oh, 4, src);
        else ok = stbi_write_png_to_func(grow, &out, ow, oh, 4, src, ow * 4);
        if (ok && !out.fail && out.buf && out.len > 0) {
            result = out.buf;
            result_len = (int)out.len;
        } else {
            free(out.buf);
        }
    }
    free(resized); free(cropped); free(px);
    if (!result) return NULL;
    *out_len = result_len;
    return result;
}

void vena_img_free(unsigned char *p) { free(p); }
