# Authoring a level

## Marquee

The active route uses `sales_floor` in [doorway.json](../maps/doorway.json). Each row gives a stable name, material, two bounds in metres for the first corner and two for the opposite corner. Keep the authored order. Projection, visibility masks, combat and cover share fixture IDs. The compiler expands obstacles by the body radius and connects 125 walkable cells. `hall_stair` describes the P09 climb and `approaches` records the other three flights.

The BSP profile supplies the shared coordinate system, inspection view and materials. The older shop, market and street partition examples below are [library fixtures](../assets/library/bays.json). Keep these separate from the sales floor. Run `make generate` and `make check` after edits.

## Source of truth

| Edit | File |
| --- | --- |
| Profile, sector lights, layer stacks, surfaces, connections, spawn, probes and things | [maps/doorway.json](../maps/doorway.json) |
| Patch rectangles, pivots, rotations, states, types and source sheet references | [maps/actors.json](../maps/actors.json) |
| Named surfaces, sheet rectangles, affine placement and lighting | [maps/surfaces.json](../maps/surfaces.json) |
| Prop placement and asset inventory | `maps/dressing.json`, `assets/catalog.json` and the [asset workflow](assets.md) |
| Indexed artwork | [gfx/lava-castle/](../gfx/lava-castle/README.md) |
| Surface extraction, palettes, packing and generated outputs | [generate_demo_assets.py](../tools/generate_demo_assets.py) |
| Geometry and asset validation | [compile_map.py](../tools/compile_map.py) |
| Diagnostics names and halfword order | [diagnostics.py](../tools/diagnostics.py) |

Run `make generate` from the root. It combines the authored actor layers with the environment to create `maps/demo-assets.json`, writes the tile sheet, palette, tileset and viewer atlas, then compiles the level and assets once. The same result feeds the canonical JSON, analysis, C++ header and packed texture banks. The final step emits C++ and TypeScript diagnostics. The canonical outputs include the gameplay runner and Streetlife vendor headers. Generated files are replaced on every run. Keep private target packs under `build/`. Run `make longplay-assets` to rebuild the multiboot pack.

The compiler validates the complete map in Python and emits `static_assert(bsp::validateMap(map))`. The runtime view omits source linedefs, BSP nodes, segments and camera probes so they can drop out of the linked image. The canonical JSON still contains them. Doorway is the sole product map. [Level.hpp](../game/level/Level.hpp) binds the build to one map. The generated map, profile and atlas headers must agree on a content hash. The viewer also checks the canonical JSON against its Wasm build.

## Camera path

The game uses [manual turns](turns.md). The authored paths place the openings and describe the editor preview. The runner can turn before or after reaching a doorway.

