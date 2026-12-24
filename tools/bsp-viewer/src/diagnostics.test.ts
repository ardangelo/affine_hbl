import { expect, test } from "bun:test";
import { readDiagnostics } from "./diagnostics";
import { rendererFields, spriteFields } from "./diagnostics.gen";
test("preview reads signed pitch and unsigned counters at the exported addresses", () => {
  const bytes = new ArrayBuffer(64);
  const data = new DataView(bytes);
  data.setUint16(4, 65535, true);
  data.setInt16(22, -546, true);
  data.setUint16(32 + 28, 7, true);
  const renderer = readDiagnostics(bytes, 4, rendererFields);
  expect(renderer.frame).toBe(65535);
  expect(renderer.pitch).toBe(-546);
  expect(renderer).not.toHaveProperty("reserved");
  expect(readDiagnostics(bytes, 32, spriteFields).shadows).toBe(7);
});
