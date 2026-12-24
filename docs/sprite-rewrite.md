# Doorway sprites and measured limits

Doorway has eight active things. Two armored sentries patrol the dark hoist and the bright spillway. A wraith crosses the first gate and another floats above the throne room carpet. Two animated braziers, an urn and a crystal beacon give stationary points of reference. See the [indexed sheet](../gfx/lava-castle/actors.png) and [map placements](../maps/doorway.json).

**Shadows start enabled.** Press L and R together on GBA, A and S together in SDL, or use Shadows in the browser. Press the pair once more to turn them back on. Each shoulder button still controls height on its own. Start resets the scene. Select cycles through the three fields of view.

## What fits

Run `make sprite-probe` for the crowd and seeded camera sweeps. The shared renderer charges 1,210 OBJ cycles per line, 128 entries and 32 independent matrices. The fixed simulation pool has 32 slots. The first limit in the crowd test was scanline time.

| Requested | Admitted on one row | Peak cycles | Admitted on two rows | Peak cycles | Repeats in 120 refreshes, one / two rows |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 0 | 572 | 0 | 572 | 0 / 0 |
| 1 | 1 | 710 | 1 | 710 | 0 / 0 |
| 4 | 4 | 1,060 | 4 | 996 | 0 / 0 |
| 8 | 5 | 1,198 | 8 | 1,208 | 0 / 0 |
| 16 | 5 | 1,198 | 10 | 1,208 | 0 / 0 |
| 32 | 5 | 1,198 | 10 | 1,208 | 0 / 0 |

The camera is stationary at (0, 0, 1.5), looking level at 90°. The actors at Z = 11.5 repeat sentry, brazier, wraith and urn across eight X positions. Their centers are at Y = 0 or ±5.25. The strips alone cost 572 cycles and 26 entries. The renderer fits up to four shadows after reserving the actors. Later actors overlap earlier ones. Admitted counts include overlapping objects. Smaller images, different strips and other row distributions change these limits.

The host probe measures resource counts. The repeats column is a separate uncapped mGBA run with the same layout written to the live pool at refresh 65. Count adjacent equal display indices on refreshes 91–210. This includes the cost of rejecting excess actors and reuses stationary geometry.

### Camera sweep

The probe uses seed 74623, 30,000 poses in A and B, horizontal and vertical offsets, pitch up to ±30° and 30°, 60° and 90° FOV. Actors have their initial states and shadows are enabled. The probe decodes every OAM entry independently to check the busiest line and the number of distinct matrices.

| Per frame | Median | p95 | Maximum |
| --- | ---: | ---: | ---: |
| Projected actors | 5 | 8 | 8 |
| Admitted actors | 4 | 7 | 8 |
| Optional shadows | 1 | 5 | 7 |
| Actor entries including shadows | 12 | 51 | 121 |
| Wall entries | 11 | 21 | 26 |
| All matrices | 7 | 13 | 17 |
| Busiest line, OBJ cycles | 1,010 | 1,194 | 1,210 |
| Actor fragment bytes | 1,472 | 4,096 | 6,144 |
| Total streamed OBJ bytes | 5,312 | 7,488 | 11,072 |

The maxima occur in different frames. Of 30,000 poses, 4,945 dropped at least one actor. There were 8,863 refusals for line cost, 57 for fragment space, 52 for entries and zero for matrices. Occlusion and optional shadow omissions are counted separately from resource failures. The pass admitted 19,548 masked actors. At spawn the browser reported seven admitted actors, five shadows and 942 cycles. Disabling shadows reduced the peak to 868 and freed four matrices.

### Display timing

**Keep the two-refresh default for gameplay.** A+B toggles uncapped publication on GBA, Z+X on SDL. Holding either pitch key alone still looks up or down. The default gives 29.86 updates per second when work fits in 561,792 cycles. Uncapped mode publishes at the first available VBlank, up to 59.73 Hz. Both modes use the same sprites, resolution, lighting, masking and shadows.

With a production ROM, its matching ELF and the configured headless mGBA, run `python3 tools/profile_renderer.py --pacing --out /tmp/pacing.json`. Each route starts from reset, warms up for 100 refreshes and counts intervals between display-index changes. The clock is 16,777,216 Hz and each refresh takes 280,896 cycles. The FOV and pitch routes include the time spent changing the view.

| Route | Default FPS | Uncapped FPS | Default gaps of 2 / 3 refreshes | Uncapped gaps of 1 / 2 / 3 |
| --- | ---: | ---: | ---: | ---: |
| 60° walk from Z = 4 to 64 | 29.86 | 42.77 | 239 / 0 | 207 / 136 / 0 |
| 30° walk | 29.86 | 47.41 | 254 / 0 | 299 / 105 / 0 |
| 90° walk | 29.86 | 41.39 | 247 / 0 | 191 / 152 / 0 |
| Approach and strafe | 29.86 | 30.14 | 109 / 0 | 2 / 108 / 0 |
| Look down about 6° and advance | 29.03 | 33.35 | 165 / 10 | 52 / 139 / 10 |

The previous eight-actor build took a median 449,793 cycles and a maximum 771,216 on the level 60° route. Its camera advanced once per publication, averaging about 26 FPS. The new default measured 325,097 and 490,877 cycles respectively from VBlank to the first wait, including simulation and display setup. The route covers the same distance with a different sampling interval. All 5,480 matched host poses (480 level and 5,000 randomized) had identical composed pixel hashes and actor counts across the two builds with shadows disabled.

