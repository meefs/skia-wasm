/*
 * What React Native Skia's web API needs of a surface, beyond canvas.cpp.
 * Its surfaces are SkSurface* with one reference (sk_unref).
 */
#include <emscripten/emscripten.h>
#include <webgpu/webgpu_cpp.h>

#include "include/core/SkColorSpace.h"
#include "include/core/SkImageInfo.h"
#include "include/core/SkSurface.h"
#include "include/gpu/graphite/BackendTexture.h"
#include "include/gpu/graphite/Surface.h"
#include "include/gpu/graphite/dawn/DawnGraphiteTypes.h"

#include "context.h"
#include "immediate.h"

namespace rnsurface {

// Keeps the texture a surface wraps alive as long as the surface.
void releaseTexture(void* texture) {
  wgpu::Texture::Acquire(static_cast<WGPUTexture>(texture));
}

}  // namespace rnsurface

extern "C" {

EMSCRIPTEN_KEEPALIVE int sk_surface_width(SkSurface* surface) {
  return surface->width();
}

EMSCRIPTEN_KEEPALIVE int sk_surface_height(SkSurface* surface) {
  return surface->height();
}

// A part of the surface as an image: a store handle, or zero.
EMSCRIPTEN_KEEPALIVE uint32_t sk_surface_snapshot_rect(SkSurface* surface,
                                                       int left,
                                                       int top,
                                                       int right,
                                                       int bottom) {
  return skwasm::storeImage(surface->makeImageSnapshot(
      SkIRect::MakeLTRB(left, top, right, bottom)));
}

// A surface on a texture of the page (WebGPU.importJsTexture(), reference
// taken over): drawing into it draws into the texture.
EMSCRIPTEN_KEEPALIVE SkSurface* sk_surface_from_texture(WGPUTexture cTexture) {
  skwasm::Context* context = skwasm::Context::Get();
  sk_sp<SkSurface> surface = SkSurfaces::WrapBackendTexture(
      context->recorder(),
      skgpu::graphite::BackendTextures::MakeDawn(cTexture),
      SkColorSpace::MakeSRGB(), nullptr, rnsurface::releaseTexture, cTexture);
  if (!surface) {
    wgpu::Texture::Acquire(cTexture);
    skwasm::setError("Graphite cannot draw into this texture.");
  }
  return surface.release();
}

// A surface that Graphite owns the texture of, in sRGB or, when `displayP3`
// is 1, in Display P3. One reference (sk_unref), or null.
EMSCRIPTEN_KEEPALIVE SkSurface* sk_offscreen_new_in(int width,
                                                    int height,
                                                    int displayP3) {
  sk_sp<SkColorSpace> colorSpace =
      displayP3 ? SkColorSpace::MakeRGB(SkNamedTransferFn::kSRGB,
                                        SkNamedGamut::kDisplayP3)
                : SkColorSpace::MakeSRGB();
  sk_sp<SkSurface> surface = SkSurfaces::RenderTarget(
      skwasm::Context::Get()->recorder(),
      SkImageInfo::Make(width, height, kRGBA_8888_SkColorType,
                        kPremul_SkAlphaType, std::move(colorSpace)));
  if (!surface) {
    skwasm::setError("Graphite did not create the surface.");
  }
  return surface.release();
}

}  // extern "C"
