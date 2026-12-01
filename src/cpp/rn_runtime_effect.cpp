/*
 * Runtime effects of React Native Skia's web API: SkRuntimeEffect* with one
 * reference (sk_unref), which the recorder also reads from a prop. Uniforms
 * are laid out as React Native Skia's native JsiSkRuntimeEffect does.
 */
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include <emscripten/emscripten.h>

#include "include/core/SkData.h"
#include "include/core/SkImageFilter.h"
#include "include/core/SkShader.h"
#include "include/core/SkString.h"
#include "include/effects/SkImageFilters.h"
#include "include/effects/SkRuntimeEffect.h"

#include "immediate.h"
#include "rnskia/api/RuntimeEffectUniform.h"

namespace rnruntimeeffect {

inline const SkRuntimeEffect::Uniform* uniformAt(const SkRuntimeEffect* effect,
                                                 int index) {
  if (index < 0 || static_cast<size_t>(index) >= effect->uniforms().size()) {
    skwasm::setError("invalid uniform index");
    return nullptr;
  }
  return &effect->uniforms()[index];
}

// The uniform block of `effect` from one float per slot: integers are
// converted, as JsiSkRuntimeEffect::castUniforms does.
inline sk_sp<SkData> uniformsOf(const SkRuntimeEffect* effect,
                                const float* values,
                                int count) {
  if (static_cast<size_t>(count) * sizeof(float) != effect->uniformSize()) {
    skwasm::setError(
        "Uniforms size differs from effect's uniform size. Received " +
        std::to_string(count) + " expected " +
        std::to_string(effect->uniformSize() / sizeof(float)));
    return nullptr;
  }
  sk_sp<SkData> uniforms = SkData::MakeUninitialized(effect->uniformSize());
  for (const SkRuntimeEffect::Uniform& u : effect->uniforms()) {
    const RNSkia::RuntimeEffectUniform reu =
        RNSkia::RuntimeEffectUniform::Make(u);
    for (int j = 0; j < reu.columns * reu.rows; ++j) {
      const size_t offset = reu.slot + j;
      const float fValue = values[offset];
      const int iValue = static_cast<int>(fValue);
      const float value = reu.isInteger ? RNSkia::SkBits2Float(iValue) : fValue;
      memcpy(
          SkTAddOffset<void>(uniforms->writable_data(), offset * sizeof(value)),
          &value, sizeof(value));
    }
  }
  return uniforms;
}

// A builder with a uniform block as is (setUniform copies floats).
inline SkRuntimeEffectBuilder builderOf(SkRuntimeEffect* effect,
                                        const void* uniforms) {
  return SkRuntimeEffectBuilder(
      sk_ref_sp(effect), SkData::MakeWithCopy(uniforms, effect->uniformSize()));
}

}  // namespace rnruntimeeffect

