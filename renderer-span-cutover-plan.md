# Generated visibility-chain renderer cutover

## 1. Outcome and acceptance contract

Replace the production `rasterizeView()` path that traverses every BSP segment and builds 160-row candidate arrays with a generated, sector-local boundary-chain renderer. The runtime will project only the current sector's ordered boundary, reduce it to contiguous visible runs, publish the front run to BG2, and follow portal runs once to publish the back run to BG3.

This is a clean cutover, not a second renderer:

- `World::Render()` still produces one 160-row `RenderFrame` and `LightingFrame`.
- BG2 remains the front publication depth; BG3 remains the optional back depth.
- Window bounds remain half-open `[left, right)` and use the current exact `RationalStepper` ceil/floor rules.
- Affine PA/X/Y and texture V retain the current 16-row anchored fixed-point interpolation for a selected surface.
- Lighting is still attached to the authored surface and pre-portal sector.
- Runtime traversal stops after one portal. Doorway's two-layer stack remains the hard limit.
- SDL, Wasm, and GBA continue to call the same renderer core. No target-specific algorithm or compatibility fallback is added.
- Existing golden frames must remain byte-identical. A changed pixel is acceptable only when a differential trace proves the old candidate interpolation selected a geometrically farther boundary; that is an invalid old result, not a discretionary visual change.
- The measured worst sampled `Game::Render()` cost must be at or below approximately 260,000 GBA cycles, and a 120-display-frame cadence run must publish at least 119 new frames.

The BSP arrays remain in generated output for the structural viewer and compiler topology diagnostics, but production rendering no longer traverses them.

## 2. Architecture

```mermaid
flowchart LR
    A[Authored sector polygons and linedefs] --> B[compile_map.py]
    B --> C[Ordered sectorBoundaryLinedefs]
    C --> D[Project current sector chain]
    D --> E[Build row event bands]
    E --> F[Order active edges by exact ray depth]
    F --> G[Coalesce visible front runs]
    G --> H[Publish BG2, window, lighting]
    G --> I{Portal run?}
    I -->|yes| J[Project destination chain excluding entry edge]
    J --> K[Coalesce runs clipped by front window]
    K --> L[Publish BG3, window, lighting]
```

### 2.1 Generated topology contract

Add `sector_boundary_linedefs` to canonical schema 4 and `Span<LinedefId> sectorBoundaryLinedefs` to `bsp::MapData`.

Do not enlarge `bsp::Sector`. The new array is one-to-one with `sectorPolygonVertices`: for sector `s`, both arrays use `s.polygonOffset` and `s.polygonCount`. Entry `i` names the unique linedef joining polygon vertex `i` to vertex `(i + 1) % polygonCount`. The linedef may be authored in either direction.

Compiler validation becomes strong enough for this array to be the production visibility topology:

1. Every sector polygon is simple and CCW; non-adjacent edges may not intersect or overlap.
2. Every consecutive polygon edge matches exactly one canonical linedef incident to that sector.
3. Every linedef incident to a sector appears exactly once in that sector's boundary chain. No internal or dangling incident line is silently omitted.
4. A portal appears once in each adjacent sector's chain and has the same two endpoints in opposite polygon traversal directions.
5. Each sector has at most `bsp::MaxSectorBoundaryEdges = 16`; Doorway's actual maximum is 10 and its flattened chain has 22 entries.
6. Existing portal stack reversal, primary sidedef, material, and texture-range checks remain unchanged.

`bsp::validateMap()` mirrors the generated-data invariants that can be checked constexpr: shared array lengths, valid ranges, valid linedef IDs, incident-sector membership, and endpoint agreement with each polygon edge. `tools/compile_map.py` owns the more expensive simple-polygon and uniqueness diagnostics.

Generated analysis adds `sector_boundary_edges` and `max_sector_boundary_edges`; schema, JSON, analysis, and header regenerate together with `make generate`.

### 2.2 Runtime visibility algorithm

Replace `ProjectedSegment` with a sector-local `ProjectedEdge` keyed by `LinedefId`. Refactor `projectSegment()` into `projectLinedef()` while retaining the existing row clipping equations, portal-versus-solid near-plane rule, and projected lambda/mu numerators and denominator steps.

For a render job `(sector, enteredThrough, layer, firstRow, lastRow, clipSource)`:

