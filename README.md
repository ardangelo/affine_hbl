# Affine HBlank · Last Copy

Reach the courtyard EXIT beyond the fish market and the glass arcade. Press **Start** to play or restart. Eleven guards stand between the roof and the exit. Fight through them, outrun them or double back. During testing, damage stops at one HP. Color drains as you take damage, and the red arc points toward your attacker. After a knockdown use the D-pad to crawl and tap **A** to get back up.

1. **Roofline and laundry.** At the first vent press **A** for cover. Hold **R** to lean out, steer the laser with the D-pad and fire with **A**. Release both buttons, then press **Up + A** while in cover to vault. Sprint up to the opening, press **B + Right** to turn east and vault the second vent the same way.
2. **Service landing and café.** Press **B + Left** at the next opening to face north. Sprint off the lip to drop, or walk down the slope. Pass to the right of the fans. Take cover at the café island, watch the far corner and cross left in front of the striped awning.
3. **Market and stairs.** Go right around the stall and down the center of the steps. Follow the DVD sign to the right.
4. **DVD shop.** Pass either side of the rack and head for the blue chevron in the middle of the rear wall. Walk through the doorway.
5. **Middle hall and Submarket.** Stay right past the screens and produce counter. Move left around the shuttered arcade, then back to the middle at the butcher stalls.
6. **Market center and fish hall.** Pass left of the van and the fish sign. Move right around the ice display, then approach the middle of the EXIT shutter for **MARKET END**. Keep walking through the center of the shutter.
7. **Glass Hall and Big Street.** Pass between the glass panes and the ticket booth. Go left around the hotel, then right around the red tram.
8. **Courtyard.** Pass the fans on the left, go right of the balconies and walk toward the red EXIT doors for **COURT END**. Exploration and combat stay active. Use **B + Down** to face back and hold Up to retrace the route.

In the browser, **Z** is A, **X** is B, **C** is R and **Shift** is L. See the [Wayfinding recordings and checks](trials/wayfinding/README.md).

