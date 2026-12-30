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
    let set = vena_image.variants(bytes, [320, 640, 1280], .Jpeg, 80)
    let resp = vena_image.img_response(ctx, src)   // /img?w=&h=&fmt=&q=
}
```

- Input: PNG, JPEG, GIF (first frame), BMP, WebP, TGA, PSD, HDR, PIC,
  PNM (whatever stb_image decodes). Output: PNG, JPEG (quality
  1–100), BMP. No WebP/AVIF encoding (stb_image_write has none).
- `thumbnail` center-crops to the target aspect before resizing;
  `resize_width` keeps aspect; `resize` is exact.
- `img_response` reads `w`, `h`, `fmt` (png|jpeg|bmp), `q` query
  params and returns immutable cache headers. Stored route handlers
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
exposing one transform entry point to keep the FFI surface tiny.
stb_image_resize is the deprecated v0.97 header (the resize2 header
was not at the expected upstream path); it is a quality Mitchell
filter, fine for web thumbnails.