1. Read only that sector's generated boundary chain. Skip `enteredThrough` so the back pass cannot immediately traverse the portal it entered.
2. Project each remaining line once and intersect its valid row range with the job range.
3. Build sorted row events from every projected `firstRow` and `lastRow + 1`, plus the job endpoints. At most 16 boundary edges produce at most 34 event positions.
4. For each event band, form the active edge set and order it by exact positive ray depth `abs(lambdaNumerator) / orientedDenominator` at a representative row. Use an explicit 128-bit product comparison assembled from 32-bit limbs; do not introduce `__aeabi_lmul`, division helpers, or native 64-bit division. Canonical `LinedefId` is the exact-depth tie break.
5. Sweep the rows in that band. Advance the projected horizontal window for every active edge on every row, including edges after the winner, so all steppers remain synchronized. Choose the first depth-ordered edge whose half-open window intersects the job clip. This retains correctness for an off-axis camera outside the extruded X slab, where a nearer YZ boundary can have no visible horizontal pixels.
6. Coalesce consecutive rows with the same winning linedef and portal/clip source into `VisibilityRun` records; per-row numeric window bounds may continue changing inside a run. A fixed capacity of 160 runs preserves correctness under worst-case integer window alternation; normal Doorway views should produce only a handful.
7. Emit each run in one pass. Resolve the side, destination, `RenderSurface`, lighting group, and constant affine setup once per run. Preserve the existing 16-row anchor phase relative to the projected edge's original `firstRow`, even when a run begins later; otherwise texture coordinates change at run boundaries.

The depth ordering is geometric rather than based on the old interpolated Q16 lambda. The interpolated lambda remains the affine scale/depth input after an edge wins. Differential tests must identify any selection change. If one occurs only because the old Q16 ordering tied or inverted two unequal rational depths, record it as a corrected invalid selection and inspect the affected pixels; otherwise the cutover is wrong.

### 2.3 Portal and publication flow

Front selection covers rows 0–159 for the located root sector and root stack layer 0. Its runs publish BG2, front lighting, flags, and WIN1 exactly as today.

A front run whose winning linedef leads to another sector creates a portal job over that run's rows:

- destination: the sector across the linedef;
- entered-through: the winning linedef;
- layer: root stack layer 1, preserving the existing stack-reversal semantics;
- clip: the published front window for each row. If front affine construction was rejected, use the portal edge's projected candidate window, matching current `publishDepth()` behavior.

Adjacent portal jobs with the same destination and entry line are merged. Each job renders the destination boundary chain once, excludes the entry line, clips every candidate against the front window, and publishes BG3/front-or-back lighting only inside that span. It never follows a second portal.

`World::Render()` retains composition conflict handling, window masks, row-160 blank state, diagnostics publication, and lighting invalidation. `RenderFrame`, `LightingFrame`, palette/effect frames, DMA layouts, and HBlank code do not change.

### 2.4 Fixed storage and hot-path layout

Use compile-time bounded scratch storage; no heap, recursion, dynamic initialization, or STL containers enter runtime code.

Expected scratch components:

- 16 projected edges;
- 34 row events;
- 16 active edge indices/order entries;
- per-active-edge horizontal `RationalStepper` state;
- up to 160 compact visibility runs.

Keep one reusable scratch object per `rasterizeView()` invocation so front and back jobs reuse memory instead of nesting large arrays. Measure stack usage with an ARM `-fstack-usage` build; require the `rasterizeView()` frame to stay below 4 KiB and at least 50% below the existing path. Do not move scratch to target-specific global state merely to pass the stack gate.

Introduce a small `LayerLineSetup` containing run-invariant affine values (`cameraOffsetScaled`, U bounds/width, and material V bounds). Refactor `buildLayerLine()` to consume this setup plus per-row lambda/localV/window. This removes repeated checked products and material lookups without changing PA rounding, U clamping, or 16-bit affine-reference validation.

Remove the old runtime-only machinery after differential equivalence is established:

- BSP traversal stack in `rasterizeView()`;
- `PortalRow[160]` and `PortalCandidate[160]`;
- `selectSegment()` and `publishDepth()`;
- render-time iteration over `map.segs`/`map.nodes`.

Retain `Seg`, `BspNode`, `root`, compiler BSP generation, and structural viewer rendering because they remain an authoring/debug representation. Document explicitly that they are not the production visibility path.

## 3. Implementation sequence

### Stage A — Freeze evidence before changing schema

1. Run `make generate`, `make check`, `make viewer-test`, `make viewer`, `make main.gba`, and `make check-gba-link`.
2. Capture raw `RenderFrame`, `LightingFrame`, diagnostics, and preview pixels for the pose matrix below using the current renderer.
3. Run the existing Doorway mGBA scenario and retain its reviewed screenshots/hashes.
4. Measure the current cycle/cadence baseline with the same profiler and positions used for final acceptance.

