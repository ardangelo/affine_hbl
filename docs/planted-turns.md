# Planted turns in Last Copy

Both corners now use the same ten-tic stop and turn on the way out and back. The runner keeps the lane you chose all the way to the pivot. The camera swings around those planted feet for about 335 ms. Release Up during the pan to stay there, or hold Up to step straight along the next aisle on the following tic. B + Down still reverses in place on demand. During a pan it queues the reversal for the endpoint.

## What to try

Start Free Run and sprint over the first two rails. As soon as you land in the Gallery, move left for ten walking tics, about a third of a second. Continue straight. This puts you 2.5 units left of center on the approach that used to bog down. The shutter should be visible on the left, then straight ahead. Repeat from the other side and stop during the pan. Walk into the Stockroom, turn around and hold Up to retrace the route.

To check cover, stop just beyond the first doorway with the camera still in the Arcade. Walk right. The jamb should hide the player progressively, then completely. Walking backward should stop at the wall. Return to the opening, vault the next rail and walk beside the long display. Its near edge should hide just the part of the player behind it.

Watch the floor grid behind the Gallery guards and through the shutter. The rows should recede toward the wall, even when you move sideways. The low L-shaped displays mark the limits of the Gallery landing. Their top and front edges stay visible across the vault. Some shimmer remains possible at high-contrast edges and across distance bands on the indexed display.

## Why the old view broke

* The second turn mixed forward travel, a changing heading and lateral compression. The camera and the runner appeared to disagree about the path. The [new mapping](../game/shop/Folded.hpp) exchanges axes with a sign change at the endpoint. Starting the left turn at X −2.5 now puts the player 2.5 units farther along the exit aisle than a center approach. The position in the folded room is unchanged.
* The old plane step stopped growing at 40/256 world units per pixel. At a focal length of 135, every row beyond about 21.1 units sampled the same depth. That produced the flat strip in the Gallery and through the shutter. The [renderer](../game/render/ElbowRaster.hpp) keeps perspective through the visible spans and bounds the singularity behind the walls.
* As the floor recedes, a pixel can cover multiple source texels. The [generator](../tools/generate_demo_assets.py) builds three versions of the same pattern. At 23/256 units per pixel the renderer selects a filtered patch. At 32/256 it selects a half-size filtered patch with the same world period. Distant shelving uses a vertical three-texel filter. The indexed art near the camera keeps its original detail.
* A cheaper silhouette for the distant displays made their faces appear suddenly after the vault. The final version draws the textured faces throughout. When the eye is above a display, the far edge still bounds its visible top. The east-facing shortcut through the arch projects the west return once and carries its top across the affected rays.

The two [authored intervals](maps.md#camera-path) locate the pivots. Neither interval is an animation path for the body. Keep a clear aisle to each pivot, a legible end surface ahead and a visible opening to the side. Check both extreme lanes, the reverse approach and the first free step. Allow a clear shot on landing. The first exposure line starts enemy reaction if the player has held fire. [Stage Designer](stage-designer.md#check-the-whole-approach-and-exit) shows the folded geometry and flags violations before publishing.

## Verification

The production ROM held two refreshes per game frame on mGBA 0.10.5, or 29.86 FPS. The separate timer ROM measured the following peak cycles on a center-lane round trip. Each measurement includes all nine interior frames and the exit.

| Crossing | Handicam | Steady |
| --- | ---: | ---: |
| Arcade → Gallery | 469,952 | 464,256 |
| Gallery → Stockroom | 400,128 | 388,160 |
| Stockroom → Gallery | 399,872 | 394,176 |
| Gallery → Arcade | 386,880 | 381,184 |

The [gameplay replay](testing.md#last-copy-on-mgba-0105) measured 3,697 intervals in each camera mode. Across all routes the highest preparation cost was 544,192 of 561,792 cycles. The separate 96-path stress run recorded 20,884 two-refresh intervals. These are emulator measurements. No physical GBA timing was measured.

The [parity replay](../trials/turn-tiled/parity.py) matched all 1,106 frames at RGB555 precision after accounting for [mGBA screenshot rounding](testing.md#last-copy-on-mgba-0105) and checked the actor and scenery sample grid on 72 interior frames. Both 356-tic browser combat runs matched native output. The Blender checker completed 34 round trips covering 19,850 gameplay tics with zero flags. These tests sample specific routes and cannot establish coverage of every possible input sequence.

The filtered wall levels cost 9,792 bytes of EWRAM including their offsets. The [link audit](gba.md#shop-columns) leaves 38,568 bytes of EWRAM and 2,324 bytes under the project's IWRAM ceiling. The first shop frame appears at refresh 19.
