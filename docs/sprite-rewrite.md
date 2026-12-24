# Proposal for replacing the sprite renderer

Start before the next renderer optimization pass. Wall visibility, actor occlusion, and scanline cost all depend on the shape and placement of sprites. The current crate and moving billboard are useful regression fixtures until the first replacement can cross the doorway. The new artwork and runtime described below are proposed work.

## What the existing demo measures

The host probe uses 30,000 seeded poses in A and B at 30°, 60° and 90° FOV, including pitch and lateral offsets. It projects the two actors in their initial states. These are distributions per frame, except for the last row, which measures the busiest scanline in each frame.

| Resource | Median | p95 | Maximum |
| --- | ---: | ---: | ---: |
| Actor entries | 1 | 4 | 4 |
| Wall entries | 9 | 15 | 24 |
| Matrices allocated today | 10 | 18 | 28 |
| Distinct wall transforms | 2 | 2 | 3 |
| Distinct transforms including actors | 3 | 6 | 7 |
| Charged OBJ cycles on busiest line | 552 | 976 | 1,188 |

These maxima can occur in different frames. The current renderer assigns one matrix per entry. Exact transform sharing alone fits all measured cases into seven of 32 matrices. It saves no scanline cycles. At the observed peak just 22 cycles remain under the 1,210 limit. Even an 8-pixel affine object costs 26 by the existing model.

The engine flagged 14,259 of 37,368 submitted actor primitives as exceeding the hardware box. This counts faces and billboards whose projected extents exceed double size. It cannot tell how many opaque pixels were actually lost. Run the same probe after each stage.

```bash
g++ -std=c++17 -O3 -I. -DSYS_SDL -DRENDER_BENCHMARK \
  tools/probe_portal_coverage.cpp game/{BSP.iwram,World,World.iwram,Sprites,SideWalls,Portal}.cpp \
  math/division.iwram.cpp -o /tmp/doorway-coverage
/tmp/doorway-coverage
```

## First change to land

Split active OAM entry count from matrix count. Keep the old art for this one comparison. Give the wall planner fixed matrix IDs for the right strip, flipped left strip and its narrow variant. Each uses PA = PD = 0, PB = 128, and PC = 128, −128 or −127. Preserve the latter's sampling correction. Use exact equality for actor matrix sharing initially.

Change the allocator, both emitters, VBlank upload, software sampler and budget tests together. Attributes occupy halfwords 0–2 per entry. Matrix components occupy halfword 3 every four entries. Upload all active attributes, retire stale objects, and write every used matrix even when it extends past the active entry count. Verify this with 40 entries sharing two matrices, then one entry using a high matrix ID, then an empty frame. Keep the published frame ABI and the four HBlank streams.

## Removal order

1. **Remove the center-point priority decision.** `finalizeObjPriorities` samples one clamped point for an entire primitive. A foot behind a stair, a shoulder at a jamb and a head beneath a lintel can require different visibility on the same sprite. Preserve the priority values as a fast path only after checking the covered silhouette.
2. **Remove box faces and the generic plane builder from the actor path.** The crate can project three faces independently. Each fit approximates perspective, carries its own center depth and can clip independently. Use a solid prop in the world model with a directional image. Author structural cover as map geometry when it must occlude other objects like a wall.
3. **Replace the 32×32 special case, its early center cull, and double-size cropping.** Reject using projected opaque bounds. A nearby object's center can be offscreen while its silhouette still fills half the display.
4. **Remove the two sorts, per-object three-face scratch array and unconditional actor-first reservation.** Keep deterministic nearest-first ordering by depth then actor ID. Share one interval budget between walls and admitted actors. Drop the hard-coded actor count heuristic in `advanceRows` once the planner can compare actual costs.
5. **Retire `gfx/demo-sprites.png`, the box-specific patch schema and the old map fixtures.** Switch the compiler, Doorway data, mirrors and tests in one change. Keep the fixed-size object pool, 30 Hz state ticks, sector lookup, input, fixed-point projection utilities, palette conventions and double buffering.

## Replacement frame

- **Simulate.** Advance objects on game ticks. Collect live IDs by sector. Keep camera-relative projection and drawing at every display refresh.
- **Render geometry first.** In the shared renderer, record the entry and exit spans of the actual portal chain while producing BG windows. Keep the final depth rows. A window alone is insufficient because opaque gate texels and the software aperture can be inside it. Record the projected sidewall boundaries as well. Reserve the geometry needed to close the scene before admitting actors.
- **Project candidates.** Reject unreachable sectors and objects wholly outside the frustum. Start with one foot-anchored, camera-facing upright image. Compute forward depth, screen position and projected size from the same reciprocal. For pitch, project head and foot independently and derive the shear between them. Use the authored pivot and opaque bounds for clipping. Reuse the sector light curve at the actor's depth.
- **Resolve visibility.** Intersect each projected opaque run with the entrance spans along its sector path. Test the resulting rows against the nearer tread, gate and sidewall boundaries. For ordinary BG geometry one priority may already give the right result via tile transparency. Prove that it works across the visible rows. A rear actor in a software portal needs the aperture mask even when the entire room is a single BG3 texture. Clip the actor before emission so its pixels cannot cover the solid surround.
- **Emit.** Use one affine OBJ for a fitting silhouette with a uniform priority. For a partially hidden or oversized actor, try independently placed pieces from the same source with a common world pivot. Where a boundary still crosses a piece, rasterize just the affected visible region into a bounded scratch tile page with transparent zero. Do not also draw an unmasked original underneath it. Order overlapping OBJ pixels near to far. A hidden actor must not win OBJ selection and then disappear behind a BG, punching a hole in a wall OBJ.
- **Publish.** Stage tile changes, attributes, transforms and palettes for the same frame. Reuse the existing VBlank transfer point. Test incomplete uploads and repeated display frames. Keep one shared visibility and draw implementation on GBA, SDL and Wasm.

## First art and budget experiment

Use a stationary iron brazier and a walking armored sentry with a bright visor. Give the brazier a foot pivot and two flame poses. Give the sentry asymmetric details to catch incorrect facing, five authored directions mirrored into eight where appropriate, and two stride poses. Start with native 32×32 indexed art. Compile trimmed bounds, row opacity runs, anchors, facing aliases and tile offsets offline. Keep transparency at index zero. Verify the base and the moving silhouette in dark B and bright C.

Twelve unique 32×32 4bpp images cost 6,144 bytes uncompressed. The existing 22 patches use 11,264 bytes of OBJ VRAM but compress to just 1,148 bytes in the image. Richer art may cost more multiboot space even with fewer poses. Measure both. Keep this first set resident. A 32×32 masked patch costs another 512 bytes per upload. Start with a pooled limit of two such patches per frame and measure VBlank before increasing it. Larger near views need padded source pieces or screen-resolution fragments. Splitting geometry alone does not remove the affine double-size bound.

Test 0, 1, 4, 8 and 16 actors both spread apart and aligned on one scanline. Include a strafe past each jamb, a floor step, a gate transition, actors overlapping each other and wall strips, and a near pass with the pivot outside the viewport. Compare to a host reference mask for lost and leaked opaque pixels. Log display repeats, projected and admitted actor counts, fallback bytes, matrix count, worst row and drops by reason. Measure the empty scene and the first real sentry before choosing which subsystem to optimize next.
