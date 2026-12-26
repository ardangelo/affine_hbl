import { describe, expect, test } from "bun:test";
import doorway from "../../../game/generated/doorway.json";
import {
  decodeCanonical,
  initialCamera,
  resolveProvenance,
  structuralSurface,
  traceRow,
  worldToThree,
  ViewerState,
} from "./model";

describe("canonical BSP viewer model", () => {
  const map = decodeCanonical(doorway);
  test("decodes generated arrays without requantization", () => {
    expect(map.schema).toBe(6);
    expect(map.layer_stacks).toEqual([0, 1, 1, 2, 2, 1]);
    expect(worldToThree({ y: -256, z: 512 }, 3)).toEqual([3, -1, 2]);
  });
  test("builds room widths and atlas coordinates from render surfaces", () => {
    expect(map.layers.map((layer) => [layer.x_offset, layer.x_width])).toEqual([
      [-3072, 6144],
      [-3072, 6144],
      [-3072, 6144],
    ]);
    expect(map.layers.map((layer) => layer.texels_per_unit)).toEqual([1024, 1024, 1024]);
    const rear = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "rear:front:lane0"),
      1024,
      1024,
    );
    const lid = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "Gallery-lid:front:lane1"),
      1024,
      1024,
    );
    const floor = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "Arcade-bed0:front:lane0"),
      1024,
      1024,
    );
    expect([rear.kind, lid.kind, floor.kind]).toEqual(["wall", "ceiling", "floor"]);
    expect([...rear.positions].filter((_, index) => index % 3 === 0)).toEqual([
      -12, 12, 12, -12, 12, -12,
    ]);
    expect([...lid.positions].filter((_, index) => index % 3 === 0)).toEqual([
      -12, 12, 12, -12, 12, -12,
    ]);
    expect([...lid.uvs].filter((_, index) => index % 2 === 0)).toEqual([
      0.09375, 0.1875, 0.1875, 0.09375, 0.1875, 0.09375,
    ]);
  });
  test("uses compiled face roles, apertures and wall names", () => {
    const changed = structuredClone(map);
    changed.render_surfaces[0]!.kind = "ceiling";
    expect(structuralSurface(changed, 0, 1024, 1024).kind).toBe("ceiling");
    expect(resolveProvenance(map, "sector", 0)["Exit mask"]).toBe("16 × 40 texels");
    expect(resolveProvenance(map, "sector", 0)["Side walls"]).toBe("Arcade-left / Arcade-right");
    expect(resolveProvenance(map, "sector", 0)["Forward paths"]).toBe(
      "Gallery",
    );
    expect(resolveProvenance(map, "thing", 0)["Patrol half-width"]).toBe(12);
    changed.render_plan.visibility.routes[0]!.path[0] = 2;
    expect(() => decodeCanonical(changed)).toThrow("portal route");
    changed.render_plan.rooms.pop();
    expect(() => decodeCanonical(changed)).toThrow("render plan");
  });
  test("resolves canonical and source picking IDs", () => {
    const index = map.linedefs.findIndex((line) => line.id === "archway");
    const picked = resolveProvenance(map, "linedef", index);
    expect(picked.Source).toBe("archway");
    expect(picked.Canonical).toBe(index);
    const thing = resolveProvenance(map, "thing", 0);
    expect(thing.Source).toBe("Lookout");
    expect(thing.Type).toBe("warden");
  });
  test("validates sprite graphs and map things", () => {
    expect(map.sprite_patches).toHaveLength(33);
    expect(map.sprite_patches[0]).toMatchObject({ x: 0, y: 0, width: 32, height: 32 });
    expect(map.sprite_patches[16]).toMatchObject({ x: 0, y: 64, width: 32, height: 32 });
    expect(map.sprite_frames.map((frame) => frame.patches.length)).toEqual([
      8, 8, 8, 8, ...Array(17).fill(1),
    ]);
    for (const frame of map.sprite_frames.slice(0, 4)) {
      expect(frame.mirror_mask).toBe(0xe0);
      expect(frame.patches.slice(5)).toEqual(frame.patches.slice(1, 4).reverse());
    }
    expect(resolveProvenance(map, "thing", 1).Type).toBe("electro");
    expect(map.sprite_states.map((state) => state.tics)).toEqual(Array(21).fill(0));
    expect(map.thing_types.map((type) => type.id)).toEqual([
      "warden",
      "runner",
      "shoulder",
      "electro",
    ]);
    expect(map.map_things).toHaveLength(4);
    const bad = structuredClone(doorway);
    bad.sprite_frames[0]!.patches[0] = 9999;
    expect(() => decodeCanonical(bad)).toThrow("sprite frame");
    const badCrop = structuredClone(doorway);
    badCrop.sprite_patches[0]!.x = -1;
    expect(() => decodeCanonical(badCrop)).toThrow("sprite patch");
  });
  test("camera and row trace follow authored stacks", () => {
    const camera = initialCamera(map);
    expect(camera.z).toBe(3);
    expect(camera.fov).toBeCloseTo(60, 2);
    const state: ViewerState = {
      tab: "engine",
      camera: { ...camera, z: 21.5 },
      showNodes: true,
      showSegs: true,
      showFrustum: true,
      scanline: 80,
    };
    expect(traceRow(map, state)).toMatchObject({ sector: "Gallery", stack: "lane1 → aisle" });
    state.camera = { ...camera, y: 1.5, z: 43 };
    expect(traceRow(map, state)).toMatchObject({ sector: "Stockroom" });
    state.camera.y = 11.5;
    expect(traceRow(map, state)).toMatchObject({ sector: "exterior" });
    state.camera.y = 1.5;
    state.camera.z = 60;
    expect(traceRow(map, state)).toMatchObject({ sector: "Stockroom" });
    state.camera = { ...camera, y: 0, z: 4 };
    expect(traceRow(map, state)).toMatchObject({ sector: "Arcade", stack: "lane0 → lane1" });
    state.camera = { ...camera, y: 20, z: 40 };
    expect(traceRow(map, state)).toMatchObject({ sector: "exterior", stack: "empty" });
  });
  test("invalid canonical references fail loudly", () => {
    const bad = structuredClone(doorway);
    bad.linedefs[0]!.v0 = 9999;
    expect(() => decodeCanonical(bad)).toThrow("invalid vertex");
  });
  test("rejects invalid sector boundary references", () => {
    const bad = structuredClone(doorway);
    bad.sector_boundary_linedefs[0] = 9999;
    expect(() => decodeCanonical(bad)).toThrow("invalid boundary linedef");
  });
  test("rejects invalid structural BSP references", () => {
    const badChild = structuredClone(doorway);
    badChild.nodes[0]!.front = 9999;
    expect(() => decodeCanonical(badChild)).toThrow("invalid child");
    const badRoot = structuredClone(doorway);
    badRoot.root = 9999;
    expect(() => decodeCanonical(badRoot)).toThrow("invalid BSP root");
  });
});
