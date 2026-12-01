/*
 * React Native Skia's Skottie animations. A wrapper's pointer is a
 * skwasm::SkottieObject*, the base of an rnskottie::Animation, which also
 * keeps the resource provider and the properties that the API reads and
 * writes (sk_skottie_delete).
 */
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkColor.h"
#include "include/core/SkData.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkRect.h"
#include "include/core/SkTypeface.h"
#include "include/ports/SkFontMgr_empty.h"
#include "modules/skottie/include/Skottie.h"
#include "modules/skottie/include/SkottieProperty.h"
#include "modules/skottie/include/SlotManager.h"
#include "modules/skresources/include/SkResources.h"
#include "modules/sksg/include/SkSGInvalidationController.h"

#include "immediate.h"
#include "rn_skresources.h"

namespace skwasm {

// The layout of React Native Skia's native JsiSkSkottie.
struct SkottieObject {
  sk_sp<skottie::Animation> _animation;
  sk_sp<skottie::SlotManager> slotManager;
};

}  // namespace skwasm

namespace rnskottie {

using rnskresources::AssetMap;

// Images and fonts by name, ignoring paths and ids (as React Native Skia).
class AssetProvider final : public skresources::ResourceProvider {
 public:
  explicit AssetProvider(AssetMap assets)
      : fAssets(std::move(assets)), fFontMgr(SkFontMgr_New_Custom_Empty()) {}

  sk_sp<skresources::ImageAsset> loadImageAsset(const char[],
                                                const char name[],
                                                const char[]) const override {
    sk_sp<SkData> data = find(name);
    return data ? skresources::MultiFrameImageAsset::Make(
                      std::move(data),
                      skresources::ImageDecodeStrategy::kPreDecode)
                : nullptr;
  }

  sk_sp<SkTypeface> loadTypeface(const char name[],
                                 const char[]) const override {
    sk_sp<SkData> data = find(name);
    return data ? fFontMgr->makeFromData(std::move(data)) : nullptr;
  }

  sk_sp<SkData> load(const char[], const char name[]) const override {
    return find(name);
  }

 private:
  sk_sp<SkData> find(const char* name) const {
    if (name == nullptr) {
      return nullptr;
    }
    auto it = fAssets.find(name);
    return it == fAssets.end() ? nullptr : it->second;
  }

  const AssetMap fAssets;
  const sk_sp<SkFontMgr> fFontMgr;
};

// The color, opacity, transform and text properties of the animation,
// grouped by node name (React Native Skia's CustomPropertyManager in
// kCollapseProperties mode). Keys come in the order of that manager's map.
class Properties final : public skottie::PropertyObserver {
 public:
  template <typename T>
  struct Group {
    std::unordered_map<std::string, std::vector<std::unique_ptr<T>>> handles;

    void add(const char* name, std::unique_ptr<T> handle) {
      // Unnamed nodes (no "nm") are skipped.
      if (name != nullptr) {
        handles[name].push_back(std::move(handle));
      }
    }

    std::vector<std::string> keys() const {
      std::vector<std::string> result;
      for (const auto& entry : handles) {
        result.push_back(entry.first);
      }
      return result;
    }

    const T* first(const std::string& key) const {
      auto it = handles.find(key);
      return it == handles.end() || it->second.empty()
                 ? nullptr
                 : it->second.front().get();
    }

    template <typename V>
    bool set(const std::string& key, const V& value) {
      auto it = handles.find(key);
      if (it == handles.end()) {
        return false;
      }
      for (auto& handle : it->second) {
        handle->set(value);
      }
      return true;
    }
  };

  void onColorProperty(
      const char name[],
      const LazyHandle<skottie::ColorPropertyHandle>& handle) override {
    colors.add(name, handle());
  }
  void onOpacityProperty(
      const char name[],
      const LazyHandle<skottie::OpacityPropertyHandle>& handle) override {
    opacities.add(name, handle());
  }
  void onTransformProperty(
      const char name[],
      const LazyHandle<skottie::TransformPropertyHandle>& handle) override {
    transforms.add(name, handle());
  }
  void onTextProperty(
      const char name[],
      const LazyHandle<skottie::TextPropertyHandle>& handle) override {
    texts.add(name, handle());
  }

