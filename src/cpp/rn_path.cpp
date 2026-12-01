/*
 * What React Native Skia's web API needs of paths, path builders and contour
 * measures, beyond path.cpp. Rects are four floats (left, top, right,
 * bottom) and rounded rects twelve (the rect, then the x and y radii of the
 * top left, top right, bottom right and bottom left corners).
 */
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkContourMeasure.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPathEffect.h"
#include "include/core/SkPathTypes.h"
#include "include/core/SkPathUtils.h"
#include "include/core/SkRRect.h"
#include "include/core/SkStrokeRec.h"
#include "include/effects/SkDashPathEffect.h"
#include "include/effects/SkTrimPathEffect.h"
#include "include/pathops/SkPathOps.h"
#include "include/utils/SkTextUtils.h"

#include "immediate.h"

namespace rnpath {

inline SkRect rectOf(const float* r) {
  return SkRect::MakeLTRB(r[0], r[1], r[2], r[3]);
}

inline SkRRect rrectOf(const float* r) {
  const SkVector corners[4] = {
      {r[4], r[5]}, {r[6], r[7]}, {r[8], r[9]}, {r[10], r[11]}};
  SkRRect rrect;
  rrect.setRectRadii(rectOf(r), corners);
  return rrect;
}

inline SkPathDirection directionOf(int ccw) {
  return ccw ? SkPathDirection::kCCW : SkPathDirection::kCW;
}

inline const float* point(SkPoint p) {
  skwasm::gResult[0] = p.x();
  skwasm::gResult[1] = p.y();
  return skwasm::gResult;
}

// The commands of the last sk_path_commands() call.
inline std::vector<float> gCommands;

// The number of floats that follow a verb in a command.
inline int argumentsOf(SkPathVerb verb) {
  switch (verb) {
    case SkPathVerb::kMove:
    case SkPathVerb::kLine:
      return 2;
    case SkPathVerb::kQuad:
      return 4;
    case SkPathVerb::kConic:
      return 5;
    case SkPathVerb::kCubic:
      return 6;
    default:
      return 0;
  }
}

// A new path from the result of a path effect on a path, or null.
inline skwasm::PathObject* filtered(const sk_sp<SkPathEffect>& effect,
                                    const SkPath& path) {
  if (!effect) {
    return nullptr;
  }
  SkStrokeRec rec(SkStrokeRec::kHairline_InitStyle);
  SkPathBuilder result;
  if (!effect->filterPath(&result, path, &rec)) {
    return nullptr;
  }
  return new skwasm::PathObject(result.detach());
}

}  // namespace rnpath

using skwasm::PathObject;

