# Shared-BSP renderer

## Runtime contract

Doorway has one BSP-authored YZ profile extruded through logical X layers. The compiler preserves polygon order for point location and the BSP for the structural viewer. It emits a separate, flat list of visibility edges for each sector. SDL, Wasm and GBA share the same visibility, projection and material code.

Each refresh, `Game::Simulate()` processes input, moves the camera, runs any pending 30 Hz object ticks and builds sprites. `Game::Render()` draws the map, resolves OBJ priorities using the live depth rows and prepares lighting. `Game::FlipAffineBuffer()` publishes the completed buffers at VBlank. The 160-row POD layout in `game/World.hpp` is part of the IRQ ABI. HBlank publishes row `vcount + 1`.

## Compiled portal spans

- The compiler resolves each primary edge's sidedef, neighbor, direction and farthest Z. The current camera's pitch and FOV keep all rays moving toward increasing Z. Descending far Z lets the runtime stop at the first edge behind the camera. It still compares overlapping depth ranges at runtime. Changing the allowed camera range requires revisiting this condition.
- The renderer projects candidate edges, finds runs with a common nearest hit and emits BG2 with its X window. It retains the parent bounds for clipping BG3. A compile-time scan of each doorway material finds the first and last transparent texture rows. The renderer uses the actual sampled BG2 V coordinates to skip opaque rows at either end of a portal before drawing the neighbor. Children reuse the root's projected edge storage. There is no per-layer BSP.
- Anchor pairs share a normalized reciprocal. The compiler also detects a common texture scale and whether all texture V deltas fit unsigned 16 bits. The emitter keeps the general arithmetic for maps that fail these checks.
- The compiler recognizes a rectangular opening made from the demo tileset's blank GID 1 in a unique far wall. It preserves the full aperture for sidewall coverage. Only the test for skipping an entire room in its last convex section uses a half-unit inset for sampling error. If the whole viewport fits, it advances the render root once, skips the entry face and spends both backgrounds in the next rooms. Gameplay sector membership stays unchanged.

### Looking through two doorways

When the foreground frame is visible, two independently transformed door frames can use both backgrounds on the same line. The second door can still show static scenery. An optional `vista_eye_z` on its sidedef reserves three copies of the door in the affine atlas. `tools/portal_views.py` casts rays through the original tiles at build time, filling only transparent texels and deduplicating the resulting 8×8 tiles. The source door retains its transparency when drawn on BG2. On BG3 the renderer selects the texture V base and a static palette for the composite.

Doorway uses eye Z of 8 for B→C and 25 for C→D. The three samples use Y = 0 and X = −6, 0, +6, switching at ±3. These are art choices. The distant image can step during strafing or when live rendering takes over. Each texel retains its own sector's distant light. The composite still shares the second slot's depth, with no independent moving objects or occlusion in the baked area. The build uses 214 of 256 affine tiles with unchanged DMA and OBJ requirements. Run `make generate` after changing either the map or the materials.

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

## Astra experiment with affine OBJ planes

The renderer projects three static textured planes for room C when looking from A through B. The wall, sloping floor and ceiling have independent affine matrices. This avoids CPU rasterization and uploading new tile pixels during play. The far door in C still shows a baked D. There is no independently simulated third-room scene or third depth buffer.

The asset generator finds a four-edge room bounded by two compatible views. It uses the compiled vertices, materials and texture coordinates to build these 4bpp OBJ patches in 1D order.

- Three 64×64 wall views contain the next room at the existing lateral eye stations.
- Each slope uses one 64×32 trapezoid with a far/near width ratio of 22/38. It matches the 60° centered handoff at Z = 12. The affine shear and scale move each frame. The same source pixels stay attached throughout the approach.
- The patches use 256 tiles, or 8 KiB, beyond the 352 existing sprite tiles. Together they use 19 of 32 KiB. The generator verifies that actor pixels only need indices 1 through 8.

`World::Render` takes the current build's optional OBJ buffer after `BuildSprites`. With a single contiguous eligible back-door span and no rejected hits, the renderer attempts to append all three priority-3 entries behind the actor entries. It charges actual transformed bounds to a conservative sprite scanline budget. Only successful admission restores the transparent BG3 door texture. This keeps the original baked image intact on failure. The game and browser viewer pass the same buffer. Map-only calls retain the baked result.

`primitiveCount` counts actor entries for depth tests. `matrixCount` includes the room entries for OAM publication. Disabled entries are retired on the next flip. RenderFrame, windows, HBlank streams and the four DMA allocations are unchanged. The 4bpp software sampler reads two halfwords per eight-pixel tile row.

### Scope and tradeoffs

The live path is tuned for Doorway's first room with |X| ≤ 6, |Y| ≤ 5, Z between 0 and 16, and vertical FOV of at least 60°. It retains the bake outside this region, for oversized or degenerate projections and under sprite pressure. On the centered 60° approach, every 1/8-unit step from spawn up to Z = 12 uses the planes. At Z = 12 the normal two-background handoff takes over. The fixed taper is approximate away from its reference pose. Switching to full affine sampling can still change individual texels. Pitch and the taper approximation can produce differences at the side edges. Room D remains static from this viewpoint. Changes to the room shape, layers or camera range require a new clipping sweep.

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

