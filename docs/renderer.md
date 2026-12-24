# Shared-BSP renderer

## Runtime contract

Doorway has one BSP-authored YZ profile extruded through logical X layers. The compiler preserves polygon order for point location and the BSP for the structural viewer. It emits a separate, flat list of visibility edges for each sector. SDL, Wasm and GBA share the same visibility, projection and material code.

Each update, `Game::Simulate()` processes input, moves the camera in refresh-sized steps and runs any pending 30 Hz object ticks. `Game::Render()` draws or reuses the map, clips actors against the live geometry, admits optional shadows and prepares lighting. `Game::FlipAffineBuffer()` publishes the completed buffers at VBlank. The default shares two refreshes between all stages. A+B switches to the earliest available VBlank. The 160-row POD layout in `game/World.hpp` is part of the IRQ ABI. HBlank publishes row `vcount + 1`.

## Lava Castle runtime layout

The [art source](../gfx/lava-castle/README.md) provides a complete gate or end wall, two independent side elevations and two flats for each room. `make generate` builds the Tiled source map, viewer atlas and banked GBA streams. Tiled GID 1 represents transparent pixels. The GIDs can exceed 256. Each runtime map byte selects a tile inside its own 16 KiB character block. Both backgrounds share a 64×64 affine map at screen blocks 30 and 31.

| Character block | Atlas V | Static tiles including blank | Other uses | Slots free |
| --- | --- | ---: | --- | ---: |
| 0 | 0–63 | 176 | All gates, end wall and trim | 80 |
| 1 | 64–127 | 236 | A and B floors and ceilings | 20 |
| 2 | 128–191 | 249 | C and D floors and ceilings | 7 |
| 3 | 192–383 | 77 | Prelit surrounds, step trim, 48 aperture tiles and 64 slots for the map | 67 |

A layer uses one material per scanline. Its lighting record also selects the character block. DMA1 streams BG2CNT and BG3CNT in HBlank. The row's two controls occupy a contiguous array at the start of the original palette frame allocation. SDL and Wasm decode those same control bits. The [lighting notes](lighting.md) cover the resident palette and blend limits.

The software cache occupies 77,824 bytes in external RAM. At startup the empty sidewall area holds one unpacked character block and the map, so the loader can gather B's jamb and the C and D faces without a second copy of those textures in the ROM. The final sidewall stream then overwrites the scratch area. The cache holds texture indices only. Camera projections are computed at runtime.

The multiboot build measures 112,832 bytes with 2,804 bytes of EWRAM left after zero-fill allocations. IWRAM use is 28,240 of 28,672 audited bytes. Packed graphic streams total 37,286 bytes including the map, actors and shadow. Run `python3 tools/renderer_budget.py` to remeasure the streams independently of the linker.

On GBA the linker places the geometry and actor passes at a shared IWRAM address. The Makefile moves each translation unit’s local text into its own overlay. IRQ code, shared helpers and the caller stay resident. `World::Render` loads geometry before rasterization, then actors before emission. On a stationary cache hit the actor image is already present. The link audit checks both entry points, the external load images and the shared destination. Including data and BSS, the highest occupied offset is 0x6fc7, leaving 56 bytes before the 28 KiB boundary.

The [sprite measurements](sprite-rewrite.md) cover the eight-actor build, including the new display timing, shadow controls and crowd limits.

### Historical handoff timing before the sprite rewrite

These mGBA replays include simulation and both actors. A repeat means the display buffer index stayed the same over a refresh. Physical hardware timing remains unverified.

| Replay | Refreshes | Repeats at 61dd7fe | Repeats at dc787b4 | Repeats with stronger falloff |
| --- | ---: | ---: | ---: | ---: |
| 60° strafes | 3,328 | 337 | 0 | 0 |
| 60° walk | 600 | 9 | 6 | 8 |
| 30° approach | 591 | 0 | 0 | 0 |
| 96 stress paths | 41,960 | 8,588 | 7,396 | 8,347 |

Each strafe starts after 80 idle refreshes, a fixed number of forward movement steps and 10 idle refreshes. Forward step counts are 38, 46, 51 through 66 inclusive, 70, 76, 85, 96, 113, 126, 142 and 170. Hold left 32 refreshes, right 64 and left 32. Across these runs the slowest frame reached the VBlank wait at 271,333 of 280,896 cycles. The 60° walk includes forward travel through the handoff, which changes the projection every step. The stress test starts each path in `tools/wall_stress_inputs.txt` after 60 idle refreshes and excludes the next 16 refreshes. Wide, pitched views still frequently miss the 60 Hz budget.

## Compiled portal spans

- The compiler resolves each primary edge's sidedef, neighbor, direction and farthest Z. The current camera's pitch and FOV keep all rays moving toward increasing Z. Descending far Z lets the runtime stop at the first edge behind the camera. It still compares overlapping depth ranges at runtime. Changing the allowed camera range requires revisiting this condition.
- The renderer projects candidate edges, finds runs with a common nearest hit and emits BG2 with its X window. It retains the parent bounds for clipping BG3. A compile-time scan of each doorway material finds the first and last transparent texture rows. The renderer uses the actual sampled BG2 V coordinates to skip opaque rows at either end of a portal before drawing the neighbor. There is no per-layer BSP.
- For the immutable Doorway map each sector retains its last list of clipped edges in EWRAM. Camera Y and Z, the four ray coefficients, the incoming linedef and the portal row range must match. A pure X strafe can reuse those edges while recomputing windows, horizontal texture coordinates, portal decisions, depth, lighting and OBJ placement. Other map instances always rebuild their edges.
- Anchor pairs share a normalized reciprocal. The compiler also detects a common texture scale and whether all texture V deltas fit unsigned 16 bits. The emitter keeps the general arithmetic for maps that fail these checks.
- The compiler recognizes a rectangular opening made from the demo tileset's blank GID 1 in a unique far wall. It preserves the full aperture for sidewall coverage. Only the test for skipping an entire room in its last convex section uses a half-unit inset for sampling error. If the whole viewport fits, it advances the render root once, skips the entry face and spends both backgrounds in the next rooms. Gameplay sector membership stays unchanged.

