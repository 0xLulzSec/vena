# vena-image

Image optimization for Vena: resize, thumbnails, responsive width
variants, and format conversion inside the app binary — no external
image service, no ImageMagick process.

```blood
provide { vena_image.Image } {
    let meta = vena_image.info(bytes)              // Option<Info>
    let thumb = vena_image.thumbnail(bytes, 320, 240, .Jpeg, 82)
    let wide = vena_image.resize_width(bytes, 800, .Jpeg, 82)
    let exact = vena_image.resize(bytes, 100, 100, .Png, 82)
    let set = vena_image.variants(bytes, [320, 640, 1280], .Webp, 80)
    let resp = vena_image.img_response(ctx, src)   // /img?w=&h=&fmt=&q=
    let cached = vena_image.cached_variant("cache/img", bytes, 800, 0, .Avif, 82)
}
```

- Input: PNG, JPEG, GIF (first frame), BMP, TGA, PSD, HDR, PNM
  (whatever stb_image decodes; WebP/AVIF *decoding* is not included,
  though `info()` reads their headers). Output: PNG, JPEG (quality
  1–100), BMP, WebP, AVIF.
- WebP output is lossless VP8L from Vena's own encoder in the shim
  (subtract-green transform, frequency-built Huffman codes, LZ77
  backward references); the quality argument is accepted for API
  symmetry and ignored. There is no lossy VP8 encoding.
- AVIF output muxes an AV1 bitstream from the system libaom, loaded
  at runtime with `dlopen` (no link-time dependency), into an AVIF
  container written by the shim. Colour is identity-matrix GBR
  4:4:4, so quality 100 is lossless; non-opaque alpha becomes a
  monochrome auxiliary alpha item. When libaom is not installed,
  AVIF encoding fails closed (`.None` / HTTP 415) instead of
  emitting a placeholder.
- EXIF orientation (JPEG APP1 and PNG `eXIf`, TIFF IFD0 tag
  0x0112) is applied to decoded pixels before every transform, and
  `info()` reports display dimensions plus the orientation value.
  Malformed EXIF is ignored, never trusted.
- Fail-closed caps: input at most 64 MiB, source/output at most
  16384 px per axis and 64 Mpix, WebP/AVIF encode at most 16 Mpix.
  Unknown `fmt=` values and out-of-range dimensions in
  `img_response` are HTTP 400, never silently substituted.
- `thumbnail` center-crops to the target aspect before resizing;
  `resize_width` keeps aspect; `resize` is exact.
- `img_response` reads `w`, `h`, `fmt` (png|jpeg|jpg|bmp|webp|avif),
  `q` query params and returns immutable cache headers.
  `cached_variant(dir, ...)` / `cached_img_response(ctx, src, dir)`
  add a disk variant cache: files are named by blake3 of the source
  bytes plus every transform parameter, written atomically, and
  re-validated (magic, header dimensions, expected size) before
  being served, so a corrupt or stale file is regenerated rather
  than served. `cache_prune(dir, max_bytes)` removes oldest cache
  files down to a size bound and only ever touches files matching
  the cache key pattern. Stored route handlers
  cannot carry the `Image` service, so transform at upload/startup
  time or in any `needs { vena_image.Image }` code path, then serve
  the bytes.
- The app must grant `allow_ffi: true` on the `vena_image` dep and
  `provide { vena_image.Image }` at the root.

## Vendored code and license

`vendor/` contains the stb single-header libraries by Sean Barrett,
**public domain** (dual-licensed MIT where public domain is not
recognized; see the license text at the end of each header), fetched
from https://github.com/nothings/stb on 2026-12-30:

| File | Version | SHA-256 |
| --- | --- | --- |
| stb_image.h | 2.34 | dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020 |
| stb_image_write.h | 1.19 | 5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b |
| stb_image_resize.h | 0.97 | 6a0e75adbabb48df9031c2e39ccd97437bb226fe31e7d4a01c7bf70a18d32ec6 |

`vendor/vena_image.c` is Vena's own shim (MIT, like the rest of Vena)
exposing one transform entry point to keep the FFI surface tiny. It
also contains the VP8L WebP encoder, the EXIF orientation parser,
and the AVIF container mux (the AV1 bitstream itself comes from the
system libaom at runtime; libaom is BSD-2-Clause and is not vendored
or linked).
stb_image_resize is the deprecated v0.97 header (the resize2 header
was not at the expected upstream path); it is a quality Mitchell
filter, fine for web thumbnails.
