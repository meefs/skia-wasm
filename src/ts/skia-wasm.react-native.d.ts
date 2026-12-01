/**
 * The types of skia-wasm.react-native.js: skia-wasm.js without import.meta,
 * for React Native's bundler (see load.react-native.ts). The build copies
 * this file next to it in dist/lib.
 */
import type { ModuleOptions, WasmModule } from "./module";

declare const factory: (options?: ModuleOptions) => Promise<WasmModule>;

// Emscripten exports the factory as the default of its ES module.
// eslint-disable-next-line import/no-default-export
export default factory;