extern "C" {

// ---- Queries.

EMSCRIPTEN_KEEPALIVE int sk_path_count_points(PathObject* path) {
  return path->path().countPoints();
}

// x and y in skwasm::gResult; (0, 0) out of range.
EMSCRIPTEN_KEEPALIVE const float* sk_path_point(PathObject* path, int index) {
  return rnpath::point(path->path().getPoint(index));
}

// x and y in skwasm::gResult; (0, 0) for an empty path.
EMSCRIPTEN_KEEPALIVE const float* sk_path_last_point(PathObject* path) {
  return rnpath::point(
      path->path().getLastPt().value_or(SkPoint::Make(0, 0)));
}

EMSCRIPTEN_KEEPALIVE int sk_path_fill_type(PathObject* path) {
  return static_cast<int>(path->path().getFillType());
}

EMSCRIPTEN_KEEPALIVE int sk_path_is_volatile(PathObject* path) {
  return path->path().isVolatile() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int sk_path_equals(PathObject* one, PathObject* two) {
  return one->path() == two->path() ? 1 : 0;
}

EMSCRIPTEN_KEEPALIVE int sk_path_is_interpolatable(PathObject* one,
                                                   PathObject* two) {
  return one->path().isInterpolatable(two->path()) ? 1 : 0;
}

// `one` weighted by `weight` plus `two` weighted by 1 - weight, as
// SkPath::interpolate. Null unless the two paths have the same verbs.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_weighted(PathObject* one,
                                                  PathObject* two,
                                                  float weight) {
  SkPath result;
  if (!one->path().interpolate(two->path(), weight, &result)) {
    return nullptr;
  }
  return new PathObject(result);
}

// The verbs and points as commands: each verb (a PathVerb) is followed by
// its numbers (move and line: x, y; quad: x1, y1, x2, y2; conic: the same
// then the weight; cubic: three points; close: none). Returns how many
// floats there are, read with sk_path_commands_data().
EMSCRIPTEN_KEEPALIVE int sk_path_commands(PathObject* path) {
  const SkPath& p = path->path();
  rnpath::gCommands.clear();
  SkSpan<const SkPoint> points = p.points();
  SkSpan<const float> weights = p.conicWeights();
  size_t pointIndex = 0;
  size_t weightIndex = 0;
  for (SkPathVerb verb : p.verbs()) {
    rnpath::gCommands.push_back(static_cast<float>(verb));
    int count = 0;
    switch (verb) {
      case SkPathVerb::kMove:
        count = 1;
        break;
      case SkPathVerb::kLine:
        count = 1;
        break;
      case SkPathVerb::kQuad:
      case SkPathVerb::kConic:
        count = 2;
        break;
      case SkPathVerb::kCubic:
        count = 3;
        break;
      default:
        break;
    }
    for (int i = 0; i < count && pointIndex < points.size(); i++) {
      rnpath::gCommands.push_back(points[pointIndex].x());
      rnpath::gCommands.push_back(points[pointIndex].y());
      pointIndex++;
    }
    if (verb == SkPathVerb::kConic) {
      rnpath::gCommands.push_back(
          weightIndex < weights.size() ? weights[weightIndex++] : 1.0f);
    }
  }
  return static_cast<int>(rnpath::gCommands.size());
}

EMSCRIPTEN_KEEPALIVE const float* sk_path_commands_data() {
  return rnpath::gCommands.data();
}

// ---- New paths.

// From commands as sk_path_commands() writes them. Null if one is invalid.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_from_commands(const float* commands,
                                                       int count) {
  SkPathBuilder builder;
  int i = 0;
  while (i < count) {
    const int verb = static_cast<int>(commands[i]);
    if (verb < 0 || verb > static_cast<int>(SkPathVerb::kClose)) {
      skwasm::setError("Found an unknown command.");
      return nullptr;
    }
    const SkPathVerb pathVerb = static_cast<SkPathVerb>(verb);
    const int arguments = rnpath::argumentsOf(pathVerb);
    if (i + 1 + arguments > count) {
      skwasm::setError("Invalid command found.");
      return nullptr;
    }
    const float* a = commands + i + 1;
    switch (pathVerb) {
      case SkPathVerb::kMove:
        builder.moveTo(a[0], a[1]);
        break;
      case SkPathVerb::kLine:
        builder.lineTo(a[0], a[1]);
        break;
      case SkPathVerb::kQuad:
        builder.quadTo(a[0], a[1], a[2], a[3]);
        break;
      case SkPathVerb::kConic:
        builder.conicTo(a[0], a[1], a[2], a[3], a[4]);
        break;
      case SkPathVerb::kCubic:
        builder.cubicTo(a[0], a[1], a[2], a[3], a[4], a[5]);
        break;
      case SkPathVerb::kClose:
        builder.close();
        break;
    }
    i += 1 + arguments;
  }
  return new PathObject(builder.detach());
}

// The outlines of UTF-8 text, its baseline starting at (x, y).
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_from_text(const char* text,
                                                   float x,
                                                   float y,
                                                   const SkFont* font) {
  SkPath path;
  SkTextUtils::GetPath(text, strlen(text), SkTextEncoding::kUTF8, x, y, *font,
                       &path);
  return new PathObject(path);
}

// The outline of a stroke of the path. Null for a hairline (width 0).
// `precision` scales the tolerance of the curves, as a scaled canvas would.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_stroke_rn(PathObject* path,
                                                   float width,
                                                   int cap,
                                                   int join,
                                                   float miter,
                                                   float precision) {
  SkPaint paint;
  paint.setStyle(SkPaint::kStroke_Style);
  paint.setStrokeWidth(width);
  paint.setStrokeCap(static_cast<SkPaint::Cap>(cap));
  paint.setStrokeJoin(static_cast<SkPaint::Join>(join));
  paint.setStrokeMiter(miter);
  SkPathBuilder result;
  if (!skpathutils::FillPathWithPaint(path->path(), paint, &result, nullptr,
                                      SkMatrix::Scale(precision, precision))) {
    return nullptr;
  }
  return new PathObject(result.detach());
}

