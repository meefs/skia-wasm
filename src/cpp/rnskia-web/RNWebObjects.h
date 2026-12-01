/*
 * The objects of React Native Skia's web API, as wasm holds them, and how
 * the recorder finds them in a prop.
 *
 * A wrapper of the web API is a JS object with `__typename__` (the name of
 * its type, as SkJSIInstance has it) and `pointer`: the number that the
 * exports of this module know the object by.
 *
 *   Path              PathObject*                 owned (sk_path_delete)
 *   Paint             SkPaint*                    owned (sk_paint_delete)
 *   Font              SkFont*                     owned (sk_font_delete)
 *   Image             handle of the store         sk_resource_release
 *   Shader, ColorFilter, ImageFilter, MaskFilter, PathEffect, Picture,
 *   Typeface, RuntimeEffect, SVG, FontMgr, TypefaceFontProvider
 *                     SkRefCnt subclass*          one reference (sk_unref)
 *   TextBlob          SkTextBlob*                 sk_text_blob_unref
 *   Vertices          SkVertices*                 sk_vertices_unref
 *   Paragraph         ParagraphObject*            owned
 *   SkottieAnimation  SkottieObject*              owned
 *
 * Matrix, Rect, RRect, Point and RSXform are JS values: the recorder reads
 * their properties.
 */
#pragma once

#include <memory>
#include <string>
#include <utility>

#include "include/core/SkPaint.h"
#include "include/core/SkPicture.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkTextBlob.h"
#include "include/core/SkVertices.h"
#include "include/effects/SkRuntimeEffect.h"
#include "modules/skottie/include/Skottie.h"
#include "modules/skottie/include/SlotManager.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/svg/include/SkSVGDOM.h"

#include <jsi/jsi.h>

#include "immediate.h"

namespace skwasm {

struct ParagraphObject {
  std::shared_ptr<skia::textlayout::Paragraph> paragraph;
};

struct SkottieObject {
  sk_sp<skottie::Animation> _animation;
  sk_sp<skottie::SlotManager> slotManager;
};

/** The `pointer` of a wrapper of type `typeName`, or 0. */
inline double webPointer(facebook::jsi::Runtime& runtime,
                         const facebook::jsi::Object& object,
                         const char* typeName) {
  const auto& raw = object.raw();
  emscripten::val type = raw["__typename__"];
  if (!type.isString() || type.as<std::string>() != typeName) {
    return 0;
  }
  emscripten::val pointer = raw["pointer"];
  return pointer.isNumber() ? pointer.as<double>() : 0;
}

}  // namespace skwasm

namespace RNSkia {

namespace jsi = facebook::jsi;
namespace para = skia::textlayout;

template <typename T>
std::shared_ptr<T> tryGetJsiObject(jsi::Runtime& runtime,
                                   const jsi::Object& object) {
  return T::fromJs(runtime, object);
}

template <typename T>
std::shared_ptr<T> tryGetJsiObject(jsi::Runtime& runtime,
                                   const jsi::Value& value) {
  if (!value.isObject()) {
    return nullptr;
  }
  return T::fromJs(runtime, value.asObject(runtime));
}

template <typename T>
std::shared_ptr<T> getJsiObject(jsi::Runtime& runtime,
                                const jsi::Value& value) {
  auto result = tryGetJsiObject<T>(runtime, value);
  if (result == nullptr) {
    throw std::runtime_error(std::string("Expected a ") + T::CLASS_NAME +
                             " object");
  }
  return result;
}

/** A wrapper whose `pointer` is a T* that it owns or holds a reference of. */
template <typename Self, typename T>
class WebPointerObject {
 public:
  explicit WebPointerObject(T* object) : fObject(object) {}

  static std::shared_ptr<Self> fromJs(jsi::Runtime& runtime,
                                      const jsi::Object& object) {
    const double pointer =
        skwasm::webPointer(runtime, object, Self::CLASS_NAME);
    if (pointer == 0) {
      return nullptr;
    }
    return std::make_shared<Self>(
        reinterpret_cast<T*>(static_cast<uintptr_t>(pointer)));
  }

