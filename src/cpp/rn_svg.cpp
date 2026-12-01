/*
 * React Native Skia's SVGs: SkSVGDOM* with one reference (sk_unref), which
 * the recorder draws (ImageSVG).
 */
#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>

#include <emscripten/emscripten.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkStream.h"
#include "modules/skresources/include/SkResources.h"
#include "modules/svg/include/SkSVGDOM.h"

#include "immediate.h"
#include "rn_skresources.h"

namespace rnsvg {

using rnskresources::AssetMap;

// Images by name (React Native Skia's SVGAssetProvider).
class AssetProvider final : public skresources::ResourceProvider {
 public:
  explicit AssetProvider(AssetMap assets) : fAssets(std::move(assets)) {}

  sk_sp<skresources::ImageAsset> loadImageAsset(const char[],
                                                const char name[],
                                                const char[]) const override {
    if (name == nullptr) {
      return nullptr;
    }
    auto it = fAssets.find(name);
    return it == fAssets.end()
               ? nullptr
               : skresources::MultiFrameImageAsset::Make(
                     it->second, skresources::ImageDecodeStrategy::kPreDecode);
  }

 private:
  const AssetMap fAssets;
};

}  // namespace rnsvg

extern "C" {

// An SVG from its bytes, a font manager for its text (may be null: no text)
// and its images by name (`count` names, byte pointers and lengths, copied).
// Null if Skia cannot read the SVG.
EMSCRIPTEN_KEEPALIVE SkSVGDOM* sk_svg_make(const uint8_t* bytes,
                                           size_t length,
                                           SkFontMgr* fontMgr,
                                           const char* const* names,
                                           const uint8_t* const* assets,
                                           const uint32_t* lengths,
                                           int count) {
  sk_sp<SkFontMgr> manager = sk_ref_sp(fontMgr);
  SkSVGDOM::Builder builder;
  if (manager) {
    builder.setFontManager(manager);
  }
  // Data URIs, and the named images otherwise, as textures.
  builder.setResourceProvider(
      sk_make_sp<rnskresources::TextureResourceProvider>(
          skresources::DataURIResourceProviderProxy::Make(
              sk_make_sp<rnsvg::AssetProvider>(
                  rnskresources::assetsOf(names, assets, lengths, count)),
              skresources::ImageDecodeStrategy::kPreDecode, manager)));
  SkMemoryStream stream(bytes, length, false);
  sk_sp<SkSVGDOM> svg = builder.make(stream);
  if (!svg) {
    skwasm::setError("Not an SVG that Skia can read.");
  }
  return svg.release();
}

// The container size (width, height) in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_svg_size(SkSVGDOM* svg) {
  const SkSize size = svg->containerSize();
  skwasm::gResult[0] = size.width();
  skwasm::gResult[1] = size.height();
  return skwasm::gResult;
}

// Draws an SVG at a container size; a negative width or height sizes it to
// the canvas, as React Native Skia's drawSvg() without a size does.
EMSCRIPTEN_KEEPALIVE void sk_canvas_draw_svg(SkCanvas* canvas,
                                             SkSVGDOM* svg,
                                             float width,
                                             float height) {
  if (width >= 0 && height >= 0) {
    svg->setContainerSize(SkSize::Make(width, height));
  } else {
    svg->setContainerSize(SkSize::Make(canvas->getBaseLayerSize()));
  }
  svg->render(canvas);
}

}  // extern "C"
