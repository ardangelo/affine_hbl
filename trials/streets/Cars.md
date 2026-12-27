# Four-car cover trial

Build `5cfe3bd` on `scenery-materials` replaces the first street partition and the former utility box with sedans and reworks the two existing cars. All four face east. The [previous Street build](README.md#previous-street-build) is the control. Cars.gba is the 684,368-byte Spectrum cartridge with audio. Cars.mb.gba is the 233,792-byte silent multiboot release.

## Trying cover

Face a bumper or a long side within two units. Release R and tap A at **A COVER**. Wait for **MOVING** to finish. The runner slides to an open shoulder and crouches below the deck. Hold R to lean out and aim. With a loaded gun, release R and tap A again to blind fire. Press Down to leave.

The previous cover probe skipped sideways headings and required the runner to be near a corner. It could miss both the center of a long side and the entire rear bumper. The new probe accepts all 14 open faces. The two ends against walls are inaccessible. The shoulder, muzzle and guard sight tests rotate with the view.

## Comparing captures

The videos use silent mGBA captures of the release ROMs. Cover.mp4 pairs the two new builds. Street-vs-Cars.mp4 pairs each with its predecessor. Both play at quarter speed. Avenue.mp4 is the complete run at game speed. All use matched inputs and displayed frame numbers. Camera positions can diverge where geometry or cover behavior changed. The old cartridge took three refreshes on four Front intervals, so that comparison advances by displayed frames.

| Replay | Displayed frames | What to check |
| --- | --- | --- |
| [Row](row.json) | 0611 | Four.png labels the four cars by bay. Both guards have markers. The far guard is almost entirely obscured by the last car. |
| [East](east.json) | 0678, 0693, 0699 | Face the rear of the third car. Compare the split window, the prompt and the crouch in East.png. |
| [Park](park.json) | 0649–0665 | Slide around the rear of the first car, crouch and lean. |
| [Front](front.json) | 0652–0667 | Enter at the front of the second car with a guard beyond the headlight. |
| [Row](row.json) | 0665–0698 | Enter from the doors and move to the open shoulder. |
| [Lean](../wayfinding/lean.json) | 0627–0710 | Aim at the guard and blind fire from behind the car. |
| [Avenue](../wayfinding/avenue.json) | 0651–0714 | Pass the fourth car. All 697 frames outside 0599–0740 match Street in each profile. |

## Rendering limits

The side and end meet at the same world corner. Each column uses one continuous painted silhouette for the car and the actor clip. The window and underbody are opaque. The nearer car wins where two cars overlap on one ray. Both profiles use 60 rays in the parking section, each covering four screen pixels. The [cartridge paint](../../docs/assets.md) carries more detail, but the outline still steps at close range.

The cabin is part of the two pictures. At shallow angles the renderer lowers the grazing outline toward the deck to suppress a second windshield. Diagonal views can still show a crease. The [shot tests](../../docs/maps.md#partitions-beyond-the-shutter) approximate the shape with a raised cabin and a low body. A separate windshield pass exceeded the two-refresh budget in a close turn.

## Measurements

[Route timings](cars.csv) cover 22 routes per build. All 11,521 release intervals per profile took two refreshes in mGBA (29.86 fps). The separate preparation probes peaked at 534,080 cycles on cartridge and 530,112 on multiboot. The parity check matched all 11,543 simulation tics. The link audit left 36 bytes of peak IWRAM on cartridge. Multiboot retained 128 bytes of IWRAM and 1,292 bytes of EWRAM after reserves. Physical hardware was not tested.

The [native tests](../../tests/renderer_tests.cpp) check occupied columns at four distinct depths, clipping just in front of and behind each car, and shots above the hood and through the cabin height. The [input tests](../../tests/stockroom_geometry.inc) approach every accessible face, press A, check the crouch, aim and disengage. The [testing guide](../../docs/testing.md) lists the build and regression commands.

Both 96-path stress runs recorded 20,884 two-refresh intervals. The 4,000-cycle holdouts and return vaults passed. The native, profile, browser replay, SDL build, viewer, link and asset checks passed. The multiboot test process was interrupted after the 22 release replays. Its stress, shop and runner checks completed on resumption with the same binaries.