A fixed affine shear can follow the horizon, but it cannot move the vertical mortar joints at different rates across the wall. Instead, `game/SideWalls.cpp` intersects the current camera rays with the side planes every render. The background windows, actor depth tests, and 160-row IRQ layout are unchanged. Priority-3 affine objects carry the resulting wall texture behind the actors, room planes and both backgrounds.

### Projection and material

For a wall at lateral distance D, let u be horizontal offset from center, h the distance above row 80, f the focal length and p the pitch. At the center of each 2×2 screen sample the hit is

    Y = eyeY + D * (f * sin(p) + h * cos(p)) / abs(u)
    Z = eyeZ + D * (f * cos(p) - h * sin(p)) / abs(u)

The reciprocal table is shared by all rooms and both sides. Y and Z are linear down each column. A column advances in Q12 and starts each eight-sample run from its own center to limit accumulated error. At zero pitch a single Z lookup covers the entire column. Centered views share the projected tiles between the two sides. With pitch, the doorway can cross a column. The renderer trims the nearer strip in the opaque gap between wall and jamb to reveal the next sector’s lighting.

The two 128-byte profiles from `tools/side_walls.py` describe horizontal courses and vertical joints across a four-unit repeat. On first use the renderer expands these profiles into 15,872 bytes in external RAM. Each table has 64 center phases, with 41 Y or 21 Z slope steps. Negative Z steps reflect around phase 3. The material coordinates inside a run are quantized more coarsely than in the old 62,464-byte tables. Projection and the 2×2 sample footprint stay the same. Fine grain can still shimmer. The two profiles support staggered procedural masonry. Arbitrary painted textures would require a different sampler.

### Diminished lighting

`game/Lighting.hpp` defines the distance response for the world and actors. For sector light L in 0..31 and forward camera depth d, the current curve is

    t = min(d / 16, 1)
    light = min(31, round((L + 5) * (1 - t) + 0.875 * L * t) + lavaBoost)

`fadeDistance` sets the end of the fade in world units. Use a power of two for the fixed-point division. `farSixteenths` sets the final brightness as a fraction of the authored level, currently 14/16. `nearBoost` adds five steps to the foreground. `lavaBoost` adds three steps to Doorway's horizontal group, which contains only lava. A, B, C and D have authored levels of 24, 10, 28 and 14, reaching 21, 9, 25 and 12 respectively in the distance. Light comes from the sector owning the hit. The depth is measured from the camera through every portal.

- BG2 and BG3 use the row's interpolated ray multiplier times focal length. Level front-facing walls reuse a constant depth. Floors, stairs, ceilings and tilted walls use the same formula. The grouped palette and residual darkening still resolve two live layers sharing a material on one row.
- The side plane has constant camera depth down a column, even with pitch. The reciprocal used for texture projection also gives depth `f * D / abs(u)`. At compile time the renderer picks four grayscale shades spaced two indices apart per light level with a mean near that of the brick material. Adding the broadcast bias to eight packed 0, 2, 4 or 6 samples yields 4bpp indices in 1..15 without carry. Bank zero reserves index zero for transparency.
- Distant OBJ surfaces use the corresponding BG palette colors from `game/VistaPalette.hpp`. Bank one holds seven C brick tones, four D brick tones and four D lava tones. C slopes use four spare colors in bank two. Actors use banks 2..15 with lighting evaluated at each primitive's center, plus the existing box face offset.
- A composite BG3 view is prelit at the distant end of the curve. Its high nibble selects a source sector plus one, and the low nibble selects a material color. This encoding supports the first 15 sector IDs and 15 material colors. It keeps those texels outside the 11 dynamic palette entries. The composite opts out of the blend residual. A successful live replacement restores both the original texture and its dynamic lighting group. Increasing the fade range beyond the baked geometry's distance can make transitions visible.

### Forward motion through the first doorway

At X = −0.125, Y = 0, vertical FOV 60°, the old off-center slot limit could replace C with a baked view as the actor bounds grew, then switch it back. In the static actor replay those changes happened at Z = 4.75 and 6.75. The live wall also mapped D's brick to a near-uniform gray. The new palette retains separate dark tones. The extra slot cap now applies only above 60°. The tile, matrix and scanline limits remain active at every FOV.

The approach now retains the live room through Z = 12, followed by a single handoff to BG3 at Z = 12.125. At that step the mean absolute red-channel change in the central floor sample (X 103..137, Y 97..112) fell from 35.4 to 11.0 on a scale of 0..255. This host comparison uses the two demo objects at their initial positions. It includes normal motion and the lighting change. It measures neither full-image error nor general texture aliasing.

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

### What replacing the distant views requires

Removing the BG3 composite alone on c4f1c53 left 6,418 and 1,346 uncovered pixels at the two lower approach poses with the billboard advanced 1,800 ticks. Peak mixed cost fell only from 274,109 to 274,058 cycles. A failed projection usually costs time before selecting the bake. The composite itself is just a texture base and lighting group.

