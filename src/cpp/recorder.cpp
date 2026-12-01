/*
 * React Native Skia's scene recorder (src/cpp/rnskia), for its web renderer.
 * The scene graph visitor records the props of each node; the recording
 * replays on a canvas, with the values of the shared values that animate it
 * read in between frames (sk_recorder_apply_updates).
 *
 * Props arrive as JS values (an EM_VAL handle made by Emval.toHandle()),
 * which the recorder reads through the JSI facade of src/cpp/rnskia-web. A
 * call that fails returns 0 and leaves its error in sk_last_error().
 */
#include <exception>
#include <memory>
#include <string>

#include <emscripten/emscripten.h>
#include <emscripten/val.h>

#include "rnskia-web/RNWebObjects.h"
#include "rnskia/api/recorder/RNRecorder.h"

using emscripten::EM_VAL;

namespace {

using emscripten::val;
using emscripten::EM_VAL;
using RNSkia::Recorder;
namespace jsi = facebook::jsi;

jsi::Runtime gRuntime;

// What sk_recorder_draw records: commands that read one props object.
enum class Draw {
  kCircle,
  kRect,
  kLine,
  kTextPath,
  kText,
  kPath,
  kImage,
  kPoints,
  kRRect,
  kOval,
  kPatch,
  kVertices,
  kDiffRect,
  kTextBlob,
  kGlyphs,
  kPicture,
  kImageSVG,
  kParagraph,
  kAtlas,
  kSkottie,
  kBlurMaskFilter,
  kSaveCTM,
};

// What sk_recorder_command records: commands without props.
enum class Command {
  kMaterializePaint,
  kRestorePaint,
  kDrawPaint,
  kRestoreGroup,
  kRestorePaintDeclaration,
  kComposePathEffect,
  kComposeImageFilter,
  kComposeColorFilter,
  kRestoreCTM,
  kSaveLayer,
  kSaveBackdropFilter,
};

// What sk_recorder_push records, for a node type.
enum class Push { kShader, kPathEffect, kColorFilter, kImageFilter };

template <typename F>
int guarded(F&& f) {
  try {
    f();
    return 1;
  } catch (const std::exception& error) {
    skwasm::setError(error.what());
    return 0;
  }
}

jsi::Object objectOf(EM_VAL handle) {
  return jsi::Object(val::take_ownership(handle));
}

}  // namespace



