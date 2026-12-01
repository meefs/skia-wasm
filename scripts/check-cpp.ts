/**
 * Compiles C++ files of src/cpp for errors only, with the flags of the
 * module: a quick check of one file, without linking the whole module.
 *
 *   yarn check-cpp src/cpp/path.cpp
 */
import { execFileSync } from "child_process";
import path from "path";

import { compileFlags, run } from "./emcc";
import { findEmscripten } from "./emscripten";
import { prepareSkia } from "./skia";

run(async () => {
  const files = process.argv.slice(2);
  if (files.length === 0) {
    throw new Error("Usage: yarn check-cpp <file.cpp>...");
  }
  const { metadata } = await prepareSkia();
  const emscripten = findEmscripten(metadata.emscripten);
  const flags = await compileFlags();
  for (const file of files) {
    execFileSync(
      path.join(emscripten, "em++"),
      [path.resolve(file), ...flags, "-fsyntax-only"],
      { stdio: "inherit" }
    );
    console.log(`✅ ${file}`);
  }
});
