# Review the first turn

Use the [shop recordings](../tests/routes/shop/) to check the landing and the approach to the DVD aisle. The player requests a [manual turn](turns.md) with B + Right. The runner stays planted for eight tics. Forward movement resumes along the new heading after the turn.

## Capture both releases

```sh
make preview PROFILE=cartridge ROUTE=shop/side
make preview PROFILE=multiboot ROUTE=shop/side
```

Compare the same frame numbers in `build/preview/cartridge/shop/side/` and `build/preview/multiboot/shop/side/`. Inspect the last frame before the turn, the intermediate views and the first steps after it. Look at the images at 240 × 160 before enlarging an edge.

| Recording | What to inspect |
| --- | --- |
| [Approach](../tests/routes/shop/approach.json) | Strafe in both directions. The stair edge and wall returns should stay attached to the same surfaces. |
| [Side](../tests/routes/shop/side.json) | Watch the runner’s feet and the nearest jamb during the right turn. Check that a foreground case hides the same part of the runner as its visible lip. |
| [Traversal](../tests/routes/shop/early.json) | Follow the first turn through the next flight and into the shop. Check the landing height and the case silhouettes as the camera settles. |
| [Return](../tests/routes/shop/shopback.json) | Check the reverse approach through the later aisles. Compare the faces of each fixture from the two directions. |

## Isolate a difference

Use [Stage Designer](stage-designer.md#turn-preview) to inspect the authored opening and compare camera presets. The live encounter controls when the turn starts. For a manual check, release Up before turning, then take one step forward after the camera settles. Repeat from each side of the opening.

The [Spectrum renderer](architecture.md#exterior-profiles-on-spectrum) shares a colour sample across two geometry columns. Check a case’s lip, foot and actor clipping together. If an actor moves through an edge, compare the two releases with `make test-parity` before investigating the projected columns. Run [the release and timing checks](testing.md#compare-the-two-targets) after changes.
