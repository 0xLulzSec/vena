/* vena_image shim over stb single-header libraries (public domain).
   One transform entry point keeps the Blood FFI surface tiny. */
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

int vena_img_info(const unsigned char *data, int len, int *w, int *h, int *comp) {
    return stbi_info_from_memory(data, len, w, h, comp);
}

static void grow(void *ctx, void *data, int size) {
    /* ctx: struct { unsigned char *buf; int len; int cap; } */
    unsigned char **buf = (unsigned char **)ctx;
    int *lens = (int *)((char *)ctx + sizeof(unsigned char *));
    int len = lens[0], cap = lens[1];
    if (len + size > cap) {
        int ncap = cap ? cap * 2 : 65536;
        while (ncap < len + size) ncap *= 2;
        unsigned char *nb = (unsigned char *)realloc(*buf, ncap);
        if (!nb) return;
        *buf = nb; cap = ncap;
    }
    memcpy(*buf + len, data, size);
    lens[0] = len + size; lens[1] = cap;
}

/* mode: 0 resize exact w x h, 1 fit width w (keep aspect), 2 thumbnail
   crop-fill w x h, 3 convert only. format: 0 png, 1 jpeg, 2 bmp.
   Returns malloc'd encoded bytes or NULL; *out_len set on success. */
unsigned char *vena_img_transform(const unsigned char *data, int len, int mode,
                                  int tw, int th, int quality, int format,
                                  int *out_len) {
    int w = 0, h = 0, comp = 0;
    unsigned char *px = stbi_load_from_memory(data, len, &w, &h, &comp, 4);
    if (!px) return NULL;
    int ow = w, oh = h;
    if (mode == 0) { ow = tw; oh = th; }
    else if (mode == 1) { ow = tw; oh = (int)((long long)h * tw / w); if (oh < 1) oh = 1; }
    else if (mode == 2) { ow = tw; oh = th; }
    if (ow < 1 || oh < 1 || ow > 16384 || oh > 16384) { stbi_image_free(px); return NULL; }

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
        if (!cropped) { stbi_image_free(px); return NULL; }
        for (int y = 0; y < ch; y++)
            memcpy(cropped + (size_t)y * cw * 4, px + ((size_t)(y + y0) * w + x0) * 4, (size_t)cw * 4);
        src = cropped; sw = cw; sh = ch;
    }

    unsigned char *resized = NULL;
    if (ow != sw || oh != sh) {
        resized = (unsigned char *)malloc((size_t)ow * oh * 4);
        if (!resized || !stbir_resize_uint8(src, sw, sh, 0, resized, ow, oh, 0, 4)) {
            free(resized); free(cropped); stbi_image_free(px); return NULL;
        }
        src = resized;
    }

    struct { unsigned char *buf; int len; int cap; } out = { NULL, 0, 0 };
    int ok = 0;
    if (format == 1) ok = stbi_write_jpg_to_func(grow, &out, ow, oh, 4, src, quality);
    else if (format == 2) ok = stbi_write_bmp_to_func(grow, &out, ow, oh, 4, src);
    else ok = stbi_write_png_to_func(grow, &out, ow, oh, 4, src, ow * 4);
    free(resized); free(cropped); stbi_image_free(px);
    if (!ok || !out.buf) { free(out.buf); return NULL; }
    *out_len = out.len;
    return out.buf;
}

void vena_img_free(unsigned char *p) { free(p); }