  Group<skottie::ColorPropertyHandle> colors;
  Group<skottie::OpacityPropertyHandle> opacities;
  Group<skottie::TransformPropertyHandle> transforms;
  Group<skottie::TextPropertyHandle> texts;
};

struct Animation : skwasm::SkottieObject {
  // The named assets and data URIs, with images as textures.
  sk_sp<skresources::ResourceProvider> resources;
  sk_sp<Properties> properties;
};

inline Animation* of(skwasm::SkottieObject* object) {
  return static_cast<Animation*>(object);
}

// The kinds of the key lists, as JsiSkottieAnimation.ts numbers them.
enum class Keys : int {
  kColorProps,
  kOpacityProps,
  kTransformProps,
  kTextProps,
  kColorSlots,
  kScalarSlots,
  kVec2Slots,
  kImageSlots,
  kTextSlots,
};

// What sk_skottie_keys() collected, for sk_skottie_key().
inline std::vector<std::string> gKeys;

inline void collect(const skia_private::TArray<SkString>& ids) {
  for (const SkString& id : ids) {
    gKeys.emplace_back(id.c_str());
  }
}

inline void writeColor(SkColor color, float* out) {
  const SkColor4f c = SkColor4f::FromColor(color);
  out[0] = c.fR;
  out[1] = c.fG;
  out[2] = c.fB;
  out[3] = c.fA;
}

// Floats of a text value, in this order: text size, min and max text size,
// stroke width, line height, line shift, ascent, max lines, horizontal
// align (TextAlign), vertical align, stroke join, direction (TextDirection),
// line break (LineBreakType), resize policy, box (x, y, width, height), fill
// color (4), stroke color (4). For a write, NaN leaves a value as it is.
constexpr int kTextFloats = 26;

inline void writeText(const skottie::TextPropertyValue& text, float* out) {
  out[0] = text.fTextSize;
  out[1] = text.fMinTextSize;
  out[2] = text.fMaxTextSize;
  out[3] = text.fStrokeWidth;
  out[4] = text.fLineHeight;
  out[5] = text.fLineShift;
  out[6] = text.fAscent;
  out[7] = static_cast<float>(text.fMaxLines);
  switch (text.fHAlign) {
    case SkTextUtils::kCenter_Align:
      out[8] = 2;
      break;
    case SkTextUtils::kRight_Align:
      out[8] = 1;
      break;
    default:
      out[8] = 0;
      break;
  }
  out[9] = static_cast<float>(text.fVAlign);
  out[10] = static_cast<float>(text.fStrokeJoin);
  out[11] = text.fDirection == skottie::Shaper::Direction::kRTL ? 0 : 1;
  out[12] =
      text.fLineBreak == skottie::Shaper::LinebreakPolicy::kParagraph ? 0 : 1;
  out[13] = static_cast<float>(text.fResize);
  out[14] = text.fBox.x();
  out[15] = text.fBox.y();
  out[16] = text.fBox.width();
  out[17] = text.fBox.height();
  writeColor(text.fFillColor, out + 18);
  writeColor(text.fStrokeColor, out + 22);
}

inline void readText(const float* in, skottie::TextPropertyValue& text) {
  const auto given = [&](int i) { return !std::isnan(in[i]); };
  float* const fields[] = {&text.fTextSize,    &text.fMinTextSize,
                           &text.fMaxTextSize, &text.fStrokeWidth,
                           &text.fLineHeight,  &text.fLineShift,
                           &text.fAscent};
  for (int i = 0; i < 7; i++) {
    if (given(i)) {
      *fields[i] = in[i];
    }
  }
  if (given(7)) {
    text.fMaxLines = static_cast<size_t>(in[7]);
  }
  if (given(8)) {
    const int align = static_cast<int>(in[8]);
    text.fHAlign = align == 2   ? SkTextUtils::kCenter_Align
                   : align == 1 ? SkTextUtils::kRight_Align
                                : SkTextUtils::kLeft_Align;
  }
  if (given(9)) {
    text.fVAlign = static_cast<skottie::Shaper::VAlign>(in[9]);
  }
  if (given(10)) {
    text.fStrokeJoin = static_cast<SkPaint::Join>(in[10]);
  }
  if (given(11)) {
    text.fDirection = in[11] == 0 ? skottie::Shaper::Direction::kRTL
                                  : skottie::Shaper::Direction::kLTR;
  }
  if (given(12)) {
    text.fLineBreak = in[12] == 0
                          ? skottie::Shaper::LinebreakPolicy::kParagraph
                          : skottie::Shaper::LinebreakPolicy::kExplicit;
  }
  if (given(13)) {
    text.fResize = static_cast<skottie::Shaper::ResizePolicy>(in[13]);
  }
  if (given(14)) {
    text.fBox = SkRect::MakeXYWH(in[14], in[15], in[16], in[17]);
  }
  if (given(18)) {
    text.fFillColor = SkColor4f{in[18], in[19], in[20], in[21]}.toSkColor();
    text.fHasFill = true;
  }
  if (given(22)) {
    text.fStrokeColor = SkColor4f{in[22], in[23], in[24], in[25]}.toSkColor();
    text.fHasStroke = true;
  }
}

}  // namespace rnskottie

