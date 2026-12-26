# Stage Designer

Launch Blender from the checkout with `make stage-designer`. It opens the product map by default. To open another authored map, use **Stage → Open Map** or pass its path at launch.

```sh
make stage-designer STAGE_MAP=levels/market.json
```

The path above is an example. To start from an existing layout, wait for **Ready**, click **Save As**, and choose a new JSON file. Blender opens the copy and keeps its reference to the same art pack, even across directories. Save As never overwrites an existing file. Only the current map has an active editing session. Save changes before switching maps. Saving a .blend does not persist the session.

The repository-local add-on needs Blender with NumPy, GNU Make, g++ and an external Python 3 with Pillow. Tested on Linux with Blender 5.2 and Pillow 12. Set `BLENDER=/path/to/blender` to select another executable. Blender must be able to invoke the build tools and execute a temporary binary.

## Maps and art packs

Use the [map compiler's Tiled JSON format](maps.md). The map's existing `asset_map` property identifies the generated asset file. Its parent directory holds the authored `actors.json` and `surfaces.json`. For example, two maps can share this layout.

```text
levels/
  market.json            asset_map = industrial/assets.json
  loading-dock.json      asset_map = industrial/assets.json
  industrial/
    actors.json          obj_image = cast.png
    surfaces.json        sheet = walls.png or flats.png on each face
    cast.png
    walls.png
    flats.png
```

The generated `assets.json` need not exist. The preview builds it in temporary storage. Use relative paths from the map to its asset file and from the pack to each sheet. The repository's existing pack under `maps/` keeps its surface sheets in `gfx/lava-castle/`. For separate art, copy the pack and indexed sheets into a new directory, adjust the sheet references and point the map's `asset_map` there.

Maps sharing a pack must satisfy the compiler's material placement rules. Each affine material must be used and belongs to one sector. A map with a different room count will usually need its own surface manifest. Multiple packs can still reference the same indexed PNGs.

For the [Blender and PhotoCraft art workflow](stage-art.md), keep the reference models and painting files separate from the indexed sheets. Apply layout changes **before** replacing any source art. Open the map again to load the new sheets.

## Edit and preview

In the 3D View press N and choose **Stage**. In **Free Eye** the viewport shows textured editing guides. The Image Editor displays a 240×160 still from the native build of the browser viewer's C++ entry point. Widen or zoom the Image Editor for a larger view. Judge lighting, sprite direction, clipping and admission in the engine frame. Free Eye starts in the actors’ spawn states. Switch to **Turn** for a moving preview of the shop crossing.

The preview eye and spawn cubes are camera poses. Place a grounded character with **Add Actor** and give the thing the name used by the game. Select a sector to edit a horizontal floor's Cover, Vault, Approach and Landing fields. Use the [tread rules](maps.md#cover-and-vaults). Set both side fields to `none` to remove an annotation before splitting the edge. Check the preview for compiler errors, then test the character in the playable build. The still does not simulate movement.

Stay in Object Mode. Blender XYZ correspond to game XZY (lateral, forward, height). Object names start with their role. Select an object and scroll below the camera controls for its properties.

- Move the **preview eye** with G or the Eye fields. Click a spawn or probe to jump to it. Adjust pitch, vertical FOV and shadows. Moving the eye alone leaves the map unchanged. Moving a marker cube edits its authored position.
- Move **corner** spheres in Blender Y/Z. A sector polygon and its incident linedefs share each handle. Select both ends to translate a gate. A side view (Numpad 3) and wireframe help reach obscured corners.
- Select a **sector** to edit its light level, side elevations and sidedef material IDs. Click **+** beside a floor or ceiling to split it at the midpoint. This divides the texture interval and selects the new corner. Move it to shape the profile. Some rooms require straight floors and ceilings for software rendering. The compiler reports unsupported changes.
- Select a **things** billboard to edit type, facing, velocity in game XYZ per tic or an existing patrol bound. Use **Add Actor at Cursor** or **Duplicate Actor** with a unique name. Use X to remove an actor. Shift-D duplicates the source ID and will be rejected.

Use the source JSON for connecting new rooms, changing layer stacks, creating forks, editing actor definitions or laying out sheets. Reopen after external edits. Avoid parenting handles, editing the derived meshes or deleting structural controls.

## Room lighting

Open the product map and expand **Stage → Room lighting**. **Restore Moderate** sets Arcade, Gallery and Stockroom to 28, 24 and 20. Arch reach and Shutter reach set how far light crosses each opening in world units (7 and 5 by default, 0 disables that opening). **Floor weight / 16** sets how much of the floor shows through a grounded shadow. At 10 the floor keeps roughly 63% of its brightness. Higher values lighten the shadow.

Wait for **Ready**, then click **View Bake** to compare the continuous target with the near and far tile grades. **Engine** returns to the rendered image. Check the folded preview in **Turn**, including the rail top and both directions through the opening. Free Eye uses the inspection renderer. The [lighting notes](lighting.md) explain the differences. Check each target’s palette and packing with the [asset workflow](assets.md).

Room levels belong to the map. Reach and shadow weight belong to the shared `maps/surfaces.json` pack. Preview rebuilds a private copy. **Apply + Generate** publishes both files when needed. Apply shared edits or restore their original values before **Save As**. A combination of room levels that needs too many tile IDs fails generation. Reduce the number of distinct grades or restore Moderate.

## Turn preview

This is an authoring tool for the folded layout. In the game [manual quarter-turns](turns.md) take eight tics at a position chosen by the player. Check actual play with both GBA targets after changing a doorway or camera path.

Open the DVD shop or a copy with its [camera path](maps.md#camera-path) and shop roster. In the Stage sidebar, choose **Turn**. Click **Turn** again to fit the diagrams after zooming or panning. Choose **Free Eye** to return to the textured layout. Other levels without a camera path keep their original inspection controls.

Select **1 · archway** or **2 · shutter** to jump to the midpoint. The gold rectangle marks the authored turn area. The mint line marks exposure. At the arch, the Gallery guards start reacting there unless the player fires earlier. Check that the player can aim from cover as soon as the turn ends. Below it the folded plan shows both wall openings, the low counters, the runner in mint and the heading in white. The sidebar reports center-lane exit clearance. Set **Turn tics** from 8 to 10 and **Exposure Z** on each turn. At the arch edit **Arcade end wall Z**, **Counter edge X** and **Counter start Z**. At the shutter set **East display offset** and **South display offset**. See [placement and clearance](maps.md#camera-path).

1. Press **Play** or drag the percentage slider. Choose **Walk**, **Sprint** or **Aim**. Set **Runner X** to compare the outside and inside of the bend. **Reverse** approaches from the other side. Try −5 to +4.9 for the outbound arch, ±5.5 on return, −2.5 and +3 approaching the shutter, and ±1.5 coming back.
2. Compare **Handicam** on the left and **Steady** on the right. Both panes sample the same gameplay tic. The Handicam toggle selects which image appears in the Image Editor and drives the white indicators. Try a sprint at quarter speed, then aim. Use **Impulse** for a recoil, impact or reload at the midpoint.
3. Select a colored dot on the local swing diagram, or use its numbered button. Adjust **Yaw** in the sidebar. Both shop turns use yaw only. Position is locked. Mint and orange identify the left and right yaw rails. The arrow tracks the blended view. The plot uses local right and forward axes before mirroring.
4. **Insert** adds a midpoint after the selected knot. **Remove** deletes the selection. Knots are evenly spaced in animation time. The duration stays fixed as you edit the path. The two end poses stay fixed. Keep yaw nondecreasing. Use Ctrl-Z to undo edits.
5. Drag a range endpoint with G or type exact values in **Ranges**. The gate diagram shows the two room **Anchors**, runner **Travel** and lateral **Lane**. Travel edits snap in eighth-unit increments. The other three sliders control **Height**, **Pitch** and vertical **FOV**. White dots indicate the current constrained values.

For each seek the worker starts eight strides from the pivot. The ten-tic moving bend uses four strides of run-up, so 0% is the last straight frame, 50% is the fifth moving step and 100% is the first frame in the new coordinates. Eight- and nine-tic turns use the full eight strides to reach the stationary pivot. It holds forward and replays the shop’s movement, follow and Handicam code to the requested tic. It keeps Gallery guards on watch and suppresses combat interruptions. Each seek starts from rest. A full playthrough can enter the gate with a different stride, zoom or camera velocity. Runner X, movement, playback speed and impulses are study settings and stay out of the map.

### Check the whole approach and exit

On the folded shop, **Turn → Review traversal** opens the most recent background check. A new build runs 34 round trips from spawn to the Stockroom and back. It covers left, center and right approaches, walking, sprinting, aiming, both camera modes, reversed input, recoil and both arch jambs. Ten trips target the shutter. They strafe after the vault to −2.5, −5.25 and +8.5 or approach the return at ±1.5. Use the normal turn slider for an isolated bend.

The left pane shows the game and marks suspect samples red. The right shows which walls, counters and openings should be visible, using flat colors. The dark area represents the floor or ceiling. Use **‹ Issue** and **Issue ›** to jump between flagged frames, or step a tic at a time to see when a gap opens. The strip shows the current trip, red marks and a white playhead. The inset tracks the actual runner in mint and the eye in white. The Image Editor follows the selected game frame. Click the route name to cycle through trips. Editing the map or changing the normal pose closes the review.

The [checker](../tools/stage_designer/Traversal.hpp) casts the game's quantized rays against bounded planes and counter boxes, then compares depth and surface ownership with the wall pass and its packed tile transparency. It ignores one sample along silhouettes. It reports sprite admission, composition and terminal material errors. At both turns it checks for backward steps or jumps through a moving bend, drift in a stationary turn, unexpected steering or a stall, projected sprite contact, shear, boom clearance and changes in heading and screen position. It separately projects the exposed ends of each floor and ceiling span, comparing depth, texture phase, distance band and atlas bounds. Flagged frames and incomplete trips block Apply. These tests use scripted inputs and allow for fixed-point rounding. Inspect texture shimmer, poses and movement feel in motion.

### Preview a fork

Use this separate four-room exercise for distance-driven paths and stacked doors. Create it once in a new directory. The generator refuses to overwrite existing work.

```sh
python3 -m tools.test_profiles --fork-stage build/camera-fork
make stage-designer STAGE_MAP=build/camera-fork/map.json
```

Choose **Stage → Turn** and use **Route through fork** to switch between **vault1** (lower) and **vault2** (upper). Switching keeps the playback percentage and movement settings. The runner room readout follows the player even when the eye is still in the previous room. Click a numbered bend to jump to its midpoint. Try walking forward to Z 26, then Z 42 where both branches enter turn 5. Try **Reverse** and compare the Handicam and Steady panes again.

Moving an anchor or travel handle at the split or merge updates every bend sharing that endpoint. The two middle rooms have independent handles even at the same Z. **Above floor** sets the eye range relative to each room. Use the source map to connect rooms and assign gates. The sidebar derives its choices from the compiled openings. Keep the shop roster for playable turn preview.

To test on mGBA, run `make shop-mgba` and load `build/shop/fork/release/main.gba`. This replay builds the original example independently of edits to your Stage Designer copy. Press Start and go straight for the lower branch. Tap Right for about three tics before advancing for the upper branch. Stay close to the center so the runner fits through the opening. Hold Down to retrace that branch. Return before Z 10 to choose again.

### Live updates

With the layout and anchors unchanged, **Live draft** shows the compiler’s new curve samples immediately. A private build verifies the draft before saving. Changing a room anchor, either travel interval or the end wall triggers a rebuild so the projected openings follow the edited route. Wait for **Ready** before applying. If the runner cannot cross, check the travel interval, runner position and guard visibility from each Gallery anchor.

## Saving a preview

After 350 ms of quiet the editor runs the same generator as `make generate` in private storage and builds a worker against those headers. Camera changes reuse it. A superseded build is discarded. An invalid draft keeps the last good image marked stale. Correct the indicated field or undo with Ctrl-Z. Redo with Ctrl-Shift-Z.

**Apply to Map** saves only the selected JSON. **Apply + Generate** appears for the repository's product map, `maps/doorway.json`, and also publishes its matching generated files. Other maps never replace those outputs. The C++ build still links one profile at a time.

Apply checks the preview revision, source bytes, referenced artwork and build files. If another editor changed them, reopen before applying. Undo changes the draft only. To reverse a saved edit, undo, wait for Ready and apply again. Review the diff and use the [repository checks](testing.md) before committing.

If the map has unsaved edits when a sheet changes, reopening will lose those edits. Restore the original sheet bytes, apply the layout, then put the revised sheet back and reopen. For an art-only change to the product, run `make generate` directly. The Apply button requires a map edit.

## The same operations from an agent

In the Blender Python console or an agent session, use the same operators as the sidebar. For example, this copies the active map and edits a light in the copy. Choose a new destination filename.

```python
import bpy
from tools import stage_designer as designer

original = designer.current
original.validate()
target = original.sources.map.with_name("lighting-study.json")
bpy.ops.stage.save_as(filepath=str(target))
session = designer.current
base = session.validate()
room = session.good.sectors[0]
sector = designer.find("sector", room)
sector["light_level"] = (sector["light_level"] + 1) % 32
bpy.ops.stage.view()  # First spawn, including an unnamed spawn
rgba = session.validate()
print(session.stats, session.good.hash, rgba != base)
```

Inspect `session.draft` for proposed JSON and `bpy.data.images[session.image]` for the Blender image. `validate()` waits for the latest draft and returns top-down RGBA bytes or raises ValueError. Use `bpy.ops.stage.apply()` to intentionally save that preview.

Use `designer.stage.markers(session.doc, "camera-probes")` to enumerate marker IDs and records. Call `bpy.ops.stage.view(role="camera-probes", source=name)` for a probe. Actor types come from `session.guides.types`. Use `bpy.ops.stage.add_actor(source=name, kind=kind, location=xyz)`, `bpy.ops.stage.move(role="things", source=name, location=xyz)` and `bpy.ops.stage.split(source=linedef_id)`. A split rebuilds profile handles. Look them up again after a split or undo.

Use the turn controls from Python after opening the shop.

```python
bpy.ops.stage.camera()
bpy.ops.stage.turn(index=1)  # Select the Gallery bend
study = designer.current.scene.stage_camera
study.gait = 'RUN'
study.progress = 75
study.runner = -3.0
study.handheld = True
knot = designer.find("rail", "left.2")
knot["yaw"] = 42.0
designer.find("range", "lane.0").stage_value = -5.25
handicam = designer.current.validate()
steady = designer.current.comparison
```

Rail indices start at 1 for the first editable knot. Range indices 0 and 1 select the lower and upper endpoints. Use `bpy.ops.stage.camera(active=False)` for free inspection.

For background automation, add the checkout root to `sys.path`, call `designer.register()`, then `session = designer.open_stage(path)`. Call `designer.unregister()` in a finally block. For subsequent opens use `bpy.ops.stage.open_stage(filepath=str(path))` and read `designer.current` again. Run `make stage-test` for the [Blender integration test](../tests/stage_designer.py) on temporary maps and a disposable checkout.
