# Engine architecture

Follow [main.cpp](../main.cpp) for the entire lifetime of a frame. One `Game` owns the world, encounter session, input, clock and two geometry reuse records. The controller follows the DOOM separation between game control, play, rendering, platform services and content definitions.

```text
Simulate              Render                          FlipAffineBuffer
events → session      World::Render → geometry         wait for VBlank
      → World::Tick                 → actors           select completed pages
                      resolve lighting                publish and record elapsed refreshes
```

The three calls run in order. On the audio cartridge [the listener](audio.md) samples the rendered eye after `Render` and before `FlipAffineBuffer`. Gameplay and rendering share a two-refresh budget. They can cross the first VBlank at any point. During a long frame the interrupt republishes the last complete view.

Both release targets select `SHOP_GAME`. The default cartridge uses Spectrum lighting and Armature sprite packing. Exposure provides an alternate cartridge lighting mode and supplies the smaller wall tables for the silent Longplay multiboot build. See [GBA memory](gba.md) and [asset generation](assets.md). The shop uses the Doorway binding and the normal frame loop. Private profiles retain their own controls. The sign’s cycle position travels with the object page, even when the renderer reuses geometry or lighting. VBlank writes its single palette halfword for the new display page. The software sampler resolves the same color from that page.

## Team simulation

The full Doorway profile enables `SHOP_TEAM`. Solo and AI play use the same `Status::advance` controller. In AI mode the companion has its own body, health, reaction timers, navigation, cover and rifle state. A role swap exchanges the characters and their equipment while the player slot keeps the normal movement, aim and camera controls.

In independent mode [Session::step](../game/shop/Coop.cpp) runs two player controllers and one persistent roster of six guards. Each player has a local `World`, encounter state and bank. Both finish moving before shots resolve. A shared guard selects a target, advances once and keeps that target through its committed shot. Lynch fires first in a tie. Guards outside both players’ active sets retain their state while the collapse timer continues. Actors in different banks cannot block or shoot each other. Only the displayed view runs camera collision and rendering. Changing focus leaves both simulation histories intact.

For a second input source, supply a 16-bit `coopInput` at each tic boundary. Set bit 15 to pin the physical pad to Lynch, put Kane’s `shop::Keys` in bits 0–8 and set bit 14 to view Kane. Clear bit 15 to route the pad to the selected player and send neutral input to the other. The browser exports `restartTeam(2)` and `advancePair(lynchKeys, kaneKeys, viewKane)` for the same simulation. The caller supplies synchronized commands. No cable transport or network synchronization is included.

## Where changes belong

| Owner | Entry point | Contract |
| --- | --- | --- |
| Game | [Game.cpp](../game/Game.cpp), [Input.hpp](../game/Input.hpp) | Turn hardware events and elapsed refreshes into fixed commands. |
| Play | [World.cpp](../game/World.cpp), [play/](../game/play/) | Own the camera, sector membership and fixed pool of map objects. |
| Level | [level/](../game/level/) | Define immutable compiled tables, compile-time validation, point lookup and [spatial queries](collision.md). |
| Render | [Renderer.iwram.cpp](../game/render/Renderer.iwram.cpp) | Observe the world and produce rows, objects and diagnostics. Rendering may update caches. It never advances gameplay. |
| Frame assembly | [Game.iwram.cpp](../game/Game.iwram.cpp) | Choose a writable geometry slot and resolve or reuse its lighting output. |
| Platform | [system/](../system/) | Read keys, wait, transfer pages and present the result. |
| Assets | [assets/](../game/assets/), [generated/](../game/generated/) | Unpack textures once and expose immutable data from the compiler. |
| Math | [math/](../math/) | Supply fixed-point coordinates, angles, division and trigonometry. |