**Change weapons while paused.** Press Select, use Left or Right to cycle through unarmed, pistol, rifle and shotgun, then press Select again. In the browser use Enter and the arrow keys or tap the controls. Each firearm retains its own rounds. Switching cancels an unfinished reload. [See firing and reload timing](docs/gameplay.md#equipment).

![Shop entrance](tests/baseline/shop.png) ![Aiming from cover](tests/baseline/aim.png) ![Entering the archway](tests/baseline/gate.png) ![Turning toward the laundry](tests/baseline/turn.png)

These mGBA captures are part of the [regression baseline](docs/testing.md).

## Run it

From the repository root, use a C++17 compiler, GNU Make, Python 3.10+ with Pillow, and SDL2 development files for the desktop build.

```sh
make main-sdl.exe
./main-sdl.exe
```

For the GBA build install devkitARM, libgba and the devkitPro tools. The Makefile defaults to `DEVKITPRO=/opt/devkitpro` and `DEVKITARM=$DEVKITPRO/devkitARM`.

```sh
make main.gba check-gba-link
```

The default shop build uses a cartridge. Its expanded pose set exceeds the multiboot EWRAM budget. Open `main.gba` in mGBA. Plain `make` also builds SDL when `sdl2-config` is available. Generated content is checked in. Run `make generate` after editing art, map data or generators.

Run `make panorama-test` to check the cartridge's publication cadence over 18 recorded routes, including both quarter-turns, the west rail and the courtyard. See [Panorama](trials/panorama/README.md) for the rooftop and market walkthrough. The [lighting guide](docs/lighting.md) describes the distance curve and the [market elevations](trials/relight/README.md).

**DVD shop multiboot**. Run `make pocket` for the silent three-guard pistol slice in `build/pocket.gba`. The target exports the tested revision of the separate `codex/pocket` branch under `build/pocket-target/` and leaves the cartridge and working tree in place. The Git object for that branch must be available locally. Set `POCKET_REF` to test another commit from that branch. Run `make pocket-test` to check the asset and link budgets, combat, knockdown and recovery on the native core and in mGBA.

For the standalone browser game, run `make play` with Emscripten and Python installed. Open `build/shop/LastCopy.html` directly. The page includes the Wasm engine and works offline.

| Action | GBA | SDL | Browser |
| --- | --- | --- | --- |
| Start or reset | Start | Enter | Start or Restart |
| Move | D-pad | Arrows | Arrows or WASD |
| Sprint | L | A | Shift |
| Aim | R | S | C |
| Steer the laser while aiming | D-pad | Arrows | Arrows or WASD |
| Fire while aiming | R + A | S + Z | C + Z |
| Enter cover, blind fire or get up | A | Z | Z |
| Vault from cover | Up + A | Up + Z | Up + Z |
| Transfer between nearby jambs | Left or Right + A | Left or Right + Z | Left or Right + Z |
| Leave cover | Down | Down | Down |
| Crawl after knockdown | D-pad | Arrows | Arrows or WASD |
| Turn 90° | B + Left / Right | X + Left / Right | X + Left / Right |
| Face back anywhere | B + Down | X + Down | X + Down |
| Follow a corner | Hold Up | Hold Up | Hold Up or W |
| Reload | Release B alone | Release X alone | Release X alone |
| Pause or resume | Select | Backspace | Enter |
| Equip while paused | Left / Right | Left / Right | Left / Right |
| Toggle Handicam | B before starting or while paused | X before starting or while paused | Handicam / Steady |
| Toggle HUD | A while paused | Z while paused | H |

The same live view covers both directions through all three rooms. Walls and counters use 120 × 80 samples. On straights, floors, ceilings and actors use the full 240 × 160 display. The HUD stays at this resolution throughout.

[Quarter-turns](trials/manual/README.md) take eight tics, about a quarter of a second. They stop the runner and release cover. You can walk past an opening and back up to it. B + Down swings the [camera around the runner](docs/camera.md#about-face) in 12 tics, about 0.4 seconds. He plants his feet and finishes facing the camera. Hold Up to head back down the aisle. Release B between commands.

Try sprinting sideways, stopping, then moving diagonally toward the camera. The runner holds his facing at rest and turns from there on restart. Aiming plants your feet. The camera follows your aim slightly while the weapon changes direction. Switch to Steady to compare the same movement without [Handicam’s lag, sway and recoil](docs/camera.md#handicam).

Handicam starts enabled. Hold Select and press Start for free inspection on GBA, or Backspace and Enter on SDL. In inspection, L/R descend and rise, A/B change pitch, L+R toggles shadows and Select cycles the lens. Start returns to the encounter.

## Hear the Stockroom radio

The default shop build uses a cartridge. Its expanded pose set exceeds the multiboot EWRAM budget. Open `main.gba` in mGBA with stereo enabled. Press **Start** and approach the back counter to hear the shelf radio. Use **B + Start** for moving patrols. The guards react in either case. Their footsteps, calls and gunfire follow the view. The [audio guide](docs/audio.md) covers both songs, the controls and the memory and timing checks. The SDL and browser builds remain silent.

## Play the separate Sump 07 trial

Last Copy and Sump 07 share an [actor-controlled player](docs/gameplay.md#grounded-player), [terrain collision and cover](docs/collision.md), and a [third-person follow camera](docs/camera.md). Sump 07 exercises these systems with its own character and encounter.

Run `make -C trials/sump07 gba` and open `build/sump07/Sump07.gba` in mGBA. The [encounter guide](trials/sump07/README.md) covers controls, art sources and the timed replay. The trial links the engine with its own entry point and generated assets. The production build uses the DVD shop in `maps/doorway.json`.

## Animate the runner in Blender

With the three packed characters and four weapon models in `build/kl2/`, run `make runner-rig` to create `build/runner/runner.blend` with Lynch, Roof-01 and Electro-04 on a shared armature with keyed weapons and hand targets. [The art guide](gfx/lava-castle/README.md#gameplay-runner) explains how to edit and bake the atlas. Normal builds use the checked-in art. After `make shop-mgba`, open `build/shop/Armory.html` to compare the four equipment states and both cameras using captures from the release ROM.

## Edit maps in Blender

Run `make stage-designer` for the product map or set `STAGE_MAP=path/to/map.json` to edit another level with a live 240×160 engine preview. Choose **Stage → Turn** to select a bend, edit yaw knots, set the travel and lens ranges, and [compare Handicam with Steady](docs/stage-designer.md#turn-preview) during the crossing. The [Stage Designer guide](docs/stage-designer.md) covers Open Map, Save As, shared art packs and the same operations for agents. Run `make stage-test` to exercise the workflow in background Blender on a temporary checkout.

The turn editor draws the folded route, current heading and exposure points. Use **Reverse** to check the return approach. **Arcade end wall Z** moves the wall beyond the first opening. Use **East display offset** and **South display offset** to shape the Gallery landing. Both turns have adjustable **Turn tics**.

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
| Add a sprite, state, placement or texture | [Maps and assets](docs/maps.md) |
| Understand visibility, sprites or lighting | [Renderer](docs/renderer.md) · [Lighting](docs/lighting.md) |
| Check memory and DMA ownership | [GBA](docs/gba.md) |
| Reproduce image and timing checks | [Testing](docs/testing.md) |
| See why the engine targets 30 FPS | [Decisions and measurements](docs/history/README.md) |
