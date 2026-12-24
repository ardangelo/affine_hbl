import * as THREE from "three";
import { OrbitControls } from "three/examples/jsm/controls/OrbitControls.js";
import {
  CanonicalMap,
  StructuralSurfaceKind,
  ViewerState,
  structuralSurface,
  worldToThree,
} from "./model";

export async function createScene(
  structural: HTMLDivElement,
  map: CanonicalMap,
  state: ViewerState,
  select: (kind: string, index: number) => void,
) {
  const loader = new THREE.TextureLoader(),
    [atlas, sprites] = await Promise.all([
      loader.loadAsync(`/api/atlas?asset=${encodeURIComponent(map.asset_hash)}`),
      loader.loadAsync(`/api/sprites?asset=${encodeURIComponent(map.asset_hash)}`),
    ]);
  for (const texture of [atlas, sprites]) {
    texture.colorSpace = THREE.SRGBColorSpace;
    texture.magFilter = THREE.NearestFilter;
    texture.minFilter = THREE.NearestFilter;
    texture.generateMipmaps = false;
  }
  const atlasWidth = atlas.image.width,
    atlasHeight = atlas.image.height;
  const opaqueMaterial = new THREE.MeshBasicMaterial({
    map: atlas,
    alphaTest: 1 / 255,
    side: THREE.DoubleSide,
  });
  const structuralMaterials: Record<StructuralSurfaceKind, THREE.MeshBasicMaterial> = {
    wall: opaqueMaterial,
    floor: opaqueMaterial,
    ceiling: new THREE.MeshBasicMaterial({
      map: atlas,
      alphaTest: 1 / 255,
      side: THREE.DoubleSide,
      transparent: true,
      opacity: 0.35,
      depthWrite: false,
    }),
  };
  const spriteWidth = sprites.image.width,
    spriteHeight = sprites.image.height;
  const spriteMaterials = map.sprite_patches.map((patch) => {
    const texture = sprites.clone();
    texture.repeat.set(patch.width / spriteWidth, patch.height / spriteHeight);
    texture.offset.set(patch.x / spriteWidth, 1 - (patch.y + patch.height) / spriteHeight);
    texture.needsUpdate = true;
    return new THREE.MeshBasicMaterial({
      map: texture,
      alphaTest: 1 / 255,
      side: THREE.DoubleSide,
    });
  });
  const scene = new THREE.Scene();
  scene.background = new THREE.Color(0x25282c);
  scene.add(new THREE.HemisphereLight(0xffffff, 0x4b4d50, 2));
  const rooms = map.render_plan.rooms,
    low = Math.min(...rooms.map((r) => r.low)) / 256,
    high = Math.max(...rooms.map((r) => r.high)) / 256,
    front = rooms[0]!.start / 256, back = rooms[rooms.length - 1]!.end / 256,
    radius = Math.max(high - low, back - front, ...rooms.map((r) => r.half / 128)),
    center = new THREE.Vector3(0, (low + high) / 2, (front + back) / 2);
  const camera3d = new THREE.PerspectiveCamera(55, 1, 0.1, radius * 6);
  camera3d.position.set(0.56, 0.7, -0.85).multiplyScalar(radius).add(center);
  const renderer = new THREE.WebGLRenderer({ antialias: true });
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  structural.append(renderer.domElement);
  const orbit = new OrbitControls(camera3d, renderer.domElement);
  orbit.target.copy(center);
  orbit.enableDamping = true;
  const content = new THREE.Group(),
    nodeGroup = new THREE.Group(),
    segGroup = new THREE.Group(),
    frustumGroup = new THREE.Group(),
    thingGroup = new THREE.Group();
  content.add(nodeGroup, segGroup, frustumGroup, thingGroup);
  scene.add(content);
  const pickables: THREE.Object3D[] = [];
  function lineGeometry(a: [number, number, number], b: [number, number, number]) {
    return new THREE.BufferGeometry().setFromPoints([
      new THREE.Vector3(...a),
      new THREE.Vector3(...b),
    ]);
  }
  function spritePlane(center: THREE.Vector3, uHalf: THREE.Vector3, vHalf: THREE.Vector3) {
    const corner = (u: number, v: number) =>
        center.clone().addScaledVector(uHalf, u).addScaledVector(vHalf, v),
      topLeft = corner(-1, -1),
      topRight = corner(1, -1),
      bottomLeft = corner(-1, 1),
      bottomRight = corner(1, 1);
    const geometry = new THREE.BufferGeometry().setFromPoints([
      topLeft,
      topRight,
      bottomLeft,
      topRight,
      bottomRight,
      bottomLeft,
    ]);
    geometry.setAttribute(
      "uv",
      new THREE.BufferAttribute(new Float32Array([0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0]), 2),
    );
    geometry.computeVertexNormals();
    return geometry;
  }
  function addTexturedThings() {
    map.map_things.forEach((thing, index) => {
      const type = map.thing_types[thing.type],
        stateDef = type && map.sprite_states[type.spawn_state],
        frame = stateDef && map.sprite_frames[stateDef.frame];
      if (!type || !frame) return;
      const view = Math.atan2(state.camera.x - thing.x_q8 / 256, state.camera.z - thing.z_q8 / 256);
      const dir =
        frame.patches.length === 1 ? 0 : Math.round((view * 4) / Math.PI - thing.angle / 8192) & 7;
      const id = frame.patches[dir]!,
        patch = map.sprite_patches[id]!,
        mirror = (frame.mirror_mask >> dir) & 1;
      const sx = (type.size_x_q8 / 256) * (mirror ? -1 : 1),
        sy = type.size_y_q8 / 256;
      const center = new THREE.Vector3(
        thing.x_q8 / 256 + sx * (0.5 - patch.pivot_x / patch.width),
        thing.y_q8 / 256 + sy * (patch.pivot_y / patch.height - 0.5),
        thing.z_q8 / 256,
      );
      const mesh = new THREE.Mesh(
        spritePlane(center, new THREE.Vector3(sx / 2, 0, 0), new THREE.Vector3(0, -sy / 2, 0)),
        spriteMaterials[id],
      );
      mesh.userData = { kind: "thing", index };
      thingGroup.add(mesh);
      pickables.push(mesh);
    });
  }
  // Build fixed geometry once. Only billboards and the frustum depend on the preview eye.
  map.sidedefs.forEach((_, index) => {
    const surface = structuralSurface(map, index, atlasWidth, atlasHeight),
      geometry = new THREE.BufferGeometry();
    geometry.setAttribute("position", new THREE.BufferAttribute(surface.positions, 3));
    geometry.setAttribute("uv", new THREE.BufferAttribute(surface.uvs, 2));
    const mesh = new THREE.Mesh(geometry, structuralMaterials[surface.kind]);
    mesh.userData = { kind: "linedef", index: surface.linedef };
    content.add(mesh);
    pickables.push(mesh);
  });
  // Clip each elevation to its actual YZ polygon. Show the inside face
  // only, so the near wall leaves the structural view open.
  const elevation = new THREE.MeshBasicMaterial({ map: atlas });
  rooms.forEach((room, index) => {
    const sector = map.sectors[index]!;
    const contour = map.sector_polygon_vertices
      .slice(sector.polygon_offset, sector.polygon_offset + sector.polygon_count)
      .map((id) => new THREE.Vector2(map.vertices[id]!.z, map.vertices[id]!.y));
    const triangles = THREE.ShapeUtils.triangulateShape(contour, []).flat();
    room.sideUV.forEach(([u, v], side) => {
      const positions = [], uv = [];
      for (const i of triangles) {
        const { x: z, y } = contour[i]!;
        const t = (z - room.start) / (room.end - room.start);
        positions.push((side ? room.half : -room.half) / 256, y / 256, z / 256);
        uv.push((u + 64 * (side ? 1 - t : t)) / atlasWidth,
          1 - (v + 64 * (room.high - y) / (room.high - room.low)) / atlasHeight);
      }
      const geometry = new THREE.BufferGeometry();
      geometry.setAttribute("position", new THREE.Float32BufferAttribute(positions, 3));
      geometry.setAttribute("uv", new THREE.Float32BufferAttribute(uv, 2));
      if (!side) geometry.setIndex(triangles.map((_, i) => triangles.length - i - 1));
      const mesh = new THREE.Mesh(geometry, elevation);
      mesh.userData = { kind: "sector", index };
      content.add(mesh);
      pickables.push(mesh);
    });
  });
  map.segs.forEach((seg, index) => {
    const a = worldToThree(map.vertices[seg.v0]!, 0.02),
      b = worldToThree(map.vertices[seg.v1]!, 0.02);
    const object = new THREE.Line(
      lineGeometry(a, b),
      new THREE.LineBasicMaterial({ color: 0xffd54f }),
    );
    object.userData = { kind: "linedef", index: seg.linedef };
    segGroup.add(object);
    pickables.push(object);
  });
  map.nodes.forEach((node) => {
    const scale = 8,
      a = worldToThree({ y: node.y - node.dz * scale, z: node.z + node.dy * scale }),
      b = worldToThree({ y: node.y + node.dz * scale, z: node.z - node.dy * scale });
    nodeGroup.add(
      new THREE.Line(
        lineGeometry(a, b),
        new THREE.LineDashedMaterial({ color: 0x71c9a0, dashSize: 0.5, gapSize: 0.35 }),
      ),
    );
  });
  const staticCount = pickables.length;
  const frustumMaterial = new THREE.LineBasicMaterial({ color: 0xffffff });
  function updateView() {
    for (const child of [...frustumGroup.children, ...thingGroup.children]) {
      if (child instanceof THREE.Mesh || child instanceof THREE.Line) child.geometry.dispose();
    }
    frustumGroup.clear();
    thingGroup.clear();
    pickables.length = staticCount;
    const c = state.camera,
      half = Math.tan((c.fov * Math.PI) / 360) * 12,
      origin: [number, number, number] = [c.x, c.y, c.z];
    frustumGroup.add(
      new THREE.LineSegments(
        new THREE.BufferGeometry().setFromPoints([
          new THREE.Vector3(...origin),
          new THREE.Vector3(c.x - half, c.y, c.z + 12),
          new THREE.Vector3(...origin),
          new THREE.Vector3(c.x + half, c.y, c.z + 12),
        ]),
        frustumMaterial,
      ),
    );
    addTexturedThings();
    nodeGroup.visible = state.showNodes;
    segGroup.visible = state.showSegs;
    frustumGroup.visible = state.showFrustum;
  }
  renderer.domElement.addEventListener("click", (event) => {
    const bounds = renderer.domElement.getBoundingClientRect(),
      mouse = new THREE.Vector2(
        ((event.clientX - bounds.left) / bounds.width) * 2 - 1,
        (-(event.clientY - bounds.top) / bounds.height) * 2 + 1,
      ),
      ray = new THREE.Raycaster();
    ray.setFromCamera(mouse, camera3d);
    const hit = ray
      .intersectObjects(pickables)
      .find(({ object }) => object.parent?.visible)?.object;
    if (hit) select(hit.userData.kind, hit.userData.index);
  });
  new ResizeObserver((entries) => {
    const box = entries[0]?.contentRect;
    if (!box?.width || !box.height) return;
    renderer.setSize(box.width, box.height, false);
    camera3d.aspect = box.width / box.height;
    camera3d.updateProjectionMatrix();
  }).observe(structural);
  function animate() {
    if (state.tab === "structural") {
      orbit.update();
      renderer.render(scene, camera3d);
    }
    requestAnimationFrame(animate);
  }
  animate();
  updateView();
  return updateView;
}
