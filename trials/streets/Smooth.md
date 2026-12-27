# Car detail transitions on cartridge

This trial compares the default Spectrum cartridge with [Stacked](Stacked.md) at `a4fade5`. The new ROM is 683,680 bytes. Multiboot is byte-identical to the four-car release.

## What to watch

The comparisons put Stacked on the left and Smooth on the right, using the same mGBA input and displayed frame number. Crossings.mp4 runs at quarter speed. Watch the first car at 3.35 seconds. In [Row](row.json) frames 625 and 626 the camera barely moves, yet the old roof and decks disappear in one frame. The new roof stays in view. Crossings.png enlarges the same fixed crop around all three crossings, at frames 615–616, 625–626 and 645–646. Play.mp4 shows all six street approaches at normal speed.

In the 120 × 54 crop starting at (106, 49), 2,186 pixels changed from 625 to 626 on Stacked and 718 on Smooth. This counts all RGB changes in that rectangle, including camera motion and the background. Fast turns still move the whole car across the four-pixel columns.

## How it works

One fixed-point weight per car replaces the 12-unit switch. At normal zoom the roof, window and deck edges move from the flat outline at 15 units to the full box projections around 11.8 units. The range contracts at wide fields of view and the weight tapers at the sides. Glass replaces the old pillar paint from the roof down. The body is sampled once, and the actor mask follows the painted top. There is no frame history or temporal dither.

The native regression moves the camera in 81 steps past the front pillar and checks that the runner and guard clipping boundaries agree. No step may move the edge by more than one logical row.

## Timing

[Route measurements](smooth.csv) cover 11,521 release intervals across 22 routes. All took two refreshes in mGBA, or 29.86 fps. A separate timing probe peaked at 533,952 cycles in [Front](front.json) at sample 712. The 96-path stress sweep recorded 20,884 two-refresh intervals. Status matched multiboot on all 11,543 ticks. Physical hardware was not tested.
