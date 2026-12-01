/*
 * What React Native Skia's web API needs of a canvas, beyond canvas.cpp.
 * Rects are four floats: left, top, right, bottom. Rounded rects are twelve:
 * the rect, then the x and y radii of the four corners (see roundedRectOf).
 * Colors given per vertex or per sprite are SkColor (ARGB, unpremultiplied).
 */
#include <cstdint>
#include <optional>
#include <string>

#include <emscripten/emscripten.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkImage.h"
#include "include/core/SkData.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPicture.h"
#include "include/core/SkRRect.h"
#include "include/core/SkRSXform.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkSpan.h"
#include "include/core/SkSurface.h"
#include "include/core/SkVertices.h"

#include "immediate.h"
#include "rn_atlas.h"
#include "rn_blend_modes.h"

namespace rncanvas {

// A filter mode and a mipmap mode; a negative `filter` is the cubic
// resampler (B, C).
inline SkSamplingOptions samplingOf(int filter, int mipmap, float B, float C) {
  if (filter < 0) {
    return SkSamplingOptions(SkCubicResampler{B, C});
  }
  return SkSamplingOptions(static_cast<SkFilterMode>(filter),
                           static_cast<SkMipmapMode>(mipmap));
}

inline SkRect rectOf(const float* r) {
  return SkRect::MakeLTRB(r[0], r[1], r[2], r[3]);
}

inline SkRRect roundedRectOf(const float* r) {
  return skwasm::roundedRectOf(r[0], r[1], r[2] - r[0], r[3] - r[1], r + 4);
}

// A blend mode for the entry points that take an SkBlendMode, or nothing
// with the error in sk_last_error().
inline std::optional<SkBlendMode> blendModeOf(int mode) {
  const auto blendMode = RNSkia::toBlendMode(mode);
  if (!blendMode) {
    skwasm::setError("Unsupported blend mode: " + std::to_string(mode));
  }
  return blendMode;
}

}  // namespace rncanvas

