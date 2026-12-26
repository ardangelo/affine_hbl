# Panorama · Rooftops to the fish market

Start on the roof facing the turquoise towers. Tap **A** at the vent, release and press **Up + A** to vault. Hold **Up + L** to sprint through the arch. The steel water tank and crane mark the east view. Vault the second vent, follow the turn left and head down through the café to DVD. Walk between the blue jambs behind the rental rack, then follow the Submarket route to the illuminated **EXIT** shutter. **B + Down** turns you around anywhere along the route.

The two rooftops share a continuous skyline. The distant buildings follow camera direction, while the parapets, laundry, piers and cover move in perspective. The eight guards keep their combat state across the DVD passage. The second hall shares the original floor profile and uses its own partitions, lighting and scenery.

## Controller recordings

| Recording | What to watch |
| --- | --- |
| [Roofs](../skyline/roofs.json) | Both vaults, aiming and two about-faces |
| [Passage](../district/passage.json) | The DVD threshold, fish market exit and return |
| [Counter](../district/counter.json) | Combat and cover on either side of the threshold |

Run these commands from the combined checkout with the project's GBA and mGBA toolchains.

```sh
make -j4 CART=1 main.gba check-gba-link
make -j4 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
for route in skyline/roofs district/passage district/counter; do
    python3 tools/capture_route.py "trials/$route.json" build/gba-cart/main.gba "build/review/$route"
    python3 tools/capture_route.py "trials/$route.json" build/gba-bench-cart/main.gba "build/review/$route" --measure
done
```

See the [skyline notes](../skyline/README.md) for the tile banks and the [district notes](../district/README.md) for door transitions. In this combined build the per-actor counter edge projection uses Thumb instructions in the turn overlay. The per-column sampling kernels keep their ARM implementation.
