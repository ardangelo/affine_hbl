type Field = readonly [string, "uint16_t" | "int16_t"];

export function readDiagnostics<T extends readonly Field[]>(
  buffer: ArrayBuffer,
  address: number,
  fields: T,
) {
  const data = new DataView(buffer, address, fields.length * 2);
  const result: Record<string, number> = {};
  fields.forEach(([key, kind], index) => {
    if (key === "reserved") return;
    result[key] =
      kind === "int16_t" ? data.getInt16(index * 2, true) : data.getUint16(index * 2, true);
  });
  return result as Record<Exclude<T[number][0], "reserved">, number>;
}
