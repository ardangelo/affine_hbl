# Arcade to Gallery review

**Keep the live tiled renderer and the ten-tic planted turn for evaluation.** The first corner takes about 335 ms. The runner stays at the same physical point through the last tic. Holding Up then takes the first step in the new direction. Releasing Up during the pan leaves the runner standing there. B + Down still reverses on a straight and queues during a turn.

## What to try

Start Free Run, using Up to vault. Shift in the browser or L on GBA sprints. X + Down in the browser is B + Down on GBA.

| Test | What to watch |
| --- | --- |
| Back up to the rear stop and strafe across the room | The rear shelves keep one material. The body stays upright as guards enter and leave view. |
| Approach in the center or four units left | The open floor on the right, lit jamb and Gallery counter stay in the same places as the camera turns. Lane choice changes the distance left to the arch. |
| Approach near the right wall and release Up after the pan starts | The camera eases back onto the shoulder. The runner remains planted. Tap Up to verify that the new forward direction is east. |
| Walk into the low counter at the far left | Forward motion stops. Strafe right to clear the visible edge. There is no automatic sidestep. |
| Reverse after crossing, walk toward the arch and hold Up | The camera pans left toward the Arcade. Try stopping midway and requesting an about-face. |

The first turn still has a brief input lock. Movement and firing resume after the endpoint. The heading changes automatically only with forward intent. In combat, the Gallery guards wait until the runner reaches the gate. The west counter leaves room for the camera above it. The extra space beyond the far jamb gives the returning boom clearance.

## What changed

The end walls use fixed, world-aligned texture coordinates. The player, guards and HUD markers use the same vertical projection as the scenery. The follow camera adjusts framing at the rear stop and for the cropped aiming pose. The renderer always reserves two actor boxes per row for the runner and one for each guard. No change in the guard count can switch the runner's shear.

A 132-tic rear-stop and strafe trace recorded zero shear. The projected ground contact stayed between rows 150 and 151. The upright sprite pivot was within half a pixel of that contact before display sampling.

There is no lateral scaling on approach to the first corner. The Arcade maps to physical coordinates directly. On the Gallery straight the physical point is `(Z − 13.578125, 14.421875 − X)`. The endpoint converts between these coordinate systems without moving the point. The raw route Z can therefore change at the join. The Blender inset and movement checker use the physical point.

In three sprint traces the center, left and right approaches held their respective X coordinates of 0, −5 and +4.75 throughout the pan. Near the right wall the projected runner moves across the screen as the shoulder clears the wall. The largest single change during that pan was under eight pixels, down from a 71-pixel jump found during development.

## Renderer selection

Three independently implemented trials used the [same snapshot](../trials/turn-base.py). Each measurement includes the exit frame. The costs here precede the later counter and visibility optimizations.

| Trial | Measured result in mGBA | Decision |
| --- | --- | --- |
| [Live tiled](../trials/turn-tiled/README.md) | Handicam free sprint peak 509,696 cycles. All 70 software comparisons matched, including 36 interior frames with paired pixels. | Selected. Existing pages, live rays and native HUD. |
| [Precomputed rays](../trials/turn-rays/README.md) | Across 60 frames, 439,385 cycles on average versus 438,845 for its dynamic control. Added 8,872 bytes of EWRAM. | No measured saving. Fixed lens and yaw reduce flexibility. |
| [Temporary Mode 4](../trials/turn-bitmap/README.md) | Uniform 120 × 80 world. All 40 sampled turn and exit intervals met budget. The next two frames after the outbound Handicam sprint exit took three refreshes. | Better plane detail during the pan, with a visible pacing risk immediately afterward. Only 24 bytes of IWRAM headroom. |

During the nine intermediate frames the selected renderer uses 2 × 2 wall and actor pixels and 4 × 2 floor and ceiling pixels. The emulator produced identical captures with horizontal affine mosaic set to two and with it disabled. Four-wide groups kept plane edges aligned to the even grid. Entry and exit use ordinary straight sampling. The HUD remains native. Physical GBA behavior remains unverified.

## Integrated verification

The [timing report](testing.md#last-copy-on-mgba-0105) gives the full breakdown. On the integrated build the ten-tic combat turn peaked at 464,320 cycles with Handicam and 460,288 with Steady. The most expensive gameplay frame used 528,576 of 561,792 cycles. Release replay measured 2,227 intervals per mode at two refreshes each, about 29.86 FPS. The separate 96-path inspection stress test held two refreshes for all 20,884 intervals. Both combat runs finished with full health and seven shots.

[Stage Designer](stage-designer.md#check-the-whole-approach-and-exit) checked 24 round trips spanning 12,530 tics. All finished with zero flags. Fault injection in a temporary checkout confirmed that missing counter coverage, the wrong terminal texture, unintended movement and sprite shear each produced flags and blocked Apply. The checker allows one sample of edge quantization. It tests specific paths and cannot judge how the pan feels.

The native replay checked 4,587 frames. Each release point on both sides of the first corner preserved the physical position through the endpoint and resumed along the correct axis. Both 356-tic Wasm combat replays matched their native frames. The [parity test](../trials/turn-tiled/parity.py) also matched the integrated ROM on both passes in both camera modes at RGB555 precision.

## Review boundary

The Stockroom still has the earlier moving turn and its lateral compression. Removing automatic steering means a wide approach can require manual alignment with the narrow shutter. The second corner and encounter layout are deferred. Evaluate the duration of the first pause, the shoulder movement from the rightmost lane and the clarity of the opening from the left before extending the design.
