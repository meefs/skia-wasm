/*
 * What React Native Skia's web API needs of shaders and filters, beyond
 * paint.cpp: gradient flags, crop rects and the image filters that paint.cpp
 * does not have. As there, a factory returns one reference (sk_unref).
 *
 * Rects are four floats: left, top, right, bottom. A crop rect of null is
 * none, an input filter of null is the source being drawn.
 */
#include <cstdint>
#include <string>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkBlendMode.h"
#include "include/core/SkColor.h"
#include "include/core/SkColorFilter.h"
#include "include/core/SkImageFilter.h"
#include "include/core/SkPicture.h"
#include "include/core/SkPoint3.h"
#include "include/core/SkShader.h"
#include "include/core/SkTileMode.h"
#include "include/effects/SkGradient.h"
#include "include/effects/SkImageFilters.h"

#include "immediate.h"

namespace rneffects {

inline SkRect rectOf(const float* r) {
  return SkRect::MakeLTRB(r[0], r[1], r[2], r[3]);
}

inline SkImageFilters::CropRect cropOf(const float* r) {
  return r ? SkImageFilters::CropRect(rectOf(r)) : SkImageFilters::CropRect{};
}

// As React Native Skia's FilterMode (nearest, linear) and MipmapMode (none,
// nearest, linear).
inline SkSamplingOptions samplingOf(int filterMode, int mipmapMode) {
  return SkSamplingOptions(static_cast<SkFilterMode>(filterMode),
                           static_cast<SkMipmapMode>(mipmapMode));
}

// Colors are RGBA floats; `positions` may be null for evenly spaced stops.
// `flags` as SkGradient::Interpolation::FromFlags (1: in premul).
inline SkGradient gradientOf(const float* colors,
                             const float* positions,
                             int count,
                             int tileMode,
                             int flags) {
  const SkSpan<const SkColor4f> stops(
      reinterpret_cast<const SkColor4f*>(colors), count);
  const SkSpan<const float> offsets =
      positions ? SkSpan<const float>(positions, count) : SkSpan<const float>();
  return SkGradient(
      SkGradient::Colors(stops, offsets, static_cast<SkTileMode>(tileMode)),
      SkGradient::Interpolation::FromFlags(static_cast<uint32_t>(flags)));
}

inline SkColor colorOf(const float* c) {
  return SkColor4f{c[0], c[1], c[2], c[3]}.toSkColor();
}

template <typename T>
T* made(sk_sp<T> object, const char* what) {
  if (!object) {
    skwasm::setError(std::string("Skia did not create the ") + what + ".");
  }
  return object.release();
}

// Skia makes null for a filter that does nothing (as composing two nulls),
// which React Native Skia's native API passes on as no filter at all. A
// wrapper holds an object: the same pass-through, as a filter.
inline SkImageFilter* filterOf(sk_sp<SkImageFilter> filter) {
  if (!filter) {
    filter = SkImageFilters::Offset(0, 0, nullptr);
  }
  return filter.release();
}

}  // namespace rneffects

