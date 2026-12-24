export type Vertex = { y: number; z: number };
export type Layer = { id: string; x_offset: number; x_width: number; texels_per_unit: number };
export type Sector = {
  id: string;
  polygon_offset: number;
  polygon_count: number;
  stack_offset: number;
  stack_count: number;
  light_level: number;
};
export type Linedef = {
  id: string;
  v0: number;
  v1: number;
  front_sector: number;
  back_sector: number;
  sidedef_offset: number;
  sidedef_count: number;
};
export type Sidedef = {
  id: string;
  linedef: number;
  side: number;
  layer: number;
  material: number;
  texture_v0: number;
  texture_v1: number;
};
export type SpritePatch = {
  id: string;
  tile_index: number;
  x: number;
  y: number;
  width: number;
  height: number;
  pivot_x: number;
  pivot_y: number;
  bounds: number[];
  rows: number[];
};
export type SpriteFrame = { id: string; mirror_mask: number; patches: number[] };
export type SpriteState = { id: string; frame: number; next: number; tics: number };
export type ThingType = {
  id: string;
  stable_id: number;
  kind: number;
  size_x_q8: number;
  size_y_q8: number;
  spawn_state: number;
};
export type MapThing = {
  id: string;
  stable_id: number;
  x_q8: number;
  y_q8: number;
  z_q8: number;
  patrol_half_q8: number;
  velocity_x_q8: number;
  velocity_y_q8: number;
  velocity_z_q8: number;
  type: number;
  angle: number;
  sector: number;
};
export type CanonicalMap = {
  schema: number;
  name: string;
  asset_hash: string;
  profile_hash: number;
  render_plan: {
    rooms: {
      start: number; end: number; low: number; high: number; half: number;
      walls: [string, string];
      peak?: number;
      sideUV: [number, number][];
    }[];
    holes: [number, number, number, number][];
    gateBase: number;
    gateSlots: number[];
    visibility: {
      exits: number[][];
      routes: {root: number; destination: number; path: number[]}[];
    };
    palette: number[];
    joined: number[];
  };
  openings: { linedef: number; next: number }[];
  portal_views: { destination: number; v: number; surface: number }[];
  vertices: Vertex[];
  layers: Layer[];
  sectors: Sector[];
  linedefs: Linedef[];
  sidedefs: Sidedef[];
  render_surfaces: {
    kind: "floor" | "ceiling" | "gate";
    layer: number;
    side: number;
    lighting_group: number;
    x_left_q8: number;
    x_right_q8: number;
    texels_per_unit_q8: number;
    material_u0: number;
    material_v0: number;
    material_v1: number;
    texture_v0_q8: number;
    texture_v_delta_q8: number;
  }[];
  segs: { v0: number; v1: number; linedef: number; authored_order: number }[];
  nodes: {
    y: number;
    z: number;
    dy: number;
    dz: number;
    seg_offset: number;
    seg_count: number;
    front: number;
    back: number;
  }[];
  sector_polygon_vertices: number[];
  sector_boundary_linedefs: number[];
  layer_stacks: number[];
  spawns: { x: number; y: number; z: number; pitch: number; fov: number; sector: number }[];
  sprite_patches: SpritePatch[];
  sprite_frames: SpriteFrame[];
  sprite_states: SpriteState[];
  thing_types: ThingType[];
  map_things: MapThing[];
  probes: unknown[];
  root: number;
  analysis: Record<string, number | boolean>;
};
export type Camera = { x: number; y: number; z: number; pitch: number; fov: number };
export type ViewerState = {
  tab: "structural" | "engine";
  camera: Camera;
  showNodes: boolean;
  showSegs: boolean;
  showFrustum: boolean;
  selected?: { kind: string; index: number };
  scanline: number;
};
export type StructuralSurfaceKind = "wall" | "floor" | "ceiling";
export type StructuralSurface = {
  kind: StructuralSurfaceKind;
  linedef: number;
  positions: Float32Array;
  uvs: Float32Array;
};
const objSizes = new Set(["8x8", "16x16", "32x32"]);
export function decodeCanonical(input: unknown): CanonicalMap {
  if (!input || typeof input !== "object") throw new Error("canonical payload is not an object");
  const map = input as Partial<CanonicalMap>;
  if (
    map.schema !== 6 ||
    !Array.isArray(map.vertices) ||
    !Array.isArray(map.linedefs) ||
    !Array.isArray(map.sidedefs) ||
    !Array.isArray(map.render_surfaces) ||
    map.render_surfaces.length !== map.sidedefs.length ||
    !Array.isArray(map.sectors) ||
    !Array.isArray(map.layers) ||
    !Array.isArray(map.segs) ||
    !Array.isArray(map.nodes) ||
    !Array.isArray(map.sector_polygon_vertices) ||
    !Array.isArray(map.sector_boundary_linedefs) ||
    map.sector_polygon_vertices.length !== map.sector_boundary_linedefs.length ||
    !Array.isArray(map.sprite_patches) ||
    !Array.isArray(map.sprite_frames) ||
    !Array.isArray(map.sprite_states) ||
    !Array.isArray(map.thing_types) ||
    !Array.isArray(map.map_things)
  )
    throw new Error("unsupported canonical BSP schema");
  const canonical = map as CanonicalMap;
  const plan = canonical.render_plan;
  if (
    !Number.isInteger(map.profile_hash) ||
    !Array.isArray(plan?.rooms) || plan.rooms.length !== map.sectors.length ||
    !Array.isArray(canonical.openings) || !Array.isArray(plan.holes) ||
    plan.holes.length !== canonical.openings.length ||
    !Array.isArray(plan.visibility?.exits) || plan.visibility.exits.length !== plan.rooms.length ||
    !Array.isArray(plan.visibility.routes) ||
    !Array.isArray(plan.gateSlots) || plan.gateSlots.length !== plan.rooms.length ||
    !Array.isArray(map.portal_views) ||
    plan.rooms.some((r) => !(r.half > 0 && r.end > r.start && r.high > r.low) ||
      r.walls?.length !== 2 || r.sideUV?.length !== 2) ||
    map.render_surfaces.some((s) => !["floor", "ceiling", "gate"].includes(s.kind))
  ) throw new Error("invalid compiled render plan");
  if (
    plan.visibility.exits.some((edges, source) =>
      !Array.isArray(edges) || edges.some(i => {
        const gate = canonical.openings[i];
        const line = gate && canonical.linedefs[gate.linedef];
        return !line || line.front_sector !== source || line.back_sector !== gate.next;
      })) ||
    plan.visibility.routes.some(r => {
      let room = r.root;
      if (!Array.isArray(r.path) || !r.path.length || r.path.length > 3) return true;
      for (const edge of r.path) {
        if (!plan.visibility.exits[room]?.includes(edge)) return true;
        room = canonical.openings[edge]!.next;
      }
      return room !== r.destination;
    })
  ) throw new Error("invalid portal route");
  if (
    map.sectors.some(
      (sector) =>
        !Number.isInteger(sector.light_level) || sector.light_level < 0 || sector.light_level > 31,
    ) ||
    map.render_surfaces.some(
      (surface) =>
        !Number.isInteger(surface.lighting_group) ||
        surface.lighting_group < 0 ||
        surface.lighting_group > 1,
    )
  )
    throw new Error("invalid canonical lighting fields");
  for (const line of map.linedefs)
    if (line.v0 >= map.vertices.length || line.v1 >= map.vertices.length)
      throw new Error(`linedef ${line.id} has invalid vertex`);
  for (const [sectorId, sector] of map.sectors.entries()) {
    if (
      sector.polygon_count > 16 ||
      sector.polygon_offset + sector.polygon_count > map.sector_boundary_linedefs.length
    )
      throw new Error(`sector ${sectorId} has invalid boundary range`);
    for (let edge = 0; edge < sector.polygon_count; edge++) {
      const line = map.sector_boundary_linedefs[sector.polygon_offset + edge];
      if (line === undefined || !Number.isInteger(line) || line < 0 || line >= map.linedefs.length)
        throw new Error(`sector ${sectorId} has invalid boundary linedef`);
    }
  }
  if (
    typeof map.root !== "number" ||
    (map.nodes.length === 0 ? map.root !== 65535 : map.root >= map.nodes.length)
  )
    throw new Error("invalid BSP root");
  for (const [index, node] of map.nodes.entries()) {
    if (node.seg_offset + node.seg_count > map.segs.length)
      throw new Error(`node ${index} has invalid segment range`);
    if (
      (node.front !== 65535 && node.front >= map.nodes.length) ||
      (node.back !== 65535 && node.back >= map.nodes.length)
    )
      throw new Error(`node ${index} has invalid child`);
  }
  for (const [index, patch] of canonical.sprite_patches.entries())
    if (
      !objSizes.has(`${patch.width}x${patch.height}`) ||
      !Number.isInteger(patch.tile_index) ||
      patch.tile_index < 0 ||
      patch.tile_index + (patch.width * patch.height) / 64 > 1024 ||
      !Number.isInteger(patch.x) ||
      patch.x < 0 ||
      !Number.isInteger(patch.y) ||
      patch.y < 0 ||
      !Number.isInteger(patch.pivot_x) ||
      patch.pivot_x < 0 ||
      patch.pivot_x > patch.width ||
      !Number.isInteger(patch.pivot_y) ||
      patch.pivot_y < 0 ||
      patch.pivot_y > patch.height ||
      patch.bounds?.length !== 4 ||
      patch.bounds.some((v) => !Number.isInteger(v) || v < 0 || v > patch.width) ||
      patch.bounds[0]! >= patch.bounds[2]! ||
      patch.bounds[1]! >= patch.bounds[3]! ||
      patch.rows?.length !== patch.height ||
      patch.rows.some((v) => !Number.isInteger(v) || v < 0 || v >= 2 ** patch.width)
    )
      throw new Error(`sprite patch ${index} is invalid`);
  for (const [index, frame] of canonical.sprite_frames.entries()) {
    const count = frame.patches.length;
    if (
      (count !== 1 && count !== 8) ||
      !Number.isInteger(frame.mirror_mask) ||
      frame.mirror_mask < 0 ||
      frame.mirror_mask >= 2 ** count ||
      frame.patches.some(
        (patch) =>
          !Number.isInteger(patch) || patch < 0 || patch >= canonical.sprite_patches.length,
      )
    )
      throw new Error(`sprite frame ${index} is invalid`);
  }
  for (const [index, state] of canonical.sprite_states.entries())
    if (
      !Number.isInteger(state.frame) ||
      state.frame < 0 ||
      state.frame >= canonical.sprite_frames.length ||
      !Number.isInteger(state.next) ||
      state.next < 0 ||
      state.next >= canonical.sprite_states.length ||
      !Number.isInteger(state.tics) ||
      state.tics < 0 ||
      state.tics > 255
    )
      throw new Error(`sprite state ${index} is invalid`);
  for (const [index, type] of canonical.thing_types.entries()) {
    if (
      (type.kind !== 0 && type.kind !== 1) ||
      type.size_x_q8 <= 0 ||
      type.size_y_q8 <= 0 ||
      type.spawn_state < 0 ||
      type.spawn_state >= canonical.sprite_states.length
    )
      throw new Error(`thing type ${index} is invalid`);
  }
  if (canonical.map_things.length > 32) throw new Error("map thing capacity exceeded");
  for (const [index, thing] of canonical.map_things.entries())
    if (
      !Number.isInteger(thing.type) ||
      thing.type < 0 ||
      thing.type >= canonical.thing_types.length ||
      !Number.isInteger(thing.sector) ||
      thing.sector < 0 ||
      thing.sector >= canonical.sectors.length
    )
      throw new Error(`map thing ${index} is invalid`);
  return canonical;
}
export function q8(raw: number): number {
  return raw / 256;
}
export function worldToThree(vertex: Vertex, x = 0): [number, number, number] {
  return [x, q8(vertex.y), q8(vertex.z)];
}
export function structuralSurface(
  map: CanonicalMap,
  index: number,
  atlasWidth: number,
  atlasHeight: number,
): StructuralSurface {
  const side = map.sidedefs[index],
    surface = map.render_surfaces[index];
  if (!side || !surface) throw new Error("invalid structural surface");
  const line = map.linedefs[side.linedef];
  if (!line) throw new Error(`sidedef ${index} has invalid linedef`);
  const a = map.vertices[line.v0],
    b = map.vertices[line.v1];
  if (!a || !b) throw new Error(`linedef ${side.linedef} has invalid vertex`);
  const kind = surface.kind === "gate" ? "wall" : surface.kind;
  const x0 = q8(surface.x_left_q8),
    x1 = q8(surface.x_right_q8),
    ay = q8(a.y),
    az = q8(a.z),
    by = q8(b.y),
    bz = q8(b.z);
  const textureU0 = surface.material_u0,
    textureU1 =
      textureU0 + ((surface.x_right_q8 - surface.x_left_q8) * surface.texels_per_unit_q8) / 65536;
  const textureV0 = surface.material_v0 + q8(surface.texture_v0_q8),
    textureV1 = surface.material_v0 + q8(surface.texture_v0_q8 + surface.texture_v_delta_q8);
  const u0 = textureU0 / atlasWidth,
    u1 = textureU1 / atlasWidth,
    v0 = 1 - textureV0 / atlasHeight,
    v1 = 1 - textureV1 / atlasHeight;
  return {
    kind,
    linedef: side.linedef,
    positions: new Float32Array([
      x0,
      ay,
      az,
      x1,
      ay,
      az,
      x1,
      by,
      bz,
      x0,
      ay,
      az,
      x1,
      by,
      bz,
      x0,
      by,
      bz,
    ]),
    uvs: new Float32Array([u0, v0, u1, v0, u1, v1, u0, v0, u1, v1, u0, v1]),
  };
}
export function initialCamera(map: CanonicalMap): Camera {
  const spawn = map.spawns[0];
  if (!spawn) throw new Error("canonical map has no spawn");
  return {
    x: q8(spawn.x),
    y: q8(spawn.y),
    z: q8(spawn.z),
    pitch: (spawn.pitch * 360) / 65536,
    fov: (spawn.fov * 360) / 65536,
  };
}
export function resolveProvenance(
  map: CanonicalMap,
  kind: string,
  index: number,
): Record<string, string | number> {
  if (kind === "linedef") {
    const line = map.linedefs[index];
    if (!line) throw new Error("invalid linedef selection");
    return {
      Kind: "Linedef",
      Canonical: index,
      Source: line.id,
      Front: line.front_sector,
      Back: line.back_sector === 65535 ? "exterior" : line.back_sector,
    };
  }
  if (kind === "sector") {
    const sector = map.sectors[index];
    const plan = map.render_plan, room = plan.rooms[index];
    if (!sector || !room) throw new Error("invalid sector selection");
    const exits = plan.visibility.exits[index]!;
    const masks = exits.map(i => plan.holes[i]!).map(
      ([l, r, t, b]) => `${r-l} × ${b-t} texels`);
    const views = map.portal_views.filter(v =>
      map.linedefs[map.sidedefs[v.surface]!.linedef]!.front_sector === index);
    const paths = plan.visibility.routes.filter(r => r.root === index);
    return {
      Kind: "Sector",
      Canonical: index,
      Source: sector.id,
      "Stack entries": sector.stack_count,
      "Light level": sector.light_level,
      "Near light": room.peak ?? plan.palette[plan.gateBase + index]!,
      "Side walls": room.walls.join(" / "),
      "Width": q8(2 * room.half),
      "Default patrol half-width": q8(room.half),
      "Exit mask": masks.join(" / ") || "closed",
      "Software view": views.map(v => `V = ${v.v}`).join(" / ") || "none",
      "Forward paths": paths.map(r => r.path.map(i =>
        map.sectors[map.openings[i]!.next]!.id).join(" → ")).join(", ") || "none",
      "Joined strip": plan.joined.includes(index) ? "yes" : "no",
    };
  }
  if (kind === "layer") {
    const layer = map.layers[index];
    if (!layer) throw new Error("invalid layer selection");
    return {
      Kind: "Layer",
      Canonical: index,
      Source: layer.id,
      "X offset": q8(layer.x_offset),
      "X width": q8(layer.x_width),
    };
  }
  if (kind === "thing") {
    const thing = map.map_things[index],
      type = thing && map.thing_types[thing.type];
    if (!thing || !type) throw new Error("invalid thing selection");
    return {
      Kind: "Thing",
      Canonical: index,
      Source: thing.id,
      Type: type.id,
      X: q8(thing.x_q8),
      Y: q8(thing.y_q8),
      Z: q8(thing.z_q8),
      Sector: thing.sector,
      "Patrol half-width": type.kind ? q8(thing.patrol_half_q8 || map.render_plan.rooms[thing.sector]!.half) : "none",
    };
  }
  return { Kind: kind, Canonical: index };
}
function contains(sector: Sector, map: CanonicalMap, y: number, z: number): boolean {
  const ids = map.sector_polygon_vertices.slice(
    sector.polygon_offset,
    sector.polygon_offset + sector.polygon_count,
  );
  let inside = false;
  for (let i = 0, j = ids.length - 1; i < ids.length; j = i++) {
    const a = map.vertices[ids[i]!]!,
      b = map.vertices[ids[j]!]!,
      ay = q8(a.y),
      az = q8(a.z),
      by = q8(b.y),
      bz = q8(b.z);
    const cross = (z - az) * (by - ay) - (y - ay) * (bz - az);
    if (
      Math.abs(cross) < 1e-9 &&
      y >= Math.min(ay, by) &&
      y <= Math.max(ay, by) &&
      z >= Math.min(az, bz) &&
      z <= Math.max(az, bz)
    )
      return true;
    if (az > z !== bz > z && y < ay + ((by - ay) * (z - az)) / (bz - az)) inside = !inside;
  }
  return inside;
}
export function traceRow(map: CanonicalMap, state: ViewerState): Record<string, string | number> {
  const sector = map.sectors.find((candidate) =>
    contains(candidate, map, state.camera.y, state.camera.z),
  );
  return {
    row: state.scanline,
    sector: sector?.id ?? "exterior",
    stack: sector
      ? map.layer_stacks
          .slice(sector.stack_offset, sector.stack_offset + sector.stack_count)
          .map((i) => map.layers[i]?.id)
          .join(" → ")
      : "empty",
    pitch: state.camera.pitch,
    fov: state.camera.fov,
  };
}