 protected:
  T* fObject;
};

/** The same for a reference counted object: getObject() is an sk_sp. */
template <typename Self, typename T>
class WebRefObject : public WebPointerObject<Self, T> {
 public:
  using WebPointerObject<Self, T>::WebPointerObject;
  sk_sp<T> getObject() const { return sk_ref_sp(this->fObject); }
};

class JsiSkPaint : public WebPointerObject<JsiSkPaint, SkPaint> {
 public:
  static constexpr const char* CLASS_NAME = "Paint";
  using WebPointerObject::WebPointerObject;
  SkPaint* getObject() const { return fObject; }
};

class JsiSkFont : public WebPointerObject<JsiSkFont, SkFont> {
 public:
  static constexpr const char* CLASS_NAME = "Font";
  using WebPointerObject::WebPointerObject;
  SkFont* getObject() const { return fObject; }
};

class JsiSkPath : public WebPointerObject<JsiSkPath, skwasm::PathObject> {
 public:
  static constexpr const char* CLASS_NAME = "Path";
  using WebPointerObject::WebPointerObject;
  // The recorder takes a snapshot: getObject()->snapshot().
  const JsiSkPath* getObject() const { return this; }
  SkPath snapshot() const { return fObject->path(); }
};

class JsiSkImageFilter : public WebRefObject<JsiSkImageFilter, SkImageFilter> {
 public:
  static constexpr const char* CLASS_NAME = "ImageFilter";
  using WebRefObject::WebRefObject;
};

class JsiSkPicture : public WebRefObject<JsiSkPicture, SkPicture> {
 public:
  static constexpr const char* CLASS_NAME = "Picture";
  using WebRefObject::WebRefObject;
};

class JsiSkTextBlob : public WebPointerObject<JsiSkTextBlob, SkTextBlob> {
 public:
  static constexpr const char* CLASS_NAME = "TextBlob";
  using WebPointerObject::WebPointerObject;
  sk_sp<SkTextBlob> getObject() const { return sk_ref_sp(fObject); }
};

class JsiSkRuntimeEffect
    : public WebRefObject<JsiSkRuntimeEffect, SkRuntimeEffect> {
 public:
  static constexpr const char* CLASS_NAME = "RuntimeEffect";
  using WebRefObject::WebRefObject;
};

class JsiSkSVG : public WebRefObject<JsiSkSVG, SkSVGDOM> {
 public:
  static constexpr const char* CLASS_NAME = "SVG";
  using WebRefObject::WebRefObject;
};

class JsiSkSkottie
    : public WebPointerObject<JsiSkSkottie, skwasm::SkottieObject> {
 public:
  static constexpr const char* CLASS_NAME = "SkottieAnimation";
  using WebPointerObject::WebPointerObject;
  skwasm::SkottieObject* getObject() const { return fObject; }
};

class JsiSkParagraph
    : public WebPointerObject<JsiSkParagraph, skwasm::ParagraphObject> {
 public:
  static constexpr const char* CLASS_NAME = "Paragraph";
  using WebPointerObject::WebPointerObject;
  std::shared_ptr<skia::textlayout::Paragraph> getObject() const {
    return fObject->paragraph;
  }
};

/** An image is a handle of the store, not a pointer. */
class JsiSkImage {
 public:
  static constexpr const char* CLASS_NAME = "Image";
  explicit JsiSkImage(sk_sp<SkImage> image) : fImage(std::move(image)) {}

  static std::shared_ptr<JsiSkImage> fromJs(jsi::Runtime& runtime,
                                            const jsi::Object& object) {
    const double handle = skwasm::webPointer(runtime, object, CLASS_NAME);
    if (handle == 0) {
      return nullptr;
    }
    return std::make_shared<JsiSkImage>(
        skwasm::imageOf(static_cast<uint32_t>(handle)));
  }
  sk_sp<SkImage> getObject() const { return fImage; }

 private:
  sk_sp<SkImage> fImage;
};

/**
 * JS values: none is a wrapper of a wasm object, so fromJs() reads the
 * values, or leaves the plain object forms to the recorder.
 */
class JsiSkRect {
 public:
  static constexpr const char* CLASS_NAME = "Rect";
  static std::shared_ptr<JsiSkRect> fromJs(jsi::Runtime&, const jsi::Object&) {
    // The recorder reads x, y, width and height, which the wrapper has.
    return nullptr;
  }
  std::shared_ptr<SkRect> getObject() const { return nullptr; }
};

class JsiSkRRect {
 public:
  static constexpr const char* CLASS_NAME = "RRect";
  static std::shared_ptr<JsiSkRRect> fromJs(jsi::Runtime&,
                                            const jsi::Object&) {
    // The recorder reads rect, rx and ry, which the wrapper has.
    return nullptr;
  }
  std::shared_ptr<SkRRect> getObject() const { return nullptr; }
};

class JsiSkRSXform {
 public:
  static constexpr const char* CLASS_NAME = "RSXform";
  explicit JsiSkRSXform(SkRSXform xform)
      : fXform(std::make_shared<SkRSXform>(xform)) {}