These artifacts are comparison inputs, not checked-in alternate renderer data.

### Stage B — Add generated boundary chains without changing rendering

1. In `tools/compile_map.py`, construct and validate the one-to-one boundary-linedef array after canonical linedefs are known.
2. Bump canonical schema 3 to 4; emit the array in JSON/header and add analysis counts.
3. Extend `bsp::MapData`, `bsp::validateMap()`, and the generated initializer.
4. Update viewer TypeScript schema decoding and its schema-version/reference tests. Structural BSP display remains unchanged.
5. Regenerate all checked-in products and prove determinism by running `make generate` twice with no content difference.

### Stage C — Implement span selection behind host differential coverage

1. Add `projectLinedef()`, exact rational-depth comparison, row-event construction, active ordering, projected-window sweep, and run coalescing in `game/BSP.iwram.cpp`.
2. Keep the new selector internal to the shared renderer. During development only, a host test may call both old and new selectors; do not ship a compile flag or fallback.
3. Add run-level affine setup and output emission, preserving anchor phase, rounding, clamps, window packing, lighting attribution, rejected-hit accounting, and row-160 blank state.
4. Add front portal-job construction and one-depth destination rendering.
5. Switch `rasterizeView()` to the new path.

### Stage D — Differential correction and clean removal

1. Compare every baseline pose row-by-row and field-by-field: flags, both affine layers, both windows, both lighting entries, diagnostics, and rendered pixels.
2. For a mismatch, log the row, old/new linedef, exact rational depths, Q16 interpolated lambdas, window bounds, side, sector, and portal entry. Fix implementation drift.
3. Permit a changed winner only when the exact rational trace proves the old winner was farther. Inspect the rendered pixel delta and update the independent oracle to the exact rule. No other golden movement is accepted.
4. Once equivalence/corrected-invalid selection is proved, delete the legacy traversal/candidate path and all temporary dual-render instrumentation.

### Stage E — Optimize only against measured hotspots

Profile first. Apply optimizations in this order only if the 260,000-cycle gate is missed:

1. Hoist event-band active-set construction and depth order so no row rebuilds or sorts it.
2. Cache `surfaceFor()` and `LayerLineSetup` per winning run.
3. Merge adjacent portal jobs and reuse projected destination chains when `(destination, enteredThrough, row band)` permits it.
4. Inline only profiler-confirmed tiny helpers in the IWRAM translation unit; verify code-size impact after each change.
5. If exact 128-bit comparison dominates, cache comparison keys per event band. Do not replace it with lower-precision ordering.

Do not weaken row accuracy, remove the back layer, synthesize a lighting pattern, expand IWRAM blindly, or move work to SDL/Wasm-only code to meet the budget.

### Stage F — Documentation and final cleanup

Create `docs/rendering.md` and update the stale runtime-path lines in `docs/lighting.md`. Regenerate mGBA scenario addresses after the final ELF layout, inspect screenshots, then remove all transient profiler scripts/captures from `.omp/skills/mgba-development/work/`.

## 4. Profiling plan

### 4.1 Pose matrix

Use production `main.gba`, the Doorway spawn/reset path, and deterministic controller actions. Measure:

- spawn in sector A;
- the concave part of sector B;
- immediately before and after the B→C portal;
- the last room;
- pitches −25°, 0°, and +25° at FOV 60° for each position;
- FOV 30° and 90° at the B→C threshold;
- X offsets −7.5, 0, and +7.5 at the threshold to exercise clipped/off-axis layer windows.

The same camera raw values feed host differential tests and mGBA profiling.

### 4.2 Measurements

Use mGBA's cascaded Timer0/Timer1 around ELF-resolved function entry/return addresses. Timers continue through IRQs, so results include real HBlank interference.

For each pose:

- discard 8 warm-up frames;
- collect 120 `Game::Render()` samples;
- report minimum, median, p95, and maximum;
- separately profile `World::Render()`, visibility selection, run emission, `buildLightingOutput()`, and frame flip when the total misses budget;
- count new `rendererDiagnostics.frame` values over 120 VBlank intervals;
- retain a scanline histogram of raster work to detect a single pathological band hidden by the aggregate.

Also record:

- IWRAM bytes and forbidden helper results from `make check-gba-link`;
- `.su` stack usage for `rasterizeView()` and `World::Render()`;
- ROM delta for the 22-entry chain and new code;
- HBlank DMA/IRQ cost, which should be unchanged because frame publication formats are unchanged.

### 4.3 Hard gates

