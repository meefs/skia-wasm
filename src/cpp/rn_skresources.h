/*
 * Assets of React Native Skia's SVGs and Skottie animations (rn_svg.cpp,
 * rn_skottie.cpp): bytes by name, and images that Graphite can draw.
 */
#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <utility>

#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/gpu/graphite/Image.h"
#include "modules/skresources/include/SkResources.h"

#include "context.h"

namespace rnskresources {

using AssetMap = std::unordered_map<std::string, sk_sp<SkData>>;

// `count` names, byte pointers and lengths; the bytes are copied.
inline AssetMap assetsOf(const char* const* names,
                         const uint8_t* const* bytes,
                         const uint32_t* lengths,
                         int count) {
  AssetMap assets;
  for (int i = 0; i < count; i++) {
    assets[names[i]] = SkData::MakeWithCopy(bytes[i], lengths[i]);
  }
  return assets;
}

// The frames of an image asset as textures: Graphite only draws GPU images.
class TextureImageAsset final : public skresources::ImageAsset {
 public:
  explicit TextureImageAsset(sk_sp<skresources::ImageAsset> asset)
      : fAsset(std::move(asset)) {}

  bool isMultiFrame() override { return fAsset->isMultiFrame(); }

  FrameData getFrameData(float t) override {
    FrameData frame = fAsset->getFrameData(t);
    if (frame.image && !frame.image->isTextureBacked()) {
      // The decoded frame is cached by the asset: upload it once.
      if (frame.image->uniqueID() != fFrameID || !fTexture) {
        fFrameID = frame.image->uniqueID();
        fTexture = SkImages::TextureFromImage(
            skwasm::Context::Get()->recorder(), frame.image.get());
      }
      frame.image = fTexture;
    }
    return frame;
  }

 private:
  const sk_sp<skresources::ImageAsset> fAsset;
  uint32_t fFrameID = 0;
  sk_sp<SkImage> fTexture;
};

// Wraps the image assets of a provider (data URIs included) in
// TextureImageAsset.
class TextureResourceProvider final
    : public skresources::ResourceProviderProxyBase {
 public:
  explicit TextureResourceProvider(sk_sp<skresources::ResourceProvider> proxy)
      : ResourceProviderProxyBase(std::move(proxy)) {}

  sk_sp<skresources::ImageAsset> loadImageAsset(
      const char path[],
      const char name[],
      const char id[]) const override {
    sk_sp<skresources::ImageAsset> asset =
        ResourceProviderProxyBase::loadImageAsset(path, name, id);
    return asset ? sk_make_sp<TextureImageAsset>(std::move(asset)) : nullptr;
  }
};

}  // namespace rnskresources
