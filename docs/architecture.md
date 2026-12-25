# Engine architecture

Follow [main.cpp](../main.cpp) for the entire lifetime of a frame. One `Game` owns the world, encounter session, input, clock and two geometry reuse records. The controller follows the DOOM separation between game control, play, rendering, platform services and content definitions.

```text
Simulate              Render                          FlipAffineBuffer
events → session      World::Render → geometry         wait for VBlank
      → World::Tick                 → actors           select completed pages
                      resolve lighting                publish and record elapsed refreshes
```

The three calls run in order. Gameplay and rendering share a two-refresh budget. They can cross the first VBlank at any point. During a long frame the interrupt republishes the last complete view.

The production build selects `SHOP_GAME`. The shop uses the Doorway binding and the normal frame loop. Private profiles retain their own controls. The sign’s cycle position travels with the object page, even when the renderer reuses geometry or lighting. VBlank writes its single palette halfword for the new display page. The software sampler resolves the same color from that page.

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

The shop compiles a single linear BSP. The [heading](../game/World.hpp) stores which straight is active, the travel direction, a turn clock and a pending about-face. Neighboring straights overlap on an authored turn area. The straight renderer substitutes the opaque end wall at the next bend, limiting the visible stack to two rooms.

[Reverse.hpp](../game/level/Reverse.hpp) derives reversed vertices, chain ordering, sector IDs and openings at compile time. The view negates X and Z, swaps wall sides and transforms the visible actors. Physical collision and all persistent actor positions stay in the original coordinates. A billboard exactly at a doorway belongs to its far side for rendering. The geometry reuse key includes direction and visible opening.

The [first bend](../game/render/Elbow.hpp) maps route Z into local XZ using the integrated KL2 quarter turn. Camera yaw uses the turn clock and the feet use swept travel. The [local renderer](../game/render/ElbowRaster.hpp) casts 90 columns into two perpendicular rooms. A ray through the compiled arch samples Gallery surfaces behind the nearer lintel. The aperture and counter spans clip live guard sprites. Each 64-pixel affine box displays 24 samples along each axis. The last column and row of boxes extend beyond the screen.

After asset upload, [prepareCorner](../game/shop/Corner.cpp) transposes local surface samples and bakes four shutter views, an incoming and outgoing pair per direction. The shutter samples the selected pair during its 15 intermediate tics. Both renderers use twelve affine objects in the wall stream, disable background windows, clear depth and lighting and invalidate geometry reuse. The runner has a separate tile stream. The renderer diagnostics’ reserved halfword reports the intermediate tic and returns to zero on completion.

The private continuous-path and fork fixtures still use distance-driven curves, guard stamps and Q8 travel diagnostics. They exercise the general graph compiler separately from the protected shop turns.

## Optional rolling turns

[TurnTrack.hpp](../game/render/TurnTrack.hpp) describes a linear sequence of authored quarter turns over an unfolded YZ profile. Each elbow has a start tic, two independent Q8 camera anchors and a left/right flag. A straight advances 64 Q8 units per tic. The 16-tic curve shares one table across the route. The compile-time continuity check requires adjacent anchors to agree along the connecting straight and leaves room for both reversal zones. Actual preparation time depends on scene cost.

[Turn.hpp](../game/render/Turn.hpp) exposes a single pair of active views and one neighbouring pair. To opt in, put a private `turn_profile.hpp` defining `TURN_CACHE_PADDING` in the profile include root. Use a separate build directory for each profile. Padding sets the virtual overscan in half-resolution rows on each edge and must be a positive multiple of four. The warp clamps reads outside the 80 stored rows. Each static view occupies 4,800 bytes and each live view occupies 5,120 bytes, including alignment. The two slots and two live views together use 29,440 bytes regardless of route length. The renderer expects the OBJ palette immediately below the actor banks to contain the 15 opaque turn colours. The GBA [overlay audit](gba.md) checks the extra code phase.

1. Initialize the tile reader after asset upload. Rewind a `turns::Cursor<elbows,end>` and request its two anchors using the same reference camera and slot `index & 1`. Each tic call `move` with −1, 0 or +1 and the pair's readiness. Request the new pair when the index changes. Pending work blocks entry only. Keep ticking the world.
2. Prepare one side at a time. While `needsGeometry` is true, run `buildGeometry` with the reference camera, one call per budgeted phase. Finish that side before switching. Check readiness again before sampling. Both sides share one scratch page. Call `beginSampling` after any other render phase, then `sample` with that side's layers until complete or out of time. A restored row batch can advance progress by eight.
3. On straights render the live camera. Inside a turn render the source page with the reference lens, X, height and pitch at the cursor's Z. For an opaque turn that only includes local actors, set `World::turnActorsOnly` for this draw and clear it before returning to live rendering. The renderer keeps depth and lighting, closes child entrances and skips hidden wall and portal artwork. The geometry reuse key distinguishes the two passes. Pass the live camera at that Z and the reference camera to `compose` before flipping. It replaces the build page's actor prefix and fragments with the projected image. Keep sector filtering and gameplay in the client.
4. Cancel stale predictions on `redirect`. While the active pair is complete, `predict` can begin the adjacent elbow in the opposite slot. Use `beginSampling` and `predictRow` while `predicting` and within budget. A matching request resumes a partially sampled image. Completed keys assume static scenery for the lifetime of the profile.

For graph profiles, `TURN_STAGED` splits private endpoint work across sector projection, side walls and portal imagery. Joined walls still run during projection when they affect window selection. Only the private page, wall root and portal span survive between phases. The live renderer can overwrite its scratch workspace between calls. A redirect cancels the unfinished prediction. Keep calling `predict` while budget permits until `predicting()` reports that rows can be sampled. Once a prediction finishes, its saved key lets the next call advance to the other side.

The [four-room example](../trials/kl2/README.md#four-room-round-trip) owns the controls, reference lens, actor selection, startup policy and measured timer cutoffs. Its two views approximate parallax on a single plane. Check visibility, entry delays and publication cadence in both directions for each new route.
