# Last Copy · From the roof to the video shop

The skyline, crane, laundry, café shutters, striped market and video shop draw on the project’s L01 scene studies. The folded street is an adaptation for the GBA. Its doors and staircases follow the walkable BSP, and its skyline and shop fronts are painted scenery.

At the first vent tap A for cover, release A, then hold Up+A to vault. Sprint through the bend and repeat at the second vent. Keep right of the fans, cut left at the café, pass the striped stall and head down the center of the steps. Go right at the DVD sign. Press B+Down to see the return faces. In the browser use Z for A, X for B, Shift to sprint and C to aim.

## Reproduce the camera tour

```sh
make -j4 CART=1 main.gba check-gba-link
python3 tools/capture_route.py trials/art/scenery.json build/gba-cart/main.gba build/review/scenery
python3 tools/capture_route.py trials/geometry/retrace.json build/gba-cart/main.gba build/review/retrace
```

The scenery input pauses for laser sweeps. Retrace visits the back wall and returns to the upper roofs. Captures come from the uninstrumented cartridge. For frame costs, build with BENCHMARK=1, use build/gba-bench-cart/main.gba and append --measure.

## Art pipeline

- Edit the facing panels and side elevations in `tools/shopfront.py`. The seven solids have separate outgoing and returning faces. The width of the painted portion follows the width of the collision face.
- `tools/shop_walls.py` builds filtered mip levels, deduplicates column pairs and encodes addresses for the wall sampler. The radio can replace its reserved area at the back of the shop.
- `tools/shop_planes_art.py` supplies the shared BG2 atlas and 14 neutral, blue and concrete shades. They share the health desaturation ramp with the rest of the scene. Index 127 remains available for the cycling sign.
- Run `make generate` after edits and check both directions in motion. Distant letters need thicker strokes to survive filtering.
