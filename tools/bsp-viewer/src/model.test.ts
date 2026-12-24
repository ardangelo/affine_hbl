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
    expect(map.layer_stacks).toEqual([0, 1, 1, 0, 0, 1, 1, 0]);
    expect(worldToThree({ y: -256, z: 512 }, 3)).toEqual([3, -1, 2]);
  });
  test("builds room widths and atlas coordinates from render surfaces", () => {
    expect(map.layers.map((layer) => [layer.x_offset, layer.x_width])).toEqual([
      [-2048, 4096],
      [-4096, 8192],
    ]);
    expect(map.layers.map((layer) => layer.texels_per_unit)).toEqual([1024, 1024]);
    const narrow = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "a-rear:front:layer-a"),
      1024,
      1024,
    );
    const wide = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "b-ceiling-slope:front:layer-b"),
      1024,
      1024,
    );
    const floor = structuralSurface(
      map,
      map.sidedefs.findIndex((side) => side.id === "a-floor:front:layer-a"),
      1024,
      1024,
    );
    expect([narrow.kind, wide.kind, floor.kind]).toEqual(["wall", "ceiling", "floor"]);
    expect([...narrow.positions].filter((_, index) => index % 3 === 0)).toEqual([
      -8, 8, 8, -8, 8, -8,
    ]);
    expect([...wide.positions].filter((_, index) => index % 3 === 0)).toEqual([
      -16, 16, 16, -16, 16, -16,
    ]);
    expect([...wide.uvs].filter((_, index) => index % 2 === 0)).toEqual([
      0.25, 0.375, 0.375, 0.25, 0.375, 0.25,
    ]);
  });
  test("uses compiled face roles, apertures and wall names", () => {
    const changed = structuredClone(map);
    changed.render_surfaces[0]!.kind = "ceiling";
    expect(structuralSurface(changed, 0, 1024, 1024).kind).toBe("ceiling");
    expect(resolveProvenance(map, "sector", 1)["Exit mask"]).toBe("64 × 48 texels");
    expect(resolveProvenance(map, "sector", 0)["Side walls"]).toBe("a-left / a-right");
    expect(resolveProvenance(map, "sector", 0)["Forward paths"]).toBe("B, B → C, B → C → D");
    expect(resolveProvenance(map, "thing", 0)["Patrol half-width"]).toBe(4);
    changed.render_plan.visibility.routes[0]!.path[0] = 2;
    expect(() => decodeCanonical(changed)).toThrow("portal route");
    changed.render_plan.rooms.pop();
    expect(() => decodeCanonical(changed)).toThrow("render plan");
  });
  test("resolves canonical and source picking IDs", () => {
    const index = map.linedefs.findIndex((line) => line.id === "door-a-b");
    const picked = resolveProvenance(map, "linedef", index);
    expect(picked.Source).toBe("door-a-b");
    expect(picked.Canonical).toBe(index);
    const thing = resolveProvenance(map, "thing", 0);
    expect(thing.Source).toBe("gate-watch");
    expect(thing.Type).toBe("sentry");
  });
  test("validates sprite graphs and map things", () => {
    expect(map.sprite_patches).toHaveLength(24);
    expect(map.sprite_patches[0]).toMatchObject({ x: 0, y: 0, width: 32, height: 32 });
    expect(map.sprite_patches[16]).toMatchObject({ x: 0, y: 64, width: 32, height: 32 });
    expect(map.sprite_frames.map((frame) => frame.patches.length)).toEqual([
      8, 8, 1, 1, 8, 8, 1, 1,
    ]);
    expect(map.sprite_frames[0]!.mirror_mask).toBe(224);
    expect(map.sprite_states.map((state) => state.tics)).toEqual([6, 6, 4, 4, 8, 8, 0, 0]);
    expect(map.thing_types.map((type) => type.id)).toEqual([
      "sentry",
      "brazier",
      "wraith",
      "urn",
      "beacon",
    ]);
    expect(map.map_things).toHaveLength(8);
    const bad = structuredClone(doorway);
    bad.sprite_frames[0]!.patches[0] = 9999;
    expect(() => decodeCanonical(bad)).toThrow("sprite frame");
    const badCrop = structuredClone(doorway);
    badCrop.sprite_patches[0]!.x = -1;
    expect(() => decodeCanonical(badCrop)).toThrow("sprite patch");
  });
  test("camera and row trace follow authored stacks", () => {
    const camera = initialCamera(map);
    expect(camera.z).toBe(4);
    expect(camera.fov).toBeCloseTo(60, 2);
    const state: ViewerState = {
      tab: "engine",
      camera: { ...camera, z: 20 },
      showNodes: true,
      showSegs: true,
      showFrustum: true,
      scanline: 80,
    };
    expect(traceRow(map, state)).toMatchObject({ sector: "B", stack: "layer-b → layer-a" });
    state.camera = { ...camera, y: -5, z: 40 };
    expect(traceRow(map, state)).toMatchObject({ sector: "C", stack: "layer-a → layer-b" });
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