extern "C" {

EMSCRIPTEN_KEEPALIVE Recorder* sk_recorder_new() { return new Recorder(); }

EMSCRIPTEN_KEEPALIVE void sk_recorder_delete(Recorder* recorder) {
  delete recorder;
}

EMSCRIPTEN_KEEPALIVE double sk_recorder_id(Recorder* recorder) {
  return recorder->id;
}

EMSCRIPTEN_KEEPALIVE int sk_recorder_draw(Recorder* recorder,
                                          int draw,
                                          EM_VAL props) {
  auto object = objectOf(props);
  return guarded([&] {
    auto& rt = gRuntime;
    switch (static_cast<Draw>(draw)) {
      case Draw::kCircle:
        return recorder->drawCircle(rt, object);
      case Draw::kRect:
        return recorder->drawRect(rt, object);
      case Draw::kLine:
        return recorder->drawLine(rt, object);
      case Draw::kTextPath:
        return recorder->drawTextPath(rt, object);
      case Draw::kText:
        return recorder->drawText(rt, object);
      case Draw::kPath:
        return recorder->drawPath(rt, object);
      case Draw::kImage:
        return recorder->drawImage(rt, object);
      case Draw::kPoints:
        return recorder->drawPoints(rt, object);
      case Draw::kRRect:
        return recorder->drawRRect(rt, object);
      case Draw::kOval:
        return recorder->drawOval(rt, object);
      case Draw::kPatch:
        return recorder->drawPatch(rt, object);
      case Draw::kVertices:
        return recorder->drawVertices(rt, object);
      case Draw::kDiffRect:
        return recorder->drawDiffRect(rt, object);
      case Draw::kTextBlob:
        return recorder->drawTextBlob(rt, object);
      case Draw::kGlyphs:
        return recorder->drawGlyphs(rt, object);
      case Draw::kPicture:
        return recorder->drawPicture(rt, object);
      case Draw::kImageSVG:
        return recorder->drawImageSVG(rt, object);
      case Draw::kParagraph:
        return recorder->drawParagraph(rt, object);
      case Draw::kAtlas:
        return recorder->drawAtlas(rt, object);
      case Draw::kSkottie:
        return recorder->drawSkottie(rt, object);
      case Draw::kBlurMaskFilter:
        return recorder->pushBlurMaskFilter(rt, object);
      case Draw::kSaveCTM:
        return recorder->saveCTM(rt, object);
    }
    throw std::runtime_error("Unknown draw command " + std::to_string(draw));
  });
}

EMSCRIPTEN_KEEPALIVE int sk_recorder_command(Recorder* recorder, int op) {
  return guarded([&] {
    switch (static_cast<Command>(op)) {
      case Command::kMaterializePaint:
        return recorder->materializePaint();
      case Command::kRestorePaint:
        return recorder->restorePaint();
      case Command::kDrawPaint:
        return recorder->drawPaint();
      case Command::kRestoreGroup:
        return recorder->restoreGroup();
      case Command::kRestorePaintDeclaration:
        return recorder->restorePaintDeclaration();
      case Command::kComposePathEffect:
        return recorder->composePathEffect();
      case Command::kComposeImageFilter:
        return recorder->composeImageFilter();
      case Command::kComposeColorFilter:
        return recorder->composeColorFilter();
      case Command::kRestoreCTM:
        return recorder->restoreCTM();
      case Command::kSaveLayer:
        return recorder->saveLayer();
      case Command::kSaveBackdropFilter:
        return recorder->saveBackdropFilter();
    }
    throw std::runtime_error("Unknown command " + std::to_string(op));
  });
}

// `nodeType` is a NUL-terminated string in wasm memory.
EMSCRIPTEN_KEEPALIVE int sk_recorder_push(Recorder* recorder,
                                          int push,
                                          const char* nodeType,
                                          EM_VAL props,
                                          int children) {
  auto object = objectOf(props);
  const std::string type(nodeType);
  return guarded([&] {
    auto& rt = gRuntime;
    switch (static_cast<Push>(push)) {
      case Push::kShader:
        return recorder->pushShader(rt, type, object, children);
      case Push::kPathEffect:
        return recorder->pushPathEffect(rt, type, object);
      case Push::kColorFilter:
        return recorder->pushColorFilter(rt, type, object);
      case Push::kImageFilter:
        return recorder->pushImageFilter(rt, type, object);
    }
    throw std::runtime_error("Unknown push " + std::to_string(push));
  });
}

EMSCRIPTEN_KEEPALIVE int sk_recorder_save_paint(Recorder* recorder,
                                                EM_VAL props,
                                                int standalone) {
  auto object = objectOf(props);
  return guarded(
      [&] { recorder->savePaint(gRuntime, object, standalone != 0); });
}

// `props` is 0 for a group without props.
EMSCRIPTEN_KEEPALIVE int sk_recorder_save_group(Recorder* recorder,
                                                EM_VAL props) {
  if (props == nullptr) {
    return guarded([&] { recorder->saveGroup(gRuntime, nullptr); });
  }
  jsi::Value value(val::take_ownership(props));
  return guarded([&] { recorder->saveGroup(gRuntime, &value); });
}

EMSCRIPTEN_KEEPALIVE int sk_recorder_draw_box(Recorder* recorder,
                                              EM_VAL props,
                                              EM_VAL shadows) {
  auto object = objectOf(props);
  jsi::Array array(val::take_ownership(shadows));
  return guarded([&] { recorder->drawBox(gRuntime, object, array); });
}

/**
 * Pushes the shared values the recording reads onto the array `out`, in the
 * order sk_recorder_apply_updates() expects their values, and lets go of
 * them (as JsiRecorder.getSharedValues()).
 */
EMSCRIPTEN_KEEPALIVE int sk_recorder_take_shared_values(Recorder* recorder,
                                                        EM_VAL out) {
  auto array = val::take_ownership(out);
  return guarded([&] {
    auto values = recorder->variables.takeSharedValues(gRuntime);
    const auto count = values.size(gRuntime);
    for (size_t i = 0; i < count; i++) {
      array.call<void>("push", values.getValueAtIndex(gRuntime, i).raw());
    }
  });
}

/**
 * Reads the shared values `values` (in the order of
 * sk_recorder_take_shared_values) into the recording. Returns 0 when one of
 * them is invalid for its prop: the others are read all the same.
 */
EMSCRIPTEN_KEEPALIVE int sk_recorder_apply_updates(Recorder* recorder,
                                                   EM_VAL values) {
  jsi::Array array(val::take_ownership(values));
  return guarded([&] {
    if (auto error = recorder->readUpdates(gRuntime, array)) {
      throw std::runtime_error(*error);
    }
  });
}

/**
 * Reads the shared values that the recording still holds, for a recording
 * that nobody updates (as JsiRecorder.makePicture()).
 */
EMSCRIPTEN_KEEPALIVE int sk_recorder_read_shared_values(Recorder* recorder) {
  return guarded([&] {
    if (auto error = recorder->readSharedValues(gRuntime)) {
      throw std::runtime_error(*error);
    }
  });
}

EMSCRIPTEN_KEEPALIVE int sk_recorder_is_ready(Recorder* recorder) {
  return recorder->isReady() ? 1 : 0;
}

/** Plays the recording on `canvas`, with the values of the last read. */
EMSCRIPTEN_KEEPALIVE int sk_recorder_play(Recorder* recorder,
                                          SkCanvas* canvas) {
  return guarded([&] {
    RNSkia::DrawingCtx ctx(canvas);
    recorder->play(&ctx);
  });
}

/** The recording played into a picture, or null (see sk_last_error()). */
EMSCRIPTEN_KEEPALIVE SkPicture* sk_recorder_make_picture(Recorder* recorder) {
  SkPicture* picture = nullptr;
  guarded([&] { picture = recorder->makePicture().release(); });
  return picture;
}

}  // extern "C"
