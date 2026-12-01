/*
 * The GPU half of React Native Skia's ShapeBlob on the web (JsiSkShapeBlob.ts
 * lays the shapes out and rasterizes the atlas): the atlas as a shader, the
 * quads as vertices, drawn with one drawVertices call in kModulate.
 */
#include <cstdint>

#include <emscripten/emscripten.h>

#include "include/core/SkBlendMode.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkColorSpace.h"
#include "include/core/SkImage.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkMaskFilter.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathEffect.h"
#include "include/core/SkPixmap.h"
#include "include/core/SkShader.h"
#include "include/core/SkVertices.h"
#include "include/gpu/graphite/Image.h"

#include "context.h"
#include "immediate.h"

namespace rnshapeblob {

struct Blob {
  sk_sp<SkShader> atlas;
  sk_sp<SkVertices> vertices;
};

}  // namespace rnshapeblob

extern "C" {

EMSCRIPTEN_KEEPALIVE rnshapeblob::Blob* sk_shape_blob_new() {
  return new rnshapeblob::Blob();
}

EMSCRIPTEN_KEEPALIVE void sk_shape_blob_delete(rnshapeblob::Blob* blob) {
  delete blob;
}

// The atlas: premultiplied RGBA, uploaded since Graphite only draws GPU
// images. 0 if Graphite did not make the texture.
EMSCRIPTEN_KEEPALIVE int sk_shape_blob_set_atlas(rnshapeblob::Blob* blob,
                                                 const uint8_t* pixels,
                                                 int width,
                                                 int height) {
  const SkImageInfo info =
      SkImageInfo::Make(width, height, kRGBA_8888_SkColorType,
                        kPremul_SkAlphaType, SkColorSpace::MakeSRGB());
  sk_sp<SkImage> raster =
      SkImages::RasterFromPixmapCopy(SkPixmap(info, pixels, width * 4));
  sk_sp<SkImage> image =
      raster ? SkImages::TextureFromImage(skwasm::Context::Get()->recorder(),
                                          raster.get())
             : nullptr;
  if (!image) {
    blob->atlas = nullptr;
    skwasm::setError("Graphite did not create the atlas of the ShapeBlob.");
    return 0;
  }
  blob->atlas = image->makeShader(SkTileMode::kClamp, SkTileMode::kClamp,
                                  SkSamplingOptions(SkFilterMode::kLinear));
  return 1;
}

// Triangles: `count` vertices, each with a position (x, y), a texture
// coordinate in the atlas (u, v) and a color (SkColor).
EMSCRIPTEN_KEEPALIVE void sk_shape_blob_set_vertices(rnshapeblob::Blob* blob,
                                                     const SkPoint* positions,
                                                     const SkPoint* texs,
                                                     const SkColor* colors,
                                                     int count) {
  blob->vertices = SkVertices::MakeCopy(SkVertices::kTriangles_VertexMode,
                                        count, positions, texs, colors);
}

// `paint` may be null. Its shader, style, path effect and mask filter do not
// apply.
EMSCRIPTEN_KEEPALIVE void sk_shape_blob_draw(rnshapeblob::Blob* blob,
                                             SkCanvas* canvas,
                                             const SkPaint* paint) {
  if (!blob->vertices || !blob->atlas) {
    return;
  }
  SkPaint p = paint ? *paint : SkPaint();
  p.setStyle(SkPaint::kFill_Style);
  p.setPathEffect(nullptr);
  p.setMaskFilter(nullptr);
  p.setShader(blob->atlas);
  canvas->drawVertices(blob->vertices, SkBlendMode::kModulate, p);
}

}  // extern "C"
