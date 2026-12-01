/*
 * What React Native Skia's web API needs of a paint, beyond paint.cpp.
 */
#include <emscripten/emscripten.h>

#include "include/core/SkPaint.h"

#include "immediate.h"
#include "rnskia/api/CustomBlendModes.h"

extern "C" {

// Its color as four floats (r, g, b, a) in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_paint_color(const SkPaint* paint) {
  const SkColor4f color = paint->getColor4f();
  skwasm::gResult[0] = color.fR;
  skwasm::gResult[1] = color.fG;
  skwasm::gResult[2] = color.fB;
  skwasm::gResult[3] = color.fA;
  return skwasm::gResult;
}

EMSCRIPTEN_KEEPALIVE int sk_paint_stroke_cap(const SkPaint* paint) {
  return static_cast<int>(paint->getStrokeCap());
}

EMSCRIPTEN_KEEPALIVE int sk_paint_stroke_join(const SkPaint* paint) {
  return static_cast<int>(paint->getStrokeJoin());
}

EMSCRIPTEN_KEEPALIVE float sk_paint_stroke_miter(const SkPaint* paint) {
  return paint->getStrokeMiter();
}

EMSCRIPTEN_KEEPALIVE float sk_paint_stroke_width(const SkPaint* paint) {
  return paint->getStrokeWidth();
}

// Replaces `paint` with a copy of `source`.
EMSCRIPTEN_KEEPALIVE void sk_paint_assign(SkPaint* paint,
                                          const SkPaint* source) {
  *paint = *source;
}

// Back to a new paint: anti-aliased, as sk_paint_new makes them.
EMSCRIPTEN_KEEPALIVE void sk_paint_reset(SkPaint* paint) {
  *paint = SkPaint();
  paint->setAntiAlias(true);
}

// A blend mode of React Native Skia's BlendMode: Skia's, or one of its own
// (PlusDarker, PlusLighter).
EMSCRIPTEN_KEEPALIVE void sk_paint_set_blend_mode_rn(SkPaint* paint,
                                                     int mode) {
  RNSkia::applyBlendMode(*paint, mode);
}

}  // extern "C"