Use [Stage → Turn](stage-designer.md#turn-preview) in Blender to edit the curves and compare Handicam with Steady. **Apply + Generate** updates the product map and its matching assets together. You can also edit the ordered `camera_paths` array in [doorway.json](../maps/doorway.json) and run `make generate`.

| Field | Meaning |
| --- | --- |
| `gate`, `direction` | Name the opening after the corner. Choose `left` or `right` outbound. The return direction is derived. |
| `anchors` | Two eye Z positions in the approach room, one per facing. On cached bends each eye supplies both ends of its animation. |
| `travel` | A four-unit authoring interval, with endpoints in eighth-unit increments. This locates the two pivot planes. The interval also sets the approach for the layout preview. |
| `duration` | 8 to 10 simulation tics including the first frame facing the new aisle. Both authored paths specify 10. Gameplay uses eight-tic planted quarter-turns. |
| `side_opening.end_wall` | Z of the Arcade end wall. The first turn faces right through the actual archway. |
| `side_opening.counter_x`, `counter_z` | Inner X edge and leading Z edge of the west counter. Its top sits two units above the Arcade floor. Camera and collision share this footprint. |
| `side_opening.east_pocket`, `south_pocket` | At the left turn, measure east and south from the shutter pivot to the low displays. Use 3–5.125 and 8–10 units respectively. Both must clear the arch, rail and shutter. The supplied values are 5 and 9.5. |
| `exposure` | First exposed Z. In the Gallery this starts guard reaction unless the player already fired on that leg. Aiming is available as soon as the pan ends. Place both eyes and the whole turn area before this line. Order the coordinates as first eye, start, end, second eye, exposure, then gate. Exposure may coincide with the gate. |
| `lane` | Eye X at the left and right limits of the blend. Use a span of at least one unit within −12 to 12. The Arcade also uses this centered range for turn clearance. |
| `height`, `pitch`, `fov` | Minimum and maximum eye Y, pitch in degrees and vertical FOV in degrees. Doorway uses world Y from 0 to 3. Stacked fixtures use 0 to 8 units above the floor. Keep the full interval inside the opening. Pitch accepts −19 to −3 and FOV accepts 50 to 75. |
| `left`, `right` | Two curves, each with 3 to 17 equally spaced `[right, forward, yaw]` knots. The first two coordinates are local world units in a right turn before mirroring. Yaw is in degrees. |

Give each of the two shop gates a folded turn with a real side opening. Match the widths and ceiling heights throughout, and keep the floors level through both gate turns. End the forward sight line with a recognizable wall or counter and reveal the side opening before the runner turns. Keep the approach and exit level and clear of actors and vault landings. Leave at least three units from the interval end to exposure. Allow five units for the shoulder boom.

For either turn, use `travel[0] + 620/256` as the outbound pivot and `travel[1] − 620/256` for the return. Allow four strides of approach and room for the moving exit. Adjust camera yaw only. Right and forward locate the handles in the diagram. The two yaw curves start at 0° and end at 90°. Keep yaw nondecreasing. Try the center, both outer lanes, and reverse playback in [Stage Designer](stage-designer.md#turn-preview).

Both doorways have a four-unit opening centered at X = 0 in their outgoing aisle. The two transparent tiles across each gate in the [indexed sheets](../gfx/lava-castle/pack.py) determine its width at four texels per unit. The renderer, collision checks and sightlines use the compiled edges at −2 and +2. With a half-unit body radius the runner can cross at lateral positions from −1.5 to +1.5. The jamb cover positions are one unit outside each edge.

The first bend runs from 13.5 to 17.5. The arch center is at Z `travel[0] + 620/256` (15.921875) and its wall is at X `gate.z - travel[1] + 620/256` (5.421875). Reserve the full turn lane from −6 to +6 around the center. Its near edge clears the back of the Arcade counter by 1.921875 units. The far edge leaves 5.078125 units to the end wall for the returning boom. Keep at least five units there when moving the track.

The shutter wall sits `shutter.z - travel[1] + 620/256` units north of the Gallery centerline, using the second bend’s travel. This distance must clear the far edge of the Arcade turn lane. The shop’s second bend runs from 34.375 to 38.375, leaving 6.046875 units to the wall. The east and south displays meet in an L beyond the Gallery rail. Stop the player at their inner edges and leave space above them for the boom. The shutter center is at X `arch wall + second outbound trigger − archway.z`. Check the wide approach after vaulting as well as a return through each side of the shutter. Allow the player to strafe into alignment. A turn must preserve the foot position.

### Continuous test profiles

Private test maps omit `duration` and `exposure` together. A distance-driven path can specify a room or gate, with travel spanning 2 to 16 units. For a continuous handoff, start the next interval at the previous end and reuse its outgoing anchor as the new incoming anchor in the same room. The lane, height, pitch and FOV ranges must overlap across a join.

For a [stacked fork](stage-designer.md#preview-a-fork), author the crossing at each sibling gate. You can interleave the arms in the array. Give both departures the same incoming anchor and travel start. Give both arrivals at the merge the same outgoing anchor and travel end. A single entry in the shared room continues both routes. Each arm must arrive with the same total turn angle. For example, a left then a right can meet a right then a left. All limits at a shared endpoint must have a common interval.

The compiler follows the BSP openings to derive each walk, lower exit first. It keys images by room and anchor Z. Siblings can overlap in Z and have independent rails and ranges. On stacked profiles keep the 4.5-unit reference eye and the upper height limit clear of the ceiling at each anchor. Use the existing two-way fork geometry rules below.

The whole map can use up to eight distinct views, enough for seven connected turns. Each view takes 5,120 bytes of EWRAM. The total depends on the map, baked knots and guard coverage, so run the GBA link audit and check the route in preview. The compiler also reads older maps with one `camera_path` object.

Both curves start at `[0, -2.421875, 0]` and end at `[2.421875, 0, 90]`, matching KL2’s 620-unit Q8 reach. Keep right offsets within −2 to 4, forward offsets within −4 to 2 and yaw nondecreasing. To widen the outside swing, reduce the middle right offset of the left curve. To delay the pan, reduce yaw at the early knots.

[The compiler](../tools/camera_path.py) fits shape-preserving cubic segments with flat ends, samples every eighth unit, and stores Q8 positions and Q12 sine and cosine in the map header. The engine interpolates adjacent samples and blends across the lane in fixed point. See [camera behavior](camera.md#turning-into-the-gallery).

## Geometry and openings

1. Draw the shared YZ profile in Tiled. Horizontal coordinates are Z, screen Y is negative world Y. Name each sector and give it a light level, a primary X layer, and `left_wall` and `right_wall` surface IDs. The second layer must be the primary layer of every forward neighbor. That neighbor can use a third layer for its own exits. For example, Gallery uses `lane1 → aisle` and both branches use `aisle → returns`.
2. Point floors toward increasing Z and ceilings toward decreasing Z. Use an upright far edge from floor to ceiling, or split it as described below. Provide each boundary's primary sidedef. For each connection supply a back sidedef and camera probes on both sides.
3. Place the opening in the gate artwork. Use transparent zero for a rectangular opening centered horizontally, reaching the floor and aligned to eight-pixel tiles. Leave opaque jambs and a lintel. Map the complete gate bottom to top with V from 0 to 64. Close the final room with opaque art. Short risers can sample the opaque part of a gate.
4. Set the spawn and place actors. Sector order comes from Z even if the object list is shuffled. The compiler derives the local layer bounds for enemy patrols. Short chains also have a fast lookup in their common clear Y band. Set the optional positive `patrol_half_width` on an enemy to restrict its centered route. Its starting X must fit the route. The free camera still permits inspection outside the profile. Collision is separate from sector lookup.

[render_plan.py](../tools/render_plan.py) resolves sidedefs, room bounds, light banks and apertures. [portal_views.py](../tools/portal_views.py) selects software views, layouts, shared strips and texture copies. Inspect `render_plan` in the [canonical map](../game/generated/doorway.json). The [profile header](../game/generated/profile.gen.hpp) supplies the C++ constants. There are no authored software portal flags.

### Descents beyond the shutter

Draw each descent directly in the Stockroom sector polygon and its increasing-Z floor linedefs. Give each floor segment a primary sidedef and a contiguous slice of the same floor texture. The current route uses two ramps and one stair flight.

| Floor linedef | Route Z | World Y | Shape |
| --- | --- | --- | --- |
| `Service-ramp` | 46–50 | −3 to −4.5 | Ramp |
| `Cafe-ramp` | 55–60 | −4.5 to −6 | Ramp |
| `Market-stairs` | 90–100 | −6 to −8.5 | 10 steps |

Keep the ceiling level. Author one to four descents with a combined drop of at most six units and up to twelve stair risers. The floor must stay level or descend, with at least two level units after the shutter and before the end wall. Use a maximum drop of one unit per two units of travel. For a staircase, add the integer `steps` property to the sloping floor linedef. Each step covers one unit of travel and drops one quarter unit. The first and last half treads put the risers at Z 90.5 through 99.5 on the current flight.

The compiler derives `level::cameraPath::grades` from these floor edges. It checks that the Q16 slope multiplier gives the same Q8 support height as exact division at every sample. [Grade.hpp](../game/shop/Grade.hpp) evaluates those heights from route Z. Movement follows the center of the runner’s feet. The spatial index expands stair treads at compile time for line-of-sight tests.

### Partitions beyond the shutter

The shop, market hall and street share the terminal BSP sector. At the centered doorway the game switches the active partition set and rebases local Z. The [encounter](gameplay.md#combat) saves the inactive guards. The [artwork guide](../gfx/lava-castle/README.md#gameplay-walls) covers the elevations and dressing.

The initial stretch uses a top-level `partitions` array in [doorway.json](../maps/doorway.json). Each entry describes one solid rectangle extending from floor to ceiling. These walls and kiosks share the final BSP sector’s floor, ceiling and X bounds. Edit their footprints in route coordinates. X is measured from the shutter center and Z continues along the profile, from 42 at the shutter to 122 at the end wall.

```json
{"id": "Cafe kiosk", "x": [-3, 1], "z": [62, 67]}
```

Use a unique, nonempty `id` and two increasing numeric bounds on each axis. The compiler rounds to signed Q8 before checking clearance. The route end and all bounds must fit in signed Q8, with a maximum of 127 + 255/256 units.

- List one to eight partitions (one bit per wall in the camera cutaway mask), in increasing Z order. Leave at least two units between successive rectangles and between the first and last rectangles and the room ends. The renderer visits these depth intervals in forward or reverse order.
- Keep X within the sector width, currently −12 to +12. Give each partition at least two units of width for the cover positions. A partition may touch one side wall. Leave at least two units on every open side. A freestanding kiosk therefore has two walkable paths.
- Keep spawn points, camera probes and actor origins clear of the rectangles, including their edges.

Run `make generate` after editing. The renderer, movement and shot traces read the same `level::cameraPath::partitions` array. Profiles without folded turns omit the field.

Use the optional `cover` field on a market or street rectangle to give it a low silhouette. Omit it for a full-height solid. Low solids need level ground and endpoints on the 1/32-unit grid. The low three bits of each projected Q8 plane hold its partition index. [StreetCover.hpp](../game/render/StreetCover.hpp) draws the nearest low face over the first solid wall and uses its visible top for actor clipping. Keep a full-height sight break before placing a taller low object behind another.

- The market has one `"cover": "produce"` rectangle, the [Submarket fruit stand](../trials/produce/README.md) at X −6…0, Z 64…69. Keep its 6 × 5 footprint and slot 1 for the first guard's post. The top stands 2.5 units above the floor.
- The first four street rectangles use `"cover": "sedan"`. Keep the slot IDs `Glazier`, `Ticket office`, `Hotel canopy` and `Tram` in that order. Each [car](../trials/streets/Cars.md) faces positive X. Glazier is 8 × 3 units and the others are 9 × 4. Both builds use [two stacked boxes](../trials/streets/Stacked.md) up close. The cabin reaches 4 units and sits two units in from the rear and three from the front of the 2.5-unit body.

The rectangles define movement, camera clearance and cover anchors. [Folded.cpp](../game/shop/Folded.cpp) traces fire against the same solids. Check ground height, shoulder clearance, guard sight lines and the scale assertions in [Folded.hpp](../game/shop/Folded.hpp) after a move.

### Cover and vaults

Add properties to the increasing-Z **top linedef** of a raised, horizontal tread with a vertical riser down at each end. The compiler emits `level::covers` keyed by the linedef. The collision and visible geometry share the same endpoints and room width. Unmarked steps remain ordinary terrain.

| Property | Meaning | Default |
| --- | --- | --- |
| `cover` | Automatic crouch sides | `none` |
| `vault` | Permitted launch sides | `none` |
| `approach` | Maximum center distance from the approached face, in world units | 1 |
| `landing` | Landing center distance beyond the opposite face, in world units | 0.75 |

Use `near` for the lower-Z side, `far` for higher Z, or `both`. Distances must quantize to positive unsigned Q8. A usable landing needs at least one body radius. See `Intake-bed1` in [shift.json](../trials/sump07/shift.json) and the [swept clearance rules](collision.md). Partial-width barriers need separate visible geometry and are outside this format.

Place a grounded player as a named thing with its feet on the support for its entire footprint. A camera spawn is a separate marker. The client binds the thing and [pose names](stage-art.md) at build time and checks body clearance when binding. A drawable sector can have steps, slopes or portals the selected body cannot traverse.

### Visibility and forks

[visibility.py](../tools/visibility.py) tries each sector as an eye sector. A forward path must admit a straight line through its vertical gate intervals. The compiler widens each interval by two source rows and one Q8 tick, then intersects the slope bounds from all pairs of gates. A line that grazes an edge counts. This conservative test ignores the FOV and lateral clipping, so it can reject a layout that would be hidden in play. It never intentionally hides a fifth room. Inspect `render_plan.visibility` for the paths and the first blocked sequences, indexed by opening ID.

To make a fork, split the far edge into two upright gate linedefs that meet at a vertex. Give each its own material placement. Each gate reaches the bottom of its segment. Connect them to separate trapezoids above and below one another. The two arms need equal Z lengths, aperture widths and sector light levels. They share an X layer and an OBJ palette, and may use different elevation art. Both arms must end together or enter the same room. Split the rear edge of the receiving room at the join and give each connection its own back sidedef. See `fork` and `recessed_fork` in [the temporary fixtures](../tools/test_profiles.py).

A fork must be in one of the two live affine depths for every possible eye sector. Only two paths from one sector to the same destination may be live. Each row selects one branch, so independent left/right destinations across X, cycles, and arbitrary overlapping volumes remain outside the format.

### Limits checked at generation

- The lighting field addresses up to 16 sectors. The BSP accepts 64 segments total. All sectors must be reachable from the first through forward gates. The live horizon is two affine and two software depths. A fifth potentially visible room fails compilation. Varying elevations can break long sightlines.
- Room boundaries have at most 16 edges. Floors and ceilings must be monotone in Z. For the pitched sidewall bound, each vertex may extend beyond the far wall vertically by at most its distance in Z from that wall. Rooms reached in software require straight, full-face floors and ceilings. Slopes are supported.
- Layers are centered on X zero. Choose one horizontal density of 2, 4 or 8 texels per world unit. A gate may open up to the destination width. The compact nested side projection uses quarter-unit entrance and exit heights and a quarter-unit total elevation of at most 32 units. The compiler checks the fixed-point projection range.
- Each software opening can span up to 64 columns. Simultaneous views share 48 writable tiles in total. Static surrounds, trim, blank tile and the largest writable page share 192 tiles in character block 3. Only compact chains of up to four rooms use reduced views and joined strips. The reduced view needs 16-texel alignment and a nonoverlapping half-scale surround. Otherwise the renderer uses the full view. A joined strip requires the jamb to meet the next side plane.
- Tile and palette capacity also depend on art. The compiler shares byte-identical oriented elevations across names. Two ordinary 4-bit elevations can share one 4,096-byte block. Joined strips need their own remapped colors and compact software samples can reserve the low nibble. Full-height opaque risers use a static trim copy just like partial risers. Check `python3 tools/renderer_budget.py` and the [link audit](gba.md) after any change. Successful compilation alone cannot establish the frame rate.

The [gameplay wall art](../gfx/lava-castle/README.md#gameplay-walls) uses a 16-texel grid per world unit across the 24-unit aisle. Align both aperture edges to that grid, keep a unit free for each jamb and retain 6.25 units of headroom. The generator rejects mismatched dimensions. The Stockroom needs clear walking space to the last half-unit before the wall for the [camera stop](camera.md#stockroom-end-wall).

The shop Runner uses a separate [64×64 gameplay atlas and manifest](../gfx/lava-castle/README.md#gameplay-runner). Keep its 32×32 bindings and the cover spawn for inspection.

## Place an existing actor

The shop encounter binds Lookout, Mechanic, Chief and Runner in that order. Three guard slots rotate through the eleven persistent opponents. Update the encounter bindings and tests together when changing that roster. The old four-room profile lives in `tests/fixtures/castle` and only builds for tests.

1. In the `things` layer, duplicate an object such as `Lookout` and give it a unique name. Preserve the Tiled property structure.
2. Set its `type` to an existing name in `thing-types`. Tiled object X becomes world Z, negative Tiled Y becomes world Y and the custom property `x` supplies lateral X. The pivot must belong to exactly one sector.
3. Set `angle_deg` in [0, 360) and optional `velocity_x`, `velocity_y`, `velocity_z` in world units per tic. For example, `velocity_x = 0.03125` adds eight raw units per tic. Avoid a shared edge at spawn.
4. Regenerate and inspect the structural view, preview and crowd probe. The pool holds 32 things. A busy scanline can limit visible actors sooner.

## Add a type or state

Work through these layers of `maps/actors.json` in order.

1. Add indexed art to `actors.png`. A `sprite-patches` rectangle is an 8, 16 or 32 pixel square aligned to eight pixels. Keep it disjoint from other patches. Set `pivot_x` and `pivot_y` at the foot position. Transparent index zero determines the trimmed bounds and per-row opacity masks.
2. Add a `sprite-frames` record. Use `rotation0` alone for a prop. Five rotations numbered 0–4 mirror 3, 2, 1 to fill the remaining directions. Eight rotations supply all directions explicitly.
3. Add a `sprite-states` record with `frame`, `tics` and `next_state`. For a two-frame loop, point the two states at each other. A zero-tic state holds until explicitly changed. For a shop guard, set the ready state as `spawn_state` and its `next_state` to that guard’s reload pose. Use zero tics for both. The encounter selects reload after a shot and restores ready 40 tics later.
4. Add a `thing-types` record with `kind` set to `enemy` or `prop`, positive `size_x` and `size_y` in world units and a valid `spawn_state`. Place an instance as above.

## Change a surface

Give each face a unique ID, a kind, a sheet filename and a source rectangle `[x, y, width, height]` in pixels. Source art uses a shared 16-color indexed palette with transparent zero. Faces are 64 pixels high. A `side` is 64 pixels wide and has no affine placement. For a `gate`, `floor` or `ceiling`, width equals layer width times density, in multiples of eight up to 128. Use `atlas` for the pixel origin. U must be tile-aligned within the 512-pixel map. V is 0 for gates and 64 or 128 for flats. Use a separate atlas entry per room for independent light banks. Multiple entries may use the same source rectangle.

The compiler preserves authored atlas locations while they fit. If either flat bank exceeds 255 nonblank tinted tiles, it tries to redistribute complete faces across both banks. The greedy packing can reject a layout even when another arrangement would fit. Reduce the number of distinct tinted tiles or adjust the authored layout. Gate placement stays fixed. The compiler updates the sampled UVs and tilemap together.

The generator reverses gate and floor rows and reverses the right elevation horizontally. The [Doorway sheets](../gfx/lava-castle/README.md) illustrate these conventions. The viewer atlas adds the side elevations outside the hardware map.

Run `make generate` twice and check that the second run produces no additional differences. Run [the checks](testing.md), review the generated changes and commit the source and outputs together. Intentional content changes require a reviewed baseline update.
