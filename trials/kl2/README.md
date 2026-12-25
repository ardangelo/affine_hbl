# Last Copy | Scene Inspector and rolling turns

From the checkout root, run `make -C trials/kl2 inspect`. This starts a fresh Blender session with the **Market** tab in the 3D View sidebar. The local Steam installation is read only. Set `KL2_ROOT` to the install directory if it is outside the default Flatpak Steam library. The GBA build has no dependency on the install or Blender.

## Explore

1. Use **Plan** for the five SubMarket zones or **Entry** for the first elbow. Orbit or zoom as usual. Select a box to see its dimensions in the Market tab. Use the visibility switches to separate low objects from partitions, or turn on the two additional groups.
2. Select **P12** through **P11** in route order to look through each opening. The pink outlines are the measured planes. Green arrows show the stored normals, which can point against travel. Select an outline and inspect Object Properties → Custom Properties for its center, normal, width and height.
3. Choose **Turn at entry** and scrub or play frames 1–45. The Image Editor on the right follows the same frame. The animated reference camera moves at a fixed height into the elbow between P12 and P8. Its position follows the 45 samples exported by the native trial. Its yaw matches the prototype at frames **13** (0°), **21** (45°) and **29** (90°). The route is illustrative. The scene files contain no playthrough camera recording.
4. Use **Profile**, **GBA Incoming** and **GBA Outgoing** to see the original trial's two sectors. These are the textured Stage Designer guides. The Image Editor is the authoritative engine picture. The marker for the camera turn on the reference side and the unfolded GBA rooms use different coordinate systems and scales.
5. For a larger image, hover the Image Editor and scroll or press Ctrl+Space. In a camera, use Numpad 0 to return to the viewport or Shift+` for Blender walk navigation. Home over the timeline fits the frame range.

The map inspector reads the installed PC version's L01 visibility records and one common class of physics bounding volumes. On the inspected installation it checks 35 planes and finds six touching the SubMarket. It shows 1,123 of 1,497 candidate boxes by default. The classifications are heuristic. Nearby scenery can appear and pieces can overlap or be absent. These boxes are useful for studying proportions, offsets, corners and cover. They cannot establish exact triangles, material assignments, collision or walkability. Blender XYZ corresponds to game XZY. The portal locations are scaled by 1/100 to line up with the physics data.

## Original single-elbow prototype

Open `build/kl2/LastCopy.gba` in mGBA. Hold Up from power-on to check the uninterrupted approach. To try a late change, stop at the counter just before the yaw begins, then press Select while moving forward. The new camera appears immediately. If the new views need more time, the player stays at turn entry while actors continue moving. Backing away is always available.

| Control | Action |
|---|---|
| Up or Right | Advance |
| B while advancing into the elbow | Choose a left turn in the single-elbow single-plane builds |
| Down or Left | Reverse |
| Release | Hold the current position or turn angle |
| A + Left or Right | Shift X in quarter-unit steps between −0.5 and +0.5 |
| A + Up or Down | Adjust pitch in 2° steps between −6° and +6° |
| Select | Switch in place between the 68° level preset and the 78° preset with X +0.5 and pitch +6° |
| Start | Reset to the approach with the selected preset |

The two presets use vertical FOV. Position, pitch and lens controls lock during the 15 intermediate angles. The route still accepts forward, reverse, hold and reset. One gallery guard patrols while the camera turns.

## Four-room round trip

Both four-room profiles use the [shared turn renderer](../../docs/architecture.md#optional-rolling-turns). The engine owns the track cursor, partial preparation, two cache slots, actor refresh and single-plane projection. The trial supplies the route, camera controls, sector filtering and frame budgets. `prepare.py` writes `turn_profile.hpp` in each private build directory. The original single-elbow comparisons keep their uncached scheduling and optional two-depth projection in `Runtime.iwram.cpp`. They use the same [sampling kernels](../../game/render/TurnRaster.hpp).

Open `build/kl2/chain/LastCopy.gba`. Hold **Up** through Arcade, Stacks, Lobby and Gallery. Hold **Down** to back out. The track turns right, left and right. Release travel halfway through a bend, try the camera controls, then reverse. Four wardens keep patrolling throughout.

| Chain ROM control | Action |
|---|---|
| Up / Down | Advance / reverse |
| L / R | Lower / raise the camera by 0.25 units per tic, up to ±1.5 from spawn. Both together cancel. Works while moving, turning or holding |
| Left / Right | Pitch down / up in 2° steps, from −6° through +6°. Combine with travel or hold the current turn angle |
| B + Left / Right | Shift the player laterally by 0.25 units per tic, within ±0.5. Works while travelling |
| A + D-pad | Adjust in place. Up / Down changes pitch, Left / Right changes X |
| Select | Toggle between 68° level at X 0 and 78° at pitch +6° and X +0.5. Height stays unchanged. Try pressing exactly as yaw starts |
| Start | Reset the route to the selected preset |

```sh
make -C trials/kl2 KL2_MODE=chain moving heights
KL2_MODE=chain python3 trials/kl2/chain_movie.py
```

For just the ROM use the `gba` target. `mgba` adds host comparisons, preset switches, holds and reversals. `stress` adds full pose sweeps and about-faces. `moving` also tests edits on the straights and consecutive runs with continuous camera input. `heights` checks all 13 height levels against both lenses, five X offsets and seven pitches. It also varies height while cycling the other controls. `compare` runs `mgba` and makes all three movies using the local FFmpeg and font prerequisites.

- `Height.mp4` compares two mGBA runs at the same pitch, lateral position and lens. The cameras start at opposite height limits by the first bend, cross at 45° in the middle bend and retrace the route. Y is relative to the spawn. The bars show the timed share of the frame budget.
- `FourRooms.mp4` shows the two preset mGBA runs side by side.
- `PoseChanges.mp4` toggles Select on all six turn entries. The left panel shows mGBA. During each bend the right shows a native control with static endpoints built specifically for that pose and the same patrol timing. The bar shows the measured GBA build time. The reference images only exist on the host.

| Bend | Direction | Default route tics | Unfolded Z at entry | Unfolded Z at exit |
|---|---|---:|---:|---:|
| Arcade to Stacks | Right | 26–42 | 9 | 37.5 |
| Stacks to Lobby | Left | 54–70 | 40.5 | 67.25 |
| Lobby to Gallery | Right | 82–98 | 70.25 | 84 |

`chain.py` builds one private four-sector map. The three portals use 32 × 32, 32 × 32 and 16 × 32 texel openings. Four wardens keep patrolling. Only the source sector's actors are projected onto each view to avoid showing them twice in the unfolded corridor. The two actor layers refresh on alternate turn tics, so a newly visible enemy can lag at an edge.

### Live camera and spacing

Each corner uses two runtime views, both at X 0 with a level 80° vertical FOV. This extra coverage reduces edge stretching when the player switches to the 78° lens. Each output column uses the live focal length for the ray direction and the prepared focal length for its source coordinates. Pitch changes the horizon of the live ray. Both lateral and vertical displacement use the same 16-unit plane. At the 80° source lens, raising the eye by one unit subtracts about 2.97 half-resolution rows from the lookup origin. The image moves down as it would for a raised eye. The offset stays in Q12 through the column calculation. Bounds for the first and last sample use the shifted origin before entering the pixel loop. No second image pass is required.

On straight sections the renderer uses the actual camera. During turns it projects moving actors at the reference pose, stamps them onto the prepared images and warps the result using the requested pose. The nearer side refreshes first. Both source pages then alternate. The live camera remains editable while moving, holding or reversing. Only the display warp changes when the player adjusts pitch, X, height or lens. The source stays at its reference height for both endpoint images and actor rendering. The ordinary actor renderer maintains its own geometry pages and the predictor can still work on the next corner.

This approximation cannot reveal hidden surfaces. Nearby actors and shop fittings share the plane's lateral shift. Inclined walls, ceiling lights and shelf edges can move differently in the pose-specific render. The 120 × 80 source also loses some detail when cropping to 68°. At the height limits, nearby floors and shelving can shift when the display switches between live rendering and the turn. Yaw follows the track. The trial assumes the reference and live eyes remain in the same sector with the same visible portals. Test that assumption before extending this technique to stairs, low openings or stacked rooms. Free yaw, arbitrary lenses and dynamic scenery are outside the test.

At 0.25 units per tic the default gives **3 straight units** from bend exit to the next entry, or 7 units between starts including a 16-tic bend. The earlier pose-specific build needed 5 straight units for the tested early edits and held 10–12 tics for a last-input preset switch. The current trial passed both at 3 units. This is a tested spacing for this map. `KL2_GAP` and `KL2_APPROACH` set the straight and initial preparation times in tics (12 and 26 by default). There are 24 tics after the last bend. Changing the gap shifts exit anchors within the same sectors. A genuinely unprepared corner can still block travel.

| Default 12-tic gap in mGBA | Result |
|---|---|
| Two FOVs × seven pitches × five X offsets | 70 steady round trips, 70 with edits on the straights and 70 with edits at entry and during yaw. No skipped steps or extra waits |
| Last-input X or pitch edits | 420 turn entries. Both static views stayed complete and the active geometry build counter stayed unchanged through yaw |
| Select on all six entries | Zero waits. All 90 intermediate captures matched the same ROM with the target preset chosen in advance, pixel for pixel |
| Height sweep | 910 round trips and 5,460 turn entries. Each approach changes height, restores the target level on entry and sweeps six steps during yaw. Both views stayed ready and the active build count stayed fixed through each bend |
| Native comparison using the same wide reference | All 180 intermediate preset captures and 180 height captures matched within seven RGB levels |
| Backtracking | 60 sustained about-faces across the middle bend, both preset reversal scripts and a held 45° camera sweep followed by immediate retreat |
| Continuous controls | 24 round trips with repeated lens switches, pitch, strafe and mixed input, plus 24 with the shoulders sweeping height throughout. The held-turn test covers both height limits, opposite inputs, reset and backtracking |
| Entire chain suite | 307,768 two-refresh intervals at 29.86 FPS. Peak timed build 545,280 of 561,792 cycles |

The replay checks displayed page cadence, route position, readiness, height relative to spawn and all four patrol positions. Timer 2 measures the build before publication in 64-cycle increments. These are emulator results. The time left after a build also pays for the flip and interrupts.

### Scheduling and memory

The trial uses a third code overlay at the same IWRAM address as geometry and actor code. The link audit opts in with `--turn-overlay`. It verifies the placement of the sampler, actor patcher and projection routines. The largest overlay still determines the peak. The padded multiboot image is **117,760 bytes**. Free audited IWRAM is **956 bytes**. Free EWRAM is **31,348 bytes**. Height adds no new image buffers or per-pose data.

During yaw the predictor uses spare time after composition to rasterize the next pair into the other cache slot. Reversing redirects prediction. In-flight rows can continue on the exit and the next straight tic. Each static image carries a key for X, Y, anchor Z, pitch and FOV. Only fully sampled images publish a cache key. A matching partial prediction can continue using its scratch geometry. Two steps past an elbow, preparation switches to the next pair. Returning to the previous boundary can reuse its cached pixels. The live projections use separate four-bit surfaces. Geometry jobs during yaw start below 313,000 elapsed cycles. Row sampling stops admitting work at 485,000 cycles. Recheck these thresholds for new sectors, apertures and actor loads.

| Storage in the linked trial | Bytes | Scaling |
|---|---:|---|
| Route records | 48 | 16 per elbow for start, two Q8 anchors and handedness including alignment |
| Motion and sine tables | 68 | Shared across all turns and poses |
| Palette remap | 256 | Shared by this art pack |
| Static endpoint pixels | 19,200 | Four 120 × 80 images at 4 bits/pixel in two reusable slots |
| Projection surfaces | 10,240 | Two 80-row images with 64 bytes per row |
| Geometry and depth scratch | 19,132 | One reusable job |
| Mirrored tilemap prefix | 0 | Read both the tilemap and immutable character data from VRAM |
| Turn overlay load image | 3,972 | Shared code, counted in multiboot size |

No baked turn frames, per-pose warp tables or per-corner depth maps are stored. The buffer rows above exclude small keys, dirty bands, counters and ordinary engine state. A hundred route records would take 1,600 bytes, 1,552 more than three. The flat build would have 29,796 bytes left before adding any geometry, art or actors. Its textures already use 45,056 bytes. Branches would need a policy for choosing the next pair. Changing scenery requires invalidating its cached endpoints.

### EWRAM and larger maps

| Linked profile | Free before (bytes) | Free now | Recovered | Free audited IWRAM | Peak timed build (cycles) |
|---|---:|---:|---:|---:|---:|
| Four rooms, flat | 1,532 | 31,348 | 29,816 | 956 | 545,280 |
| Four rooms, terrain | 676 | 28,420 | 27,744 | 956 | 545,984 |
| Eight vaults, seven bends | 31,856 | 59,104 | 27,248 | 848 | 532,096 |
| Sixteen vaults, fifteen bends | 29,776 | 57,008 | 27,232 | 812 | 547,968 |

Each row compares the same map with the old and new layouts. The graph baselines also zero-initialize the raster workspace to avoid a dynamic initializer. Multiboot EWRAM includes the linked payload. The flat and terrain builds trade 152 bytes of audited IWRAM for the smaller EWRAM footprint.

A live row stores pixels 0–3 in the low nibbles of one word and pixels 4–7 in the high nibbles. This repeats for 120 samples. Four spare bytes keep the pitch a power of two. The projection clamps boundary samples instead of allocating repeated edge rows. Both lenses retain the same virtual overscan. A prepared counter now reaches 81 after geometry and 80 image rows. The opaque turn pass renders local actor depth and lighting while skipping the covered background geometry for walls and portal views.

Against `1246d03`, all 1,080 native turn captures and all 900 intermediate mGBA captures matched exactly. Three live frames on the terrain low-eye return changed by 10, 20 and 20 pixels in the bottom five rows (`lowwide236`, `237`, `239`). Rendering the hidden background in a control build also changes this strip on the host. The live transition is not bit-identical.

Run `make -C trials/kl2 scale` to generate both longer routes from the engine's sloped vault fixtures. Each room has an urn and shared side materials. The tests use 2 texels per unit, eight-texel-high openings, a fixed eye at Y 4 and ten straight units between turns. They use 16,384 and 13,312 texture bytes respectively, far less than the shop. Both lenses completed both directions with no travel holds in 5,160 two-refresh intervals. The graph builds admit prediction below 292,000 cycles and rows below 457,000. The sixteen-room run has little time left for publication.

Before splitting endpoint work, the same room counts with taller openings missed publications when a live view coincided with endpoint geometry. The 32-actor test also missed deadlines on straight sections. The following experiments keep the original control builds available.

### Handicam with rolling turns

```sh
make -C trials/kl2 KL2_MODE=chain handicam
make -C trials/kl2 KL2_MODE=terrain handicam
```

Open `build/kl2/<mode>/handicam/LastCopy.gba`. Walk with Up or Down and hold B for the sprint gait. B still enables lateral adjustment. Travel stays at the same quarter-unit speed so both runs reach each bend together. The normal ROM keeps its steady camera.

The [trial adapter](Handicam.hpp) samples [CameraMotion](../../game/play/CameraMotion.cpp) once per simulation tic using signed travel for stride. It applies the right-shoulder offsets to the current controls, with X, height and pitch bounded by the tested range. Straight travel uses the Z displacement directly. During yaw, a first-order focal adjustment on the 16-unit plane approximates Z, capped at 120 pixels. The reference views stay fixed. The controls retain their original pose when the gait settles. Sump07 combat impulses and follow collision are outside this test.

| Handicam build | Free EWRAM | Two-refresh intervals | Peak timed build |
|---|---:|---:|---:|
| Flat | 28,940 | 12,136 | 541,568 |
| Terrain | 26,020 | 12,952 | 543,616 |

Each profile runs 66 cold boots covering walking, sprinting, both lenses, simultaneous camera edits, held yaw, settling and reversal at all 15 intermediate angles of the middle bend in both directions. The replays check actual position, publication and readiness. The round trips also check that pitch moves during yaw or stays at a control limit and that the active geometry build count never rises inside a bend.

### Handicam swing-out

```sh
make -C trials/kl2 KL2_MODE=terrain swing-compare
make -C trials/kl2 KL2_MODE=chain swing-compare
```

The `swing` target alone builds and tests the alternate camera. `swing-compare` also runs the rail control and produces `build/kl2/<mode>/swing/Comparison.mp4` from matching mGBA sprint inputs. It checks that every live frame outside yaw matches pixel for pixel. Open `swing/LastCopy.gba` for the alternate camera and `handicam/LastCopy.gba` for the rail. Both use the same gait, buttons, 16-tic turn, endpoint images and moving guards.

The experiment models an operator swinging wide and catching up with the pan. It uses a designed curve. It does not reconstruct a measured camera path from the PC game. For turn fraction *t*, a lateral offset of 1.125 × 16*t*²(1−*t*)² world units follows the outside normal to the rail. The offset and its slope vanish at both anchors. The pan lags by up to 3° on entry and leads by up to 3° on exit. The camera travels 5.77 units instead of 4.00 in the same 0.54 seconds. Travel peaks near 0.41 units per tic at the apex. Reversing retraces the curve and the handheld gait keeps ticking. The offset is visual and performs no collision sweep. Allow space on the outside of the bend.

`TURN_SWING` is the peak displacement in Q8, set to 288 in these builds. It costs 128 extra bytes of multiboot payload on the shop profiles and uses the same IWRAM allocation. The four-room swing suite completed 25,088 two-refresh intervals across 132 replays with a worst timed build of 543,936 cycles. The terrain ROM has 25,892 bytes of free EWRAM.

### Full portal openings and crowds

```sh
make -C trials/kl2 production
```

The [production test](production.py) uses the original 16-texel-high apertures, twice the height of the earlier [scale control](scale.py). It runs both camera curves with both lenses, walking, sprinting, mixed pitch, strafe, height and lens input, plus reversals across recently visited turns. Sprint changes the gait and keeps route speed fixed. The straight between turns is ten units. Track position, cache readiness, actor drops and displayed page cadence are checked separately. ROMs are under `build/kl2/scale/<case>-swing/LastCopy.gba` and `<case>-rail/LastCopy.gba`.

| Case | Rooms | Actors in map | Free EWRAM with swing | Free audited IWRAM | Peak cycles with swing |
|---|---:|---:|---:|---:|---:|
| `wide8` | 8 | 8 | 56,056 | 832 | 527,872 |
| `wide16` | 16 | 16 | 53,976 | 796 | 528,512 |
| `dense` | 8 | 32 | 44,352 | 2,352 | 542,976 |
| `moving` | 8 | 32 | 44,352 | 2,352 | 542,016 |
| `packed` | 8 | 32 | 36,008 | 660 | 518,784 |
| `patrol` | 8 | 32 | 36,008 | 660 | 537,344 |

All 96 production replays finished at 29.86 FPS in mGBA. Every one of the 99,080 measured display intervals lasted two refreshes. The maximum timed build across both camera variants was 542,976 cycles. The remaining 18,816 cycles must also cover publication and interrupts. These are synthetic fixtures with shared artwork and 13,312–28,672 texture bytes, compared with 45,056 bytes in the shop.

The two wide fixtures use the original sprite renderer. The `dense` and `moving` controls distribute four actors per room. In `moving`, sentries and wraiths patrol laterally. Every active actor ticks. As on the shop route, the trial draws actors from the current source sector to avoid duplicates through the unfolded portals. Peak admission in the distributed controls was four.

- **Scheduling.** `TURN_STAGED` spreads private sector projection, walls and portal images across tics. The live view still finishes every tic. Prediction starts a phase below 306,000 cycles. Row admission stops at 451,000 cycles on the wide fixtures and 466,000 on the crowd fixtures. The initial pair is prepared before the first publication.
- **Distributed crowd controls.** With `TURN_CROWD` alone the renderer disables actor shadows, limits billboard enlargement to 1.25× native size and removes skew when capped. This bounds close-up size, which is most noticeable as the eye passes an actor. The level turn sampler clips the affine box once and reads resident or masked tiles directly. The regular shop builds keep their existing sprite scaling and shadows.
- **Fidelity check.** The [native comparison](graph_check.cpp) keeps the same sprite settings and disables both staging and the fast sampler in the control. All 3,000 turn images matched byte for byte with both lenses and directions. This comparison isolates the optimizations from the deliberate sprite quality changes.
- **Limits.** The `tight` diagnostic retains the older 2.5-unit gaps. It held at entrances while rows finished, even though page cadence stayed at two refreshes. Run `KL2_MODE=chain python3 trials/kl2/production.py tight` to reproduce that failed check.

### Sixteen actors in the first room

```sh
KL2_MODE=chain python3 trials/kl2/production.py packed patrol --native --capture
KL2_MODE=chain python3 trials/kl2/production.py packed patrol --rail
```

Open `build/kl2/scale/patrol-swing/LastCopy.gba` for moving enemies or `packed-swing/LastCopy.gba` for stationary enemies. Hold Up or Down to travel, B to sprint and Select to switch lenses. Start resets the run. The first room contains seven enemies and nine props at the same Z, spaced one unit apart. All 32 actors tick across eight rooms. The silhouettes overlap, especially as enemies cross paths. Admission counts the actors submitted for drawing, including ones covered by another sprite.

Both profiles enable `TURN_LOD` with Handicam. Across 32 mGBA runs, all 31,832 intervals took two refreshes. No route step stalled and no hardware admission failed. The worst timed build left 24,448 of 561,792 cycles for publication and interrupts. With the enlargement limit removed and the original admission policy, the two stationary-crowd swing sprints missed 250 and 273 of 1,098 intervals each.

- **Distance and detail.** A projected footprint up to 31 pixels uses a 16×16 version of the current animation pose. Larger poses use the 32×32 source and can span multiple affine objects. The native test checks that a first-room sprite exceeds 2× width on both lenses. Small unmirrored props between 13 and 18 pixels snap to a 16-pixel box anchored at the feet. Shadows stay off. Conservative clipping can trim a texel at a wall or floor.
- **Priority.** Subject and focus retain their reservations. Other enemies precede props, ordered by horizontal ground distance to the eye. The renderer restores depth order for drawing, with priority breaking ties on a common Z plane. It budgets scanline cycles and sprite work before masking, with less work available under pitch. During a turn, each refreshed endpoint gets at most one actor. Actors can pop in or out as the budget changes.
- **Measured visibility.** At 68° all 16 were admitted on 16 frames of the stationary and moving sprint round trips. The pitched 78° sprint peaked at ten. All seven enemies were admitted throughout the first 50 positions on both approaches and returns. The native test checks the nearest enemy against the live patrol positions through step 104. At short range the budget may leave only one enemy. Two displayed-page masks identify admitted and reduced-detail slots 0–15. Hardware drops are counted separately.
- **Preparation.** Adjacent samples of one magnified background texel reuse its index. On backtracking, a cold geometry phase waits until the live view is priced and the timer is below 350,000 cycles. The native control disables repeated-sample reuse as well as staging. All 840 packed-room turn images matched.
- **Space.** The padded swing ROM is 129,280 bytes. Its compile-time mip sheet costs 264 bytes per unique bottom-centred 32×32 patch, or 6,336 bytes for these 24 poses. The sheet is shared across rooms and turns. Relative to the distributed swing controls the full profile uses 8,344 more EWRAM bytes and 1,692 more audited IWRAM bytes. The fixture shares artwork and leaves little IWRAM for additional hot code.

## Terrain stress test

```sh
make -C trials/kl2 KL2_MODE=terrain compare moving heights
```

Use `build/kl2/terrain/LastCopy.gba` with the four-room controls above. Run `compare` for the native and mGBA comparisons, `moving` for the motion suite and `heights` for the full pose matrix. The output directory is separate from `chain`. Doorway leaves turns disabled.

- `Height.mp4` shows two eye heights at the same pitch and X. Watch the first exit under the lintel, then the opposing height sweeps during the second turn.
- `PoseChanges.mp4` compares Select on the first yaw input with a host reference prepared for each preset. `FourRooms.mp4` compares the two steady presets.
- `Sightlines.png` shows two centerline visibility checks from the compiled YZ geometry. The turquoise ray reaches the gold point. The pink ray intersects solid geometry first.

| Room | Geometry in world units | Minimum vertical eye clearance |
|---|---|---:|
| Arcade | Three steps rise 0.5, 0.5 and 0.25 at Z 4, 6 and 8. The landing drops 1.25 at Z 13 | 0.25 |
| Stacks | Raised sill and lintel leave a four-unit opening at Z 38.5–39.75. A second lintel spans Z 45–46 | 0.50 |
| Lobby | Floor falls two units over 30 | 2.45 |
| Gallery | Floor rises two units over 20 | 2.70 |

The trial crosses all three risers and the low opening. The drop and second lintel are visible beyond the turn anchors. The last two rooms use single-span sloped floors because the software portal views require straight flats. `terrain_walk` uses scripted shoulder input to climb and duck, then retraces the path. These tests cover the eye and renderer. Player body clearance, collision response and automatic stair following remain separate.

### Results and constraints

The flat profile's 12-tic straights produced waits on the held-angle retreat and a wide-lens reversal. The terrain default uses 16 straight tics (4 units) between bends. Starts are at 26, 58 and 90, with 16 tics of yaw each way. The minimum can vary with the rendered view. Cold sampling during the stair approach caused up to eight tics of waiting in the initial six probes. Extending the approach to 35 tics still missed a publication. The trial builds only the starting pair at load time. In the stair replay the first displayed page arrived at emulator refresh 42. The other pairs are prepared during play.

| Final mGBA run | Observed result |
|---|---|
| 910 combinations of height, pitch, X and lens | 5,460 turn entries with both views ready and no extra travel holds |
| Reversal and motion checks | Both directions, all 15 intermediate angles in the middle bend, held-angle edits, continuous input, stair climb and retreat passed |
| Entire terrain suite after first publication | 328,648 intervals across 310 replays, each two refreshes (29.86 FPS). Worst timed build 545,984 / 561,792 cycles |
| Start after the first pair has been evicted | Four trials held at spawn for 6–11 tics as the cache refilled. Guards and page publication continued |
| Link audit | 119,728-byte padded multiboot image, 28,420 bytes free EWRAM, 956 bytes free audited IWRAM |

Terrain retains 28 virtual overscan rows on each edge. The flat route uses 32. The terrain host comparison mirrors the ARM integer bearing calculation when selecting billboard frames. The Lobby patrol passes close enough to a 22.5° boundary for libm and ARM to choose different poses for two frames. All 360 final intermediate mGBA captures across the two presets and height sweeps matched the native reference within seven RGB levels.

### Where reprojection loses information

`terrain_probe.py` tests the compiled local profile in a vertical slice at X 0. It checks upper and lower clearance at each straight step and casts rays toward samples on the lower floor and second lintel. At Y +1.5 the live eye sees floor samples around Z 14.65–15.85 hidden behind the landing from the reference eye. At Y −1.5 it sees a narrow strip of the far lintel past the first. These are geometry visibility differences, independent of palette or pixel rounding. The two prepared images cannot recover the missing detail. Avoid placing important targets there. Check the lead time and sightlines per bend when selecting a new route.

## Original single-elbow rolling motion

Hold Up to walk at 0.25 units/tic for 44 tics. Yaw eases through 90° over tics 12–28. The camera travels four units along the bend, covering 620/256 units on each axis. Q8 rounding and the straight chord between samples give measured displacements of 0.2491–0.2515 units/tic. Reversing follows the same samples.

The larger curve needs room. On reset the trial moves the camera back from the map spawn at Z 3 to Z 0.578 to retain the 12-tic preparation window. The entry view is at Z 3.578 with the arcade corner still at Z 6. In the separately authored gallery the exit view is at Z 20, leaving 16 straight tics to Z 24. These route choices keep the camera clear of both counters without editing the map.

[TurnTrack.hpp](../../game/render/TurnTrack.hpp) stores 17 signed Q8 offsets (34 bytes). Integrating forward travel along the eased heading gives the curve. Reading the offsets in reverse gives the other axis by symmetry. The host exports right, forward and anchor Z in Q8 to `track.txt` for Blender and the comparison movie.

## Incremental preparation in the uncached comparisons

`Route.hpp` keeps each source camera at its endpoint while the compositor moves the eye. The first two map actors belong to the gallery. They keep ticking when excluded from the arcade view.

1. At video initialization, copy the tilemap and occupied parts of the immutable character blocks into EWRAM. This avoids contention with scanout. No endpoint images or turn frames are stored in ROM.
2. Predict both endpoint poses from the current X, Y, pitch and FOV and the two target Z coordinates. Walking along the route leaves these keys unchanged. A different key discards the affected geometry and all completed rows before the entry decision.
3. Use private geometry pages so the live renderer retains its actor fragments and DMA buffers. Each geometry pass is indivisible. The two preset starts can run a pass before the live render. Subsequent passes use the remaining frame budget. At either endpoint the sampler can borrow the matching live geometry for that tic. Only static wall strips, background spans and portal data go into the base images.
4. Sample one row at a time until the timer reaches 523,000 cycles. The remaining time covers the last row, interrupts and publication. The two preparation counters each reach 113 after one geometry step, 80 image rows and 32 pairs of replicated edge rows. These are work counts, not equal time increments.
5. Enter the turn only when both views match. The gallery refreshes actors on arrival. The arcade consumes the previous page's actors just before departure. During yaw, alternate source cameras with the two build pages to keep their wall geometry cached. Each side updates at roughly 15 Hz. An actor entering the newly revealed edge can briefly be absent or use its previous position.

## Joining the two views

`Depth.hpp` reads the compiled map's visibility chains at build time. For each endpoint it finds the nearest vertical boundary at eye height (wall or portal) and a rising step below the eye in front of that boundary. The foreground uses the step depth and its drop from eye height. With no step it uses the room plane. The compiled arcade distances are 14.422 and 3.672 units. The gallery distances are 16 and 4.25 units. Both rails sit one unit below the eye. The native test also checks a different profile with a descending edge and no remaining step after crossing the rail.

`Runtime.iwram.cpp` rotates a pinhole ray per column and selects the source with the larger forward component. Horizontal sampling uses the moving eye, with a limit on gallery magnification to keep the diagonal inside its aperture. The two views have different depths at the diagonal. Using each depth independently would still give a visible jump. For vertical sampling each pair of faces shares a depth interpolated by the squared sine of yaw, correcting for different counter heights. At either endpoint the weight selects that view exactly. The first eight-sample tile that can touch the counter switches to the foreground projection. Twelve affine objects expand the 120 × 80 samples to the display.

This is a two-plane approximation for full-width features in an unfolded YZ profile. Route anchors and the sector pair still belong to the trial. Sloped or partial-width features and multiple overlapping counters need richer coverage data. Actors share the room projection. No new map fields or turn images are required.

## Single-plane experiment

The default remains `dual`. `KL2_MODE=single` keeps the original map and compares one assumed distance (16 map units) across both images. `KL2_MODE=aligned` uses that same projection with a private change to the gallery counter. The original JSON and product engine stay untouched.

All builds retain the two prepared images, camera track, 16-tic rotation, controls and actor refreshes. A single plane uses one magnification for both views and one lateral offset per view. The squared sine of yaw blends the eye's forward displacement in the two local coordinate systems. A column uses the same transform from ceiling to floor. The single-plane ROM skips the compiled depth query and foreground switch. Nearby objects lose their extra parallax. Each endpoint still needs to be prepared.

| mGBA measurement | Two planes | One plane | One plane, aligned |
|---|---:|---:|---:|
| Peak build during rotation, cycles | 496,448 | 471,168 | 472,192 |
| Peak across all tests, cycles | 533,184 | 533,184 | 533,952 |
| Padded ROM, bytes | 109,632 | 109,120 | 109,120 |
| Free audited IWRAM, bytes | 100 | 224 | 224 |
| Exact right-turn joins out of 140 | 128 | 12 | 98 |
| Largest counter mismatch, screen pixels | 2 | 6 | 2 |

The right-turn sweep in each mode completed 5,880 two-refresh intervals across 70 poses. The main savings occur during rotation. The late lens change still took five extra tics at entry.

### Authoring for one plane

For a ledge crossing the join, match its vertical distance below the eye divided by its distance ahead at the two anchors. The projected height relative to the horizon is this ratio times focal length for a level camera. Check the result at both pitch limits. In this example the distances ahead are 3.672 and 4.25. Lowering the gallery lip from 1 to 1.15625 units below eye height matches their apparent height to Q8 precision. `variant.py` applies that edit only to the private map draft used by the aligned build and its Blender guides.

A post, a dark recess or a change in material can hide a texture break. Avoid carrying strong repeated lines across the corner unless both projections register. Keep close actors away from the join while turning, since they share the scenery's transform. The counter test measures one edge at 45°. It cannot establish fidelity for other surfaces or maps.

Run the three replays from the checkout root, then create the comparison without Blender.

```sh
make -C trials/kl2 stress
make -C trials/kl2 KL2_MODE=single stress
make -C trials/kl2 KL2_MODE=aligned stress
python3 trials/kl2/compare.py --planes
```

The optional builds live in `build/kl2/single/` and `build/kl2/aligned/`. `build/kl2/Planes.mp4` shows both lenses at full and one-third playback speed. The same mode selection works for the inspector.

## Left and right layout study

Run these commands from the checkout root. Open `build/kl2/<mode>/LastCopy.gba` in mGBA. Hold **Up** for right or **Up+B** for left through entry. You can release B as soon as yaw begins. **Down** retraces the chosen bend. Walk back through entry to choose again.

```sh
for m in aligned open canopy offset; do
    make -C trials/kl2 KL2_MODE="$m" stress || break
