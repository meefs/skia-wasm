/*
 * What React Native Skia's web API needs of fonts, typefaces, font managers
 * and text blobs, beyond text.cpp.
 */
#include <cstdint>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRSXform.h"
#include "include/core/SkString.h"
#include "include/core/SkTextBlob.h"
#include "include/core/SkTypeface.h"
#include "modules/skparagraph/include/TypefaceFontProvider.h"

#include "immediate.h"

namespace rntext {

// Where the functions that return a list of numbers leave it: the count,
// then the numbers.
inline std::vector<float> gList;

}  // namespace rntext

extern "C" {

// ---- Fonts.

EMSCRIPTEN_KEEPALIVE float sk_font_size(const SkFont* font) {
  return font->getSize();
}

EMSCRIPTEN_KEEPALIVE float sk_font_scale_x(const SkFont* font) {
  return font->getScaleX();
}

EMSCRIPTEN_KEEPALIVE float sk_font_skew_x(const SkFont* font) {
  return font->getSkewX();
}

EMSCRIPTEN_KEEPALIVE int sk_font_is_embolden(const SkFont* font) {
  return font->isEmbolden() ? 1 : 0;
}

// SkFontHinting: 0 none, 1 slight, 2 normal, 3 full.
EMSCRIPTEN_KEEPALIVE void sk_font_set_hinting(SkFont* font, int hinting) {
  font->setHinting(static_cast<SkFontHinting>(hinting));
}

EMSCRIPTEN_KEEPALIVE void sk_font_set_embedded_bitmaps(SkFont* font,
                                                       int embeddedBitmaps) {
  font->setEmbeddedBitmaps(embeddedBitmaps != 0);
}

EMSCRIPTEN_KEEPALIVE void sk_font_set_linear_metrics(SkFont* font,
                                                     int linearMetrics) {
  font->setLinearMetrics(linearMetrics != 0);
}

// One reference to its typeface, or null.
EMSCRIPTEN_KEEPALIVE SkTypeface* sk_font_ref_typeface(const SkFont* font) {
  return font->refTypeface().release();
}

// A copy, released with sk_font_delete().
EMSCRIPTEN_KEEPALIVE SkFont* sk_font_copy(const SkFont* font) {
  return new SkFont(*font);
}

// Ascent, descent, leading, then 1 and the bounds of all glyphs (left, top,
// right, bottom) if the font knows them, 0 otherwise. Valid until the next
// call.
EMSCRIPTEN_KEEPALIVE const float* sk_font_metrics_rn(const SkFont* font) {
  SkFontMetrics metrics;
  font->getMetrics(&metrics);
  float* r = skwasm::gResult;
  r[0] = metrics.fAscent;
  r[1] = metrics.fDescent;
  r[2] = metrics.fLeading;
  r[3] = (metrics.fFlags & SkFontMetrics::kBoundsInvalid_Flag) ? 0 : 1;
  r[4] = metrics.fXMin;
  r[5] = metrics.fTop;
  r[6] = metrics.fXMax;
  r[7] = metrics.fBottom;
  return r;
}

// The advances of the glyphs; `paint` may be null.
EMSCRIPTEN_KEEPALIVE void sk_font_glyph_widths_paint(const SkFont* font,
                                                     const uint16_t* glyphs,
                                                     int count,
                                                     const SkPaint* paint,
                                                     float* widths) {
  font->getWidthsBounds(SkSpan(glyphs, count), SkSpan(widths, count), {},
                        paint);
}

// Where a horizontal band crosses positioned glyphs: a count, then pairs of
// x values. Valid until the next call.
EMSCRIPTEN_KEEPALIVE const float* sk_font_intercepts(const SkFont* font,
                                                     const uint16_t* glyphs,
                                                     const SkPoint* positions,
                                                     int count,
                                                     float top,
                                                     float bottom) {
  const std::vector<SkScalar> intercepts = font->getIntercepts(
      SkSpan(glyphs, count), SkSpan(positions, count), top, bottom);
  std::vector<float>& list = rntext::gList;
  list.clear();
  list.push_back(static_cast<float>(intercepts.size()));
  list.insert(list.end(), intercepts.begin(), intercepts.end());
  return list.data();
}

// ---- Typefaces.

// Writes the glyph identifiers if `capacity` is enough, and returns how many
// the text has.
EMSCRIPTEN_KEEPALIVE int sk_typeface_glyphs(const SkTypeface* typeface,
                                            const char* text,
                                            int byteLength,
                                            uint16_t* glyphs,
                                            int capacity) {
  const int count = static_cast<int>(
      typeface->textToGlyphs(text, byteLength, SkTextEncoding::kUTF8, {}));
  if (count <= capacity) {
    typeface->textToGlyphs(text, byteLength, SkTextEncoding::kUTF8,
                           SkSpan(glyphs, count));
  }
  return count;
}

// ---- Font managers. A TypefaceFontProvider is an SkFontMgr.

// A manager of the typefaces registered with it: there are no system fonts
// on the web.
EMSCRIPTEN_KEEPALIVE SkFontMgr* sk_typeface_font_provider_new() {
  return sk_make_sp<skia::textlayout::TypefaceFontProvider>().release();
}

EMSCRIPTEN_KEEPALIVE void sk_typeface_font_provider_register(
    SkFontMgr* provider,
    SkTypeface* typeface,
    const char* family) {
  static_cast<skia::textlayout::TypefaceFontProvider*>(provider)
      ->registerTypeface(sk_ref_sp(typeface), SkString(family));
}

EMSCRIPTEN_KEEPALIVE int sk_font_mgr_count_families(const SkFontMgr* manager) {
  return manager->countFamilies();
}

// Valid until the next call.
EMSCRIPTEN_KEEPALIVE const char* sk_font_mgr_family_name(
    const SkFontMgr* manager,
    int index) {
  SkString name;
  manager->getFamilyName(index, &name);
  skwasm::gText = name.c_str();
  return skwasm::gText.c_str();
}

// One reference to the closest typeface of the family, or null.
EMSCRIPTEN_KEEPALIVE SkTypeface* sk_font_mgr_match_family_style(
    const SkFontMgr* manager,
    const char* family,
    int weight,
    int width,
    int slant) {
  return manager
      ->matchFamilyStyle(
          family, SkFontStyle(weight, width,
                              static_cast<SkFontStyle::Slant>(slant)))
      .release();
}

// ---- Text blobs. One reference, given up with sk_text_blob_unref().

// Glyphs laid out with their advances.
EMSCRIPTEN_KEEPALIVE SkTextBlob* sk_text_blob_from_glyph_ids(
    const uint16_t* glyphs,
    int count,
    const SkFont* font) {
  return SkTextBlob::MakeFromText(glyphs, count * sizeof(uint16_t), *font,
                                  SkTextEncoding::kGlyphID)
      .release();
}

// One transform per glyph of the text.
EMSCRIPTEN_KEEPALIVE SkTextBlob* sk_text_blob_from_text_transforms(
    const char* text,
    int byteLength,
    const SkRSXform* transforms,
    int count,
    const SkFont* font) {
  const size_t glyphs =
      font->countText(text, byteLength, SkTextEncoding::kUTF8);
  if (glyphs > static_cast<size_t>(count)) {
    skwasm::setError("Expected one RSXform per glyph of the text.");
    return nullptr;
  }
  return SkTextBlob::MakeFromRSXform(text, byteLength,
                                     SkSpan(transforms, glyphs), *font,
                                     SkTextEncoding::kUTF8)
      .release();
}

}  // extern "C"