// The part of the whole path between two fractions of its length (or the
// rest, `complement`), as SkTrimPathEffect makes it. Fractions in [0, 1].
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_trim_rn(PathObject* path,
                                                 float start,
                                                 float stop,
                                                 int complement) {
  return rnpath::filtered(
      SkTrimPathEffect::Make(start, stop,
                             complement ? SkTrimPathEffect::Mode::kInverted
                                        : SkTrimPathEffect::Mode::kNormal),
      path->path());
}

// Dashes of `on` then gaps of `off`, from `phase`.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_dash(PathObject* path,
                                              float on,
                                              float off,
                                              float phase) {
  const float intervals[] = {on, off};
  return rnpath::filtered(SkDashPathEffect::Make(SkSpan(intervals, 2), phase),
                          path->path());
}

// The same area, filled with the winding rule.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_as_winding(PathObject* path) {
  std::optional<SkPath> result = AsWinding(path->path());
  return result ? new PathObject(*result) : nullptr;
}

// What the builder holds as a new path; the builder is then empty.
EMSCRIPTEN_KEEPALIVE PathObject* sk_path_detach(PathObject* path) {
  return new PathObject(path->edit().detach());
}

// ---- Edits.

EMSCRIPTEN_KEEPALIVE void sk_path_r_move_to(PathObject* path,
                                            float dx,
                                            float dy) {
  path->edit().rMoveTo(dx, dy);
}

EMSCRIPTEN_KEEPALIVE void sk_path_r_line_to(PathObject* path,
                                            float dx,
                                            float dy) {
  path->edit().rLineTo(dx, dy);
}

EMSCRIPTEN_KEEPALIVE void sk_path_r_quad_to(PathObject* path,
                                            float dx1,
                                            float dy1,
                                            float dx2,
                                            float dy2) {
  path->edit().rQuadTo(dx1, dy1, dx2, dy2);
}

EMSCRIPTEN_KEEPALIVE void sk_path_r_conic_to(PathObject* path,
                                             float dx1,
                                             float dy1,
                                             float dx2,
                                             float dy2,
                                             float weight) {
  path->edit().rConicTo(dx1, dy1, dx2, dy2, weight);
}

EMSCRIPTEN_KEEPALIVE void sk_path_r_cubic_to(PathObject* path,
                                             float dx1,
                                             float dy1,
                                             float dx2,
                                             float dy2,
                                             float dx3,
                                             float dy3) {
  path->edit().rCubicTo(dx1, dy1, dx2, dy2, dx3, dy3);
}

// An arc of the oval in `rect`, angles in degrees.
EMSCRIPTEN_KEEPALIVE void sk_path_arc_to_oval(PathObject* path,
                                              const float* rect,
                                              float start,
                                              float sweep,
                                              int forceMoveTo) {
  path->edit().arcTo(rnpath::rectOf(rect), start, sweep, forceMoveTo != 0);
}

// The arc of SVG: radii, rotation in degrees, then the end point (relative
// to the last point for sk_path_r_arc_to).
EMSCRIPTEN_KEEPALIVE void sk_path_arc_to_rotated(PathObject* path,
                                                 float rx,
                                                 float ry,
                                                 float rotation,
                                                 int small,
                                                 int ccw,
                                                 float x,
                                                 float y) {
  path->edit().arcTo({rx, ry}, rotation,
                     small ? SkPathBuilder::kSmall_ArcSize
                           : SkPathBuilder::kLarge_ArcSize,
                     rnpath::directionOf(ccw), {x, y});
}

EMSCRIPTEN_KEEPALIVE void sk_path_r_arc_to(PathObject* path,
                                           float rx,
                                           float ry,
                                           float rotation,
                                           int small,
                                           int ccw,
                                           float dx,
                                           float dy) {
  path->edit().rArcTo({rx, ry}, rotation,
                      small ? SkPathBuilder::kSmall_ArcSize
                            : SkPathBuilder::kLarge_ArcSize,
                      rnpath::directionOf(ccw), {dx, dy});
}

EMSCRIPTEN_KEEPALIVE void sk_path_add_rect_rn(PathObject* path,
                                              const float* rect,
                                              int ccw) {
  path->edit().addRect(rnpath::rectOf(rect), rnpath::directionOf(ccw));
}

EMSCRIPTEN_KEEPALIVE void sk_path_add_oval_rn(PathObject* path,
                                              const float* rect,
                                              int ccw,
                                              int startIndex) {
  path->edit().addOval(rnpath::rectOf(rect), rnpath::directionOf(ccw),
                       static_cast<unsigned>(startIndex));
}