### Looking through two doorways

When the two door frames need both affine backgrounds, the second doorway can still show the rooms beyond. A `software_portal` sidedef reserves a copy of the opaque surround with writable tile IDs in its cutout. The ordinary material remains transparent. BG reassignment takes priority. When B and C can share a sidewall strip, C occupies BG3 below the lintel and the aperture shows D. Otherwise B keeps BG3 and its aperture shows C and D together. A direct C/D background pair needs no software page.

`game/Portal.cpp` traces through the centers of the aperture texels from the current eye. At each far wall the depth ratio is shared across the whole projection. A row intersects a wall or a sloping flat, then the sampler advances U across the source painting. C's side hits share one intersection per column. Transparent texels on C's gate reveal D. BG3 applies pitch and FOV. A ray outside the terminal texture clamps to its edge. The composite shares BG3 depth and has no independent actor occlusion.

Doorway only needs one such view per frame. D uses 32×48 texels. C uses 64×48 at 30° and 32×24 at 60° or 90°. The smaller C surround shares the upper atlas band with the larger one. PA and the UV origin change together to keep the center ray fixed. All three views alias one 48-tile range after the static surrounds in block 3. The build page is part of the corresponding `ObjFrame`. VBlank copies only the active tiles via 16-bit DMA3, after the sidewall upload and before rearming HBlank. SDL and Wasm read the same page directly. No change to the 160-row ABI is needed. Geometry-only calls without an object page describe the BG placement without producing pixels.