- Worst observed `Game::Render()` sample across the matrix: ≤260,000 cycles.
- Cadence: ≥119 new rendered frames per 120 display frames at every standard pose; no alternating 30 Hz update pattern.
- IWRAM: below the existing 28 KiB audit limit, with no forbidden runtime helper.
- `rasterizeView()` stack: <4 KiB and at least 50% smaller than baseline.
- HBlank streams: still 35 EWRAM halfwords and within the documented 272-cycle HBlank budget.
- Output: byte-identical baseline or an individually proven old-depth-selection correction.

A build that passes host tests but misses cycle, cadence, stack, or link gates is not complete.

## 5. Test plan

### 5.1 Map compiler and generated ABI

Extend `tools/test_compile_map.py` to cover observable schema contracts:

- deterministic schema-4 chain emission in polygon order;
- shared portal membership in both sector chains;
- concave simple polygon acceptance;
- missing boundary linedef rejection;
- duplicate/ambiguous boundary linedef rejection;
- incident linedef not represented by the polygon rejection;
- self-intersecting/overlapping polygon rejection;
- 17-edge sector capacity rejection;
- invalid generated range/endpoint rejected by `bsp::validateMap()`.

Run `make generate` and confirm generated JSON, analysis, header, and map image are committed together.

### 5.2 Renderer contracts

Keep `tests/renderer_tests.cpp` independent from the generated chain algorithm. Refactor its reference rasterizer to scan canonical linedefs directly, compute exact nearest depth, apply the same near-plane and half-open window rules, and follow at most one portal. It must not consume `sectorBoundaryLinedefs` to decide visibility; otherwise a bad generated chain could agree with itself.

Cover:

- every baseline pose in the profiling matrix;
- all rows at pitches −25°, 0°, +25° and FOV 30°/60°/90°;
- front-only, front+back, empty, and composition-conflict rows;
- exact left/right window boundaries at screen edges and doorway edges;
- canonical tie behavior at shared vertices;
- off-axis X positions where a near boundary window is clipped out;
- entry-line exclusion and no second portal traversal;
- concave sector B visibility runs;
- affine PA/X/Y and texture V continuity across a run boundary and a 16-row anchor boundary;
- lighting sector/group stability when a surface moves BG3→BG2 across a portal;
- row 160 remains all-zero publication padding;
- existing frame/storage ABI static assertions remain unchanged.

Run ASan-enabled `make check` after the narrow renderer executable passes.

### 5.3 Viewer and visual verification

- Update `tools/bsp-viewer/src/model.test.ts` for schema 4 and invalid chain references.
- Run `make viewer-test` and `make viewer`.
- Serve through `tools/bsp-viewer/serve.py`, drive the production Wasm preview in Chromium, and inspect spawn, concave B, B→C, last room, pitched, wide-FOV, and off-axis views.
- Compare captured pixels to the frozen baseline. Inspect every changed screenshot before touching a golden hash.

### 5.4 GBA verification

Run, in order:

```bash
make generate
make check
make viewer-test
make viewer
make main.gba
make check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
```

Then run the Doorway mGBA scenario and the cycle/cadence matrix. Confirm no scanline/window tearing, correct BG2/BG3 transparency, stable lighting through portals, and unchanged DMA destinations/counts.

## 6. Documentation changes

`docs/rendering.md` will document:

- the YZ-profile/X-layer coordinate model;
- canonical sector boundary-chain generation and capacity limits;
- projection, row events, exact depth ordering, half-open horizontal clipping, and run coalescing;
- BG2 front/BG3 back publication and one-portal limit;
- fixed-point formats, 16-row anchor phase, PA/X/Y/V rounding, and why exact depth comparison is separate from affine interpolation;
- scratch/IWRAM/stack/DMA constraints;
- measured cycle/cadence table for the final implementation;
- commands and visual acceptance poses.

`docs/lighting.md` lines describing `rasterizeView()` will change from “traverses the shared BSP” to “renders generated sector boundary runs,” while retaining the authored-sector lighting invariant and unchanged palette/effect/DMA behavior.

## 7. Expected file groups

- Generated contract: `game/BSP.hpp`, `tools/compile_map.py`, `tools/test_compile_map.py`, `game/generated/doorway.{json,analysis.json}`, `game/generated/doorway_map.gen.hpp`.
- Runtime: `game/BSP.iwram.cpp`, `tests/renderer_tests.cpp`.
- Viewer schema: `tools/bsp-viewer/src/model.ts`, `tools/bsp-viewer/src/model.test.ts`.
- Documentation: new `docs/rendering.md`, updated `docs/lighting.md`.

No map authoring change, hardware publication ABI change, new renderer target, or permanent profiler artifact is planned.