The optional [grounded player](gameplay.md#grounded-player) binds one actor. The client supplies input, arena limits, encounter rules and artwork bindings. The engine moves the actor, evaluates cover and vaults, follows the actor and chooses a pose. The renderer handles admission, lighting and occlusion for the subject just as it does for other actors.

## Shared paths

[core.sources](../game/core.sources) lists the renderer and gameplay translation units for GBA, SDL, native tests, probes and Wasm. Add common implementation files there. Keep timing-sensitive routines together when inlining or ARM section placement depends on it.

- The GBA consumes completed pages through the video registers and DMA.
- SDL runs the same loop and interprets the published pages in [SoftwareRenderer.cpp](../game/render/SoftwareRenderer.cpp).
- The viewer calls [viewer_core.cpp](../tools/bsp-viewer/viewer_core.cpp) for each preview, starting from spawn states and using `SetView`. This produces a reproducible still. The separate Three.js scene is an authoring aid.

The foreground renderer uses one shared workspace and one projected-sector cache. Render calls must run serially. A frame that will be displayed again must retain all its persistent pages. See [buffer ownership](gba.md) and [render stages](renderer.md).

## Shop turn

The shop compiles a single linear BSP. The [heading](../game/World.hpp) stores the active straight, travel direction, separate bend and orbit clocks, pending about-face, body angle, last rotation direction and gait phase. Collision, cover and persistent actors use local coordinates on the active straight. [Reverse.hpp](../game/level/Reverse.hpp) derives reversed BSP geometry for inspection and private profiles.

[Folded.hpp](../game/shop/Folded.hpp) maps the Arcade and Stockroom north and the Gallery east. At each corner two local charts describe the same floor. [Encounter.cpp](../game/shop/Encounter.cpp) exchanges forward and lateral coordinates on the flat approach while preserving position and compass heading. The player chooses when to [turn in place](turns.md). [Tactics.cpp](../game/shop/Tactics.cpp) switches active guards between the six posts as the team moves through the [sales floor](maps.md#doorway-sales-floor).

The [wall compiler](../tools/shop_walls.py) prepares facing panels, filtered copies and packed strips. The [shop material compiler](../tools/shop_materials.py) resolves case styles and wall finishes by fixture name. At boot [textures::load](../game/assets/Textures.cpp) reads the needed data before video setup reuses the boot storage. Longplay also places immutable lookup data in unused background character slots.

The [shop renderer](../game/render/ElbowRaster.hpp) projects 120 scenery columns through up to three rooms. Spectrum shares 60 colour rays across those columns. See [exterior profiles](#exterior-profiles-on-spectrum). Each ray can pass under the arch and shutter lintels. Each guard samples the wall, lintel and counter depths across its full projected width. The same rays [clip the runner](gba.md#gameplay-player) against any intervening wall, lintel or counter. The swept body determines doorway clearance. The follow camera can stay across a doorway while its view of the player is blocked. The Gallery aisle follows the collision layer up to the back of the rail, where the wall steps out around the recessed display.

Twelve affine objects display 120 × 80 samples at double size. [Spectrum](lighting.md) uses 8bpp scenery. Exposure and Longplay use 4bpp. Transparent samples expose the BG2 floor or ceiling. During a pan, actors use double-size samples and the affine plane pairs rows. Per-row PA and PC follow camera angle. BG2 selects one of three filter levels by character bank. The 256 × 192 floor and ceiling regions use square texels, thirteen per eight world units. The three longitudinal sections reuse the same map rows with different horizontal origins. The depth page keeps the actual distance and switching filter levels keeps the same world coordinates.

[Corner.cpp](../game/shop/Corner.cpp) compares body direction to the rendered eye at the runner’s feet. The sprite plan carries the view, stride phase, weapon and action beat. [RunnerArt.hpp](../game/render/RunnerArt.hpp) selects a complete equipped pose on cartridge. Multiboot uses selected bodies and pairs a reduced set of action poses with movement phases. The original 32×32 patches still drive projection and inspection. Only the base patch or aim crop travels in the temporary OAM tile field. The resolved 64-tile map feeds both the upload and the repair pass. The runner has a separate [tile stream](gba.md#gameplay-player). One double-size 64×64 object carries the player. At an occluding edge, 8×8 fragments restore the visible part of any split texel at the same depth. See [guard visibility and combat](collision.md#guard-visibility-and-combat) for guard masking and the independent muzzle trace. The renderer diagnostics’ reserved halfword reports the intermediate tic and returns to zero on completion. On cartridge and SDL, when entering free inspection, each display page restores the vertical window ranges and zeroes BG2 PC before drawing the unfolded profile.

The private continuous-path and fork fixtures still use distance-driven curves, guard stamps and Q8 travel diagnostics. They exercise the general graph compiler separately from the protected shop turns.

## Optional rolling turns in private fixtures

[TurnTrack.hpp](../game/render/TurnTrack.hpp) describes a linear sequence of authored quarter turns over an unfolded YZ profile. Each elbow has a start tic, two independent Q8 camera anchors and a left/right flag. A straight advances 64 Q8 units per tic. The 16-tic curve shares one table across the route. The compile-time continuity check requires adjacent anchors to agree along the connecting straight and leaves room for both reversal zones. Actual preparation time depends on scene cost.

[Turn.hpp](../game/render/Turn.hpp) exposes a single pair of active views and one neighbouring pair. To opt in, put a private `turn_profile.hpp` defining `TURN_CACHE_PADDING` in the profile include root. Use a separate build directory for each profile. Padding sets the virtual overscan in half-resolution rows on each edge and must be a positive multiple of four. The warp clamps reads outside the 80 stored rows. Each static view occupies 4,800 bytes and each live view occupies 5,120 bytes, including alignment. The two slots and two live views together use 29,440 bytes regardless of route length. The renderer expects the OBJ palette immediately below the actor banks to contain the 15 opaque turn colours. The GBA [overlay audit](gba.md) checks the extra code phase.

1. Initialize the tile reader after asset upload. Rewind a `turns::Cursor<elbows,end>` and request its two anchors using the same reference camera and slot `index & 1`. Each tic call `move` with −1, 0 or +1 and the pair's readiness. Request the new pair when the index changes. Pending work blocks entry only. Keep ticking the world.
2. Prepare one side at a time. While `needsGeometry` is true, run `buildGeometry` with the reference camera, one call per budgeted phase. Finish that side before switching. Check readiness again before sampling. Both sides share one scratch page. Call `beginSampling` after any other render phase, then `sample` with that side's layers until complete or out of time. A restored row batch can advance progress by eight.
3. On straights render the live camera. Inside a turn render the source page with the reference lens, X, height and pitch at the cursor's Z. For an opaque turn that only includes local actors, set `World::turnActorsOnly` for this draw and clear it before returning to live rendering. The renderer keeps depth and lighting, closes child entrances and skips hidden wall and portal artwork. The geometry reuse key distinguishes the two passes. Pass the live camera at that Z and the reference camera to `compose` before flipping. It replaces the build page's actor prefix and fragments with the projected image. Keep sector filtering and gameplay in the client.
4. Cancel stale predictions on `redirect`. While the active pair is complete, `predict` can begin the adjacent elbow in the opposite slot. Use `beginSampling` and `predictRow` while `predicting` and within budget. A matching request resumes a partially sampled image. Completed keys assume static scenery for the lifetime of the profile.

For graph profiles, `TURN_STAGED` splits private endpoint work across sector projection, side walls and portal imagery. Joined walls still run during projection when they affect window selection. Only the private page, wall root and portal span survive between phases. The live renderer can overwrite its scratch workspace between calls. A redirect cancels the unfinished prediction. Keep calling `predict` while budget permits until `predicting()` reports that rows can be sampled. Once a prediction finishes, its saved key lets the next call advance to the other side.

Each private profile supplies its own controls, reference lens, actor selection, startup policy and timer cutoffs. Check visibility, entry delays and publication cadence in both directions for each new route.

## Exterior profiles on Spectrum

The boundaries between solids tell the player where the aisle continues. Keep wall returns, roof lines, case silhouettes, steps and floor contacts on a fixed 120 × 80 grid. A nearby guard, camera movement and a cache hit must all preserve that grid. Painted bands and other detail inside a surface use the coarser colour samples.

1. [ElbowRaster](../game/render/ElbowRaster.hpp) dispatches the view. [ShopRays](../game/render/ShopRays.hpp) and [SalesFloor](../game/render/SalesFloor.hpp) determine intersections. Keep the projected horizontal endpoints before rounding to ray coverage. Each of 60 colour samples starts with two geometry columns, centred one display pixel to either side.
2. [SalesFloor](../game/render/SalesFloor.hpp) projects the lip and foot at both centres. Clip each rear fixture to the visible interval left by the nearer ones. Record the actor opening for each half so a guard cannot show through a raised edge.
3. [Packed8](../system/Packed8.hpp) writes the common colour to a 304-unit page. [SurfaceOwnership](../game/render/SurfaceOwnership.hpp) edits crossed rows, either extending the solid ink or exposing the affine layer. When adjacent rays disagree on the front face, its projected endpoint can transfer a half-column. Move its pixels, portal hits, extra depth records and runner interval together. A face skipped by both rays has no colour to transfer.
4. [ShopStairs](../game/render/ShopStairs.hpp) shares one tread profile along a flight and projects two samples per ray across it. Continue the tread under the camera to the wall even if no nose is crossed. Intermediate five-step flights change the floor level under a common roof. Oblique turns use the simpler stair projection.
5. The still cache copies completed scenery and visibility over successive updates. Rebuild affine rows, lighting, actor composition, contact shadows and HUD each frame. [Video](../system/Video.iwram.cpp) publishes the selected paving windows with the page that needs them.

Exposure and multiboot retain the compact wall path. The floor and ceiling projections use the same [world anchors](../game/render/PlaneAtlas.hpp) across headings. See [plane projection](renderer.md#plane-projection), [surface authoring](assets.md#shop-materials) and [overlay lifetimes](gba.md#spectrum-overlays).
