/**
 * Copies React Native Skia's recorder into src/cpp/rnskia, verbatim: the
 * scene recorder of its <Canvas>, which reads the props of the scene graph and
 * the shared values that animate them, and replays the recording. React Native
 * Skia's web renderer draws with it, as its native renderers do.
 *
 *   yarn sync-rnskia ../react-native-skia
 *
 * The headers keep their paths under packages/skia/cpp. What they include of
 * React Native Skia's JSI bindings (jsi/jsi.h, api/JsiSk*.h) is in
 * src/cpp/rnskia-web instead: a facade of JSI over emscripten::val, and the
 * unwrapping of the objects of its web API.
 */
import fs from "fs";
import path from "path";

import { PackageRoot } from "./skia";

export const RNSkiaFiles = [
  "api/CustomBlendModes.h",
  "api/RuntimeEffectUniform.h",
  "api/third_party/CSSColorParser.cpp",
  "api/third_party/CSSColorParser.h",
  "api/recorder/ColorFilters.h",
  "api/recorder/Command.h",
  "api/recorder/Convertor.h",
  "api/recorder/DataTypes.h",
  "api/recorder/DrawingCtx.h",
  "api/recorder/Drawings.h",
  "api/recorder/ImageFilters.h",
  "api/recorder/ImageFit.h",
  "api/recorder/Paint.h",
  "api/recorder/PathEffects.h",
  "api/recorder/PropTypes.h",
  "api/recorder/RNRecorder.h",
  "api/recorder/RNRecording.h",
  "api/recorder/ReplayCache.h",
  "api/recorder/Shaders.h",
  "api/recorder/Values.h",
  "rnskia/RNSkAtlas.h",
];

const Destination = path.join(PackageRoot, "src", "cpp", "rnskia");

if (require.main === module) {
  const [, , checkout] = process.argv;
  if (!checkout) {
    throw new Error("Usage: yarn sync-rnskia <react-native-skia checkout>");
  }
  const source = path.join(path.resolve(checkout), "packages", "skia", "cpp");
  if (!fs.existsSync(source)) {
    throw new Error(`No ${source}.`);
  }
  fs.rmSync(Destination, { recursive: true, force: true });
  for (const file of RNSkiaFiles) {
    const target = path.join(Destination, file);
    fs.mkdirSync(path.dirname(target), { recursive: true });
    fs.copyFileSync(path.join(source, file), target);
  }
  console.log(`✅ ${RNSkiaFiles.length} files in src/cpp/rnskia`);
}
