# Doorway sprites and measured limits

Doorway has eight active things. Two armored sentries patrol the dark hoist and the bright spillway. A wraith crosses the first gate and another floats above the throne room carpet. Two animated braziers, an urn and a crystal beacon give stationary points of reference. See the [indexed sheet](../gfx/lava-castle/actors.png) and [map placements](../maps/doorway.json).

**Shadows start enabled.** Press L and R together on GBA, A and S together in SDL, or use Shadows in the browser. Press the pair once more to turn them back on. Each shoulder button still controls height on its own. Start resets the scene. Select cycles through the three fields of view.

## What fits

Run `make sprite-probe` for the crowd and seeded camera sweeps. The shared renderer charges 1,210 OBJ cycles per line, 128 entries and 32 independent matrices. The fixed simulation pool has 32 slots. The first limit in the crowd test was scanline time.

| Requested | Admitted on one row | Peak cycles | Admitted on two rows | Peak cycles | Repeats in 120 refreshes, one / two rows |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 0 | 572 | 0 | 572 | 0 / 0 |
| 1 | 1 | 710 | 1 | 710 | 0 / 0 |
| 4 | 4 | 1,060 | 4 | 848 | 0 / 0 |
| 8 | 5 | 1,198 | 8 | 1,124 | 0 / 0 |
| 16 | 5 | 1,198 | 10 | 1,208 | 0 / 60 |
| 32 | 5 | 1,198 | 10 | 1,208 | 60 / 60 |

The camera is stationary at (0, 0, 1.5), looking level at 90°. The actors at Z = 11.5 repeat sentry, brazier, wraith and urn across eight X positions. Their centers are at Y = 0 or ±5.25. The strips alone cost 572 cycles and 26 entries. This synthetic layout has no eligible shadows. Later actors overlap earlier ones. Admitted counts include overlapping objects. Smaller images, different strips and other row distributions change these limits.

The host probe measures resource counts. The repeats column is a separate mGBA run with the same layout written to the live pool at refresh 65. Count adjacent equal display indices on refreshes 91–210. This includes the cost of rejecting excess actors and reuses stationary geometry.

### Camera sweep

The probe uses seed 74623, 30,000 poses in A and B, horizontal and vertical offsets, pitch up to ±30° and 30°, 60° and 90° FOV. Actors have their initial states and shadows are enabled. The probe decodes every OAM entry independently to check the busiest line and the number of distinct matrices.

| Per frame | Median | p95 | Maximum |
| --- | ---: | ---: | ---: |
| Projected actors | 5 | 8 | 8 |
| Admitted actors | 4 | 7 | 8 |
| Optional shadows | 1 | 3 | 5 |
| Actor entries including shadows | 11 | 51 | 121 |
| Wall entries | 11 | 21 | 26 |
| All matrices | 7 | 12 | 16 |
| Busiest line, OBJ cycles | 984 | 1,194 | 1,210 |
| Actor fragment bytes | 1,472 | 4,096 | 6,144 |
| Total streamed OBJ bytes | 5,312 | 7,488 | 11,072 |

The maxima occur in different frames. Of 30,000 poses, 4,945 dropped at least one actor. There were 8,863 refusals for line cost, 57 for fragment space, 52 for entries and zero for matrices. Occlusion and optional shadow omissions are counted separately from resource failures. The pass admitted 19,548 masked actors. At spawn the browser reported seven admitted actors, four shadows and 952 cycles. Disabling shadows reduced the peak to 868 and freed three matrices.

### Display timing

In mGBA, wait 100 refreshes at spawn and hold Up for 600 at the default 60° FOV. The display index changed 259 times, about 26 new frames per second, with 341 repeats. The longest gap between updates was three refreshes. The old two-actor walk had eight repeats. Movement advances once per submitted frame, so the heavier scene covers less ground in this interval. Pitched close passes at 30° can be slower still. This remains a CPU performance limitation. The stationary cache cannot help during movement.

A separate instruction trace measured the end of the final DMA setup in `programDisplayedFrame` from the start of VBlank. The latest completion on the walk was 21,592 cycles, at VCOUNT 177. Forcing 128 entries, 32 matrices, 6 KiB of walls, 6 KiB of fragments and 48 BG tiles together for one publication finished at 38,245 cycles, VCOUNT 191. This tests transfer time only. A repeated frame rearms the four streams without uploading another page. These are emulator measurements. Physical hardware remains untested.

## Frame construction

1. `Game::Simulate` moves the camera and advances the pool on 30 Hz game ticks. Each enemy has two strides and five authored directions. The compiler resolves three mirrored aliases and records pivots, trimmed bounds, row opacity bits and 1D tile offsets for each patch. Index zero stays transparent.
2. `World::Render` resolves the BSP, BG windows, depth, entrance intervals and wall strips before actors. Each persistent buffer may reuse its geometry when the sector, position, pitch and FOV match. Actor projection and admission run again on every submission.
3. The actor pass sorts reachable IDs once by increasing Z, then ID. Upright images have constant Z. A pitched view uses independently projected endpoints and shear. Bounds come from the quantized transform, so a pivot outside the viewport can still contribute visible pixels.
4. A clear silhouette uses one affine OBJ. Otherwise, the pass intersects opaque rows with the side planes, depth and each gate on the route. Joined jambs use the wall sampler's grid. Software portals use BG3's sampled aperture and the D palette tags inside the C image. The reduced aperture paints all 24 pixel rows in its 12 tiles.
5. Near images use shifted source tiles on one common 64-pixel grid. The transform maps each grid step to an integer source displacement. Texels sampled on both sides of a cut are removed from the affine image and repaired inside the visible interval with plain 8×8 screen tiles. These cost eight cycles and no matrix. An unsuccessful actor rolls back all its entries, matrix allocations, fragment space and row charges. Geometry stays intact.
6. Shadows use a shared 16×16 disc projected onto the supporting floor under the pivot, including for floating enemies. The affine scale flattens the disc with distance. A shadow is skipped if its floor footprint is obstructed, crosses a screen edge, lies inside a software portal or exceeds remaining resources. All admitted actors precede shadows and wall strips in OAM.
7. VBlank uploads the active attributes, any extra interleaved matrix components, the contiguous wall and fragment page, the portal tiles and lighting for one buffer. Stale entries are disabled. The four HBlank streams and the 160-row frame ABI are unchanged.

## Memory and checks

Using the previous artwork, matrix sharing reduced the observed peak from 28 matrices to seven with the same 1,188-cycle peak. The new 24 native 32×32 images use 12,288 OBJ VRAM bytes and 6,202 packed bytes. The disc brings those totals to 12,416 and 6,270. The previous 22 patches used 11,264 and 1,148. The two 6 KiB streaming allowances leave 8,064 bytes free in OBJ VRAM. Run `python3 tools/renderer_budget.py` for the packing breakdown.

`make check` compares 82,863 expected opaque pixels at integer zooms across the jambs, a nearer step and offscreen pivots. There were zero missing and zero leaked pixels in those poses. Additional tests check both software aperture resolutions, nested D visibility, stationary reuse against a fresh render, alpha, stale OAM retirement, high matrix IDs and crowd rollback. The independent mask count covers the selected poses only. Use the Doorway and portals scenarios under `.omp/scenarios` for the moving GBA captures.