A separate host sweep used 30,000 poses in A and B with |X| ≤ 6, |Y| ≤ 5 and the two initial actors. It counted visible apertures through both background masks before actor occlusion. Rows are grouped by the room behind BG3, even when the render root moved ahead of the camera. A live view of C still embeds a static D in C's wall.

| Destination | Vertical FOV | Visible apertures | Baked in current build | Baked with soft limits removed | Largest current baked pixel count |
| --- | ---: | ---: | ---: | ---: | ---: |
| C | 30° | 3,315 | 3,315 | 3,315 | 30,543 |
| C | 60° | 4,547 | 2,042 | 1,825 | 9,884 |
| C | 90° | 4,717 | 4,442 | 1,474 | 4,813 |
| D | 30° | 3,843 | 3,843 | 3,843 | 21,477 |
| D | 60° | 4,593 | 4,593 | 4,593 | 6,085 |
| D | 90° | 4,729 | 4,729 | 4,729 | 2,746 |

Removing the four-strip and wide-view upload and slot cutoffs retained the hardware checks. The same 214,590-refresh replay had zero repeats, but 13 mixed frames exceeded 260,000 cycles and the peak rose to 265,346. The working build retains the cutoffs.

The next experiment should replace D first. At 60° its aperture fit a 64×64 rectangle in 3,991 of 4,593 views and a 128×128 rectangle in all of them. Those bounds describe coverage only. Project D's wall and visible slopes separately behind a transparent C door, and reserve sidewall strips only over the exposed rows. Then test both B→C→D and A→B→C→D. Replacing C's three wall stations with one transparent wall would free 128 OBJ tiles. At 30° the C opening can span 240 pixels, so the renderer also needs to reuse backgrounds on rows where the foreground is clear or split the projection across multiple objects. Check actual per-row OBJ costs against the 1,210-cycle limit before removing either fallback.

### Doorway checks (3a1021b)

At X = 0, Z = 23.5, 60° vertical FOV, the old half-unit margin reduced the projected coverage of the second room by roughly 6.6 pixels per edge before overlap. At Z = 10.125 the strafe between X = −4.875 and −3.625 crossed the old live-plane eligibility boundary. This changed the apparent light of C from the B doorway's palette to a bright OBJ bank. Both positions now admit the same live C bank. Baked rays that reach side planes use the procedural stone profiles at the actual hit.

A software coverage sweep counted pixels with neither an opaque BG nor an OBJ. It sampled 121 pitch positions at Z = 23.5 and 113 lateral positions at Z = 10.125, with Y = 0 and vertical FOV 60°. The old renderer had uncovered pixels in 169 of 234 poses. The revised renderer had none in this sweep.

| Production mGBA replay | Refreshes | Median | p95 | Peak | Cycles left at peak | Repeated frames |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| General | 69,912 | 156,660 | 207,521 | 242,395 | 38,501 | 0 |
| Lateral | 89,472 | 176,118 | 215,823 | 242,996 | 37,900 | 0 |
| Mixed | 55,206 | 176,942 | 222,011 | 268,217 | 12,679 | 0 |

The run excludes the first 16 refreshes per sequence. The image is 64,608 bytes with 130,596 bytes of EWRAM free. Hardware timing remains unverified.

### Publication and limits

Each OBJ frame holds up to 6 KiB of new wall data. Transposing the tiles puts eight consecutive vertical samples into one word. Three doubled 32×32 squares cover a full strip. A narrow strip can use five doubled 16×16 squares to reduce scanline cost. Only the tile rows facing the screen need separate storage. VBlank copies the completed tiles with 16-bit DMA3 before rearming the window stream. The four HBlank streams remain unchanged. SDL and Wasm read the same tile words from the OBJ frame.

- Static assets use 608 OBJ tiles and the upload reserves up to 192 more, leaving 224 free. Production IWRAM uses 28,344 of 28,672 audited bytes. The benchmark build uses 28,512 bytes.
- Actors can use up to 26 affine slots. Six slots and 276 scanline cycles are reserved for walls. Admission charges the full transformed width, including offscreen pixels. Under heavy sprite pressure, strips at the end of the room traversal can be dropped, exposing the dark backdrop.
- Doorway's live third room falls back to the existing bake if it needs more than four wall strips or exceeds the tile, matrix or scanline budget. Off center above 60° FOV, the live path also caps scenery at 17 slots, or 12 when the upload exceeds 832 words. The centered 60° approach retains the live planes. The symmetry and pitched depth bounds are checked against the compiled map.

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

The generator packs BG tiles, the affine map and static OBJ graphics into 4,808, 932 and 3,978 bytes respectively, down from a combined 51,712 bytes. The decoder reads literal, repeated and backwards-copy commands once at boot and writes halfwords directly into VRAM. Overlapping copies are read in forward order. Host tests compare all decoded pixels and tile indices against the source arrays. Compression depends on the artwork. The current 96 spare OBJ tiles hold 3 KiB, so additional animation will need a residency budget even with room in EWRAM.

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
