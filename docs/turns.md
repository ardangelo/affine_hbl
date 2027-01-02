# Turning in Last Copy

B + Right and B + Left turn 90° in eight tics. B + Down turns 180° in twelve. Release B before the next command. The runner plants his feet through the swing. Quarter-turns release cover.

## Crossing a doorway

Descend past the CRTs and turn right at the cases. Continue down the short flight, then turn left toward the sign. You can stop, strafe or back up to align with an opening. Follow the [outbound recording](../tests/routes/shop/early.json) through Middle Hall or use [shopback](../tests/routes/shop/shopback.json) to inspect the return from the market.

[Encounter.cpp](../game/shop/Encounter.cpp) changes local coordinates on the flat approach. A small overlap keeps a diagonal step at the threshold from repeatedly changing the active aisle. The swap preserves world position and compass heading. Crossing a doorway and requesting a turn are independent events.

[Corner.cpp](../game/shop/Corner.cpp) rotates the camera around the runner. The live scene uses the existing turn mosaic for seven intermediate frames. The last frame restores the full standing view. Keep the shoulder clear of the wall when testing either edge of an opening. The Stage Designer curve is a layout preview. The player controls when to turn.

## Geometry and sampling

The [shop renderer](../game/render/ElbowRaster.hpp) projects scenery and the [floor and ceiling](renderer.md#plane-projection) from the same moving eye. Watch the floor contact under a display as the view turns. The case lip and the actor outline behind it should meet at the same height.

The [wall materials](assets.md#shop-materials) stay anchored to the sales floor. A change in viewing angle can reduce horizontal detail while preserving the height of every shelf. Check the last bay and the return separately as a corner crosses the screen.

## Verification

Follow the [first-turn review](archway-review.md) for a focused visual check. Run `make shop-mgba` for cartridge and co-op, `make test-multiboot` for Longplay and `make test-parity` to compare gameplay state. Use `make play-test` for the browser routes.
