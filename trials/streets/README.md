# Street scenery and cover

**Current cartridge and multiboot** · [Main face and explicit far LOD](Facing.md)

**Previous cartridge** · [Car detail transitions](Smooth.md)

**Comparison cartridge** · [Stacked cars](Stacked.md)

**Previous multiboot and original cartridge** · [Four-car cover trial](Cars.md)

## Previous Street build

The review builds come from `76c9453` on `scenery-materials`. The controls are the [Trial 5 cartridge and original multiboot](../scenery/README.md). Street.gba is the 679,024-byte Spectrum cartridge with audio. Street.mb.gba is the 234,800-byte silent multiboot build.

## What to look for

The synchronized videos use the release ROMs in mGBA, matched by displayed frame number. Avenue runs at the native rate. The other two videos hold each frame four times. All videos are silent. Native.png shows the 240 × 160 captures at original size.

| Route | Frames | Observation |
| --- | --- | --- |
| Avenue | 0032, 0100 | Zinc joints, fasteners and the turn onto paving. |
| Avenue | 0168, 0195, 0221 | Projecting lightbox and the simple Trial 2 slats. Compare the silhouette of the guard against the wood. |
| Avenue | 0340, 0415, 0486 | Opposing shopfronts, clay floor and the lit fish canopy. Its end and underside come into view as you pass. |
| Avenue | 0617–0665 | The cars face opposite ways. Watch the end faces and the view over the hood as you move down the lane. |
| Avenue | 0677–0691 | The transformer gives cover between the parked cars and the next guard. Its warning panel loses fine detail on multiboot. |
| Lean | 0635–0705 | Approach, aim and lean around the first car. The shoulder and blind-fire positions still work. |
| Avenue | 0738, 0818 | Larger condenser above the lane, road markings and broken reflections near the exit. |

## Design and limits

The installed K&L2 L01 scene provided scale and placement references. Repeated model records included 36 instances of a fish-market awning, 12 of a small canopy, 10 of one car cover box and 27 of a puddle plane. Varying vehicle headings and grouping fixtures above shop openings suggested where to spend additional geometry. All delivered models, renders and inks were made for this project. The four facade renders used Blender's fallback color management after a local OpenColorIO version mismatch. The indexed PNGs are the build inputs.

- The car sides recede by one world unit across their bays. The renderer projects separate end faces and uses the transparent outline to reveal the scene above the body. It draws one low obstacle per ray. Glass and the strip under the chassis are opaque. At grazing angles the silhouette and the end of the car are approximations.
- Both builds use the same full-resolution silhouette for visibility. Multiboot uses one quarter of the paint samples on each axis. Walking and camera collision stay on the original axis-aligned footprints. Shots use a lower body and inset cabin for each car and one box for the transformer. [Map notes](../../docs/maps.md#partitions-beyond-the-shutter) identify the three slots.
- The cartridge doubles texel density on eligible floor rows in the lower 32 lines. Patches repeat every seven tiles across and four deep. Broken corners, puddles and drains vary within those patches. Turns and rows crossing an edge use the regular level. The native Avenue replay selected at least one close row on 824 of 838 sampled gameplay ticks, across all 16 districts.
- The cartridge shares four more peripheral ray pairs per side during ordinary play. Close cover and nearby mounts use the existing wider pairing setting. Multiboot uses that extra sharing only in the cover section. Its Avenue images match the original for all 697 frames outside 0599–0740.

## Verification

[Route measurements](timings.csv) cover 18 routes and 8,643 release intervals per build. Every interval lasted two refreshes (29.86 fps). The separate probes peaked at 530,880 cycles on cartridge and 524,032 on multiboot. The deployment tests used mGBA. No physical device was tested.

- `make test-parity` matched all 8,661 simulation tics. Both 96-path stress runs returned 20,884 two-refresh intervals. The 4,000-cycle holdouts and return vault passed.
- The link audit reports 36 bytes of peak IWRAM headroom on cartridge. Multiboot has 140 bytes of IWRAM and 288 bytes of EWRAM after reserves. Keep those budgets in view when adding fixtures.
- Generation, asset report and comparison, link audits, native tests, rendered profiles, SDL, viewer, play tests, shop mGBA and both release suites passed. The host and default GBA regressions matched the inspected captures. See the [test guide](../../docs/testing.md) for commands.