EMSCRIPTEN_KEEPALIVE void sk_path_add_rrect_rn(PathObject* path,
                                               const float* rrect,
                                               int ccw) {
  path->edit().addRRect(rnpath::rrectOf(rrect), rnpath::directionOf(ccw));
}

EMSCRIPTEN_KEEPALIVE void sk_path_add_circle_rn(PathObject* path,
                                                float x,
                                                float y,
                                                float radius,
                                                int ccw) {
  path->edit().addCircle(x, y, radius, rnpath::directionOf(ccw));
}

// Angles in degrees.
EMSCRIPTEN_KEEPALIVE void sk_path_add_arc_rn(PathObject* path,
                                             const float* rect,
                                             float start,
                                             float sweep) {
  path->edit().addArc(rnpath::rectOf(rect), start, sweep);
}

// `matrix` is nine floats or null. `extend`: the first contour of `other`
// continues the last one of `path` instead of starting a new one.
EMSCRIPTEN_KEEPALIVE void sk_path_add_path_rn(PathObject* path,
                                              PathObject* other,
                                              const float* matrix,
                                              int extend) {
  // A copy: `other` may be `path`.
  const SkPath source = other->path();
  const SkPath::AddPathMode mode =
      extend ? SkPath::kExtend_AddPathMode : SkPath::kAppend_AddPathMode;
  path->edit().addPath(source, matrix ? skwasm::matrixOf(matrix) : SkMatrix::I(),
                       mode);
}

EMSCRIPTEN_KEEPALIVE void sk_path_set_is_volatile(PathObject* path,
                                                  int isVolatile) {
  path->edit().setIsVolatile(isVolatile != 0);
}

// As SkPath::makeTransform, which also maps the curves of a perspective.
EMSCRIPTEN_KEEPALIVE void sk_path_transform_rn(PathObject* path,
                                               const float* matrix) {
  const SkPath transformed = path->path().makeTransform(skwasm::matrixOf(matrix));
  path->edit() = SkPathBuilder(transformed);
}

// ---- Contour measures. An iterator is owned (sk_contour_measure_iter_
// delete); a measure is one reference (sk_unref).

EMSCRIPTEN_KEEPALIVE SkContourMeasureIter* sk_contour_measure_iter_new(
    PathObject* path,
    int forceClosed,
    float resScale) {
  return new SkContourMeasureIter(path->path(), forceClosed != 0, resScale);
}

EMSCRIPTEN_KEEPALIVE void sk_contour_measure_iter_delete(
    SkContourMeasureIter* iterator) {
  delete iterator;
}

// The next contour, or null after the last one.
EMSCRIPTEN_KEEPALIVE SkContourMeasure* sk_contour_measure_iter_next(
    SkContourMeasureIter* iterator) {
  return iterator->next().release();
}

EMSCRIPTEN_KEEPALIVE float sk_contour_measure_length(
    const SkContourMeasure* measure) {
  return measure->length();
}

EMSCRIPTEN_KEEPALIVE int sk_contour_measure_is_closed(
    const SkContourMeasure* measure) {
  return measure->isClosed() ? 1 : 0;
}

// The position and the unit tangent at a distance: x, y, tx, ty in
// skwasm::gResult. Null if it fails.
EMSCRIPTEN_KEEPALIVE const float* sk_contour_measure_pos_tan(
    const SkContourMeasure* measure,
    float distance) {
  SkPoint position;
  SkVector tangent;
  if (!measure->getPosTan(distance, &position, &tangent)) {
    skwasm::setError("getPosTan() failed");
    return nullptr;
  }
  skwasm::gResult[0] = position.x();
  skwasm::gResult[1] = position.y();
  skwasm::gResult[2] = tangent.x();
  skwasm::gResult[3] = tangent.y();
  return skwasm::gResult;
}

// The part between two distances, as a new path. Null if it fails.
EMSCRIPTEN_KEEPALIVE PathObject* sk_contour_measure_segment(
    const SkContourMeasure* measure,
    float start,
    float stop,
    int startWithMoveTo) {
  SkPathBuilder builder;
  if (!measure->getSegment(start, stop, &builder, startWithMoveTo != 0)) {
    skwasm::setError("getSegment() failed");
    return nullptr;
  }
  return new PathObject(builder.detach());
}

}  // extern "C"