See [the software portal measurements](wall-experiments.md#software-portals) for the ROM, timing and image-quality tradeoffs. Run `make generate` after changing the map or materials.

### Baked baseline measurements (a8ba754)

Cycle counts below are mGBA measurements to the VBlank wait on six scripted camera paths, with 1,535 measured samples per build. Each row adds one change. The fixed pair includes the actor and crate without game ticks.

| Build | Map median | Map p95 | Map peak | Fixed pair median | Fixed pair peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Portal spans with paired reciprocals | 146,816 | 177,793 | 206,194 | 166,625 | 241,592 |
| Compiled chains | 144,850 | 176,881 | 204,900 | 164,475 | 240,298 |
| Compiler-proven texture bounds | 142,297 | 174,319 | 202,683 | 161,910 | 238,081 |
| Baked distant views | 142,355 | 174,474 | 202,869 | 161,975 | 238,267 |
| Full-screen handoff | 141,915 | 174,608 | 203,003 | 161,435 | 238,383 |

A separate interactive replay covered 108 input sequences with simulation and both objects. Over 70,560 post-warmup refreshes the final ROM used 167,031 cycles at median, 209,101 at p95 and 243,488 at peak. The previous span ROM used 170,919 / 212,649 / 246,988. Neither missed a refresh. The final peak leaves 37,408 cycles out of 280,896, or 16,512 before the project's 260,000 target. Production IWRAM usage is 28,376 of 28,672 audited bytes. These measurements cover Doorway in the emulator. Sidewalls, audio and larger actor counts need separate budgets.

### Where a live third room would help

A host pass sampled all 1,536 scripted poses with the final windows and indexed tiles before OBJ composition. It counted a distant pixel only when the front sample and original back door were transparent and the baked sample was opaque. Of 29,375 rows with distant pixels, 22,169 also showed opaque parts of both frames. A continuous floor can share a transform across aligned rooms on free rows. A fixed floor assignment would still leave only one wall transform on those three-contributor rows.

In 402 of 494 poses with three contributors, the distant pixels on those rows fit a 64×64 screen rectangle. This measures screen coverage. It says nothing about the cost of redrawing the pixels.

## Reusing a background below a lintel

Doorway can change which sector occupies a background partway down the screen. For BG2, `advanceRows` checks whether both jambs are offscreen over the interval. Ray Z varies monotonically with screen Y, so the tightest endpoint and a one-pixel margin suffice. `openingRow` searches the same 16-row anchors used for drawing and steps through the final block with the same V rounding. This keeps the last opaque texel of the lintel even under pitch.

The renderer emits the lintel, then traverses the next sector on the same background for the opening below. The deferred traversal reuses the projected edge scratch array. BG2 can advance from A to B and then C, freeing BG3 for C and then D. The earlier whole-viewport optimization still applies. This changes neither the gameplay sector nor the frame or HBlank contracts. Map-only calls without an OBJ buffer retain the original traversal.

BG2 can also keep A while BG3 shows B's lintel above C. The strip planner must cover B's side, the B/C jamb and C's side together before releasing B's span. Each side has its own depth and light, with the jamb projected once per 16 screen rows. If a complete plan cannot fit, or the pitch and actor limits reject it, B keeps BG3. The static OBJ sheet contains only actors.

## Historical Astra affine OBJ planes

The following experiments predate the removal of room objects. See [software portals](wall-experiments.md#software-portals) for the current path.

With A and B on BG2 and BG3, C uses a transparent rear wall and two tapered slope textures. D has its own projection through that opening. When the first doorway covers the screen, B and C move onto the backgrounds and only D needs a room OBJ. When the second doorway takes over, C and D use the two backgrounds directly.

The asset generator builds the following 4bpp patches in 1D tile order.

- C uses one 64×64 wall in place of three lateral views. Its doorway stays transparent.
- Each C slope uses one 64×32 trapezoid with a far/near width ratio of 22/38. It matches the centered 60° handoff at Z = 12. Its affine shear and scale change each frame. The ceiling consumes no matrix above the visibility threshold.
- D uses one 64×64 patch. The middle 24 rows map to the projected height of its rear wall. Each eight-row brick course contributes three filtered rows to preserve the mortar at the transition to a background. The other rows approximate the ceiling and floor using the corresponding materials with the same transform. A second 32×64 version contains exactly the middle 32 columns, repacked for the shorter tile stride. The renderer checks the source and screen bounds at both jambs before choosing a size.
- C and D take 224 tiles, or 7 KiB, in addition to 352 actor tiles and 32 jamb tiles. The two walls share one palette bank. C's slopes use entries 9 through 12 of an actor bank. Both resolve colors from the same distant sector shades used by the backgrounds.

With a single eligible BG3 portal span and no rejected hits, the renderer attempts to admit all required objects. OAM order is actors, jambs or C planes if needed, streamed side strips, then D. This lets the strips hide D's overscan. Only a successful plan restores the transparent BG3 doorway. Failed plans now fill the reserved aperture in software. The scanline ABI and window publication are unchanged.

### Scope and tradeoffs

The room OBJ projection is specific to Doorway, with |X| ≤ 6 and |Y| ≤ 5. C as an OBJ needs Z in 0..16 and vertical FOV ≥ 60°. D needs Z in 0..34 and can use any supported FOV behind C on BG3. The background reassignment itself has no eye-height cutoff. Through C's jambs at Z = 50, the outermost ray reaches Z = 68 at |X| ≤ 4 + 10 × 18 / 16 = 15.25. D's half-width is 16, so no D sidewall is visible on this path. Changes to the geometry or camera bounds require rechecking this proof. C's fixed taper and D's shared transform are approximate, especially under pitch. This path adds no actor depth layer.

### Original C-only experiment

In 100,000 randomized host poses in A, the renderer admitted live planes 9,941 times with the two demo actors and wall strips enabled. No exposed plane pixel fell outside the second doorway and no live row exceeded the OBJ budget in that sample. This checks containment. Texture alignment remains approximate.

### Interactive mGBA timing

Each row includes simulation, two demo objects, lighting, publication and waiting-call timing after startup. The matched control uses identical assets and passes no OBJ buffer to the map. Its boot time matches the plane build. The first 10 refreshes per case are excluded.

| Build and paths | Samples | Median | p95 | Peak | Missed |
| --- | ---: | ---: | ---: | ---: | ---: |
| Baked baseline, 108 paths | 70,560 | 167,031 | 209,101 | 243,488 | 0 |
| Matched control, 108 paths | 70,560 | 168,168 | 210,231 | 244,663 | 0 |
| Affine planes, 108 paths | 70,560 | 168,260 | 212,382 | 255,485 | 0 |
| Affine planes, 144 lateral paths | 90,336 | 173,403 | 222,656 | 256,022 | 0 |

The 6,027 matched samples using the live path cost an additional 11,809 cycles at median, 12,678 at p95 and 12,897 at peak. The lateral sweep used the planes on 20,163 samples. The slowest measured frame leaves 24,874 cycles to the hardware refresh interval and 3,978 cycles to the 260,000 target. Production IWRAM totals 27,984 bytes, leaving 688 audited bytes after moving the infrequent sprite budget reservation routine to ROM. A larger crowd could pay more for this change. There is little margin for sidewalls on the heaviest frames. Retain the baked option as a resource fallback and measure simultaneous sidewall and actor workloads before expanding the live region.

## Sidewalls behind portal spans

A fixed affine shear can follow the horizon, but it cannot move the vertical mortar joints at different rates across the wall. Instead, `game/SideWalls.cpp` intersects the current camera rays with the side planes every render. The background windows, actor depth tests, and 160-row IRQ layout are unchanged. Priority-3 affine objects carry the resulting wall texture behind the actors and both backgrounds.

### Projection and material

For a wall at lateral distance D, let u be horizontal offset from center, h the distance above row 80, f the focal length and p the pitch. At the center of each 2×2 screen sample the hit is

    Y = eyeY + D * (f * sin(p) + h * cos(p)) / abs(u)
    Z = eyeZ + D * (f * cos(p) - h * sin(p)) / abs(u)

The reciprocal table is shared by all rooms and both sides. The compiler normalizes the room's Z and Y extents and reverses U on the right elevation. Each side spans one 64×64 painting. Y and Z are linear down each screen column. The sampler uses Q12 ray intersections and 26 fractional bits per texture coordinate. At zero pitch a single source column covers the screen column. With pitch the sampler can skip whole words beyond the height bounds. Both sides use independent projected pixels even when the camera is centered.

At the B/C handoff one OBJ strip can carry part of B, its jamb and part of C. The jamb projection is evaluated once per 16 screen rows. This approximation can still shift details with pitch. High-frequency artwork can shimmer under the 2×2 sample footprint.

### Diminished lighting

See [surface lighting](lighting.md) for the light curve, portal banks and strip-level approximations.

### Historical forward motion through the first doorway

At X = −0.125, Y = 0, vertical FOV 60°, the old off-center slot limit could replace C with a baked view as the actor bounds grew, then switch it back. In the static actor replay those changes happened at Z = 4.75 and 6.75. The live wall also mapped D's brick to a near-uniform gray. The new palette retains separate dark tones. The extra slot cap now applies only above 60°. The tile, matrix and scanline limits remain active at every FOV.

Before background reassignment, the approach retained the live room through Z = 12, followed by a single handoff to BG3 at Z = 12.125. At that step the mean absolute red-channel change in the central floor sample (X 103..137, Y 97..112) fell from 35.4 to 11.0 on a scale of 0..255. This host comparison uses the two demo objects at their initial positions. It includes normal motion and the lighting change. It measures neither full-image error nor general texture aliasing.

With a raised eye looking down at −18.5°, the widest part of the A doorway and the innermost extent of B's walls occur on different rows. Comparing their horizontal bounds alone charged two hidden strips, pushing the total from four to six and forcing the baked view of C. Each side now tests the ray from the eye to the far end of the wall against the preceding jamb in XZ, allowing 0.25 units for edge rounding. Rejecting a wall leaves deeper rooms eligible. In mGBA, after 3,650 idle refreshes, 46 holding R, 37 holding A and then forward movement, the floor edge at screen X = 116 used to drop from row 61 to 71 for three frames and return to 60. It now stays at 60–61 through that interval.

The startup material expansion drops the two grain bits in stages when the sample spacing along either material axis reaches 12/64 and 16/64 of a world unit. Mortar and course shades remain. Over 32 forward steps from Z = 16 at X = Y = 0 and 90° FOV, mean absolute red-channel change fell from 4.80 to 1.19 in the visible left sidewall sample (columns 0..29, rows 36..123, outside BG2 in both frames). The same sample starting at Z = 4 was unchanged. This measures temporal variation, including normal movement of the joints.

### Lower approach and rendering budget

At X = 0, vertical FOV 60° and pitch −2821 BAM, the camera moves from (Y, Z) = (−884, 3151) to (−947, 3368) in Q8 over seven refreshes. C's ceiling is above the screen. Its wall needs a 128-row affine OBJ centered around row 16. The old rejection at center Y < 32 was overly conservative. A top coordinate of −96 still wraps to row 160, outside the visible display. The renderer now skips fully offscreen surfaces before allocating their scanline cost and accepts a wall centered as high as −32. In mGBA the floor edge at X = 116 moved from row 34 to 41 in one refresh before this fix. Its largest step through the handoff is now one pixel.

Each background writes its own window scratch array directly. Lighting output groups consecutive changed rows with the same key, loads the eleven colors once, and stops at the first unchanged row. The window containment check remains enabled. In 2,400 randomized software views, the composed frames matched the projection fix alone pixel for pixel. The mGBA golden capture now draws 56 secondary rows instead of 136 with an identical screenshot hash.

| Production mGBA replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 145,578 | 195,007 | 238,762 | 42,134 | 0 |
| Lateral | 89,472 | 160,498 | 204,186 | 238,578 | 42,318 | 0 |
| Mixed | 55,206 | 162,275 | 208,293 | 254,301 | 26,595 | 0 |

The run excludes the first 16 refreshes per sequence. Compared with c4f1c53, the mixed peak fell by 19,808 cycles. At 60° FOV the highest sampled cost was 213,696 cycles. The image is 65,472 bytes with 129,732 bytes of EWRAM free. The production and benchmark builds use 28,496 and 28,652 bytes of the 28,672-byte IWRAM allowance. Hardware timing remains unverified.

### Distant view baseline (030a8c9)

Removing the BG3 composite alone on c4f1c53 left 6,418 and 1,346 uncovered pixels at the two lower approach poses with the billboard advanced 1,800 ticks. Peak mixed cost fell only from 274,109 to 274,058 cycles. A failed projection usually costs time before selecting the bake. The composite itself is just a texture base and lighting group.

A separate host sweep used 30,000 poses in A and B with |X| ≤ 6, |Y| ≤ 5 and the two initial actors. It counted visible apertures through both background masks before actor occlusion. Rows are grouped by the room behind BG3, even when the render root moved ahead of the camera. In this baseline a live C still embeds a static D in its wall.

| Destination | Vertical FOV | Visible apertures | Baked at 030a8c9 | Baked with soft limits removed | Largest baseline baked area (pixels) |
| --- | ---: | ---: | ---: | ---: | ---: |
| C | 30° | 3,315 | 3,315 | 3,315 | 30,543 |
| C | 60° | 4,547 | 2,042 | 1,825 | 9,884 |
| C | 90° | 4,717 | 4,442 | 1,474 | 4,813 |
| D | 30° | 3,843 | 3,843 | 3,843 | 21,477 |
| D | 60° | 4,593 | 4,593 | 4,593 | 6,085 |
| D | 90° | 4,729 | 4,729 | 4,729 | 2,746 |

Removing the four-strip and wide-view upload and slot cutoffs retained the hardware checks. The same 214,590-refresh replay had zero repeats, but 13 mixed frames exceeded 260,000 cycles and the peak rose to 265,346. The baseline retained the cutoffs.

### Projecting D through C before background reassignment

Repeating the same sampled poses gave the following coverage. The first two rows measure whether C uses OBJ geometry through B. In the new path, D has its own transform whenever C is admitted. The other two rows measure D through C on BG3. Counts exclude views in which neither aperture was visible. Both builds still use the composite for all 7,158 sampled apertures at 30°.

| Behind BG3 | FOV | Visible | Projected at 030a8c9 | Projected with D | Still baked |
| --- | ---: | ---: | ---: | ---: | ---: |
| C | 60° | 4,547 | 2,505 | 2,254 | 2,293 |
| C | 90° | 4,717 | 275 | 1,112 | 3,605 |
| D | 60° | 4,593 | 0 | 4,454 | 139 |
| D | 90° | 4,729 | 0 | 4,622 | 107 |

At 60° the extra D object costs some C coverage. At 90° narrower strips and revised admission recover many more C views. There is still a risk of a texture jump when the plan switches to a composite. A centered level walk with both initial actors used no composite at any of the 480 tested steps from Z = 4 up to 34 at 60° and 90°. The wide spawn fills all 32 matrices. The host regression checks the scale of D, BG3 handoff and per-row OBJ charges throughout this walk. Separate coverage sweeps (120,000 randomized poses, 120,000 centered and 30,000 level) found no uncovered pixels through admitted apertures or rows over 1,210 OBJ cycles.

| Production mGBA replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 148,771 | 201,580 | 243,472 | 37,424 | 0 |
| Lateral | 89,472 | 165,696 | 212,032 | 247,121 | 33,775 | 0 |
| Mixed | 55,206 | 167,811 | 216,187 | 266,858 | 14,038 | 0 |

The mixed peak increased by 12,557 cycles over 030a8c9. Ten frames exceeded the 260,000-cycle target. All were at 90°. At 60° the measured peak was 233,402 cycles, leaving 47,494. The run excludes 16 startup refreshes per sequence. The image grew by 1,520 bytes to 66,992 bytes with 128,204 bytes of EWRAM free. Physical timing remains unverified.

### Background reassignment results

Redrawing a background after rasterization peaked at 285,974 cycles and missed seven wide-angle refreshes. A second pass for BG3 alone peaked at 280,667 in the 30° stress replay. Deciding before emission reduced that peak to 223,657 before adding the jambs. Extending the jamb objects to wider FOVs introduced extra texture changes and holes in lateral views. The final build uses them only at 30°.

The same 30,000 poses as the baseline include pitch up to ±30°. Each row groups the visible aperture by its original destination before reassignment. Any remaining composite in that view counts as baked, even if C moved to BG3 and only D is baked. Counts precede actor occlusion.

| Destination | FOV | Visible | Baked with live D | Baked after reassignment |
| --- | ---: | ---: | ---: | ---: |
| C | 30° | 3,315 | 3,315 | 727 |
| C | 60° | 4,547 | 2,293 | 2,224 |
| C | 90° | 4,717 | 3,605 | 3,562 |
| D | 30° | 3,843 | 3,843 | 804 |
| D | 60° | 4,593 | 139 | 1 |
| D | 90° | 4,729 | 107 | 68 |

Across 25,744 visible apertures, the number using any composite fell from 13,302 to 7,386. The visible area of those composites fell from 66,338,418 to 20,760,714 pixels summed over the sweep. Most of the savings came at 30°. At 90° both backgrounds often contribute on the same row and the centered spawn already uses all 32 affine slots.

The centered, level regression walks from Z = 4 to 33.875 in eighths with both initial actors. All 720 views use live rooms. At row 80, the first B/C background pair occurs at Z = 6.25, 11.5 and 13.375 for 30°, 60° and 90° respectively. The first C/D pair occurs at Z = 14.375, 24.875 and 28.75. At 30° the walk starts with A/C and two B jamb objects.

Separate host sweeps of 120,000 randomized, 120,000 centered and 30,000 level poses found no uncovered pixels through admitted portals or rows over 1,210 OBJ cycles. A full-screen comparison with actors hidden found uncovered pixels in nine of 18,000 poses in both versions. No sampled pose gained uncovered pixels. These checks do not establish exact texture alignment.

| Production mGBA replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 152,497 | 202,608 | 244,324 | 36,572 | 0 |
| Lateral | 89,472 | 166,567 | 213,188 | 248,451 | 32,445 | 0 |
| Mixed 90° | 55,206 | 168,713 | 215,698 | 264,210 | 16,686 | 0 |
| Mixed 30° | 55,206 | 128,871 | 185,802 | 235,327 | 45,569 | 0 |

Each sequence excludes 16 startup refreshes. At 90° the peak fell by 2,648 cycles, but 18 frames exceeded the 260,000-cycle target, up from ten. Across all replays the 60° peak rose from 233,402 to 233,637 and the 30° peak rose from 229,956 to 235,327. Physical hardware timing remains unverified. The image occupies 71,008 bytes with 124,188 bytes of EWRAM free.

### Joined jambs and projected panels (experimental branch)

On top of 70010c5 the planner can share an OBJ strip between B's side, its jamb and C's side. This frees BG3 for C below B's lintel. The jamb projection is an approximation over 16 screen rows. Admission still depends on Doorway geometry, OAM, tile space and timing limits. D and some views of C still use a baked composite. In 30,000 matching randomized A and B views with the two demo actors the number of views with visible composite pixels fell from 7,386 to 4,297. The change can still introduce new switches in individual poses.

Room A uses one independently oriented panel on each side. Later rooms retain masonry. The 64×64 test at 09b9682 sampled the panel every four screen pixels and stayed within the refresh interval across the five replays. The screen grid was conspicuous. Direct 2×2 sampling of a 32×32 panel repeated 3,040 of 41,960 stress refreshes. Skipping hidden words using BG windows preserved all 360 matched frames but increased repeats to 3,164.

The revised 16×16 wall covers 16 world units in Y and Z. Arbitrary four-shade art compiles into 272 bytes of vertical triples including one wrap column. At startup the renderer builds a shared table of eight-sample words indexed by three shades, slope and phase. This takes 45,056 bytes plus 3,328 bytes of Z masks for all materials. A column whose endpoints hit the same Z texel needs one table read per word. Otherwise the mask selects between neighboring material columns. The middle of each word uses the projected ray with full Q12 steps between words. Within a word, slope and phase are quantized. Extreme slopes clamp and very oblique views can alias. OBJ output still has a 2×2 screen grid.

The 75,184-byte multiboot build leaves 71,628 bytes of EWRAM free and uses 28,548 bytes of audited IWRAM. mGBA repeated the previous five input suites with six additional idle refreshes for startup and 22 initial refreshes excluded per sequence. Repeats count unchanged display indices. All occurred in mixed movement. Physical hardware timing remains unverified.

| Vertical FOV | Measured refreshes | Repeats |
|---|---:|---:|
| 30° | 75,990 | 0 |
| 60° | 126,630 | 15 |
| 90° | 121,518 | 138 |

The separate 90° walkthrough had seven repeats in 423 captured refreshes. To reproduce it, start from reset and apply these decimal GBA key masks for the indicated refresh counts, discarding the first 28 refreshes.

```text
0,33 4,6 0,5 128,27 32,33 0,18 16,70 0,16 2,12 1,12 0,10 64,64 32,37 64,100 0,8
```

### Doorway checks (3a1021b)

At X = 0, Z = 23.5, 60° vertical FOV, the old half-unit margin reduced the projected coverage of the second room by roughly 6.6 pixels per edge before overlap. At Z = 10.125 the strafe between X = −4.875 and −3.625 crossed the old live-plane eligibility boundary. This changed the apparent light of C from the B doorway's palette to a bright OBJ bank. Both positions now admit the same live C bank. Baked rays that reach side planes use the procedural stone profiles at the actual hit.

A software coverage sweep counted pixels with neither an opaque BG nor an OBJ. It sampled 121 pitch positions at Z = 23.5 and 113 lateral positions at Z = 10.125, with Y = 0 and vertical FOV 60°. The old renderer had uncovered pixels in 169 of 234 poses. The revised renderer had none in this sweep.

| Production mGBA replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 156,660 | 207,521 | 242,395 | 38,501 | 0 |
| Lateral | 89,472 | 176,118 | 215,823 | 242,996 | 37,900 | 0 |
| Mixed | 55,206 | 176,942 | 222,011 | 268,217 | 12,679 | 0 |

The run excludes the first 16 refreshes per sequence. The image is 64,608 bytes with 130,596 bytes of EWRAM free. Hardware timing remains unverified.

### Historical publication and limits

Each OBJ frame holds up to 6 KiB of new wall data. Transposing the tiles puts eight consecutive vertical samples into one word. Three doubled 32×32 squares cover a full strip. A narrow strip can use five doubled 16×16 squares or five single-size 16×32 rectangles. These cost 74 and 42 cycles per active row respectively. When the sum of all widths exceeds the line limit, the planner checks two bands separately, splitting at the top of the floor or after two fully hidden front squares. Only the tile rows facing the screen need separate storage. VBlank copies the completed tiles with 16-bit DMA3 before rearming the window stream. The four HBlank streams remain unchanged. SDL and Wasm read the same tile words from the OBJ frame.

- Static assets use 608 OBJ tiles and the upload reserves up to 192 more, leaving 224 free. Production IWRAM uses 28,188 of 28,672 audited bytes. The benchmark build uses 28,336 bytes.
- Actors can use up to 26 affine slots. Six slots and 276 scanline cycles are reserved for walls. Admission charges the full transformed width, including offscreen pixels. Under heavy sprite pressure, strips at the end of the room traversal can be dropped, exposing the dark backdrop.
- Off center above 60° FOV the four-room path caps total side strip width at 198 pixels. With three or more actor primitives, the cap drops to 172 pixels and 22 total slots. These are timing limits derived from replay. The tile, matrix and scanline checks apply in every view.

### Initial streaming results (bd85b89)

The first streaming prototype missed 449 refreshes across the two replays. The final build limits rasterization to potentially visible columns, shares centered tiles, specializes level views and copies only active OAM attributes and the extra matrix halfwords. Level door spans also reuse depth and horizontal mapping. In 18,000 host poses, map-only output matched `d8d7a50` byte for byte for flags and every visible layer's bounds, affine coordinates, depth and lighting.

Each mGBA path excludes ten startup refreshes and includes simulation, the two demo objects, lighting and publication. Values are cycles to the VBlank wait.

| Replay | Samples | Median | p95 | Peak | Above 260,000 | Missed refreshes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 108 general paths | 70,560 | 174,247 | 239,678 | 268,866 | 366 | 0 |
| 144 lateral paths | 90,336 | 196,345 | 246,549 | 276,711 | 825 | 0 |

The worst frame left 4,185 cycles to the 280,896-cycle refresh interval. The project target was exceeded on 1,191 frames. The 90° lateral views have little headroom for additional actors or game logic. Physical hardware and crowd timing remain unverified.

A host ray comparison sampled 2,049,790 exposed wall points over 28,874 in-map poses, excluding occluded pixels, rows without a map hit and the optical axis. It found no holes or incorrect room lighting banks. The selected stone shade differed from the unquantized ray reference at 88,065 points (4.3%). A separate admission sweep retained 88,606 poses including 22,131 with 32 candidate actors. The busiest sampled row cost 1,208 of 1,210 OBJ cycles. The forward-motion regression checks each 1/8-unit step through a full material repeat and a pitched joint crossing.

### Sidewall and frame cost after bd85b89, before multiboot changes

The wall column keeps its Q12 position modulo four units in the high 14 bits of an unsigned word. Addition wraps exactly at the material repeat, and the top seven bits index the same 128 samples as before. The output pointer advances at the two tile boundaries. The strip planner and emitter run in IWRAM. Neither the wall resolution, update frequency, tile capacity nor third-room admission limits changed.

A control build used the earlier `SideWalls.cpp` with all other optimizations enabled. Replacing just that file saved a median 4,542 cycles per lateral frame and 4,869 per mixed-motion frame. The remaining gains came from shared work.

- Compare whole lighting rows and resolve the two palette groups before writing colors. This avoids first copying the full palette and then overwriting it.
- Carry the preceding anchor pair between adjacent intervals. This removes the external-memory per-edge cache. A split span can recompute a pair. A full 16-row interval uses a single shift for its signed step.
- Specialize constant-depth door spans by background slot. Check the map's uniform scale and texture range at compile time to simplify V mapping. When all three window stepper terms have 14 common trailing zeroes and the reduced divisor fits in 31 bits, use an exact 32-bit accumulation. Other windows use the wide stepper.
- Keep the infrequent near-plane eligibility fallback in external memory. Use the space for sprite projection, priority resolution and sidewall planning. Inlining the full point projection into callers in external memory was expensive. A single copy in IWRAM did better.

The general and lateral replays repeat the earlier cases. The mixed replay adds 144 paths at 90° FOV. It combines forward movement with alternating strafes and pitch changes from eight starting depths and three eye heights. The previous build repeated the displayed frame on 472 of the 56,070 mixed refreshes. This changes subsequent camera poses, so per-frame timing comparisons to that build are unreliable on those paths.

| Replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 70,560 | 148,717 | 199,194 | 226,677 | 54,219 | 0 |
| Lateral | 90,336 | 168,052 | 207,031 | 229,111 | 51,785 | 0 |
| Mixed | 56,070 | 170,150 | 210,800 | 256,170 | 24,726 | 0 |

The tightest measured frame leaves 3,830 cycles to the 260,000 target. The same mixed test peaked at 262,371 cycles with the earlier wall file. Measurements use mGBA and two demo objects. Additional objects and hardware timing still need testing.

Across 50,000 deterministic host poses, checksums matched the baseline for map registers, lighting, depth, OBJ data, palette and effects. Every 50th pose included the composed software image. In a separate 657-frame mGBA walk, the wall tile and scenery attribute checksums matched on every frame. Seven rendered frames differed on the animated actor, consistent with the 30 Hz simulation timer being sampled at a slightly different point. Both browser engine captures and the mGBA golden image matched.

### Texture stability experiment

The pre-multiboot build kept the original wall grain. With two screen pixels per sample, small, high-contrast features can jump between samples during motion. A separate material experiment restricted grain contrast when the vertical sampling step exceeded 13/128 world units and widened some patches of grain in Z. These changes fit the same offline lookup tables. In a left-wall strip at X 4–15 and Y 24–135, mean absolute red-channel change over 32 forward steps fell from 6.456 to 3.712 on a 0–255 scale. This measures all local intensity changes, including legitimate motion. The alternative loses some fine contrast and still aliases at mortar edges.

### Initial multiboot build (52da5e8)

The multiboot linker loads both code and data into the same 256 KiB of external RAM. Use `make check-gba-link` to read the free space above `__end__`. The transmitted image is padded to a [16-byte transfer boundary](https://mgba-emu.github.io/gbatek/#multiboot-parameter-structure). Its final eight padding bytes fall in the region cleared at boot.

| Doorway build | Download bytes | EWRAM free after static allocation |
| --- | ---: | ---: |
| Previous optimized sidewalls | 216,316 | 45,828 |
| Zero-fill buffers and compact lit walls, raw graphics | 104,360 | 90,828 |
| Compressed graphics and final code tuning | 62,448 | 132,748 |

Moving frame buffers and scratch space to the CRT-cleared `.sbss` section saves transfer bytes. Those buffers still occupy memory while playing. Rebuilding the full old tables at startup would leave only 44,236 bytes free with raw graphics. Directly sampling ordinary indexed stone textures missed refreshes in the mixed camera test.

The generator packs BG tiles, the affine map and static OBJ graphics into 4,808, 932 and 3,978 bytes respectively, down from a combined 51,712 bytes. The decoder reads literal, repeated and backwards-copy commands once at boot and writes halfwords directly into VRAM. Overlapping copies are read in forward order. Host tests compare all decoded pixels and tile indices against the source arrays. Compression depends on the artwork. In this earlier build the 96 spare OBJ tiles hold 3 KiB, so additional animation will need a residency budget even with room in EWRAM.

With devkitARM GCC 16.1 and the two demo actors, the production image gave the following mGBA timings from the start of each refresh to the VBlank wait. The first 16 refreshes of each sequence are excluded for boot and material expansion. Input starts after warmup. The budget is 280,896 cycles.

| Replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 150,724 | 203,207 | 230,577 | 50,319 | 0 |
| Lateral | 89,472 | 171,521 | 211,265 | 233,651 | 47,245 | 0 |
| Mixed | 55,206 | 173,015 | 214,761 | 259,663 | 21,233 | 0 |

These results include the renderer and the current demo simulation. Physical multiboot transfer, real hardware timing, sound and a full level with animated enemies remain unverified.

## Fixed-point hot path

The public division operations live in `math/division.hpp`:

- `divideSpan16()` computes exact unsigned division for renderer spans from 1 through 16.
- `fixedRatioQ16()` computes a signed Q16 ratio with truncation toward zero and saturation.
- `normalizedRatioQ16()` preserves the renderer's 64-bit normalization semantics before entering the Q16 ratio core.
- `compareScaled64()` compares a signed 64-bit value with a signed-factor/unsigned-divisor product without pulling 64-bit runtime helpers into the GBA image.

The GBA definitions are in `math/division.gba.s` and remain in IWRAM. Portable C++ definitions in `math/division.iwram.cpp` provide the same observable contracts to SDL, Wasm, and host tests. The reciprocal implementation retains an exact restoring fallback, but the production pose and movement matrix must not enter it.

`locateSector()` classifies ray crossings with `compareScaled64()` instead of forming an intersection through a Q16 division. This preserves the integer crossing decision while avoiding expensive large-quotient reciprocal cases.

## Frame-budget instrumentation

Benchmark-only state is defined in `game/Benchmark.hpp` and enabled with `BENCHMARK=1`. It records total render cycles, raster cycles, camera state, selected sector, layer publication counts, rejected hits, composition conflicts, stack transitions, and frame hashes. Production builds contain none of this state.

`tools/profile_renderer.py` drives the configured headless mGBA instance and supports four modes:

- Default: fixed pose matrix, movement paths, cadence counters, screenshot, and frame hashes.
- `--division-trace`: fixed-ratio call and restoring-fallback counts across the full pose and movement matrix.
- `--division-benchmark`: primitive microbenchmark results.
- `--self-test`: the independent GBA assembly correctness oracle.

Compiler flags are not Makefile dependencies. Run `make clean` whenever switching between production, benchmark, trace, and self-test builds.

### Renderer matrix

```bash
make clean
make BENCHMARK=1 main.gba
make BENCHMARK=1 check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --out /tmp/renderer.json
```

Acceptance requires:

- every fixed pose and movement sample at or below 260,000 render cycles;
- zero over-budget samples on every movement path;
- unchanged frame and lighting hashes for equivalent baseline poses;
- an unchanged inspected screenshot when the optimization is not intended to alter rendering;
- at least 119 newly rendered frames during a 120-display-frame cadence run.

Compare two reports with:

```bash
python3 tools/profile_renderer.py --compare \
  /tmp/renderer-baseline.json /tmp/renderer.json
```

The comparison fails when a pose is missing or its frame, lighting, sector, or renderer diagnostic output differs.

### Division fallback trace

```bash
make clean
make BENCHMARK=1 DIVISION_TRACE=1 main.gba
make BENCHMARK=1 DIVISION_TRACE=1 check-gba-link
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --division-trace --out /tmp/division-trace.json
```

`restoringFallbacks` must be zero for the production pose and movement matrix. A nonzero value is a performance failure, not permission to remove the exact fallback.

### Assembly correctness oracle

```bash
make clean
make SELF_TEST=1 main.gba
make SELF_TEST=1 check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --self-test --out /tmp/division-self-test.json
```

Acceptance is `completed = 1` and `failures = 0`. This check executes the linked ARM implementation in mGBA rather than validating only the portable host implementation.

## Production verification

After benchmark work, rebuild without instrumentation and run every shared-target gate:

```bash
make clean
make check
make main.gba
make check-gba-link
make viewer-test
make viewer
```

`check-gba-link` enforces the 28 KiB IWRAM limit, required IWRAM symbols, freestanding references, and IRQ overhead. Renderer output changes additionally require browser or hardware inspection; passing compilation alone is insufficient.

## Historical shared-BSP acceptance snapshot

The shared-BSP optimization was accepted with these observed results on the Doorway matrix:

- render cycles: 174,562 p50, 229,563 p95, and 254,730 maximum;
- over-budget fixed poses and movement samples: zero;
- restoring fallback entries across 20,932 fixed-ratio, 78,534 normalized-ratio, and 76,248 span-division calls: zero;
- production IWRAM use: 26,200 bytes, leaving 2,472 bytes below the 28 KiB limit;
- GBA assembly oracle: one completed run with zero failures;
- baseline pose outputs and screenshot: identical.

These older render-only measurements use a different timing interval from the portal-span replay above. Re-run the matrix after changes to geometry, projection, fixed-point math, publication, lighting, or frame timing.
