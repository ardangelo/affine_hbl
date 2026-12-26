# From Blender and PhotoCraft to a playable scene

The [Stage Designer](stage-designer.md) reads authored Tiled JSON and indexed PNGs. It previews those files in the engine. The model renders, PhotoCraft styling and conversion to indexed sheets below are a **proposed manual workflow**. The add-on has no PhotoCraft connection or character exporter. It takes a snapshot of the pack when you open a map.

For the production sheets and target-specific packing, use the [artwork guide](../gfx/lava-castle/README.md) and [asset workflow](assets.md).

## First production trial

Use one new character, one floor, one wall and one doorway. Keep the rest of an existing room unchanged for comparison. Capture a baseline at the spawn and both sides of the doorway. Change the character first and then the surfaces. This makes it easier to tell whether a silhouette disappeared because of the pose, the lighting or the background.

Use **Save As** to make a test map, then [give it a separate pack](stage-designer.md#maps-and-art-packs) before replacing any art. Save As shares the original pack. Keep the .blend, pose references, layered artwork and full-color exports outside the pack. Keep the final indexed sheets and their manifests together. An agent can repeat a revision if it knows the camera, pose, framing, palette and target rectangle.

## Character references and sprites

1. In a separate Blender file, put the model's origin between its feet. Give it a distinctive stance and a clear gap between its body and weapon. Start with an idle pose and a second pose such as reloading. Lock the orthographic scale, lighting, canvas and foot position across all renders. Leave enough room for the widest pose.
2. For a character facing Blender +Y, render from these camera offsets in Blender XY. Maintain a constant distance from the character. This order follows the [engine rotation test](../tests/renderer_tests.cpp) with game Z mapped to Blender Y.

   | Rotation | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
   |---|---|---|---|---|---|---|---|---|
   | Camera direction from actor | +Y | +X +Y | +X | +X −Y | −Y | −X −Y | −X | −X +Y |

3. Use the renders as pose and silhouette references in PhotoCraft. Approve one reference view at the final pixel size first. Keep the same costume color blocks, shoulder width and foot line across the other views. Preserve the silhouette mask separately. Leave the floor shadow to the engine.
4. Reduce each frame to an 8, 16 or 32 pixel square. Start with 32 for a character. Clean up edges at actual size and anchor all poses at the same foot pivot. Use a single indexed sprite palette with transparent index 0 and opaque indices 1–15. Preserve that index ordering when assembling the PNG. Remove partial alpha and check for bright edge halos against both dark and light backgrounds.
5. Pack disjoint cells on an eight-pixel grid. In [actors.json](../maps/actors.json), connect each patch and pivot to a frame, state and type using the [actor instructions](maps.md#add-a-type-or-state). Five views mirror rotations 3, 2 and 1 into the last three slots. Supply all eight if a weapon or other asymmetric detail must stay on one side. One view suffices for a fixed billboard.

The shop uses [an indexed atlas of 64×64 cells and a pose manifest](../gfx/lava-castle/README.md#gameplay-runner) for the playable runner. Keep the smaller actor patches for inspection and state bindings. Stage Designer tracks both files for its preview. Check all four equipment states during a reversal, at rest on either diagonal and throughout the aim transition.

### Grounded character poses

Bind states by name through [Character](../game/play/PlayerAnimation.hpp) and check `static_assert(art.valid())`. A small pack can repeat states for multiple gait phases and omit the shoulder type. [Runner](../trials/sump07/player.cpp) binds a full-body type and a second cropped type with three aim poses. The crop's Q8 lift places its bottom above the foot pivot. Check both zoom directions at the entrance and exit distances. Keep the physical body dimensions independent of the patch. Budget each unique 32×32 pose as 16 OBJ tiles before adding [streams and overlays](gba.md#obj-budgets).

## Surfaces

Use the target face's source rectangle in [surfaces.json](../maps/surfaces.json) as a template. Paint each surface straight on in PhotoCraft. The engine supplies the perspective. Keep an editable mask for the opening. Paint grime and detail away from places where a character's face, weapon or cover edge must read against the wall.

- Every face is 64 pixels high. Side elevations are 64×64. For floors, ceilings and gates, calculate the width from layer width times texels per unit. It must be a multiple of eight up to 128.
- Use one shared 16-entry palette across the environment sheets. Reserve zero for transparency. Only a gate may have a hole. Keep it centered, rectangular, tile-aligned and open to the bottom edge, with solid jambs and a lintel. A terminal wall is opaque.
- Preserve the source orientation shown in the [sheet examples](../gfx/lava-castle/README.md#source-layout). The generator handles the sampling flips. A small asymmetric mark on a temporary face helps catch reversed art.
- Apply one palette to the whole set during conversion. Independent quantization per face can reorder colors. Recheck [material and tile limits](maps.md#change-a-surface) after adding texture noise.

## Return to the stage

Apply any pending layout changes before swapping sheets. Export the indexed PNGs to the referenced paths, then choose **Open Map** again. Check the guide meshes for placement and the engine image for the actual composition. If you need to change the pack a second time, repeat this sequence.

Review at 240×160 first, then magnify with nearest-neighbor sampling to diagnose individual pixels. Compare the same viewpoints before and after.

| Review | What to check |
|---|---|
| Near, middle and far views | Can you pick out the character and weapon before zooming? Does the head separate from the wall? |
| Two poses and all directions | Can you distinguish idle from reload? Do the feet stay planted? Does the weapon change hands unexpectedly? |
| Both sides of the opening | Does the silhouette clip at the intended edge? Is the passage still obvious without relying on color alone? |
| Dim and bright rooms | Do the important shapes survive palette shading? Try a grayscale copy to check value contrast. |
| Several actors on one row | Check Drops, Rejected and Conflicts, then inspect the frame for missing pieces. Zero counters alone do not establish readability. |

The editor still resets actors to their spawn states for each preview. For pose comparisons, temporarily choose each spawn state in the test pack and reopen. Validate transitions, movement and frame pacing in a playable build. The product build still uses the product map. Saving a separate stage does not switch the ROM to it. For product changes, run `make generate` and the [regression checks](testing.md).

## What to automate after the trial

1. Export an orthographic turntable and pose sheet from a selected Blender rig with fixed framing and recorded pivots.
2. Convert approved full-color exports to indexed PNGs with a locked palette and explicit alpha mask. Report the changed rectangles, palette errors and tile cost before accepting a replacement.
3. Reload revised art while retaining an unsaved layout and camera. Keep the current source conflict checks.
4. Render a comparison sheet from the authored spawn and probes, with native-size frames and diagnostics. Test the same views with moving actors in a playable build.
