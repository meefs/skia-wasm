/*
 * What React Native Skia's web API needs of an image, beyond image.cpp and
 * api.cpp. An image is a handle of the store.
 */
#include <cstdint>

#include <emscripten/emscripten.h>

#include "include/core/SkImage.h"
#include "include/core/SkSamplingOptions.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"

#include "immediate.h"

namespace rnimage {

// A filter mode and a mipmap mode; a negative `filter` is the cubic
// resampler (B, C).
inline SkSamplingOptions samplingOf(int filter, int mipmap, float B, float C) {
  if (filter < 0) {
    return SkSamplingOptions(SkCubicResampler{B, C});
  }
  return SkSamplingOptions(static_cast<SkFilterMode>(filter),
                           static_cast<SkMipmapMode>(mipmap));
}

}  // namespace rnimage

extern "C" {

// One reference, or null. `matrix` is nine floats or null.
EMSCRIPTEN_KEEPALIVE SkShader* sk_image_make_shader(uint32_t image,
                                                    int tileX,
                                                    int tileY,
                                                    int filter,
                                                    int mipmap,
                                                    float B,
                                                    float C,
                                                    const float* matrix) {
  sk_sp<SkImage> source = skwasm::imageOf(image);
  if (!source) {
    skwasm::setError("The image was released.");
    return nullptr;
  }
  SkMatrix storage;
  return source
      ->makeShader(static_cast<SkTileMode>(tileX),
                   static_cast<SkTileMode>(tileY),
                   rnimage::samplingOf(filter, mipmap, B, C),
                   skwasm::matrixOrNull(matrix, &storage))
      .release();
}

// 1 when the image has no alpha.
EMSCRIPTEN_KEEPALIVE int sk_image_is_opaque(uint32_t image) {
  sk_sp<SkImage> source = skwasm::imageOf(image);
  return source && source->isOpaque() ? 1 : 0;
}

}  // extern "C"