extern "C" {

// `kind`: 0 for a shader, 1 for a color filter, 2 for a blender. Null with
// the compiler's errors in sk_last_error().
EMSCRIPTEN_KEEPALIVE SkRuntimeEffect* sk_runtime_effect_make(const char* sksl,
                                                             int kind) {
  SkRuntimeEffect::Result result =
      kind == 1   ? SkRuntimeEffect::MakeForColorFilter(SkString(sksl))
      : kind == 2 ? SkRuntimeEffect::MakeForBlender(SkString(sksl))
                  : SkRuntimeEffect::MakeForShader(SkString(sksl));
  if (!result.effect) {
    skwasm::setError("Error in sksl:\n" +
                     std::string(result.errorText.c_str()));
    return nullptr;
  }
  return result.effect.release();
}

EMSCRIPTEN_KEEPALIVE const char* sk_runtime_effect_source(
    SkRuntimeEffect* effect) {
  return effect->source().c_str();
}

EMSCRIPTEN_KEEPALIVE int sk_runtime_effect_uniform_count(
    SkRuntimeEffect* effect) {
  return static_cast<int>(effect->uniforms().size());
}

// In bytes.
EMSCRIPTEN_KEEPALIVE int sk_runtime_effect_uniform_size(
    SkRuntimeEffect* effect) {
  return static_cast<int>(effect->uniformSize());
}

// Columns, rows, slot and isInteger (0 or 1) in skwasm::gResult, or null.
EMSCRIPTEN_KEEPALIVE const float* sk_runtime_effect_uniform(
    SkRuntimeEffect* effect,
    int index) {
  const SkRuntimeEffect::Uniform* u = rnruntimeeffect::uniformAt(effect, index);
  if (!u) {
    return nullptr;
  }
  const RNSkia::RuntimeEffectUniform reu =
      RNSkia::RuntimeEffectUniform::Make(*u);
  skwasm::gResult[0] = static_cast<float>(reu.columns);
  skwasm::gResult[1] = static_cast<float>(reu.rows);
  skwasm::gResult[2] = static_cast<float>(reu.slot);
  skwasm::gResult[3] = reu.isInteger ? 1.0f : 0.0f;
  return skwasm::gResult;
}

// Valid until the next call that returns text.
EMSCRIPTEN_KEEPALIVE const char* sk_runtime_effect_uniform_name(
    SkRuntimeEffect* effect,
    int index) {
  const SkRuntimeEffect::Uniform* u = rnruntimeeffect::uniformAt(effect, index);
  if (!u) {
    return nullptr;
  }
  skwasm::gText = std::string(u->name);
  return skwasm::gText.c_str();
}

// `values`: one float per slot (getUniformFloatCount). `children` are the
// shaders of its child slots, in order. `matrix` is nine floats, or null.
EMSCRIPTEN_KEEPALIVE SkShader* sk_runtime_effect_make_shader(
    SkRuntimeEffect* effect,
    const float* values,
    int count,
    SkShader* const* children,
    int childCount,
    const float* matrix) {
  sk_sp<SkData> uniforms = rnruntimeeffect::uniformsOf(effect, values, count);
  if (!uniforms) {
    return nullptr;
  }
  std::vector<sk_sp<SkShader>> slots(childCount);
  for (int i = 0; i < childCount; i++) {
    slots[i] = sk_ref_sp(children[i]);
  }
  SkMatrix storage;
  sk_sp<SkShader> shader =
      effect->makeShader(std::move(uniforms), slots.data(), slots.size(),
                         skwasm::matrixOrNull(matrix, &storage));
  if (!shader) {
    skwasm::setError("The runtime effect did not make a shader.");
  }
  return shader.release();
}

// An image filter of the effect with `uniforms`, its uniform block as is
// (uniform_size bytes). `childName` is bound to `input`; an empty name binds
// the only child of the effect.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_runtime_effect_image_filter(
    SkRuntimeEffect* effect,
    const void* uniforms,
    const char* childName,
    SkImageFilter* input) {
  sk_sp<SkImageFilter> filter = SkImageFilters::RuntimeShader(
      rnruntimeeffect::builderOf(effect, uniforms), std::string_view(childName),
      sk_ref_sp(input));
  if (!filter) {
    skwasm::setError("The runtime effect did not make an image filter.");
  }
  return filter.release();
}

// The same with several children: `names` and `inputs` hold `count` each.
EMSCRIPTEN_KEEPALIVE SkImageFilter* sk_runtime_effect_image_filter_children(
    SkRuntimeEffect* effect,
    const void* uniforms,
    float maxSampleRadius,
    const char* const* names,
    SkImageFilter* const* inputs,
    int count) {
  std::vector<std::string_view> childNames(count);
  std::vector<sk_sp<SkImageFilter>> children(count);
  for (int i = 0; i < count; i++) {
    childNames[i] = std::string_view(names[i]);
    children[i] = sk_ref_sp(inputs[i]);
  }
  sk_sp<SkImageFilter> filter = SkImageFilters::RuntimeShader(
      rnruntimeeffect::builderOf(effect, uniforms), maxSampleRadius,
      childNames.data(), children.data(), count);
  if (!filter) {
    skwasm::setError("The runtime effect did not make an image filter.");
  }
  return filter.release();
}

}  // extern "C"
