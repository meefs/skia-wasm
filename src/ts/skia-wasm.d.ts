/**
 * The types of skia-wasm.js, the JavaScript that Emscripten makes from
 * src/cpp. It is not written in TypeScript, so its declarations are written
 * here by hand: the build copies this file next to it in dist/lib.
 */
import type { ModuleOptions, WasmModule } from "./module";

/**
 * Makes the Emscripten module. `Skia.init()` calls it by itself. Call it
 * yourself to give the module options, and hand the result over:
 *
 * ```ts
 * import factory from "skia-wasm/skia-wasm.js";
 *
 * const sk = await Skia.init({
 *   device,
 *   module: () => factory({ wasmBinary }),
 * });
 * ```
 */
declare const factory: (options?: ModuleOptions) => Promise<WasmModule>;

// Emscripten exports the factory as the default of its ES module.
// eslint-disable-next-line import/no-default-export
export default factory;