  static std::shared_ptr<JsiSkRSXform> fromJs(jsi::Runtime& runtime,
                                              const jsi::Object& object) {
    if (!object.hasProperty(runtime, "scos")) {
      return nullptr;
    }
    const auto number = [&](const char* name) {
      return static_cast<float>(
          object.getProperty(runtime, name).asNumber());
    };
    return std::make_shared<JsiSkRSXform>(SkRSXform::Make(
        number("scos"), number("ssin"), number("tx"), number("ty")));
  }
  std::shared_ptr<SkRSXform> getObject() const { return fXform; }

 private:
  std::shared_ptr<SkRSXform> fXform;
};

class JsiSkMatrix {
 public:
  static constexpr const char* CLASS_NAME = "Matrix";
  explicit JsiSkMatrix(SkMatrix matrix)
      : fMatrix(std::make_shared<SkMatrix>(matrix)) {}

  /** A Matrix wrapper: its get() is the nine numbers, row-major. */
  static std::shared_ptr<JsiSkMatrix> fromJs(jsi::Runtime& runtime,
                                             const jsi::Object& object) {
    emscripten::val type = object.raw()["__typename__"];
    if (!type.isString() || type.as<std::string>() != CLASS_NAME) {
      return nullptr;
    }
    jsi::Value values(object.raw().call<emscripten::val>("get"));
    return std::make_shared<JsiSkMatrix>(getMatrix(runtime, values));
  }
  std::shared_ptr<SkMatrix> getObject() const { return fMatrix; }

  static SkMatrix getMatrix(jsi::Runtime& runtime, const jsi::Value& value) {
    const auto& object = value.asObject(runtime);
    // A typed array is not an Array: read it by index all the same.
    const jsi::Array array(object.raw());
    if (array.size(runtime) == 9) {
      const auto at = [&](size_t i) {
        return static_cast<float>(
            array.getValueAtIndex(runtime, i).asNumber());
      };
      return SkMatrix::MakeAll(at(0), at(1), at(2), at(3), at(4), at(5),
                               at(6), at(7), at(8));
    } else if (array.size(runtime) == 16) {
      const auto at = [&](size_t i) {
        return static_cast<float>(
            array.getValueAtIndex(runtime, i).asNumber());
      };
      return SkMatrix::MakeAll(at(0), at(1), at(3), at(4), at(5), at(7),
                               at(12), at(13), at(15));
    }
    throw jsi::JSError(runtime,
                       "Expected array of length 9 or 16 for matrix, got " +
                           std::to_string(array.size(runtime)));
  }

 private:
  std::shared_ptr<SkMatrix> fMatrix;
};

class JsiSkPoint {
 public:
  static constexpr const char* CLASS_NAME = "Point";

  /**
   Reads a list of points into `points`, reusing its storage. The list is
   either an array of `{ x, y }` objects (plain objects or Point wrappers), or
   a Float32Array of interleaved x, y pairs. Returns false, leaving `points`
   untouched, when `value` is neither. (As React Native Skia's JsiSkPoint.)
   */
  static bool readPoints(jsi::Runtime& runtime, const jsi::Value& value,
                         std::vector<SkPoint>& points) {
    if (!value.isObject()) {
      return false;
    }
    auto object = value.asObject(runtime);
    if (object.isArray(runtime)) {
      auto array = object.asArray(runtime);
      auto size = array.size(runtime);
      points.resize(size);
      for (size_t i = 0; i < size; i++) {
        auto element = array.getValueAtIndex(runtime, i);
        if (!element.isObject()) {
          throw jsi::JSError(runtime,
                             "Expected a point at index " + std::to_string(i));
        }
        auto point = element.asObject(runtime);
        auto px = point.getProperty(runtime, "x");
        auto py = point.getProperty(runtime, "y");
        if (!px.isNumber() || !py.isNumber()) {
          throw jsi::JSError(runtime,
                             "Expected a point at index " + std::to_string(i));
        }
        points[i] = SkPoint::Make(static_cast<float>(px.getNumber()),
                                  static_cast<float>(py.getNumber()));
      }
      return true;
    }
    if (!object.raw().instanceof(emscripten::val::global("Float32Array"))) {
      return false;
    }
    auto floats = emscripten::convertJSArrayToNumberVector<float>(object.raw());
    if (floats.size() % 2 != 0) {
      throw jsi::JSError(runtime,
                         "A Float32Array of points must hold x, y pairs");
    }
    points.resize(floats.size() / 2);
    for (size_t i = 0; i < points.size(); i++) {
      points[i] = SkPoint::Make(floats[2 * i], floats[2 * i + 1]);
    }
    return true;
  }
};

}  // namespace RNSkia
