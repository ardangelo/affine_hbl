# Affine HBlank · Last Copy

[Build and run](#run-it) · [Controls](#controls) · [Engine guides](#work-on-the-engine)

Reach the courtyard EXIT beyond the fish market and the glass arcade. Press **Start** to play or restart. Eleven guards stand between the roof and the exit. Fight through them, outrun them or double back. During testing, damage stops at one HP. Color drains as you take damage, and the red arc points toward your attacker. After a knockdown use the D-pad to crawl and tap **A** to get back up.

1. **Roofline and laundry.** At the first vent press **A** for cover. Hold **R** to lean out, steer the laser with the D-pad and fire with **A**. Release both buttons, then press **Up + A** while in cover to vault. Sprint up to the opening, press **B + Right** to turn east and vault the second vent the same way.
2. **Service landing and café.** Press **B + Left** at the next opening to face north. Sprint off the lip to drop, or walk down the slope. Pass to the right of the fans. Take cover at the café island, watch the far corner and cross left in front of the striped awning.
3. **Market and stairs.** Go right around the stall and down the center of the steps. Follow the DVD sign to the right.
4. **DVD shop.** Pass either side of the rack and head for the blue chevron in the middle of the rear wall. Walk through the doorway.
5. **Middle hall and Submarket.** Stay right past the screens and produce counter. Move left around the shuttered arcade, then back to the middle at the butcher stalls.
6. **Market center and fish hall.** Pass left of the fish sign. The cartridge also shows a painted van. Move right around the ice display, then approach the middle of the EXIT shutter for **MARKET END**. Keep walking through the center of the shutter.
7. **Glass Hall and Big Street.** Pass between the glass panes and the ticket booth. Go left around the hotel, then right around the red tram.
8. **Courtyard.** Pass the fans on the left, go right of the balconies and walk toward the red EXIT doors for **COURT END**. Exploration and combat stay active. Use **B + Down** to face back and hold Up to retrace the route.

In the browser, **Z** is A, **X** is B, **C** is R and **Shift** is L. The [Wayfinding trial](trials/wayfinding/README.md) records this part of the route.

**Change weapons.** Tap Select to cycle the four guns. Hold B and tap Select to pause, then use Left or Right to choose a gun or go unarmed. Press Select to resume. In the browser use Q to cycle or Enter to pause. Each firearm retains its own rounds. Switching cancels an unfinished reload. [See firing and reload timing](docs/gameplay.md#equipment).

![Shop entrance](tests/baseline/shop.png) ![Aiming from cover](tests/baseline/aim.png) ![Entering the archway](tests/baseline/gate.png) ![Turning toward the laundry](tests/baseline/turn.png)

These mGBA captures are part of the [regression baseline](docs/testing.md).

## Run it

Run GNU Make 4.3 or newer from the repository root. Use Python 3.10+ with Pillow and NumPy for asset generation. The GBA targets need devkitARM, libgba and the devkitPro tools. The defaults are `DEVKITPRO=/opt/devkitpro` and `DEVKITARM=$DEVKITPRO/devkitARM`. Open the resulting ROM in mGBA.

| Build | Command | What to expect |
| --- | --- | --- |
| Cartridge (default) | `make cartridge` | `main.gba` with Spectrum wall colors, lossless Armature sprite packing, stereo audio and free inspection |
| Cartridge with Exposure | `make cartridge LIGHTING=exposure` | Wall brightness varies with surface position and orientation |
| Longplay multiboot | `make multiboot` or `make longplay` | `build/longplay.gba` with Exposure lighting, reduced artwork, silent gameplay and no free inspection |
| SDL desktop | `make main-sdl.exe` | Build with a C++17 compiler and SDL2 development files, then run `./main-sdl.exe` |
| Offline browser | `make play` | Open `build/shop/LastCopy.html` directly after building with Emscripten |

Both GBA targets cover the full route, eleven guards, weapons, cover, manual turns and both camera presets. Longplay reuses some storefronts, omits the painted van and simplifies sprite shading. The vendor still ducks at the stall. Physical link-cable transfer and hardware timing remain unverified.

`make main.gba check-gba-link` builds and audits the default cartridge. Plain `make` also builds SDL when `sdl2-config` is available. Run `make generate` after editing art, map data or generators. If the GBA toolchain runs in a separate container, you can run `make longplay-assets` on the host first and share the working tree. See [assets](docs/assets.md), [lighting](docs/lighting.md) and [testing](docs/testing.md).

Use `make preview PROFILE=cartridge ROUTE=wayfinding/avenue` or `make preview PROFILE=multiboot ROUTE=wayfinding/avenue` to capture release frames with headless mGBA. Compare them in `build/preview/<profile>/wayfinding/avenue/`. The standalone browser game uses Spectrum.

For the **older Pocket trial**, run `make pocket` for the silent three-guard pistol slice in `build/pocket.gba`. The target exports the tested revision of the separate `codex/pocket` branch under `build/pocket-target/` and leaves the cartridge and working tree in place. The Git object for that branch must be available locally. Set `POCKET_REF` to test another commit from that branch. Run `make pocket-test` to check the asset and link budgets, combat, knockdown and recovery on the native core and in mGBA.

## Controls

Cartridge, SDL and the offline browser support three modes. **Solo** starts with Lynch. In **AI teammate**, the other character fights alongside you and takes cover when hurt. A green marker identifies your partner. Switch on stable footing, after finishing a turn, vault or knockdown. In **Independent**, the pad follows the selected character. The other stays where you left them and can still come under fire, even in a different district. Both modes share the eleven guards and keep separate health and ammunition for each character.

Longplay stays solo. Independent mode accepts [two input streams](docs/architecture.md#team-simulation) for testing. Link-cable multiplayer is still pending.

| Action | GBA | SDL | Browser |
| --- | --- | --- | --- |
| Start or reset solo | Start | Enter | Solo, then Start |
| Start with AI teammate | Right + Start | Right + Enter | AI teammate, then Start |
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

Handicam starts enabled. Hold Select and press Start for free inspection on cartridge, or Backspace and Enter on SDL. In inspection, L/R descend and rise, A/B change pitch, L+R toggles shadows and Select cycles the lens. Start returns to the encounter.

## Hear the Stockroom radio

Open the audio cartridge in mGBA with stereo enabled. Press **Start** and approach the back counter to hear the shelf radio. Use **B + Start** for moving patrols. The guards react in either case. Their footsteps, calls and gunfire follow the view. The [audio guide](docs/audio.md) covers both songs, the controls and the memory and timing checks. The SDL and browser builds remain silent.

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
