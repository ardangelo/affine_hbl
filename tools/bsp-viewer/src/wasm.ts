import { rendererFields, spriteFields } from "./diagnostics.gen";
import type { Camera } from "./model";
import { readDiagnostics } from "./diagnostics";

type Exports = {
  memory: WebAssembly.Memory;
  _initialize(): void;
  renderPreview(
    x: number,
    y: number,
    z: number,
    pitch: number,
    fov: number,
    shadows: number,
  ): number;
  previewProfileHash(): number;
  previewFrameAddress(): number;
  previewDiagnosticsAddress(): number;
  previewSpriteDiagnosticsAddress(): number;
};
const core = fetch("/core.wasm").then(async (response) => {
  if (!response.ok) throw new Error(`shared renderer core: HTTP ${response.status}`);
  const result = await WebAssembly.instantiateStreaming(response);
  const exports = result.instance.exports as unknown as Exports;
  exports._initialize();
  return exports;
});
export async function renderCore(camera: Camera, profile: number, shadows = true) {
  const wasm = await core;
  if ((wasm.previewProfileHash() >>> 0) !== profile)
    throw new Error("Map and renderer differ. Rebuild with make generate viewer.");
  const pitch = Math.round((camera.pitch * 65536) / 360),
    fov = Math.round((camera.fov * 65536) / 360);
  const address = wasm.renderPreview(
    Math.round(camera.x * 256),
    Math.round(camera.y * 256),
    Math.round(camera.z * 256),
    pitch,
    fov,
    Number(shadows),
  );
  const pixels = new Uint8ClampedArray(new Uint8Array(wasm.memory.buffer, address, 240 * 160 * 4));
  return {
    pixels,
    frameAddress: wasm.previewFrameAddress(),
    diagnostics: readDiagnostics(
      wasm.memory.buffer,
      wasm.previewDiagnosticsAddress(),
      rendererFields,
    ),
    spriteDiagnostics: readDiagnostics(
      wasm.memory.buffer,
      wasm.previewSpriteDiagnosticsAddress(),
      spriteFields,
    ),
  };
}