done
python3 trials/kl2/compare.py --layouts
```

`Layouts.mp4` and `LayoutsWide.mp4` in `build/kl2/` compare the presets at full speed and one-third speed. Left turns appear above right turns. Frame 20 in each PNG sequence shows 45°. Use `make -C trials/kl2 KL2_MODE=canopy inspect` or substitute another mode to inspect its unfolded guides in Blender. The reference camera still takes the right bend.

All four profiles use the same two anchors, 16-unit plane, FOV choices, actor simulation and track. B selects the sign of the lateral ray and eye offsets when the turn actually starts. It does not change the endpoint cache key. The two directions lead to the same gallery in each ROM. The original chevrons still point right on both paths. Use neutral or route-specific signage for a playable level.

| Mode | Geometry and observation | Peak yaw cycles | Peak build cycles | Late Select wait |
|---|---|---:|---:|---:|
| aligned | Paired counter lips meet cleanly. Near posts still slide. | 472,192 | 533,952 | 5 tics |
| open | Flat floor without counters. The dark tile grid changes direction at the join. | 457,024 | 533,696 | 5 tics |
| canopy | Flat floor plus paired beams seven units ahead, 2.25 above the eye. They meet but obscure the signs. | 473,088 | 540,160 | 5 tics |
| offset | Portal moved from Z 18 to 16. Only the exit has a raised counter at Z 26–28. The moving split cuts it off abruptly. | 466,432 | 535,360 | 6 tics |

The peak columns include the pose sweeps and replay cases. Every layout passed 70 poses per hand (two lenses, five lateral positions, seven pitches), including reverse travel. All 560 approaches entered without waiting after pose setup. All 47,040 sweep intervals took two refreshes in mGBA. The separate last-tic lens switch test held the camera at entry while the simulation kept running. All 15 frames after release matched a run with the lens set early. The 561,792-cycle budget leaves 21,632 cycles before the flip in the worst timed build.

At 45°, the counter lip matched in 98/140 right and 102/140 left passes. The worst step was two screen pixels. The unadjusted single-plane control had just 12/140 exact matches per hand and a worst step of six pixels. To isolate the overhead silhouette, compare the canopy and open images at the same tic. Measure the lowest changed row above Y 92 in a six-pixel strip on either side of center. This matched in 124/140 right and 86/140 left passes, with a maximum two-pixel difference. This test measures a visible outline. It cannot detect all texture mismatches or establish a bound on geometric error.

The replay compares 60 intermediate captures per single-plane layout against the software sampler. The native reference uses measured ARM rounding for the two presets. Host libm differed by one fixed-point unit in focal distance at 68° and in the forward Y coefficient at +6° pitch. These differences could select the adjacent texture row before reprojection. The trial host checks those values and matches the ROM before rendering its reference views. The ROM and production math are unchanged by this calibration.

Use this as an authored transition. Keep close silhouettes paired or terminate them behind a solid corner feature. Prefer low-contrast flooring at the join. Avoid critical actor action at the join. The experiment covers unfolded two-sector profiles at fixed anchors. It does not exercise independent branch destinations, arbitrary world-space geometry or overlapping occluders.

## Two-plane measurements and constraints

The following results use mGBA and the shared core at `3462b42`. The replay reads the published page's counters and checks every display-page interval after the first publication. Two refreshes correspond to 561,792 cycles or 29.86 FPS. Timed builds include simulation, preparation and composition, excluding the flip.

| Test | Result |
|---|---|
| Forward held from boot | Both views ready at step 8, turn entry at step 12 |
| Two lenses × five X positions × seven pitches | All 70 approached without a wait. Forward and reverse passed 5,880 two-refresh intervals |
| Select on the first turn input | Five extra tics at turn entry, about 167 ms. Actors kept moving. All 15 turn pictures matched the run with the same lens selected earlier and the same departure tic |
| Hold and reverse at every angle | 156 two-refresh intervals, both caches stayed ready |
| Counter lip at 45° | 128 of 140 forward/reverse captures aligned exactly, 12 differed by two screen pixels. Both presets matched exactly, previously 36 and 34 pixels apart |
| Peak timed build during yaw | 496,448 cycles, 11.6% remaining before the flip |
| Peak timed build across tests | 533,184 cycles, 5.1% remaining before the flip |
| Padded ROM | 109,632 bytes |
| Free EWRAM / audited IWRAM | 15,880 / 100 bytes |

The pose sweep sets the camera over six input tics before walking. It covers the trial's selectable poses. A later change can require a wait. Level complexity, actor count and the timing of the last change determine its duration. Retest the admission thresholds in `main.cpp` for another map or hardware. The current static cache assumes immutable scenery. Moving walls need explicit invalidation.

Both views need a common horizon and at least 90° horizontal coverage. The trial accepts a horizon from 66 through 94 to keep the stretched columns within the replicated rows. Pitch uses a shifted horizon approximation. The counter test measures the nearest turquoise lip samples on either side of center. Wall textures and lighting can still disagree. A tile can switch depths early, and actors can slide against the scenery. Two images cannot reveal hidden surfaces. The turn trades away some resolution, lighting and shadows, and repeats edge pixels where a ray leaves the image. Timings are emulator measurements.

## Build and verify

Use the engine's Python 3, Pillow, Make and C++17 prerequisites. Blender 5.2 was used locally. The comparison movie also needs FFmpeg with libx264 and Noto Sans fonts. GBA targets use the repository's devkitARM, libgba, gbafix and Lua-capable mGBA configuration. Run commands from the checkout root.

| Command | Result |
|---|---|
| `make -C trials/kl2 check` | Build a private profile, check the track, test 229 native views (417 for one plane) including pose changes, holds and reset, write both frame sets and review.png. |
| `make -C trials/kl2 gba` | Build and link-audit LastCopy.gba. |
| `make -C trials/kl2 mgba` | Run the native check and ROM replay, read the trial ELF symbols, check publication pacing, compare 30 intermediate frames per hand and save 45 emulator captures per camera. |
| `make -C trials/kl2 stress` | Run mgba and sweep 70 poses per supported hand, testing forward and reverse and measuring paired counter joins where present. |
| `make -C trials/kl2 blend` | Save SubMarket.blend after testing the six portal camera operators and the turn angles. |
| `make -C trials/kl2 compare` | Reopen the saved scene, verify all 45 image paths, render plan.png and Comparison.mp4. With mGBA captures, also generate Runtime.mp4 and Preparation.mp4 at normal and one-third speed. |
| `make -C trials/kl2 inspect` | Launch with the live Market sidebar. |
| `make stage-designer STAGE_MAP=trials/kl2/shop.json` | Edit just the original GBA layout with the production Stage Designer. |

To compare the motion against the prior fixed pivot, keep the old replay’s `gba00.png` through `gba44.png` in `build/kl2/fixed/` before running the rolling replay. With these files present, `compare` also creates `Rolling.mp4` with synchronized captures, path and speed at normal and one-third playback speed.

For `FullSpeed.mp4`, put the previous slow rolling build’s 45 standard captures and `track.txt` in `build/kl2/slow/` before running the new replay and comparison.

All generated output lives under ignored `build/kl2/`. Run mgba before blend or compare for emulator captures. A matching capture set is identified by a digest of the native frame sequence. Otherwise the inspector uses native frames. Keep the numbered PNG files beside the saved blend. The blend opens without automatic script execution. Numpad 0 switches to the comparison camera. The custom sidebar is registered by the inspect command.

The original environment and neon sign come from the Last Copy study. The two guards, base profile and counter approach derive from Sump07. No installed game textures, models or scene files go into the ROM. The initial art masters for this prototype are the indexed sheets and JSON in art/.
