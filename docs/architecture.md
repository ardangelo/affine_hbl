# Engine architecture

Follow [main.cpp](../main.cpp) for the entire lifetime of a frame. One `Game` owns the world, input, clock and two geometry reuse records. The controller follows the DOOM separation between game control, play, rendering, platform services and content definitions.

```text
Simulate              Render                          FlipAffineBuffer
events → TicCommand   World::Render → geometry         wait for VBlank
      → World::Tick                 → actors           select completed pages
                      resolve lighting                publish and record elapsed refreshes
```

The three calls run in order. Gameplay and rendering share a two-refresh budget. They can cross the first VBlank at any point. During a long frame the interrupt republishes the last complete view.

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
