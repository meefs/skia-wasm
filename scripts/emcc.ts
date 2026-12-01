/**
 * Links C++ sources with the Skia archives into an ES module and its .wasm,
 * with the Emscripten release, flags and defines the archives were built with,
 * and bundles the TypeScript that goes with it.
 */
import { execFileSync } from "child_process";
import fs from "fs";
import path from "path";

import { build } from "esbuild";

import { findEmscripten } from "./emscripten";
import { PackageRoot, prepareSkia } from "./skia";

export const Dist = path.join(PackageRoot, "dist");

export interface LinkOptions {
  /** Output directory, under dist. */
  directory: string;
  /** Base name of the .js and .wasm files. */
  name: string;
  sources: string[];
  /** Assertions and a lower optimization level, to chase a bad pointer. */
  debug?: boolean;
}

/**
 * What a source file of src/cpp is compiled with: the flags and defines of the
 * archives, the include paths, and the WebGPU headers of the emdawnwebgpu
 * port (which also brings the JS half of WebGPU when linking).
 */
export const compileFlags = async (debug = false) => {
  const { root, metadata } = await prepareSkia();
  return [
    // What the archives were compiled with: see metadata.json. Exceptions
    // are on in our own code: React Native Skia's recorder reports invalid
    // props with them, and sk_recorder_* catch them.
    ...metadata.cflags.filter((flag) => flag !== "-fno-exceptions"),
    "-fwasm-exceptions",
    // emscripten::val without RTTI.
    "-DEMSCRIPTEN_HAS_UNBOUND_TYPE_NAMES=0",
    ...metadata.defines.map((define) => `-D${define}`),
    ...(debug ? ["-O1", "-g2"] : ["-O3"]),
    `-I${path.join(root, "skia")}`,
    `-I${path.join(PackageRoot, "src", "cpp")}`,
    // React Native Skia's recorder (sync-rnskia.ts) and what it includes.
    `-I${path.join(PackageRoot, "src", "cpp", "rnskia")}`,
    `-I${path.join(PackageRoot, "src", "cpp", "rnskia-web")}`,
    `--use-port=${path.join(root, "emdawnwebgpu", "emdawnwebgpu.port.py")}`,
  ];
};

export const link = async (options: LinkOptions) => {
  const { root, source, metadata } = await prepareSkia();
  const emscripten = findEmscripten(metadata.emscripten);
  console.log(
    `Skia wasm archives (${source}): ${root}\nEmscripten ${metadata.emscripten}: ${emscripten}`
  );
  const directory = path.join(Dist, options.directory);
  fs.mkdirSync(directory, { recursive: true });

  // One translation unit: the Skia headers are parsed once.
  const unity = path.join(directory, `${options.name}.unity.cpp`);
  fs.writeFileSync(
    unity,
    options.sources.map((file) => `#include "${file}"\n`).join("")
  );

  const output = path.join(directory, `${options.name}.js`);
  const args = [
    unity,
    ...(await compileFlags(options.debug)),
    ...metadata.libraries.map((library) => path.join(root, "lib", library)),
    // emscripten::val, which the recorder reads props with.
    "-lembind",
    "-sMODULARIZE",
    "-sEXPORT_ES6",
    // Pages and workers: a worker draws to an OffscreenCanvas.
    "-sENVIRONMENT=web,worker",
    "-sALLOW_MEMORY_GROWTH",
    `-sASSERTIONS=${options.debug ? 1 : 0}`,
    // WebGPU.importJsDevice and importJsTexture hand over the page's objects;
    // the views are how the page writes into wasm memory.
    // Emval hands JS values to the recorder.
    "-sEXPORTED_RUNTIME_METHODS=WebGPU,Emval,HEAPU8,HEAPU32,HEAPF32,HEAPF64",
    "-sEXPORTED_FUNCTIONS=_malloc,_free",
    "-o",
    output,
  ];
  execFileSync(path.join(emscripten, "em++"), args, { stdio: "inherit" });
  fs.rmSync(unity);
  withoutImportMeta(output, options.name);
  for (const file of [`${options.name}.js`, `${options.name}.wasm`]) {
    report(path.join(directory, file));
  }
  return output;
};

/**
 * Writes <name>.react-native.js, the module without import.meta: Metro, the
 * bundler of React Native, cannot parse it, and Emscripten no longer has a
 * setting for that (USE_ES6_IMPORT_META=0). Emscripten reads it in two
 * places: the URL of the script, and the default URL of the .wasm. Without
 * it, the .wasm is looked for next to the page, unless the module is given
 * locateFile or wasmBinary. skia-wasm.js itself is left as it is.
 */
const withoutImportMeta = (file: string, name: string) => {
  const replacements: [string, string][] = [
    [
      "var _scriptName = import.meta.url;",
      'var _scriptName = typeof document != "undefined" && document.currentScript ? document.currentScript.src : undefined;',
    ],
    [
      `return new URL("${name}.wasm",import.meta.url).href`,
      `return locateFile("${name}.wasm")`,
    ],
  ];
  let source = fs.readFileSync(file, "utf8");
  for (const [from, to] of replacements) {
    if (!source.includes(from)) {
      throw new Error(`${path.basename(file)} no longer has: ${from}`);
    }
    source = source.replace(from, to);
  }
  if (source.includes("import.meta")) {
    throw new Error(`${path.basename(file)} still reads import.meta.`);
  }
  const output = path.join(path.dirname(file), `${name}.react-native.js`);
  fs.writeFileSync(output, source);
  report(output);
};

/**
 * Bundles a TypeScript entry point into one ES module for the browser. The
 * source map is inside the file, or next to it for a file that is published.
 */
export const bundle = async (
  entry: string,
  output: string,
  {
    published = false,
    reactNative = false,
  }: {
    published?: boolean;
    // The build for React Native's bundler: src/ts/load.react-native.ts in
    // place of load.ts, next to skia-wasm.react-native.js.
    reactNative?: boolean;
  } = {}
) => {
  await build({
    entryPoints: [entry],
    outfile: output,
    bundle: true,
    format: "esm",
    target: "es2022",
    sourcemap: published ? "linked" : "inline",
    external: ["./skia-wasm.react-native.js"],
    plugins: reactNative
      ? [
          {
            name: "react-native",
            setup(builder) {
              builder.onResolve({ filter: /^\.\/load$/ }, (args) => ({
                path: path.join(args.resolveDir, "load.react-native.ts"),
              }));
            },
          },
        ]
      : [],
    logLevel: "warning",
  });
  report(output);
};

const report = (file: string) => {
  const { size } = fs.statSync(file);
  console.log(
    `✅ ${path.relative(PackageRoot, file)} ${(size / (1 << 20)).toFixed(2)} MB`
  );
};

export const sourcesIn = (directory: string) =>
  fs
    .readdirSync(directory)
    .filter((file) => file.endsWith(".cpp"))
    .sort()
    .map((file) => path.join(directory, file));

export const run = (main: () => Promise<void>) => {
  main().catch((error: Error) => {
    console.error(`❌ ${error.message}`);
    process.exitCode = 1;
  });
};