extern "C" {

// An animation from its JSON and its assets (fonts and images by name):
// null, with an error, if Skottie cannot read the JSON.
EMSCRIPTEN_KEEPALIVE skwasm::SkottieObject* sk_skottie_make(
    const char* json,
    size_t length,
    const char* const* names,
    const uint8_t* const* bytes,
    const uint32_t* lengths,
    int count) {
  auto animation = std::make_unique<rnskottie::Animation>();
  animation->resources = sk_make_sp<rnskresources::TextureResourceProvider>(
      skresources::DataURIResourceProviderProxy::Make(
          sk_make_sp<rnskottie::AssetProvider>(
              rnskresources::assetsOf(names, bytes, lengths, count)),
          skresources::ImageDecodeStrategy::kPreDecode,
          SkFontMgr_New_Custom_Empty()));
  animation->properties = sk_make_sp<rnskottie::Properties>();
  skottie::Animation::Builder builder;
  builder.setResourceProvider(animation->resources);
  builder.setPropertyObserver(animation->properties);
  animation->_animation = builder.make(json, length);
  if (!animation->_animation) {
    skwasm::setError("Skottie could not read the animation.");
    return nullptr;
  }
  animation->slotManager = builder.getSlotManager();
  return animation.release();
}

EMSCRIPTEN_KEEPALIVE void sk_skottie_delete(skwasm::SkottieObject* object) {
  delete rnskottie::of(object);
}

EMSCRIPTEN_KEEPALIVE double sk_skottie_duration(
    skwasm::SkottieObject* object) {
  return object->_animation->duration();
}

EMSCRIPTEN_KEEPALIVE double sk_skottie_fps(skwasm::SkottieObject* object) {
  return object->_animation->fps();
}

// Width and height, in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_size(
    skwasm::SkottieObject* object) {
  const SkSize size = object->_animation->size();
  skwasm::gResult[0] = size.width();
  skwasm::gResult[1] = size.height();
  return skwasm::gResult;
}

// Valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* sk_skottie_version(
    skwasm::SkottieObject* object) {
  skwasm::gText = object->_animation->version().c_str();
  return skwasm::gText.c_str();
}

// Seeks a frame; the damaged rect (x, y, width, height) in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_seek_frame(
    skwasm::SkottieObject* object,
    double frame) {
  sksg::InvalidationController controller;
  object->_animation->seekFrame(frame, &controller);
  const SkRect bounds = controller.bounds();
  skwasm::gResult[0] = bounds.x();
  skwasm::gResult[1] = bounds.y();
  skwasm::gResult[2] = bounds.width();
  skwasm::gResult[3] = bounds.height();
  return skwasm::gResult;
}

// `rect` (left, top, right, bottom) may be null: the animation's own size.
EMSCRIPTEN_KEEPALIVE void sk_skottie_render(skwasm::SkottieObject* object,
                                            SkCanvas* canvas,
                                            const float* rect) {
  if (rect) {
    const SkRect dst = SkRect::MakeLTRB(rect[0], rect[1], rect[2], rect[3]);
    object->_animation->render(canvas, &dst);
  } else {
    object->_animation->render(canvas);
  }
}

// ---- Key lists: sk_skottie_keys() returns the count of a kind of keys
// (rnskottie::Keys), and sk_skottie_key() each of them.

EMSCRIPTEN_KEEPALIVE int sk_skottie_keys(skwasm::SkottieObject* object,
                                         int kind) {
  using rnskottie::Keys;
  rnskottie::gKeys.clear();
  rnskottie::Properties& props = *rnskottie::of(object)->properties;
  switch (static_cast<Keys>(kind)) {
    case Keys::kColorProps:
      rnskottie::gKeys = props.colors.keys();
      break;
    case Keys::kOpacityProps:
      rnskottie::gKeys = props.opacities.keys();
      break;
    case Keys::kTransformProps:
      rnskottie::gKeys = props.transforms.keys();
      break;
    case Keys::kTextProps:
      rnskottie::gKeys = props.texts.keys();
      break;
    default: {
      if (!object->slotManager) {
        break;
      }
      const auto info = object->slotManager->getSlotInfo();
      switch (static_cast<Keys>(kind)) {
        case Keys::kColorSlots:
          rnskottie::collect(info.fColorSlotIDs);
          break;
        case Keys::kScalarSlots:
          rnskottie::collect(info.fScalarSlotIDs);
          break;
        case Keys::kVec2Slots:
          rnskottie::collect(info.fVec2SlotIDs);
          break;
        case Keys::kImageSlots:
          rnskottie::collect(info.fImageSlotIDs);
          break;
        case Keys::kTextSlots:
          rnskottie::collect(info.fTextSlotIDs);
          break;
        default:
          break;
      }
    }
  }
  return static_cast<int>(rnskottie::gKeys.size());
}

