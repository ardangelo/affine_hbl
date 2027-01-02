# From a sector to a frame

[World::Render](../game/render/Renderer.iwram.cpp) receives a camera, world and writable output pages. The gameplay and inspection paths share the page layout, actor admission and publication rules.

## Last Copy gameplay

[ElbowRaster.hpp](../game/render/ElbowRaster.hpp) projects the folded route. Each scenery column stores the depth of nearby walls, lintels and counters before actor admission. The vendor draws into the visible part of the stall. Static props are already in the elevations. BG2 supplies the plane behind transparent pixels. The wall layer uses twelve doubled affine objects for 120 × 80 samples. A turn also reduces the plane and actor sampling resolution. The HUD stays native.

[Spectrum](lighting.md) writes 8bpp wall tiles with orientation-dependent colors. Exposure writes 4bpp wall tiles. Both consume the same floor plan. Spectrum resolves [exterior profiles](architecture.md#exterior-profiles-on-spectrum) at half the colour sample width. [RunnerArt.hpp](../game/render/RunnerArt.hpp) selects a pose and its sight anchors. Cartridge uses lossless packing and Longplay uses a reduced dictionary. The [GBA tile stream](gba.md#gameplay-player) and software sampler resolve the selected pose before the final composition.

## Plane projection

[PlaneProjection](../game/render/PlaneProjection.hpp) sets up the affine windows and projects rows for arbitrary headings. At a landing the two decks may appear in one row. BG2 and BG3 have separate origins, depths and light groups. Both use [PlaneAtlas](../game/render/PlaneAtlas.hpp) to place the tiles in world coordinates. Anchor the roof separately where crossing P08 changes the floor origin.

For Spectrum on GBA, [AxialPlanes](../game/render/AxialPlanes.hpp) handles cardinal headings in the supported horizon range. The Thumb driver groups rows with the same origin and height. The ARM loop combines the general path's projection, lighting, depth and page selection. Keep its register writes and rounding equivalent to the shared C++ path. Verify changes on both axes, both decks and a turn across the landing.

Spectrum picks a paving window from the centre of the nearest visible floor row. From row 96 down, a scanline can use twice or four times the base resolution if its projected footprint warrants it and both ends fit. Retain the underlying world position and depth when changing scale. Apply the same eligibility test on each layer. The GBA binds only changed map windows at a successful page flip. The software sampler reads the page's selections directly.

## Inspection and private profiles

Cartridge inspection, the structural viewer’s Engine Preview and private maps use the general renderer. A full submission follows this path.

```text
locate eye → project boundary chains → clip portal windows → reserve walls
           → finalize row masks and depth → admit actors → try shadows
Game::Render → resolve palette and effects → publish at VBlank
```

## Geometry

Each build uses one BSP-authored YZ profile extruded across logical X layers. The compiler derives ordered sector boundary chains. Runtime walks those chains and openings directly. The full partition tree remains available for validation and the structural viewer.

1. [Projection](../game/render/Projection.cpp) computes the forward and up basis, focal distance and horizon from pitch and vertical FOV.
2. [Geometry](../game/render/Geometry.iwram.cpp) projects sector edges to row intervals. It evaluates competing spans, maps material coordinates and records window bounds, surface lighting and forward depth. The projected-sector cache can reuse work across lateral movement.
3. Doorways restrict child rows and horizontal bounds to the parent window. BG2 carries the front layer, BG3 the optional rear. A nested back span must fit the front. A containment failure increments `compositionConflicts` and discards the bad back span. Palette index zero reveals the layer behind.
4. [SideWalls](../game/render/SideWalls.cpp) builds affine OBJ strips. Where the jamb meets the next side plane a joined strip can cover the surround and adjacent wall together. It must fit before BG3 can be reassigned.
5. [Portal](../game/render/Portal.cpp) paints more distant scenery into one writable BG tile page. In the four-room castle fixture the C view uses 64×48 samples below 60° FOV and 32×24 at 60° or wider. The terminal D view uses 32×48. Geometry, tile packing and actor clipping share [generated layout descriptors](../tools/portal_views.py). Only one page is live per submission. The view ID distinguishes equally sized pages. Sprite clipping uses the same aperture coordinates and checks the last room’s wall and flat tints inside a nested page. Both software depths sample the same elevations as the live walls. Per-column intersections share scratch storage with geometry and sprites. Each row tests its wall or flat hit before using the side sample. See [map limits](maps.md).

### Extended profiles

For longer chains and forks, [graph_plan.py](../tools/graph_plan.py) assigns contiguous tile ranges to software views. Two views may alias tiles only if their sets of possible eye sectors are disjoint. The two live layers stay on BG2 and BG3. Software views use full resolution. Only source rows sampled by BG3 are written. Each page remembers completed rows per opening while eye XYZ and root sector stay fixed. Changing pitch or FOV can expose new rows without repainting the rest. Unused bytes in a page have no display or occlusion meaning.

The CPU source cache is separate from the writable aperture. Resident chambers cost 128 bytes per texel of width for a gate and packed floor/ceiling pair. For graphs with software faces at most 32 texels wide, the compiler can share a slot between rooms that never need it from the same eye sector. It chooses this strategy only when the estimated cache is smaller. Each slot uses 192 bytes per texel of maximum width and a 28-byte owner and row mask record. On an owner change, [Textures.cpp](../game/assets/Textures.cpp) invalidates all rows and reads just the requested rows from the static BG tiles. The software hosts read the matching generated tiles. Teleports and reverse traversal require no prefetch.

A fork in the front room splits the wall strips by row. Only a 16-row word straddling the split needs sampling twice. A fork on BG3 uses separate tile ranges for each arm. The software sampler normalizes both entrances to the merged room's full cross-section. The sprite pass intersects live cuts for each route before testing objects. For a merge it selects the route covering the current row. Distant wall and flat tints distinguish adjacent software depths.

Each geometry slot has its own reuse key covering the view sector, XYZ, pitch and FOV. A match preserves its rows, depths, wall matrices and tile prefix. Moving actors and shadows are rebuilt every publication. If future gameplay changes a surface or sector light, invalidate both reuse records and any affected projection cache.

## Sprites

[emitActors](../game/render/Sprites.cpp) owns the following passes. [Objects.hpp](../game/render/Objects.hpp) defines the shared hardware limits, matrix interning and tile reservations.

| Pass | Rule |
| --- | --- |
| Project | Sort reachable slots by increasing Z, preserving slot order for ties. Resolve the facing, mirror, pivot, lighting bank and quantized affine transform. Keep visible bounds even when the pivot is offscreen. |
| Classify | Test opaque row masks against wall planes, portal entrances, the sampled aperture and final layer depths. Completely hidden objects cost no OBJ resources. |
| Mask | Use a native affine sprite for a clear fit. For a cut, remove hidden source texels. Repair visible samples that shared a removed texel with smaller pieces. Large images share a projected grid. |
| Admit | Reserve walls first. Charge each actor against entries, matrices, fragment words and every covered scanline. A failed actor rolls back the whole allocation. Later candidates can still fit. |
| Add contacts | Try floor ellipses for admitted actors only. The radius follows the full opaque width before clipping, capped at 64 screen pixels. The floor under the pivot anchors a hovering object's shadow. |
| Assemble | Place actor attributes ahead of walls in OAM for overlap priority. Preserve the independent interleaved matrix words. |

[SpritePlan](../game/render/Sprites.hpp) defaults to no priority slots and zero overlay reservations. After walls, the subject and focus get first choice of resources. Assembly restores depth order. Occlusion and allocation limits still apply. The subject lift offsets a cropped image without moving the actor. `peakCycles` includes reserved row cycles. `entries` excludes the HUD prefix added at publication. Inspect published OAM to measure the final cost.

Extended profiles bound each actor by the union of its active route intervals before testing pixels. Merges still test gaps between arms. In profiles where the authored population alone could exhaust a row with 64-pixel affine boxes, the compiler includes a fallback for an unmasked projection fitting 8×8. If the affine charge fails, one ordinary tile can reproduce the same samples for eight row cycles. Large nearby actors and overlapping walls can still force drops. See [crowd measurements](memory-results.md).

`visibleObjects` counts projections before the final visibility test. `admittedObjects` counts emitted actors. `droppedObjects` counts allocation failures. A hidden object or omitted optional shadow does not count as a dropped actor. `visiblePrimitives` includes actor pieces and shadows. `entries` also includes wall strips.

See [lighting](lighting.md) for blending, [GBA](gba.md) for hardware budgets and [testing](testing.md) for measured limits.
