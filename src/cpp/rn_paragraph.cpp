/*
 * React Native Skia's paragraphs on the web: ParagraphBuilder and Paragraph,
 * as in packages/skia/cpp/api/JsiSkParagraph*.h. A builder looks families up
 * in the font manager it is made with (a TypefaceFontProvider).
 *
 * Styles come as a stream of floats (a tag, then its values, until tag 0)
 * and a list of strings (each NUL-terminated, one after the other) that the
 * tags take in order: see JsiSkTextStyle.ts and JsiSkParagraphStyle.ts.
 */
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontArguments.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontStyle.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkString.h"
#include "include/core/SkTypes.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"
#include "modules/skunicode/include/SkUnicode_libgrapheme.h"

#include "immediate.h"

namespace skwasm {

// What a Paragraph wrapper's pointer is.
struct ParagraphObject {
  std::shared_ptr<skia::textlayout::Paragraph> paragraph;
};

}  // namespace skwasm

namespace rnparagraph {

namespace para = skia::textlayout;

struct Builder {
  sk_sp<para::FontCollection> fonts;
  std::unique_ptr<para::ParagraphBuilder> builder;
};

// Where the functions that return a list of numbers leave it: the count,
// then the numbers.
inline std::vector<float> gList;
// The fonts of the runs of the last visit, which the caller takes over.
inline std::vector<SkFont*> gFonts;

struct Reader {
  const float* values;
  const char* strings;
  // Set by a tag it does not know: what follows cannot be read.
  const char* error = nullptr;

  float number() { return *values++; }
  int integer() { return static_cast<int>(*values++); }
  bool boolean() { return *values++ != 0; }
  SkColor color() {
    const SkColor4f color{values[0], values[1], values[2], values[3]};
    values += 4;
    return color.toSkColor();
  }
  SkString string() {
    SkString result(strings);
    strings += std::strlen(strings) + 1;
    return result;
  }
  std::vector<SkString> stringList(int count) {
    std::vector<SkString> result;
    result.reserve(count);
    for (int i = 0; i < count; i++) {
      result.push_back(string());
    }
    return result;
  }
  SkFontStyle fontStyle() {
    const int weight = integer();
    const int width = integer();
    const int slant = integer();
    return SkFontStyle(weight, width, static_cast<SkFontStyle::Slant>(slant));
  }
};

// The tags of JsiSkTextStyle.ts.
inline void readTextStyle(Reader& r, para::TextStyle& style) {
  for (int tag = r.integer(); tag != 0; tag = r.integer()) {
    switch (tag) {
      case 1: {
        SkPaint paint;
        paint.setColor(r.color());
        style.setBackgroundPaint(paint);
        break;
      }
      case 2:
        style.setColor(r.color());
        break;
      case 3:
        style.setDecoration(static_cast<para::TextDecoration>(r.integer()));
        break;
      case 4:
        style.setDecorationColor(r.color());
        break;
      case 5:
        style.setDecorationThicknessMultiplier(r.number());
        break;
      case 6:
        style.setDecorationStyle(
            static_cast<para::TextDecorationStyle>(r.integer()));
        break;
      case 7:
        style.setFontFamilies(r.stringList(r.integer()));
        break;
      case 8: {
        const int count = r.integer();
        style.resetFontFeatures();
        for (int i = 0; i < count; i++) {
          const int value = r.integer();
          style.addFontFeature(r.string(), value);
        }
        break;
      }
      case 9: {
        const int count = r.integer();
        std::vector<SkFontArguments::VariationPosition::Coordinate> coords;
        for (int i = 0; i < count; i++) {
          const float value = r.number();
          const SkString axis = r.string();
          if (axis.size() == 4) {
            coords.push_back(
                {SkSetFourByteTag(axis[0], axis[1], axis[2], axis[3]), value});
          }
        }
        // Once set, skparagraph clones every typeface it matches.
        if (!coords.empty()) {
          SkFontArguments args;
          args.setVariationDesignPosition(
              {coords.data(), static_cast<int>(coords.size())});
          style.setFontArguments(args);
        }
        break;
      }
      case 10:
        style.setFontSize(r.number());
        break;
      case 11:
        style.setFontStyle(r.fontStyle());
        break;
      case 12: {
        SkPaint paint;
        paint.setColor(r.color());
        style.setForegroundPaint(paint);
        break;
      }
      case 13:
        style.setHeight(r.number());
        style.setHeightOverride(true);
        break;
      case 14:
        style.setHalfLeading(r.boolean());
        break;
      case 15:
        style.setLetterSpacing(r.number());
        break;
      case 16:
        style.setWordSpacing(r.number());
        break;
      case 17:
        style.setLocale(r.string());
        break;
      case 18: {
        const int count = r.integer();
        style.resetShadows();
        for (int i = 0; i < count; i++) {
          const SkColor color = r.color();
          const float dx = r.number();
          const float dy = r.number();
          const float blur = r.number();
          style.addShadow(para::TextShadow(color, {dx, dy}, blur));
        }
        break;
      }
      case 19:
        style.setTextBaseline(static_cast<para::TextBaseline>(r.integer()));
        break;
      default:
        r.error = "Unknown text style tag";
        return;
    }
  }
}

// A text style starts black, as on the web before (CanvasKit).
inline para::TextStyle textStyleOf(Reader& r) {
  para::TextStyle style;
  style.setColor(SK_ColorBLACK);
  readTextStyle(r, style);
  return style;
}

// The tags of the strut style in JsiSkParagraphStyle.ts.
inline para::StrutStyle readStrutStyle(Reader& r) {
  para::StrutStyle strut;
  for (int tag = r.integer(); tag != 0; tag = r.integer()) {
    switch (tag) {
      case 1:
        strut.setStrutEnabled(r.boolean());
        break;
      case 2:
        strut.setFontFamilies(r.stringList(r.integer()));
        break;
      case 3:
        strut.setFontStyle(r.fontStyle());
        break;
      case 4:
        strut.setFontSize(r.number());
        break;
      case 5:
        strut.setHeight(r.number());
        strut.setHeightOverride(true);
        break;
      case 6:
        strut.setHalfLeading(r.boolean());
        break;
      case 7:
        strut.setLeading(r.number());
        break;
      case 8:
        strut.setForceStrutHeight(r.boolean());
        break;
      default:
        r.error = "Unknown strut style tag";
        return strut;
    }
  }
  return strut;
}

// The tags of JsiSkParagraphStyle.ts.
inline para::ParagraphStyle paragraphStyleOf(Reader& r) {
  para::ParagraphStyle style;
  para::TextStyle text;
  text.setColor(SK_ColorBLACK);
  for (int tag = r.integer(); tag != 0; tag = r.integer()) {
    switch (tag) {
      case 1:
        if (r.boolean()) {
          style.turnHintingOff();
        }
        break;
      case 2:
        style.setEllipsis(r.string());
        break;
      case 3:
        style.setHeight(r.number());
        break;
      case 4: {
        const int maxLines = r.integer();
        if (maxLines != 0) {
          style.setMaxLines(maxLines);
        }
        break;
      }
      case 5:
        style.setReplaceTabCharacters(r.boolean());
        break;
      case 6:
        style.setTextAlign(static_cast<para::TextAlign>(r.integer()));
        break;
      case 7:
        style.setTextDirection(static_cast<para::TextDirection>(r.integer()));
        break;
      case 8:
        style.setTextHeightBehavior(
            static_cast<para::TextHeightBehavior>(r.integer()));
        break;
      case 9:
        style.setStrutStyle(readStrutStyle(r));
        break;
      case 10:
        readTextStyle(r, text);
        break;
      default:
        r.error = "Unknown paragraph style tag";
        break;
    }
    if (r.error) {
      return style;
    }
  }
  style.setTextStyle(text);
  return style;
}

inline sk_sp<SkUnicode> unicode() {
  static sk_sp<SkUnicode> unicode = SkUnicodes::Libgrapheme::Make();
  return unicode;
}

}  // namespace rnparagraph