EMSCRIPTEN_KEEPALIVE const char* sk_skottie_key(int index) {
  return rnskottie::gKeys[index].c_str();
}

// ---- Properties.

// RGBA floats in skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_color(
    skwasm::SkottieObject* object,
    const char* key) {
  const auto* handle = rnskottie::of(object)->properties->colors.first(key);
  rnskottie::writeColor(handle ? handle->get() : SK_ColorBLACK,
                        skwasm::gResult);
  return skwasm::gResult;
}

EMSCRIPTEN_KEEPALIVE int sk_skottie_set_color(skwasm::SkottieObject* object,
                                              const char* key,
                                              const float* rgba) {
  const SkColor color = SkColor4f{rgba[0], rgba[1], rgba[2], rgba[3]}
                            .toSkColor();
  return rnskottie::of(object)->properties->colors.set(std::string(key),
                                                       color);
}

EMSCRIPTEN_KEEPALIVE float sk_skottie_get_opacity(
    skwasm::SkottieObject* object,
    const char* key) {
  const auto* handle = rnskottie::of(object)->properties->opacities.first(key);
  return handle ? handle->get() : 0;
}

EMSCRIPTEN_KEEPALIVE int sk_skottie_set_opacity(skwasm::SkottieObject* object,
                                                const char* key,
                                                float opacity) {
  return rnskottie::of(object)->properties->opacities.set(std::string(key),
                                                          opacity);
}

// Anchor (2), position (2), scale (2), rotation, skew and skew axis, in
// skwasm::gResult.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_transform(
    skwasm::SkottieObject* object,
    const char* key) {
  const auto* handle =
      rnskottie::of(object)->properties->transforms.first(key);
  const skottie::TransformPropertyValue t =
      handle ? handle->get() : skottie::TransformPropertyValue{};
  const float values[] = {t.fAnchorPoint.x(), t.fAnchorPoint.y(),
                          t.fPosition.x(),    t.fPosition.y(),
                          t.fScale.x(),       t.fScale.y(),
                          t.fRotation,        t.fSkew,
                          t.fSkewAxis};
  std::memcpy(skwasm::gResult, values, sizeof(values));
  return skwasm::gResult;
}

// The nine floats of sk_skottie_get_transform().
EMSCRIPTEN_KEEPALIVE int sk_skottie_set_transform(
    skwasm::SkottieObject* object,
    const char* key,
    const float* v) {
  skottie::TransformPropertyValue t;
  t.fAnchorPoint = {v[0], v[1]};
  t.fPosition = {v[2], v[3]};
  t.fScale = {v[4], v[5]};
  t.fRotation = v[6];
  t.fSkew = v[7];
  t.fSkewAxis = v[8];
  return rnskottie::of(object)->properties->transforms.set(std::string(key),
                                                           t);
}

// Valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* sk_skottie_get_text(
    skwasm::SkottieObject* object,
    const char* key) {
  const auto* handle = rnskottie::of(object)->properties->texts.first(key);
  skwasm::gText = handle ? handle->get().fText.c_str() : "";
  return skwasm::gText.c_str();
}

EMSCRIPTEN_KEEPALIVE float sk_skottie_get_text_size(
    skwasm::SkottieObject* object,
    const char* key) {
  const auto* handle = rnskottie::of(object)->properties->texts.first(key);
  return handle ? handle->get().fTextSize : 0;
}

// Sets the text and its size, keeping the other fields of the value.
EMSCRIPTEN_KEEPALIVE int sk_skottie_set_text(skwasm::SkottieObject* object,
                                             const char* key,
                                             const char* text,
                                             float size) {
  rnskottie::Properties& props = *rnskottie::of(object)->properties;
  const auto* handle = props.texts.first(key);
  if (handle == nullptr) {
    return 0;
  }
  skottie::TextPropertyValue value = handle->get();
  value.fText = SkString(text);
  value.fTextSize = size;
  return props.texts.set(std::string(key), value);
}

// ---- Slots.

EMSCRIPTEN_KEEPALIVE int sk_skottie_set_color_slot(
    skwasm::SkottieObject* object,
    const char* id,
    const float* rgba) {
  return object->slotManager &&
         object->slotManager->setColorSlot(
             SkString(id),
             SkColor4f{rgba[0], rgba[1], rgba[2], rgba[3]}.toSkColor());
}

