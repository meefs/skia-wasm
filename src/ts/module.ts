/// <reference types="@webgpu/types" preserve="true" />
import type { Exports } from "./exports";

/**
 * The Emscripten module built from src/cpp: its C exports, the views on wasm
 * memory and the WebGPU glue that hands over the page's objects.
 */
export interface WasmModule extends Exports {
  // Replaced by new arrays when wasm memory grows.
  HEAPU8: Uint8Array;
  HEAPU32: Uint32Array;
  HEAPF32: Float32Array;
  HEAPF64: Float64Array;
  WebGPU: {
    importJsDevice(device: GPUDevice): number;
    importJsTexture(texture: GPUTexture): number;
  };
  /**
   * Hands a JS value to wasm: a handle that an EM_VAL parameter takes over.
   * React Native Skia's recorder reads its props this way (recorder.cpp).
   */
  Emval: {
    toHandle(value: unknown): number;
  };
  _malloc(bytes: number): number;
  _free(pointer: number): void;
}

export type ModuleFactory<M extends WasmModule = WasmModule> = () => Promise<M>;

/**
 * What skia-wasm.js can be given when it makes the module. See
 * skia-wasm.d.ts, the types of that file.
 */
export interface ModuleOptions {
  /**
   * The bytes of skia-wasm.wasm, for where the module cannot fetch them:
   * Node, or a bundle that carries them.
   */
  wasmBinary?: ArrayBuffer | ArrayBufferView;
  /**
   * Where a file of the module is, given its name ("skia-wasm.wasm") and
   * the folder that skia-wasm.js was loaded from.
   */
  locateFile?: (file: string, directory: string) => string;
  /** Receives what the module writes to its standard output. */
  print?: (text: string) => void;
  /** Receives what the module writes to its standard error. */
  printErr?: (text: string) => void;
}

const encoder = new TextEncoder();
const decoder = new TextDecoder();

/** Copies a string into wasm memory, NUL-terminated. The caller frees it. */
export const allocateString = (module: WasmModule, text: string) => {
  const bytes = encoder.encode(text);
  const pointer = module._malloc(bytes.length + 1);
  module.HEAPU8.set(bytes, pointer);
  module.HEAPU8[pointer + bytes.length] = 0;
  return pointer;
};

export const readString = (module: WasmModule, pointer: number) => {
  const heap = module.HEAPU8;
  let end = pointer;
  while (heap[end] !== 0) {
    end++;
  }
  // A copy: decode() refuses views on memory that can grow.
  return decoder.decode(heap.slice(pointer, end));
};

export const lastError = (module: WasmModule) =>
  readString(module, module._sk_last_error());