extern "C" {

// ---- ParagraphBuilder.

// `fonts` is the font manager (a TypefaceFontProvider) families are looked
// up in. Null if the style cannot be read.
EMSCRIPTEN_KEEPALIVE rnparagraph::Builder* sk_rn_paragraph_builder_new(
    const float* style,
    const char* strings,
    SkFontMgr* fonts) {
  rnparagraph::Reader reader{style, strings};
  const auto paragraphStyle = rnparagraph::paragraphStyleOf(reader);
  if (reader.error) {
    skwasm::setError(reader.error);
    return nullptr;
  }
  auto* builder = new rnparagraph::Builder();
  builder->fonts = sk_make_sp<skia::textlayout::FontCollection>();
  builder->fonts->setDefaultFontManager(sk_ref_sp(fonts));
  builder->fonts->enableFontFallback();
  builder->builder = skia::textlayout::ParagraphBuilder::make(
      paragraphStyle, builder->fonts, rnparagraph::unicode());
  return builder;
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_builder_delete(
    rnparagraph::Builder* builder) {
  delete builder;
}

// `foreground` and `background` may be null. 0 if the style cannot be read.
EMSCRIPTEN_KEEPALIVE int sk_rn_paragraph_builder_push(
    rnparagraph::Builder* builder,
    const float* style,
    const char* strings,
    const SkPaint* foreground,
    const SkPaint* background) {
  rnparagraph::Reader reader{style, strings};
  auto textStyle = rnparagraph::textStyleOf(reader);
  if (reader.error) {
    skwasm::setError(reader.error);
    return 0;
  }
  if (foreground) {
    textStyle.setForegroundPaint(*foreground);
  }
  if (background) {
    textStyle.setBackgroundPaint(*background);
  }
  builder->builder->pushStyle(textStyle);
  return 1;
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_builder_pop(
    rnparagraph::Builder* builder) {
  builder->builder->pop();
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_builder_add_text(
    rnparagraph::Builder* builder,
    const char* text,
    int byteLength) {
  builder->builder->addText(text, byteLength);
}

// `alignment`: PlaceholderAlignment. `baseline`: TextBaseline.
EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_builder_add_placeholder(
    rnparagraph::Builder* builder,
    float width,
    float height,
    int alignment,
    int baseline,
    float offset) {
  builder->builder->addPlaceholder(skia::textlayout::PlaceholderStyle(
      width, height,
      static_cast<skia::textlayout::PlaceholderAlignment>(alignment),
      static_cast<skia::textlayout::TextBaseline>(baseline), offset));
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_builder_reset(
    rnparagraph::Builder* builder) {
  builder->builder->Reset();
}

// Released with sk_rn_paragraph_delete().
EMSCRIPTEN_KEEPALIVE skwasm::ParagraphObject* sk_rn_paragraph_builder_build(
    rnparagraph::Builder* builder) {
  return new skwasm::ParagraphObject{
      std::shared_ptr<skia::textlayout::Paragraph>(builder->builder->Build())};
}

// ---- Paragraph.

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_delete(
    skwasm::ParagraphObject* paragraph) {
  delete paragraph;
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_layout(
    skwasm::ParagraphObject* paragraph,
    float width) {
  paragraph->paragraph->layout(width);
}

EMSCRIPTEN_KEEPALIVE void sk_rn_paragraph_paint(
    skwasm::ParagraphObject* paragraph,
    SkCanvas* canvas,
    float x,
    float y) {
  paragraph->paragraph->paint(canvas, x, y);
}

// Height, maximum width, minimum and maximum intrinsic widths, longest
// line. Valid until the next call.
EMSCRIPTEN_KEEPALIVE const float* sk_rn_paragraph_metrics(
    skwasm::ParagraphObject* object) {
  const auto& paragraph = object->paragraph;
  float* r = skwasm::gResult;
  r[0] = paragraph->getHeight();
  r[1] = paragraph->getMaxWidth();
  r[2] = paragraph->getMinIntrinsicWidth();
  r[3] = paragraph->getMaxIntrinsicWidth();
  r[4] = paragraph->getLongestLine();
  return r;
}

EMSCRIPTEN_KEEPALIVE int sk_rn_paragraph_position_at(
    skwasm::ParagraphObject* paragraph,
    float x,
    float y) {
  return paragraph->paragraph->getGlyphPositionAtCoordinate(x, y).position;
}

// A count, then x, y, width and height of each box (tight). Valid until the
// next call.
EMSCRIPTEN_KEEPALIVE const float* sk_rn_paragraph_rects_for_range(
    skwasm::ParagraphObject* paragraph,
    int start,
    int end) {
  using namespace skia::textlayout;
  const std::vector<TextBox> boxes = paragraph->paragraph->getRectsForRange(
      start, end, RectHeightStyle::kTight, RectWidthStyle::kTight);
  std::vector<float>& list = rnparagraph::gList;
  list.clear();
  list.push_back(static_cast<float>(boxes.size()));
  for (const TextBox& box : boxes) {
    list.push_back(box.rect.x());
    list.push_back(box.rect.y());
    list.push_back(box.rect.width());
    list.push_back(box.rect.height());
  }
  return list.data();
}

// A count, then x, y, width, height and direction of each placeholder.
// Valid until the next call.
EMSCRIPTEN_KEEPALIVE const float* sk_rn_paragraph_rects_for_placeholders(
    skwasm::ParagraphObject* paragraph) {
  using namespace skia::textlayout;
  const std::vector<TextBox> boxes =
      paragraph->paragraph->getRectsForPlaceholders();
  std::vector<float>& list = rnparagraph::gList;
  list.clear();
  list.push_back(static_cast<float>(boxes.size()));
  for (const TextBox& box : boxes) {
    list.push_back(box.rect.x());
    list.push_back(box.rect.y());
    list.push_back(box.rect.width());
    list.push_back(box.rect.height());
    list.push_back(static_cast<float>(box.direction));
  }
  return list.data();
}

// A count, then for each line: start, end, end excluding whitespaces, end
// including the newline, hard break, ascent, descent, height, width, left,
// baseline and line number. Valid until the next call.
EMSCRIPTEN_KEEPALIVE const float* sk_rn_paragraph_line_metrics(
    skwasm::ParagraphObject* paragraph) {
  std::vector<skia::textlayout::LineMetrics> lines;
  paragraph->paragraph->getLineMetrics(lines);
  std::vector<float>& list = rnparagraph::gList;
  list.clear();
  list.push_back(static_cast<float>(lines.size()));
  for (const auto& line : lines) {
    list.push_back(static_cast<float>(line.fStartIndex));
    list.push_back(static_cast<float>(line.fEndIndex));
    list.push_back(static_cast<float>(line.fEndExcludingWhitespaces));
    list.push_back(static_cast<float>(line.fEndIncludingNewline));
    list.push_back(line.fHardBreak ? 1 : 0);
    list.push_back(static_cast<float>(line.fAscent));
    list.push_back(static_cast<float>(line.fDescent));
    list.push_back(static_cast<float>(line.fHeight));
    list.push_back(static_cast<float>(line.fWidth));
    list.push_back(static_cast<float>(line.fLeft));
    list.push_back(static_cast<float>(line.fBaseline));
    list.push_back(static_cast<float>(line.fLineNumber));
  }
  return list.data();
}

// The glyphs of a line as a path (released with sk_path_delete), or null for
// a line that does not exist. Built from extendedVisit() as native does:
// Paragraph::getPath() keeps only the last run of a line.
EMSCRIPTEN_KEEPALIVE skwasm::PathObject* sk_rn_paragraph_path(
    skwasm::ParagraphObject* object,
    int lineNumber) {
  using namespace skia::textlayout;
  const auto& paragraph = object->paragraph;
  if (lineNumber < 0 ||
      static_cast<size_t>(lineNumber) >= paragraph->lineNumber()) {
    return nullptr;
  }
  SkPathBuilder builder;
  paragraph->extendedVisit([lineNumber, &builder](
                               int visitedLine,
                               const Paragraph::ExtendedVisitorInfo* info) {
    if (visitedLine != lineNumber || info == nullptr) {
      return;
    }
    struct Rec {
      SkPathBuilder* builder;
      SkPoint origin;
      const SkPoint* pos;
    } rec = {&builder, info->origin, info->positions};
    info->font.getPaths(
        {info->glyphs, static_cast<size_t>(info->count)},
        [](const SkPath* src, const SkMatrix& mx, void* ctx) {
          auto* rec = static_cast<Rec*>(ctx);
          if (src != nullptr) {
            SkMatrix total = mx;
            total.postTranslate(rec->origin.fX + rec->pos->fX,
                                rec->origin.fY + rec->pos->fY);
            rec->builder->addPath(*src, total);
          }
          rec->pos += 1;
        },
        &rec);
  });
  return new skwasm::PathObject(builder.detach());
}

/*
 * The runs of the paragraph, as extendedVisit() gives them. A count of
 * entries, then for each: the line number and 0 at the end of a line, or
 * the line number, 1, the glyph count, origin x and y, advance width and
 * height, flags, then for each glyph: its identifier, position x and y,
 * bounds (left, top, right, bottom) and where it starts in the UTF-8 text.
 * The font of each run is in sk_rn_paragraph_visit_fonts(), in order: the
 * caller takes them over (sk_font_delete). Valid until the next call.
 */
EMSCRIPTEN_KEEPALIVE const float* sk_rn_paragraph_visit(
    skwasm::ParagraphObject* object) {
  using namespace skia::textlayout;
  std::vector<float>& list = rnparagraph::gList;
  list.clear();
  list.push_back(0);
  rnparagraph::gFonts.clear();
  int entries = 0;
  object->paragraph->extendedVisit(
      [&list, &entries](int lineNumber,
                        const Paragraph::ExtendedVisitorInfo* info) {
        entries++;
        list.push_back(static_cast<float>(lineNumber));
        if (info == nullptr) {
          list.push_back(0);
          return;
        }
        list.push_back(1);
        rnparagraph::gFonts.push_back(new SkFont(info->font));
        list.push_back(static_cast<float>(info->count));
        list.push_back(info->origin.x());
        list.push_back(info->origin.y());
        list.push_back(info->advance.width());
        list.push_back(info->advance.height());
        list.push_back(static_cast<float>(info->flags));
        for (int i = 0; i < info->count; i++) {
          list.push_back(static_cast<float>(info->glyphs[i]));
          list.push_back(info->positions[i].x());
          list.push_back(info->positions[i].y());
          list.push_back(info->bounds[i].left());
          list.push_back(info->bounds[i].top());
          list.push_back(info->bounds[i].right());
          list.push_back(info->bounds[i].bottom());
          list.push_back(static_cast<float>(info->utf8Starts[i]));
        }
      });
  list[0] = static_cast<float>(entries);
  return list.data();
}

EMSCRIPTEN_KEEPALIVE SkFont* const* sk_rn_paragraph_visit_fonts() {
  return rnparagraph::gFonts.data();
}

}  // extern "C"
