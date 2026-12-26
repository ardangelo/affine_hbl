# Moving turns in Last Copy

The Arcade turns right into the Gallery and the Gallery turns left into the Stockroom. Both turns take ten simulation tics, about 335 ms. Hold Up to keep walking or sprinting through the bend. Release Up or press Down to brake. The camera completes the turn either way. B + Down queues a [12-tic about-face](camera.md#about-face) for the endpoint. A second press cancels it.

## From approach to exit

1. **Approach.** [Encounter.cpp](../game/shop/Encounter.cpp) checks the remaining distance against four steps at the current aim, walk or sprint pace. Forward intent commits the turn. The incoming lane and remaining distance determine where the runner will emerge.
2. **Bend.** Each tic closes part of the remaining approach and adds travel toward the new aisle. The runner reaches the pivot plane on step seven or sooner. Outgoing speed changes by at most 32 Q8 units per tic. The inside rail limits the return path. Actual distance advances the foot animation.
3. **View.** [Corner.cpp](../game/shop/Corner.cpp) turns the body ahead of the authored camera yaw. It measures the direction from the runner to the drawing eye to select the visible side. [Handicam](camera.md#handicam) adds a delayed shoulder and lens correction. Steady follows the same body and yaw.
4. **Exit.** Step ten moves the feet once, then [Folded.hpp](../game/shop/Folded.hpp) expresses that position in the next aisle’s coordinates. A lateral offset becomes distance down the aisle. The follow spring takes its new baseline here. Ordinary steering resumes on the next tic.

## What to try

Start the encounter and sprint between the two vaults. As soon as you land in the Gallery, move left for ten walking tics, about a third of a second. Continue straight. This puts you 2.5 units left of center on the approach that used to bog down. The shutter should be visible on the left, then straight ahead. Repeat from the other side and release Up during the pan. Walk into the Stockroom, turn around and hold Up to retrace the route.

To check cover, stop just beyond the first doorway with the camera still in the Arcade. Walk right. The jamb should hide the player progressively, then completely. Walking backward should stop at the wall. Return to the opening, vault the next rail and walk beside the long display. Its near edge should hide just the part of the player behind it.

Watch the floor grid behind the Gallery guards and through the shutter. The rows should recede toward the wall, even when you move sideways. The low L-shaped displays mark the limits of the Gallery landing. Their top and front edges stay visible across the vault. Some shimmer remains possible at high-contrast edges and across distance bands on the indexed display.

## Geometry and sampling

* The second turn mixed forward travel, a changing heading and lateral compression. The camera and the runner appeared to disagree about the path. The [new mapping](../game/shop/Folded.hpp) exchanges axes with a sign change at the endpoint. At equal pace, entering the left turn at X −2.5 puts the player 2.5 units farther along the exit aisle than a center approach. The coordinate change itself adds no displacement.
* The old plane step stopped growing at 40/256 world units per pixel. At a focal length of 135, every row beyond about 21.1 units sampled the same depth. That produced the flat strip in the Gallery and through the shutter. The [renderer](../game/render/ElbowRaster.hpp) keeps perspective through the visible spans and bounds the singularity behind the walls.
* As the floor recedes, a pixel can cover multiple source texels. The [generator](../tools/generate_demo_assets.py) builds three versions of the same pattern. At 23/256 units per pixel the renderer selects a filtered patch. At 32/256 it selects a half-size filtered patch with the same world period. Distant shelving uses a vertical three-texel filter. The indexed art near the camera keeps its original detail.
* A cheaper silhouette for the distant displays made their faces appear suddenly after the vault. The final version draws the textured faces throughout. When the eye is above a display, the far edge still bounds its visible top. The east-facing shortcut through the arch projects the west return once and carries its top across the affected rays.

The two [authored intervals](maps.md#camera-path) locate the pivots. Neither interval is an animation path for the body. Keep a clear aisle to each pivot, a legible end surface ahead and a visible opening to the side. Check both extreme lanes, the reverse approach and the first free step. Allow a clear shot on landing. The first exposure line starts enemy reaction if the player has held fire. [Stage Designer](stage-designer.md#check-the-whole-approach-and-exit) shows the folded geometry and flags violations before publishing.

## Verification

`make shop-mgba` recorded these peak preparation costs in CPU cycles on a center-lane round trip. Each sample includes the nine interior tics and the exit. The release ROM held two refreshes per published frame on this route.

| Crossing | Handicam | Steady |
| --- | ---: | ---: |
| Arcade → Gallery | 512,320 | 494,592 |
| Gallery → Stockroom | 414,848 | 397,120 |
| Stockroom → Gallery | 434,304 | 424,640 |
| Gallery → Arcade | 424,704 | 408,256 |

The [Stage Designer audit](stage-designer.md#check-the-whole-approach-and-exit) completed 34 round trips covering 18,654 gameplay tics with zero flags. See the [replay results](testing.md#last-copy-on-mgba-0105) and [link audit](gba.md#shop-columns) for the full build.
