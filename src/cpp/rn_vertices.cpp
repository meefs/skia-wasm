/*
 * Vertices of React Native Skia's web API: SkVertices* with one reference
 * (sk_vertices_unref).
 */
#include <cstdint>

#include <emscripten/emscripten.h>

#include "include/core/SkVertices.h"

#include "immediate.h"

extern "C" {

// `count` vertices: `positions` and `texs` (or null) x, y pairs, `colors`
// one SkColor each (or null), `indices` `indexCount` of them (or null).
EMSCRIPTEN_KEEPALIVE SkVertices* sk_vertices_new(int mode,
                                                 int count,
                                                 const SkPoint* positions,
                                                 const SkPoint* texs,
                                                 const SkColor* colors,
                                                 int indexCount,
                                                 const uint16_t* indices) {
  sk_sp<SkVertices> vertices = SkVertices::MakeCopy(
      static_cast<SkVertices::VertexMode>(mode), count, positions, texs,
      colors, indices ? indexCount : 0, indices);
  if (!vertices) {
    skwasm::setError("Skia did not create the vertices.");
  }
  return vertices.release();
}

// Left, top, right and bottom in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_vertices_bounds(
    const SkVertices* vertices) {
  const SkRect& bounds = vertices->bounds();
  skwasm::gResult[0] = bounds.fLeft;
  skwasm::gResult[1] = bounds.fTop;
  skwasm::gResult[2] = bounds.fRight;
  skwasm::gResult[3] = bounds.fBottom;
  return skwasm::gResult;
}

EMSCRIPTEN_KEEPALIVE uint32_t sk_vertices_unique_id(
    const SkVertices* vertices) {
  return vertices->uniqueID();
}

EMSCRIPTEN_KEEPALIVE void sk_vertices_unref(SkVertices* vertices) {
  SkSafeUnref(vertices);
}

}  // extern "C"
