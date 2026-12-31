# Affine HBlank · Last Copy / Marquee

[Build and run](#run-it) · [Controls](#controls) · [Engine guides](#work-on-the-engine)

Lead Lynch and Kane from the neon entrance at P12 to the market at P11. Six defenders remember their positions and injuries when you double back.

![CRT descent](tests/marquee/views/cart-early-0051.png) ![First DVD shop](tests/marquee/views/cart-early-0218.png) ![Middle Hall](tests/marquee/views/cart-early-0350.png)

1. Descend past the CRTs, turn right at the cases and take the short flight down to the first DVD shop. Turn left toward the pink sign.
2. Hold the main aisle behind the counters or flank around the central block through the rear passage.
3. Pass the green display cases in Middle Hall and climb the stairs to the second shop.
4. Turn right at either crossing, left into the long aisle, left again at its far end and right at the final opening.
5. Turn left at P10, follow the shuttered service corridor and climb to the market.

![Second shop](tests/marquee/views/cart-early-0452.png) ![Exit hall](tests/marquee/views/cart-early-0824.png) ![Market](tests/marquee/views/cart-early-1010.png)

These are native mGBA frames from the [full traversal](trials/marquee/early.json). See the [verification record](tests/marquee/verification.json) and [previous game and reusable scenery](assets/library/README.md).

## Run it

Run GNU Make 4.3 or newer from the repository root. Use Python 3.10+ with Pillow and NumPy for asset generation. The GBA targets need devkitARM, libgba and the devkitPro tools. The defaults are `DEVKITPRO=/opt/devkitpro` and `DEVKITARM=$DEVKITPRO/devkitARM`. Open the resulting ROM in mGBA.

| Build | Command | What to expect |
| --- | --- | --- |
| Cartridge (default) | `make cartridge` | `main.gba` with Spectrum wall colors, lossless Armature sprite packing, stereo audio and free inspection |
| Cartridge with Exposure | `make cartridge LIGHTING=exposure` | Wall brightness varies with surface position and orientation |
| Longplay multiboot | `make multiboot` or `make longplay` | `build/longplay.gba` with Exposure lighting, reduced artwork, silent gameplay and no free inspection |
| SDL desktop | `make main-sdl.exe` | Build with a C++17 compiler and SDL2 development files, then run `./main-sdl.exe` |
| Offline browser | `make play` | Open `build/shop/LastCopy.html` directly after building with Emscripten |

Both GBA releases use the same map, movement, six opponents, cover and exit. Cartridge has stereo audio and Kane support. Multiboot uses a smaller texture and pose library. Physical link play remains pending.

`make main.gba check-gba-link` builds and audits the default cartridge. Plain `make` also builds SDL when `sdl2-config` is available. Run `make generate` after editing art, map data or generators. If the GBA toolchain runs in a separate container, you can run `make longplay-assets` on the host first and share the working tree. See [assets](docs/assets.md), [lighting](docs/lighting.md) and [testing](docs/testing.md).

Use `make preview PROFILE=cartridge ROUTE=marquee/early` or `make preview PROFILE=multiboot ROUTE=marquee/early` to capture release frames with headless mGBA. Compare them in `build/preview/<profile>/marquee/early/`. The standalone browser game uses Spectrum.

For the **older Pocket trial**, run `make pocket` for the silent three-guard pistol slice in `build/pocket.gba`. The target exports the tested revision of the separate `codex/pocket` branch under `build/pocket-target/` and leaves the cartridge and working tree in place. The Git object for that branch must be available locally. Set `POCKET_REF` to test another commit from that branch. Run `make pocket-test` to check the asset and link budgets, combat, knockdown and recovery on the native core and in mGBA.

## Controls

Cartridge, SDL and the offline browser support solo play, an AI teammate and independent controller streams. Start defaults to Kane support on cartridge and SDL. Use the browser mode selector to choose a partner. Longplay runs solo. The [two-input replay](tools/team/coop.py) tests independent play on cartridge.

| Action | GBA | SDL | Browser |
| --- | --- | --- | --- |
| Start or reset solo | Right + Start | Right + Enter | Solo, then Start |
| Start with AI teammate | Start | Enter | AI teammate, then Start |
| Start independent | Left + Start | Left + Enter | Independent, then Start |
| Switch Lynch / Kane | Hold R and tap Select | Hold S and tap Backspace | V or Switch |
| Move | D-pad | Arrows | Arrows or WASD |
| Sprint | L | A | Shift |
| Aim | R | S | C |
| Steer the laser while aiming | D-pad | Arrows | Arrows or WASD |
| Fire while aiming | R + A | S + Z | C + Z |
| Hip fire when clear of cover, standing or walking | A | Z | Z |
| Enter cover, blind fire or get up | A | Z | Z |
| Vault from cover | Up + A | Up + Z | Up + Z |
| Transfer between nearby jambs | Left or Right + A | Left or Right + Z | Left or Right + Z |
| Leave cover | Down | Down | Down |
| Crawl after knockdown | D-pad | Arrows | Arrows or WASD |
| Turn 90° | B + Left / Right | X + Left / Right | X + Left / Right |
| Face back anywhere | B + Down | X + Down | X + Down |
| Start with patrolling guards | B + Start on audio cartridge or Longplay | — | — |
| Reload | Hold R, tap B | Hold S, tap X | Hold C, tap X |
| Cycle weapons | Select | Backspace | Q |
| Pause | B + Select | X + Backspace | Enter |
| Resume | Select | Backspace | Enter |
| Equip while paused | Left / Right | Left / Right | Left / Right |
| Toggle Handicam | B before starting or while paused | X before starting or while paused | Handicam / Steady |
| Toggle HUD | A while paused | Z while paused | H |

The live view works in both directions along the route. Walls and counters use 120 × 80 samples. On straights, floors, ceilings and actors use the full 240 × 160 display. The HUD stays at this resolution throughout.

[Quarter-turns](docs/turns.md) take eight tics, about a quarter of a second. They stop the runner and release cover. You can walk past an opening and back up to it. B + Down swings the [camera around the runner](docs/camera.md#about-face) in 12 tics, about 0.4 seconds. He plants his feet and finishes facing the camera. Hold Up to head back down the aisle. Release B between commands.

Try sprinting sideways, stopping, then moving diagonally toward the camera. The runner holds his facing at rest and turns from there on restart. Aiming plants your feet. The camera follows your aim slightly while the weapon changes direction. Switch to Steady to compare the same movement without [Handicam’s lag, sway and recoil](docs/camera.md#handicam).

At the cartridge title, tap **Select** to cycle through **Menu → Caught Brady → L01 → Menu**. During play the [L01 ambience](audio/L01.md) gives way to the shelf radio in the second shop. Reaching P11 starts [Caught Brady](audio/README.md#caught-brady).

Handicam starts enabled. Hold Select and press Start for free inspection on cartridge, or Backspace and Enter on SDL. In inspection, L/R descend and rise, A/B change pitch, L+R toggles shadows and Select cycles the lens. Start returns to the encounter.

## Revisit the street and car cover

Run `make last-copy` to build the original cartridge and multiboot game under `build/last-copy/`. Run `make last-copy-cars` to exercise the four street recordings with mGBA. Both targets use the [archived implementation](assets/library/README.md) and leave the active ROMs in place.

## Play the separate Sump 07 trial

Last Copy and Sump 07 share an [actor-controlled player](docs/gameplay.md#grounded-player), [terrain collision and cover](docs/collision.md), and a [third-person follow camera](docs/camera.md). Sump 07 exercises these systems with its own character and encounter.

Run `make -C trials/sump07 gba` and open `build/sump07/Sump07.gba` in mGBA. The [encounter guide](trials/sump07/README.md) covers controls, art sources and the timed replay. The trial links the engine with its own entry point and generated assets. Last Copy uses the full route in `maps/doorway.json`.

## Animate the runner in Blender

Start with the [sprite guide](docs/sprite-art.md) and [shared character workflow](docs/assets.md#character-artwork). Both builds read the same indexed masters. Run `make character-test` after editing the masters or pose selection.

With the three packed characters and four weapon models in `build/kl2/`, run `make runner-rig` to create `build/runner/runner.blend` with Lynch, Roof-01 and Electro-04 on a shared armature with keyed weapons and hand targets. [The art guide](gfx/lava-castle/README.md#gameplay-runner) explains how to edit and bake the atlas. Normal builds use the checked-in art. After `make shop-mgba`, open `build/shop/Armory.html` to compare the four firearms, unarmed movement and both cameras using captures from the release ROM.

## Edit maps in Blender

Run `make stage-designer` for the product map or set `STAGE_MAP=path/to/map.json` to edit another level with a live 240×160 engine preview. Choose **Stage → Turn** to select a bend, edit yaw knots, set the travel and lens ranges, and [compare Handicam with Steady](docs/stage-designer.md#turn-preview) during the crossing. The [Stage Designer guide](docs/stage-designer.md) covers Open Map, Save As, shared art packs and the same operations for agents. Run `make stage-test` to exercise the workflow in background Blender on a temporary checkout.

The turn editor draws the folded route, current heading and exposure points. Use **Reverse** to check the return approach. **Arcade end wall Z** moves the wall beyond the first opening. Use **East display offset** and **South display offset** to shape the Gallery landing. Both authored previews have adjustable **Turn tics**. In the game, B + Left or Right always takes eight tics.

## Inspect the map

With Bun and Emscripten on PATH, run the following from the root. Set `EMCC` to override the compiler path.

```sh
(cd tools/bsp-viewer && bun install)
make viewer-test viewer
python3 tools/bsp-viewer/serve.py --map maps/doorway.json --assets maps/demo-assets.json
```

Open the HTTP address printed by the server. **Structural 3D** shows the authored world, partitions and things. **Engine Preview** runs the shared renderer in Wasm. Use arrows to move, Page Up / Down to change height and Shift for larger steps. Click the preview tab to return keyboard focus after editing a field. The white line marks the selected row.

## Work on the engine

| Goal | Start here |
| --- | --- |
| Follow a frame through the engine | [Architecture](docs/architecture.md) |
| Change movement or actor behavior | [Gameplay](docs/gameplay.md) |
| Generate and compare target assets | [Asset workflow](docs/assets.md) |
| Add a sprite, state, placement or texture | [Maps and assets](docs/maps.md) |
| Understand visibility, sprites or lighting | [Renderer](docs/renderer.md) · [Lighting](docs/lighting.md) |
| Check memory and DMA ownership | [GBA](docs/gba.md) |
| Reproduce image and timing checks | [Testing](docs/testing.md) |
| See why the engine targets 30 FPS | [Decisions and measurements](docs/history/README.md) |