extern "C" {

// ---- Shaders. `matrix` is a local matrix of nine floats, or null.

EMSCRIPTEN_KEEPALIVE SkShader* sk_shader_linear_gradient_rn(
    float x0,
    float y0,
    float x1,
    float y1,
    const float* colors,
    const float* positions,
    int count,
    int tileMode,
    const float* matrix,
    int flags) {
  const SkPoint points[2] = {{x0, y0}, {x1, y1}};
  SkMatrix storage;
  return rneffects::made(
      SkShaders::LinearGradient(
          points,
          rneffects::gradientOf(colors, positions, count, tileMode, flags),
          skwasm::matrixOrNull(matrix, &storage)),
      "gradient");
}

EMSCRIPTEN_KEEPALIVE SkShader* sk_shader_radial_gradient_rn(
    float cx,
    float cy,
    float radius,
    const float* colors,
    const float* positions,
    int count,
    int tileMode,
    const float* matrix,
    int flags) {
  SkMatrix storage;
  return rneffects::made(
      SkShaders::RadialGradient(
          {cx, cy}, radius,
          rneffects::gradientOf(colors, positions, count, tileMode, flags),
          skwasm::matrixOrNull(matrix, &storage)),
      "gradient");
}

EMSCRIPTEN_KEEPALIVE SkShader* sk_shader_conical_gradient_rn(
    float x0,
    float y0,
    float r0,
    float x1,
    float y1,
    float r1,
    const float* colors,
    const float* positions,
    int count,
    int tileMode,
    const float* matrix,
    int flags) {
  SkMatrix storage;
  return rneffects::made(
      SkShaders::TwoPointConicalGradient(
          {x0, y0}, r0, {x1, y1}, r1,
          rneffects::gradientOf(colors, positions, count, tileMode, flags),
          skwasm::matrixOrNull(matrix, &storage)),
      "gradient");
}

// Angles in degrees.
EMSCRIPTEN_KEEPALIVE SkShader* sk_shader_sweep_gradient_rn(
    float cx,
    float cy,
    float start,
    float end,
    const float* colors,
    const float* positions,
    int count,
    int tileMode,
    const float* matrix,
    int flags) {
  SkMatrix storage;
  return rneffects::made(
      SkShaders::SweepGradient(
          {cx, cy}, start, end,
          rneffects::gradientOf(colors, positions, count, tileMode, flags),
          skwasm::matrixOrNull(matrix, &storage)),
      "gradient");
}

// ---- Color filters.

// A blend that does nothing (as Dst) is null in Skia: the identity here.
EMSCRIPTEN_KEEPALIVE SkColorFilter* sk_color_filter_blend_rn(const float* color,
                                                             int mode) {
  sk_sp<SkColorFilter> filter =
      SkColorFilters::Blend(SkColor4f{color[0], color[1], color[2], color[3]},
                            nullptr, static_cast<SkBlendMode>(mode));
  if (!filter) {
    const float identity[20] = {1, 0, 0, 0, 0, 0, 1, 0, 0, 0,
                                0, 0, 1, 0, 0, 0, 0, 0, 1, 0};
    filter = SkColorFilters::Matrix(identity, SkColorFilters::Clamp::kNo);
  }
  return filter.release();
}

// ---- Image filters.

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_compose_rn(
    SkImageFilter* outer,
    SkImageFilter* inner) {
  return rneffects::filterOf(
      SkImageFilters::Compose(sk_ref_sp(outer), sk_ref_sp(inner)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_blur_rn(
    float sigmaX,
    float sigmaY,
    int tileMode,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(
      SkImageFilters::Blur(sigmaX, sigmaY, static_cast<SkTileMode>(tileMode),
                           sk_ref_sp(input), rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_color_filter_rn(
    SkColorFilter* filter,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::ColorFilter(
      sk_ref_sp(filter), sk_ref_sp(input), rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_offset_rn(
    float dx,
    float dy,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::Offset(dx, dy, sk_ref_sp(input),
                                                    rneffects::cropOf(crop)));
}

// Channels: 0 for red, 1 for green, 2 for blue, 3 for alpha.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_displacement_map_rn(
    int channelX,
    int channelY,
    float scale,
    SkImageFilter* displacement,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::DisplacementMap(
      static_cast<SkColorChannel>(channelX),
      static_cast<SkColorChannel>(channelY), scale, sk_ref_sp(displacement),
      sk_ref_sp(input), rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter*
sk_image_filter_shader_rn(SkShader* shader, int dither, const float* crop) {
  return rneffects::filterOf(SkImageFilters::Shader(
      sk_ref_sp(shader),
      dither ? SkImageFilters::Dither::kYes : SkImageFilters::Dither::kNo,
      rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_blend_rn(
    int mode,
    SkImageFilter* background,
    SkImageFilter* foreground,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::Blend(
      static_cast<SkBlendMode>(mode), sk_ref_sp(background),
      sk_ref_sp(foreground), rneffects::cropOf(crop)));
}

// `color` is four floats. `shadowOnly`: leaves the source out.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_drop_shadow_rn(
    float dx,
    float dy,
    float sigmaX,
    float sigmaY,
    const float* color,
    int shadowOnly,
    SkImageFilter* input,
    const float* crop) {
  const SkColor c = rneffects::colorOf(color);
  return rneffects::filterOf(
      (shadowOnly ? SkImageFilters::DropShadowOnly(dx, dy, sigmaX, sigmaY, c,
                                                   sk_ref_sp(input),
                                                   rneffects::cropOf(crop))
                  : SkImageFilters::DropShadow(dx, dy, sigmaX, sigmaY, c,
                                               sk_ref_sp(input),
                                               rneffects::cropOf(crop))));
}

// `erode`: 0 to dilate.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_morphology_rn(
    int erode,
    float radiusX,
    float radiusY,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(
      (erode ? SkImageFilters::Erode(radiusX, radiusY, sk_ref_sp(input),
                                     rneffects::cropOf(crop))
             : SkImageFilters::Dilate(radiusX, radiusY, sk_ref_sp(input),
                                      rneffects::cropOf(crop))));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_arithmetic(
    float k1,
    float k2,
    float k3,
    float k4,
    int enforcePremul,
    SkImageFilter* background,
    SkImageFilter* foreground,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::Arithmetic(
      k1, k2, k3, k4, enforcePremul != 0, sk_ref_sp(background),
      sk_ref_sp(foreground), rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_crop(const float* rect,
                                                         int tileMode,
                                                         SkImageFilter* input) {
  return rneffects::filterOf(SkImageFilters::Crop(
      rneffects::rectOf(rect), static_cast<SkTileMode>(tileMode),
      sk_ref_sp(input)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_empty() {
  return SkImageFilters::Empty().release();
}

// `image` is a store handle. `src` defaults to the bounds of the image,
// `dst` to `src`.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_image(uint32_t image,
                                                          const float* src,
                                                          const float* dst,
                                                          int filterMode,
                                                          int mipmapMode) {
  sk_sp<SkImage> source = skwasm::imageOf(image);
  if (!source) {
    skwasm::setError("The image was released.");
    return nullptr;
  }
  const SkRect srcRect =
      src ? rneffects::rectOf(src) : SkRect::Make(source->bounds());
  const SkRect dstRect = dst ? rneffects::rectOf(dst) : srcRect;
  return rneffects::filterOf(
      SkImageFilters::Image(std::move(source), srcRect, dstRect,
                            rneffects::samplingOf(filterMode, mipmapMode)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_magnifier(
    const float* lens,
    float zoom,
    float inset,
    int filterMode,
    int mipmapMode,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(
      SkImageFilters::Magnifier(rneffects::rectOf(lens), zoom, inset,
                                rneffects::samplingOf(filterMode, mipmapMode),
                                sk_ref_sp(input), rneffects::cropOf(crop)));
}

// `kernel` is kernelWidth * kernelHeight floats, row-major.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_matrix_convolution(
    int kernelWidth,
    int kernelHeight,
    const float* kernel,
    float gain,
    float bias,
    int offsetX,
    int offsetY,
    int tileMode,
    int convolveAlpha,
    SkImageFilter* input,
    const float* crop) {
  return rneffects::filterOf(SkImageFilters::MatrixConvolution(
      SkISize::Make(kernelWidth, kernelHeight), kernel, gain, bias,
      SkIPoint::Make(offsetX, offsetY), static_cast<SkTileMode>(tileMode),
      convolveAlpha != 0, sk_ref_sp(input), rneffects::cropOf(crop)));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_matrix_transform_rn(
    const float* matrix,
    int filterMode,
    int mipmapMode,
    SkImageFilter* input) {
  return rneffects::filterOf(SkImageFilters::MatrixTransform(
      skwasm::matrixOf(matrix), rneffects::samplingOf(filterMode, mipmapMode),
      sk_ref_sp(input)));
}

// `filters` holds `count` filters, null for the source.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_merge(
    SkImageFilter* const* filters,
    int count,
    const float* crop) {
  std::vector<sk_sp<SkImageFilter>> inputs(count);
  for (int i = 0; i < count; i++) {
    inputs[i] = sk_ref_sp(filters[i]);
  }
  return rneffects::filterOf(
      SkImageFilters::Merge(inputs.data(), count, rneffects::cropOf(crop)));
}

// `target` defaults to the cull rect of the picture.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_picture(
    SkPicture* picture,
    const float* target) {
  const SkRect rect = target    ? rneffects::rectOf(target)
                      : picture ? picture->cullRect()
                                : SkRect::MakeEmpty();
  return rneffects::filterOf(SkImageFilters::Picture(sk_ref_sp(picture), rect));
}

EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_tile(const float* src,
                                                         const float* dst,
                                                         SkImageFilter* input) {
  return rneffects::filterOf(SkImageFilters::Tile(
      rneffects::rectOf(src), rneffects::rectOf(dst), sk_ref_sp(input)));
}

/*
 * Lighting. `light`: 0 distant, 1 point, 2 spot. `geometry` is the direction
 * (distant) or the location (point, spot) as three floats, then for a spot
 * the target (three floats), the falloff exponent and the cutoff angle.
 * `specular`: 0 for diffuse, which ignores `shininess`; `k` is kd or ks.
 */
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_image_filter_lighting(
    int light,
    int specular,
    const float* geometry,
    const float* color,
    float surfaceScale,
    float k,
    float shininess,
    SkImageFilter* input,
    const float* crop) {
  const SkPoint3 point = SkPoint3::Make(geometry[0], geometry[1], geometry[2]);
  const SkColor c = rneffects::colorOf(color);
  const SkImageFilters::CropRect cropRect = rneffects::cropOf(crop);
  sk_sp<SkImageFilter> source = sk_ref_sp(input);
  sk_sp<SkImageFilter> filter;
  if (light == 0) {
    filter = specular
                 ? SkImageFilters::DistantLitSpecular(
                       point, c, surfaceScale, k, shininess, std::move(source),
                       cropRect)
                 : SkImageFilters::DistantLitDiffuse(
                       point, c, surfaceScale, k, std::move(source), cropRect);
  } else if (light == 1) {
    filter = specular
                 ? SkImageFilters::PointLitSpecular(point, c, surfaceScale, k,
                                                    shininess,
                                                    std::move(source), cropRect)
                 : SkImageFilters::PointLitDiffuse(point, c, surfaceScale, k,
                                                   std::move(source), cropRect);
  } else {
    const SkPoint3 target =
        SkPoint3::Make(geometry[3], geometry[4], geometry[5]);
    filter = specular
                 ? SkImageFilters::SpotLitSpecular(
                       point, target, geometry[6], geometry[7], c, surfaceScale,
                       k, shininess, std::move(source), cropRect)
                 : SkImageFilters::SpotLitDiffuse(
                       point, target, geometry[6], geometry[7], c, surfaceScale,
                       k, std::move(source), cropRect);
  }
  return rneffects::filterOf(std::move(filter));
}

}  // extern "C"
