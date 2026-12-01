import type { ModuleFactory } from "./module";

/**
 * The factory of the module that Skia.init() was given, or the one of
 * skia-wasm.js next to this file. skia-wasm.js finds skia-wasm.wasm next to
 * itself. React Native's bundler loads load.react-native.ts instead (see the
 * "react-native" condition of the exports of package.json).
 */
export const loadModule = async (
  module: string | ModuleFactory | undefined
): Promise<ModuleFactory> => {
  if (typeof module === "function") {
    return module;
  }
  const url = module ?? new URL("./skia-wasm.js", import.meta.url).href;
  return (await import(/* @vite-ignore */ url)).default;
};