An instruction trace separated geometry from the remaining work, including the two overlay loads in their respective phases. On the level walk, geometry peaked at 285,666 cycles and the rest peaked at 212,079. Forcing a VBlank between them would have overrun one of 240 sampled updates. On the pitched route, 37 geometry phases and 13 remaining phases exceeded one refresh, overlapping on seven updates. A fixed split would miss 43 of 175 deadlines. Sharing the two refreshes missed ten. These split estimates use the measured phase durations before any extra synchronization overhead.

Across the 96 paths in `tools/wall_stress_inputs.txt` (60 idle refreshes, skip the first 16 route refreshes), the default gave 19,772 two-refresh intervals, 704 threes, 13 fours and five fives. Steep views and large close-up masks still produce stalls. The 30° zoom also stresses OBJ capacity. At least one actor was refused on 89 of 254 sampled updates at 30°, 12 of 239 at 60° and four of 247 at 90°. A steady cadence does not guarantee every actor fits.

### Design tradeoffs

For an uncapped comparison, disable shadows with the shoulder chord during warmup, or deactivate all but the first N authored things at refresh 65 in mGBA. The full renderer still runs with an empty pool.

| Active things | Shadows | Level FPS | Strafe FPS | Pitched FPS |
| ---: | --- | ---: | ---: | ---: |
| 8 | On | 42.77 | 30.14 | 33.35 |
| 8 | Off | 43.52 | 30.14 | 33.68 |
| 4 | On | 48.75 | 30.14 | 39.71 |
| 2 | On | 50.87 | 30.14 | 40.20 |
| 0 | Off | 53.37 | 42.82 | 40.37 |

Cutting the crowd alone cannot sustain 60 FPS on these paths. For steady gameplay, favor level movement, use the 30° zoom sparingly near enemies and stagger actors vertically or in depth. The current build keeps free pitch and all eight actors.

VBlank setup finished by 21,755 cycles (VCOUNT 177) on the level walk. Forcing 128 entries, 32 matrices, 6 KiB of walls, 6 KiB of fragments and 48 BG tiles together for one publication finished at 38,280 cycles (VCOUNT 191). This tests transfer time only. A repeated frame rearms the four streams without uploading another page. These are emulator measurements. Physical hardware remains untested.

## Frame construction

1. `Game::Simulate` steps the camera once per elapsed refresh and advances the pool on 30 Hz game ticks. Each enemy has two strides and five authored directions. The compiler resolves three mirrored aliases and records pivots, trimmed bounds, row opacity bits and 1D tile offsets for each patch. Index zero stays transparent.
2. `World::Render` resolves the BSP, BG windows, depth, entrance intervals and wall strips before actors. Each persistent buffer may reuse its geometry when the sector, position, pitch and FOV match. Actor projection and admission run again on every submission.
3. The actor pass sorts reachable IDs once by increasing Z, then ID. Upright images have constant Z. A pitched view uses independently projected endpoints and shear. Bounds come from the quantized transform, so a pivot outside the viewport can still contribute visible pixels.
4. A clear silhouette that fits uses one affine OBJ. For pitched views the fast path checks both ends of monotone side cuts, every rounded BG aperture sample and the final depth rows. Otherwise, the pass intersects opaque rows with the side planes, depth and each gate on the route. Joined jambs use the wall sampler's grid. Software portals use BG3's sampled aperture and the D palette tags inside the C image. The reduced aperture paints all 24 pixel rows in its 12 tiles.
5. Near images use shifted source tiles on one common 64-pixel grid. The transform maps each grid step to an integer source displacement. Texels sampled on both sides of a cut are removed from the affine image and repaired inside the visible interval with plain 8×8 screen tiles. These cost eight cycles and no matrix. An unsuccessful actor rolls back all its entries, matrix allocations, fragment space and row charges. The budget stores constant-cost scanline intervals and splits them only at OBJ edges. Large pieces reserve space before shifting packed rows, and the repair pass runs only for split samples.
6. Shadows use 16×8, 32×16 and 64×32 semi-transparent ellipses. Width follows the opaque patch bounds divided by the horizontal affine scale, up to 128 screen pixels. The contact stays on the floor below the pivot, including for a hovering enemy. Expand vertically one row pair at a time, stopping at a step or other obstruction. Screen edges can clip the ellipse. Omit the shadow for a hidden center, an unsupported surface, a software vista or insufficient resources. Actors precede shadows and wall strips in OAM.
7. VBlank uploads the active attributes, any extra interleaved matrix components, the contiguous wall and fragment page, the portal tiles and lighting for one buffer. Stale entries are disabled. The four HBlank streams and the 160-row frame ABI are unchanged.

## Memory and checks

Using the previous artwork, matrix sharing reduced the observed peak from 28 matrices to seven with the same 1,188-cycle peak. The new 24 native 32×32 images use 12,288 OBJ VRAM bytes and 6,202 packed bytes. The ellipses bring those totals to 13,632 and 6,438. The previous 22 patches used 11,264 and 1,148. The two 6 KiB streaming allowances leave 6,848 bytes free in OBJ VRAM. Run `python3 tools/renderer_budget.py` for the packing breakdown.

`make check` compares 82,863 expected opaque pixels at integer zooms across the jambs, a nearer step and offscreen pivots. There were zero missing and zero leaked pixels in those poses. Additional tests check both software aperture resolutions, nested D visibility, stationary reuse against a fresh render, painted shadow width, alpha, pacing controls, stale OAM retirement, high matrix IDs and crowd rollback. The independent mask count covers the selected poses only. Use the Doorway and portals scenarios under `.omp/scenarios` for the moving GBA captures.
