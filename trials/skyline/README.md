# Last Copy · Rooftop skyline

The north roof looks out on turquoise twin towers and a crane. Turn east through the illuminated arch to see an elevated water tank and apartments above the laundry. Face back with B + Down to see the industrial roofs. The original route continues to the DVD counter with all five guards, both vaults, cover and audio.

Press Start. At each vent tap A, release, then press Up + A to vault. Use Up + L to sprint and R with the D-pad to aim. The [controller recording](roofs.json) takes both vaults, sweeps the sights across each roof, turns around twice and approaches the landing. The longer [scenery](../art/scenery.json) and [return](../geometry/retrace.json) recordings also work unchanged.

## Reproduce

From the trial checkout run these commands with the project’s GBA and mGBA toolchains.

```sh
make -j4 CART=1 main.gba check-gba-link
make -j4 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
python3 tools/capture_route.py trials/skyline/roofs.json build/gba-cart/main.gba build/review/roofs
python3 tools/capture_route.py trials/skyline/roofs.json build/gba-bench-cart/main.gba build/review/roofs --measure
```

## How the view works

The roof walls now stop at a projected coping line. The arch piers, lintel and laundry rise above it. The original solid stops, rail depths and actor masks still handle combat and collision. The art above the parapet is distant scenery and cannot be reached.

A 512 × 56 indexed panorama fills the exposed BG2 rows. Each half-turn has 96 texels of overscan on either side. Yaw chooses a column, pitch tracks the horizon and the lens controls the sampling rate. Walking and strafing affect the near architecture alone. The sky uses the existing scanline controls and ten unused entries of the static background ramps, so damage washes out the distant lights as well. The landing keeps the indoor ceiling and the original floor projection.

Edit `tools/shop_sky.py` for the panorama and `tools/shopfront.py` for the parapet and gate. Run `make generate` to allocate the two tile banks and rebuild the packed assets. The allocation check rejects overlap, transparent sky pixels and bank overflow. The asset tests reconstruct both half-turns, including their overlap. The renderer test checks stable coordinates from two eye positions, a quarter-turn and the landing’s ceiling.
