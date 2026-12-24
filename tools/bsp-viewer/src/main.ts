import { createScene } from "./structural";
import "./style.css";
import {
  CanonicalMap,
  ViewerState,
  decodeCanonical,
  initialCamera,
  resolveProvenance,
  traceRow,
} from "./model";
import { renderCore } from "./wasm";

const element = <T extends HTMLElement>(id: string) => {
  const found = document.getElementById(id);
  if (!found) throw new Error(`missing #${id}`);
  return found as T;
};
const structural = element<HTMLDivElement>("structural"),
  engine = element<HTMLDivElement>("engine"),
  tree = element<HTMLDivElement>("tree"),
  properties = element<HTMLElement>("properties"),
  trace = element<HTMLElement>("trace"),
  status = element<HTMLElement>("status"),
  counts = element<HTMLElement>("counts"),
  diagnostics = element<HTMLElement>("diagnostics"),
  preview = element<HTMLCanvasElement>("preview");
const state: ViewerState = {
  tab: "structural",
  camera: { x: 0, y: 0, z: 4, pitch: 0, fov: 60 },
  showNodes: true,
  showSegs: true,
  showFrustum: true,
  scanline: 80,
};
let map: CanonicalMap,
  previewGeneration = 0;
let updateView = () => {};
function resetCamera() {
  state.camera = initialCamera(map);
  for (const key of ["fov", "pitch"] as const) {
    element<HTMLInputElement>(key).value = String(Math.round(state.camera[key]));
  }
}
function buildTree() {
  tree.replaceChildren();
  const add = (label: string, kind: string, index: number, depth: number) => {
    const button = document.createElement("button");
    button.className = `tree-row depth-${depth}`;
    button.textContent = label;
    button.type = "button";
    button.setAttribute("role", "treeitem");
    button.onclick = () => select(kind, index, button);
    tree.append(button);
  };
  map.sectors.forEach((sector, i) => {
    add(`Sector ${sector.id}`, "sector", i, 0);
    map.layer_stacks
      .slice(sector.stack_offset, sector.stack_offset + sector.stack_count)
      .forEach((layer) => add(`Layer ${map.layers[layer]?.id ?? layer}`, "layer", layer, 1));
  });
  map.map_things.forEach((thing, i) => add(`Thing ${thing.id}`, "thing", i, 0));
  map.nodes.forEach((_, i) => add(`BSP node ${i}`, "node", i, 0));
  map.linedefs.forEach((line, i) => add(`Linedef ${line.id}`, "linedef", i, 1));
}
function select(kind: string, index: number, row?: HTMLElement) {
  state.selected = { kind, index };
  tree.querySelectorAll(".selected").forEach((item) => item.classList.remove("selected"));
  row?.classList.add("selected");
  const values = resolveProvenance(map, kind, index);
  properties.replaceChildren(
    ...Object.entries(values).flatMap(([key, value]) => {
      const dt = document.createElement("dt"),
        dd = document.createElement("dd");
      dt.textContent = key;
      dd.textContent = String(value);
      return [dt, dd];
    }),
  );
}
async function renderPreview() {
  const generation = ++previewGeneration,
    ctx = preview.getContext("2d");
  if (!ctx || !map) return;
  try {
    const result = await renderCore(state.camera, map.profile_hash, element<HTMLInputElement>("shadows").checked);
    if (generation !== previewGeneration) return;
    const image = ctx.createImageData(240, 160);
    image.data.set(result.pixels);
    ctx.putImageData(image, 0, 0);
    ctx.fillStyle = "#fff";
    ctx.fillRect(0, state.scanline, 240, 1);
    trace.textContent = JSON.stringify(
      {
        ...traceRow(map, state),
        ...result.diagnostics,
        ...result.spriteDiagnostics,
        frameAddress: `0x${result.frameAddress.toString(16)}`,
      },
      null,
      2,
    );
    diagnostics.classList.remove("status-error");
    if (result.diagnostics.compositionConflicts)
      diagnostics.textContent = `${result.diagnostics.compositionConflicts} composition conflicts`;
    else
      diagnostics.textContent = map.analysis.strict
        ? "Strict analysis and shared core passed"
        : "Non-strict data";
  } catch (error) {
    diagnostics.textContent = error instanceof Error ? error.message : String(error);
    diagnostics.classList.add("status-error");
  }
}
async function loadMap() {
  status.textContent = "Loading canonical arrays…";
  diagnostics.classList.remove("status-error");
  try {
    map = decodeCanonical(await (await fetch("/api/map")).json());
    resetCamera();
    updateView = await createScene(structural, map, state, select);
    buildTree();
    renderPreview();
    counts.textContent = `${map.sectors.length} sectors · ${map.linedefs.length} linedefs · ${map.nodes.length} nodes · ${map.map_things.length} things`;
    diagnostics.textContent = map.analysis.strict ? "Strict analysis passed" : "Non-strict data";
    status.textContent = `${map.name} · ${map.asset_hash.slice(0, 12)}`;
  } catch (error) {
    diagnostics.textContent = error instanceof Error ? error.message : String(error);
    diagnostics.classList.add("status-error");
    status.textContent = "Canonical map failed validation";
  }
}
function setTab(tab: "structural" | "engine") {
  state.tab = tab;
  structural.classList.toggle("hidden", tab !== "structural");
  engine.classList.toggle("hidden", tab !== "engine");
  element("structural-tab").setAttribute("aria-selected", String(tab === "structural"));
  element("engine-tab").setAttribute("aria-selected", String(tab === "engine"));
  if (tab === "engine") renderPreview();
}
element("reset-camera").onclick = () => {
  if (!map) return;
  resetCamera();
  updateView();
  renderPreview();
};
element("structural-tab").onclick = () => setTab("structural");
element("engine-tab").onclick = () => setTab("engine");
element<HTMLInputElement>("shadows").onchange = () => renderPreview();
element<HTMLInputElement>("fov").oninput = (event) => {
  state.camera.fov = Number((event.target as HTMLInputElement).value);
  updateView();
  renderPreview();
};
element<HTMLInputElement>("pitch").oninput = (event) => {
  state.camera.pitch = Number((event.target as HTMLInputElement).value);
  renderPreview();
};
element<HTMLInputElement>("scanline").oninput = (event) => {
  state.scanline = Number((event.target as HTMLInputElement).value);
  renderPreview();
};
for (const [id, key] of [
  ["show-nodes", "showNodes"],
  ["show-segs", "showSegs"],
  ["show-frustum", "showFrustum"],
] as const)
  element<HTMLInputElement>(id).onchange = (event) => {
    state[key] = (event.target as HTMLInputElement).checked;
    updateView();
  };
window.addEventListener("keydown", (event) => {
  if ((event.target as HTMLElement).matches("input,select")) return;
  if (!map) return;
  const amount = event.shiftKey ? 1 : 0.25;
  if (event.key === "ArrowUp") state.camera.z += amount;
  else if (event.key === "ArrowDown") state.camera.z -= amount;
  else if (event.key === "ArrowLeft") state.camera.x -= amount;
  else if (event.key === "ArrowRight") state.camera.x += amount;
  else if (event.key === "PageUp") state.camera.y += amount;
  else if (event.key === "PageDown") state.camera.y -= amount;
  else return;
  event.preventDefault();
  updateView();
  renderPreview();
});
void loadMap();
