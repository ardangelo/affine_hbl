# Turning in Last Copy

B + Right and B + Left turn 90° in eight tics. B + Down turns 180° in twelve. Release B before the next command. The runner plants his feet through the swing. Quarter-turns release cover. To use a vent, turn to face down its aisle.

## Crossing a doorway

Sprint north after the first vent. Turn right when the opening is beside you. Vault the second vent and turn left at the landing. To retrace the route, turn around and make the same right and left turns in reverse order of openings. You can stop, strafe or back up to align with the jambs. The [input recording](../trials/manual/return.json) covers both directions.

[Encounter.cpp](../game/shop/Encounter.cpp) changes local coordinates on the flat approach. A small overlap keeps a diagonal step at the threshold from repeatedly changing the active aisle. The swap preserves world position and compass heading. Crossing a doorway and requesting a turn are independent events.

[Corner.cpp](../game/shop/Corner.cpp) rotates the camera around the runner. The live scene uses the existing turn mosaic for seven intermediate frames. The last frame restores the full standing view. Keep the shoulder clear of the wall when testing either edge of an opening. The Stage Designer curve is a layout preview. The player controls when to turn.

## Geometry and sampling

* Both builds shade the inside edges of the arch and shutter. The [jamb pass](../game/render/ElbowRaster.hpp) shares the partition clipper and draws up to a quarter unit of depth. It runs when the camera is less than four units from the opening plane and within five units of the opening center along the wall. The edge tapers near the camera. Room cutaways and the straight eastbound shortcut through the arch skip this pass. The trim can hide actor pixels while movement and shots still use the authored opening.
* The old plane step stopped growing at 40/256 world units per pixel. At a focal length of 135, every row beyond about 21.1 units sampled the same depth. That produced the flat strip in the Gallery and through the shutter. The [renderer](../game/render/ElbowRaster.hpp) keeps perspective through the visible spans and bounds the singularity behind the walls.
* As the floor recedes, a pixel can cover multiple source texels. The [generator](../tools/generate_demo_assets.py) builds three versions of the same pattern. At 23/256 units per pixel the renderer selects a filtered patch. At 32/256 it applies a second filter pass. Both axes stay at thirteen texels per eight world units across all three filter levels. The atlas has 192 rows. Keep the two-unit approach margin and exit camera cutaway inside this span when extending the route. Distant shelving uses a vertical three-texel filter. The indexed art near the camera keeps its original detail.
* A cheaper silhouette for the distant displays made their faces appear suddenly after the vault. The final version draws the textured faces throughout. When the eye is above a display, the far edge still bounds its visible top. The east-facing shortcut through the arch projects the west return once and carries its top across the affected rays.

## Verification

Run `make panorama-test` for the cartridge routes, including a west-side approach with a guard above a sloping rail, and `make shop-mgba` for both camera presets, input timing and audio headroom. Run `make longplay-test` for the same recorded routes on multiboot. Use `make play-test` to compare the native and browser views.
