import type { ModuleFactory, ModuleOptions, WasmModule } from "./module";

/**
 * load.ts for Metro, React Native's bundler, which refuses import() of a
 * computed specifier and cannot parse import.meta: the build makes
 * index.react-native.js with it, next to skia-wasm.react-native.js, a copy of
 * skia-wasm.js without import.meta. That module looks for skia-wasm.wasm next
 * to the page, unless it is given locateFile or wasmBinary.
 */
// import() of a URL known at run time, which no bundler sees.
const importAtRunTime = new Function("url", "return import(url)") as (
  url: string
) => Promise<{ default: (options?: ModuleOptions) => Promise<WasmModule> }>;

export const loadModule = async (
  module: string | ModuleFactory | undefined
): Promise<ModuleFactory> => {
  if (typeof module === "function") {
    return module;
  }
  if (typeof module === "string") {
    const { default: make } = await importAtRunTime(module);
    // skia-wasm.wasm next to the module it was given.
    return () =>
      make({ locateFile: (file: string) => new URL(file, module).href });
  }
  return (await import("./skia-wasm.react-native.js")).default;
};
