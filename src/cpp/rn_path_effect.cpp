/*
 * What React Native Skia's web API needs of path effects, beyond paint.cpp.
 * A factory returns one reference (sk_unref), or null when Skia makes none.
 */
#include <emscripten/emscripten.h>

#include "include/core/SkPathEffect.h"
#include "include/effects/Sk2DPathEffect.h"

#include "immediate.h"

extern "C" {

// Lines of `width` along a lattice: `matrix` is nine floats.
EMSCRIPTEN_KEEPALIVE SkPathEffect* sk_path_effect_line_2d(
    float width,
    const float* matrix) {
  return SkLine2DPathEffect::Make(width, skwasm::matrixOf(matrix)).release();
}

// Stamps `path` at each point of a lattice: `matrix` is nine floats.
EMSCRIPTEN_KEEPALIVE SkPathEffect* sk_path_effect_path_2d(
    const float* matrix,
    skwasm::PathObject* path) {
  return SkPath2DPathEffect::Make(skwasm::matrixOf(matrix), path->path())
      .release();
}

}  // extern "C"