extern "C" {

EMSCRIPTEN_KEEPALIVE void sk_canvas_draw_drrect(SkCanvas* canvas,
                                                const float* outer,
                                                const float* inner,
                                                const SkPaint* paint) {
  canvas->drawDRRect(rncanvas::roundedRectOf(outer),
                     rncanvas::roundedRectOf(inner), *paint);
}

// The image (a store handle) at (x, y). `paint` may be null.
EMSCRIPTEN_KEEPALIVE void sk_canvas_draw_image_sampled(SkCanvas* canvas,
                                                       uint32_t image,
                                                       float x,
                                                       float y,
                                                       int filter,
                                                       int mipmap,
                                                       float B,
                                                       float C,
                                                       const SkPaint* paint) {
  if (sk_sp<SkImage> source = skwasm::imageOf(image)) {
    canvas->drawImage(source.get(), x, y,
                      rncanvas::samplingOf(filter, mipmap, B, C), paint);
  }
}

// A part of the image into a rect. `fast` lets the sampling read outside of
// `src` (kFast_SrcRectConstraint). `paint` may be null.
EMSCRIPTEN_KEEPALIVE void sk_canvas_draw_image_rect_sampled(
    SkCanvas* canvas,
    uint32_t image,
    const float* src,
    const float* dst,
    int filter,
    int mipmap,
    float B,
    float C,
    int fast,
    const SkPaint* paint) {
  if (sk_sp<SkImage> source = skwasm::imageOf(image)) {
    canvas->drawImageRect(source.get(), rncanvas::rectOf(src),
                          rncanvas::rectOf(dst),
                          rncanvas::samplingOf(filter, mipmap, B, C), paint,
                          fast ? SkCanvas::kFast_SrcRectConstraint
                               : SkCanvas::kStrict_SrcRectConstraint);
  }
}

// `center` is four integers (left, top, right, bottom). `paint` may be null.
EMSCRIPTEN_KEEPALIVE void sk_canvas_draw_image_nine(SkCanvas* canvas,
                                                    uint32_t image,
                                                    const int* center,
                                                    const float* dst,
                                                    int filter,
                                                    const SkPaint* paint) {
  if (sk_sp<SkImage> source = skwasm::imageOf(image)) {
    canvas->drawImageNine(
        source.get(),
        SkIRect::MakeLTRB(center[0], center[1], center[2], center[3]),
        rncanvas::rectOf(dst), static_cast<SkFilterMode>(filter), paint);
  }
}

// `mode` is an SkBlendMode; the custom ones of React Native Skia are
// rejected (see RNSkia::toBlendMode).
EMSCRIPTEN_KEEPALIVE int sk_canvas_draw_vertices(SkCanvas* canvas,
                                                 const SkVertices* vertices,
                                                 int mode,
                                                 const SkPaint* paint) {
  const auto blendMode = rncanvas::blendModeOf(mode);
  if (!blendMode) {
    return 0;
  }
  canvas->drawVertices(vertices, *blendMode, *paint);
  return 1;
}

// `cubics` is twelve points, `colors` four SkColor or null, `texs` four
// points or null. `paint` may be null.
EMSCRIPTEN_KEEPALIVE int sk_canvas_draw_patch(SkCanvas* canvas,
                                              const SkPoint* cubics,
                                              const SkColor* colors,
                                              const SkPoint* texs,
                                              int mode,
                                              const SkPaint* paint) {
  const auto blendMode = rncanvas::blendModeOf(mode);
  if (!blendMode) {
    return 0;
  }
  canvas->drawPatch(cubics, colors, texs, *blendMode,
                    paint ? *paint : SkPaint());
  return 1;
}

// `count` sprites: `rects` four floats each (left, top, right, bottom),
// `xforms` four each (scos, ssin, tx, ty), `colors` one SkColor each or
// null. Drawn as vertices, as on native (RNSkAtlas.h).
EMSCRIPTEN_KEEPALIVE int sk_canvas_draw_atlas(SkCanvas* canvas,
                                              uint32_t image,
                                              const float* rects,
                                              const float* xforms,
                                              const SkColor* colors,
                                              int count,
                                              int mode,
                                              int filter,
                                              int mipmap,
                                              float B,
                                              float C,
                                              const SkPaint* paint) {
  sk_sp<SkImage> atlas = skwasm::imageOf(image);
  if (!atlas) {
    skwasm::setError("The image was released.");
    return 0;
  }
  const auto blendMode = rncanvas::blendModeOf(mode);
  if (!blendMode) {
    return 0;
  }
  const size_t n = static_cast<size_t>(count);
  RNSkia::drawAtlasAsVertices(
      canvas, atlas.get(),
      SkSpan(reinterpret_cast<const SkRSXform*>(xforms), n),
      SkSpan(reinterpret_cast<const SkRect*>(rects), n),
      SkSpan(colors, colors ? n : 0), *blendMode,
      rncanvas::samplingOf(filter, mipmap, B, C), paint);
  return 1;
}

// What the canvas shows, from the surface it draws into, as an image (a
// store handle). Zero when it has no surface (a picture recording).
EMSCRIPTEN_KEEPALIVE uint32_t sk_canvas_snapshot(SkCanvas* canvas) {
  SkSurface* surface = canvas->getSurface();
  if (!surface) {
    skwasm::setError("The canvas does not draw into a surface.");
    return 0;
  }
  return skwasm::storeImage(surface->makeImageSnapshot());
}

}  // extern "C"

// ---- Pictures.

extern "C" {

// The picture as bytes: one reference of an SkData (sk_data_bytes,
// sk_data_size, sk_data_unref). The images it draws are left out (no codecs).
EMSCRIPTEN_KEEPALIVE SkData* sk_picture_serialize(const SkPicture* picture) {
  return picture->serialize().release();
}

// A picture from the bytes of sk_picture_serialize: one reference, or null.
EMSCRIPTEN_KEEPALIVE SkPicture* sk_picture_from_data(const uint8_t* bytes,
                                                     size_t length) {
  sk_sp<SkPicture> picture =
      SkPicture::MakeFromData(bytes, length, nullptr);
  if (!picture) {
    skwasm::setError("The bytes are not a picture.");
  }
  return picture.release();
}

}  // extern "C"
