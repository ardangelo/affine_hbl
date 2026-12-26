# Wayfinding · From the fish hall to the courtyard

The illuminated shutter at the end of the fish market opens onto a descending glass arcade. The delivery still registers at **MARKET END**. Center the runner on the shutter and keep moving forward. A second objective, **COURT END**, waits beyond the red tram.

1. **Glass Hall** — stay between the blue panes on the right and the orange ticket machines on the left. Use **A** at the end of the ticket office for cover, then hold **R** to lean out and tap **A** to fire.
2. **Big Street** — go left of the vertical HOTEL sign. Cross to the right in front of the red tram and descend the steps past the laundry.
3. **Courtyard** — slip left of the fan wall and then right of the balconies. Approach the red EXIT doors in the center. Explore freely after arrival. Use **B + Down** to turn around, then hold **Up** to return.

Press **Start** to begin or reset. Sprint with **L**. At the first opening, press **B + Right** to face east. After the second vent, press **B + Left** at the opening to face north. Release B between turns. On the web, use **Z** for A, **X** for B, **C** for R and **Shift** for L.

## Controller recordings

Both recordings begin at the title. Each input row gives a button combination and a duration in gameplay tics. Count Start as tic zero.

* [Avenue](avenue.json) runs through all sixteen landmarks. The runner crosses the DVD threshold on tic 375, enters Glass Hall on tic 597 and reaches the courtyard objective on tic 809.
* [Lean](lean.json) drops the ticket guard with two pistol shots, takes cover, leans out, backs through the fish shutter and reenters. The casualty persists and one round remains.

## Design and limits

The supplied L01.blend ends at the roofed aisle in viewpoint 211. This trial places that aisle beyond the shutter and revisits the neon street and residential courts from viewpoints 1, 11, 31 and 61. The sequence is an original loop through those settings. The tram, signage, glazing, courtyard details and reflections are new indexed drawings. The streetcar stays parked. No Blender file or external textures are needed at runtime.

The seven new solids share Doorway's final elevation profile, two slopes and steps. The same dimensions govern movement, cover, camera, guard motion, projectiles and visual occlusion. Each threshold changes the local origin during a short exposure dip. Each door stores the three guards on its inactive side. Eleven guards retain state while only three compete for hardware sprite resources. The street uses the last six columns on each half of the affine plane map, at two lateral texels per unit. The glass roof gives way to the outdoor panorama at the street entrance. The transition switches at the camera position. The full map uses all 256 shared background tile indices.

## Checks

Run from the root with the project's normal toolchains.

```sh
make generate
make -j4 check
make -j4 main.gba check-gba-link
make -j4 BENCHMARK=1 build/gba-bench-cart/main.gba
for route in avenue lean; do
    python3 tools/capture_route.py trials/wayfinding/$route.json build/gba-cart/main.gba build/review/$route
    python3 tools/capture_route.py trials/wayfinding/$route.json build/gba-bench-cart/main.gba build/review/$route --measure
done
make play
node tools/play/replay.mjs
```

The link audit checks the straight partition writer in the turn overlay and the paired rail lighting preparation in resident IWRAM. The narrow native test is `tests/renderer_tests.exe market`. It exercises both doors in both directions, including the final return to DVD. The web replay also tests both camera modes. Timing measurements use mGBA and a separate instrumented ROM. Physical hardware has not been tested.