EMSCRIPTEN_KEEPALIVE int sk_skottie_set_scalar_slot(
    skwasm::SkottieObject* object,
    const char* id,
    float value) {
  return object->slotManager &&
         object->slotManager->setScalarSlot(SkString(id), value);
}

EMSCRIPTEN_KEEPALIVE int sk_skottie_set_vec2_slot(
    skwasm::SkottieObject* object,
    const char* id,
    float x,
    float y) {
  return object->slotManager &&
         object->slotManager->setVec2Slot(SkString(id), SkV2{x, y});
}

// The image of an asset of the animation, by name (or a data URI).
EMSCRIPTEN_KEEPALIVE int sk_skottie_set_image_slot(
    skwasm::SkottieObject* object,
    const char* id,
    const char* asset) {
  return object->slotManager &&
         object->slotManager->setImageSlot(
             SkString(id), rnskottie::of(object)->resources->loadImageAsset(
                               nullptr, asset, nullptr));
}

// Updates the fields of a text slot that are given: `typeface` and `text`
// may be null, `values` are the rnskottie::kTextFloats floats (NaN for none).
EMSCRIPTEN_KEEPALIVE int sk_skottie_set_text_slot(
    skwasm::SkottieObject* object,
    const char* id,
    SkTypeface* typeface,
    const char* text,
    const float* values) {
  if (!object->slotManager) {
    return 0;
  }
  const SkString slot(id);
  auto current = object->slotManager->getTextSlot(slot);
  if (!current) {
    return 0;
  }
  skottie::TextPropertyValue value = *current;
  if (typeface) {
    value.fTypeface = sk_ref_sp(typeface);
  }
  if (text) {
    value.fText = SkString(text);
  }
  rnskottie::readText(values, value);
  return object->slotManager->setTextSlot(slot, value);
}

// RGBA floats in skwasm::gResult; null if there is no such slot.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_color_slot(
    skwasm::SkottieObject* object,
    const char* id) {
  if (!object->slotManager) {
    return nullptr;
  }
  auto color = object->slotManager->getColorSlot(SkString(id));
  if (!color) {
    return nullptr;
  }
  rnskottie::writeColor(*color, skwasm::gResult);
  return skwasm::gResult;
}

// The value in skwasm::gResult; null if there is no such slot.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_scalar_slot(
    skwasm::SkottieObject* object,
    const char* id) {
  if (!object->slotManager) {
    return nullptr;
  }
  auto value = object->slotManager->getScalarSlot(SkString(id));
  if (!value) {
    return nullptr;
  }
  skwasm::gResult[0] = *value;
  return skwasm::gResult;
}

// x and y in skwasm::gResult; null if there is no such slot.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_vec2_slot(
    skwasm::SkottieObject* object,
    const char* id) {
  if (!object->slotManager) {
    return nullptr;
  }
  auto value = object->slotManager->getVec2Slot(SkString(id));
  if (!value) {
    return nullptr;
  }
  skwasm::gResult[0] = value->x;
  skwasm::gResult[1] = value->y;
  return skwasm::gResult;
}

// The fields of a text slot (rnskottie::kTextFloats floats) in
// skwasm::gResult; null if there is no such slot.
EMSCRIPTEN_KEEPALIVE const float* sk_skottie_get_text_slot(
    skwasm::SkottieObject* object,
    const char* id) {
  if (!object->slotManager) {
    return nullptr;
  }
  auto value = object->slotManager->getTextSlot(SkString(id));
  if (!value) {
    return nullptr;
  }
  rnskottie::writeText(*value, skwasm::gResult);
  return skwasm::gResult;
}

// The text of a text slot, valid until the next call ("" for no slot).
EMSCRIPTEN_KEEPALIVE const char* sk_skottie_get_text_slot_text(
    skwasm::SkottieObject* object,
    const char* id) {
  skwasm::gText.clear();
  if (object->slotManager) {
    if (auto value = object->slotManager->getTextSlot(SkString(id))) {
      skwasm::gText = value->fText.c_str();
    }
  }
  return skwasm::gText.c_str();
}

// The typeface of a text slot, with one reference (sk_unref), or null.
EMSCRIPTEN_KEEPALIVE SkTypeface* sk_skottie_text_slot_typeface(
    skwasm::SkottieObject* object,
    const char* id) {
  if (!object->slotManager) {
    return nullptr;
  }
  auto value = object->slotManager->getTextSlot(SkString(id));
  return value ? value->fTypeface.release() : nullptr;
}

}  // extern "C"
