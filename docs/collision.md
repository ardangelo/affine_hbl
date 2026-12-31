# Grounded movement and obstruction

[SpatialQuery](../game/level/SpatialQuery.hpp) uses the build's compiled YZ boundaries, primary X layers and openings. The constexpr index groups nonvertical edges by sector. Vertical risers appear as discontinuities between adjacent spans. All distances use raw Q8 units. Pass the sector as well as the coordinates, since different fork arms share a Z range.

## Query contracts

| Query | Result |
| --- | --- |
| `bounds(id)` | Lateral walls and Z extent of a valid sector. |
| `sample(id, first, last)` | Highest floor and lowest ceiling over a closed point or an interval within one sector. Invalid ranges have floor above ceiling. |
| `fits(feet, body)` | Standing clearance at the supplied height. A body may be airborne. |
| `step(feet, body, dx, dz)` | Grounded substep of at most one radius per axis. Replaces the point, support height and sector together on success. |
| `clearSegment(a, b)` | Unobstructed line between two world points, in either direction. Both endpoints include their sectors. |

For a point on a riser, both adjacent heights count. For a footprint, only spans with positive overlap count, so a foot can touch the front of a raised tread. A sloped edge reaches its most restrictive height at an endpoint of its overlap with the footprint. Floors round up and ceilings round down at Q8 precision. Place the feet at the highest support under the entire square footprint, including on ramps.

A body overlapping an opening must fit the jambs, lintel and terrain in both rooms. The center changes to the destination at the gate plane while moving forward and returns below it while moving backward. Reverse traversal finds incoming connections by destination and height. The renderer probes separately along its view axis.

The [controller](../game/play/Movement.cpp) tries X then Z in increments of at most 32 raw units, reduced for smaller bodies. Step and drop limits apply to each change in support. Rising must clear the old ceiling and descending must clear the new one at the old height. A blocked component can still slide along the other axis. The controller walks a height profile without gravity, arbitrary jumps or actor-to-actor collisions.

## Cover and damage

[Authored tread properties](maps.md#cover-and-vaults) give each side independent crouch and vault permissions. Proximity sets the cover opportunity. Crouch changes over time and aiming raises the character. Standing collision height remains in force throughout.

A vault requires a fresh action press while free to move. It keeps X fixed, rises in place, crosses above the tread and descends in place over 20 tics. Validation checks equal landing support, maximum lift, arena limits and a conservative bound on the entire swept footprint. The lowest ceiling along the path must clear the apex, even if it occurs near an endpoint. A vault stays inside one sector. An accepted trajectory runs to completion.

The [profile segment query](../game/level/SpatialQuery.cpp) tests the height at each end of an overlapping profile edge, the side walls and each crossed aperture. Gate X uses a left-inclusive, right-exclusive interval. The folded shop also needs the walls and displays beside the corridor.

## Guard visibility and combat

The [folded layout](../game/shop/Folded.hpp) puts the Arcade, Gallery and Stockroom in one physical coordinate system. The two doorways, their lintels, both vault rails, the west return and the two recessed displays use the same dimensions for the game and [Stage Designer](../tools/stage_designer/Traversal.hpp). Press A to take cover at a marked rail, jamb, [produce counter](../trials/produce/README.md) or [parked car](../trials/streets/Cars.md). Release A and press Up + A at a vaultable rail. Painted scenery and the vendor add no collision geometry.

* **Visibility.** The [raster](../game/render/ElbowRaster.hpp) records wall stops, lintels and counter intersections for each of 120 columns. Some peripheral pairs share a ray. In the parking section and near the produce counter all pairs share rays. Each pair uses the same low cover depth and top row for paint and actor clipping. [Guard clipping](../game/render/Sprites.cpp) evaluates those rays at each guard’s own depth. An exposed shoulder can remain visible when the pivot is hidden. The runner and guards share the row and tile limits for restoring partially covered texels. Looking down onto a low wall still shows the tread even when the near face has passed below the screen.
* **Fire.** The [shot trace](../game/shop/Folded.cpp) clips a finite segment against closed wall panels and counter boxes, including contact at an edge. The produce counter stops shots at or below the metal lip. For a car the trace checks the low body and the inset cabin. The floor and ceiling also block shots. [Combat](../game/shop/Encounter.cpp) tries the chest, head and both shoulders in order. The player fires from the raised or lowered muzzle. A guard fires at the point chosen twelve tics before release. The runner can move or duck after that decision. If all samples are blocked, the first obstruction on the chest ray supplies the impact. A blocked lock attempt holds fire. Firing with no aligned target still spends a round.
* **Timing.** The runner plants both feet during a manual quarter-turn. Player fire is suppressed through the turn, which has seven intermediate frames. After the turn, a living guard on the current leg can be targeted immediately if forward, aligned and reachable. Crossing the Gallery exposure line or firing on that leg alerts the guards. Their existing reaction timers start counting down. Backing up does not reset awareness. A new run does.
* **Feedback.** The final camera projects the selected aim point and the saved endpoints of incoming shots. Camera shake and sprite masking have no effect on damage. A shoulder camera can see past a jamb that blocks the muzzle. A guard behind the camera can still hit the runner, and a rail behind both actors provides no protection.

### How guards use cover

Each Marquee post has a [shelter near a counter](../game/shop/Tactics.cpp). A guard who withdraws reaches that point before ducking, then rises to peek. Aggressors can flank while another guard aims or fires. They choose a route from the last observed position. A guard covering the withdrawal holds the firing lane.

When the countdown reaches twelve tics, the guard checks the exposed chest, head and shoulders. Crouching and leaning move these samples. The guard selects a target, applies [spread](../game/shop/Accuracy.hpp) once and holds the resulting bearing through release. The shot checks the committed point against the current body and intervening cover. A close miss or wound can [interrupt the attack](../game/shop/Pressure.hpp).

Compare the [near miss](../trials/enemies/suppress.json) with the [wound](../trials/enemies/wound.json). Both recordings interrupt the first guard at publication 226. Pressure lasts 14 tics after the miss and 22 after the wound. The cartridge upload check verifies the withdrawal, peek and return to aiming.

### Reproducing the threshold

Follow the `early` route in the [combat replay](../tools/shop_replay.lua). After the vault, wait through tic 137, walk forward through 141 and sprint through 155. Turn right with B + Right, sprint one more tic, strafe right through 171 and take cover on 172. Wait through 176, then hold R.

| Completed tic | Expected result |
| ---: | --- |
| 164 | Three player health, Mechanic timer still at 68 |
| 184 | Lock before exposure, timer still at 68 |
| 185 | R + A takes the Mechanic from two health to one and starts the timer at 67 |
| 203 | After holding aim through 196 and steering right through 202, the second shot defeats the Mechanic with all three player health points intact |

The [renderer tests](../tests/renderer_tests.cpp) compare isolated guard pixels to unobstructed artwork and scenery, test contact points in both directions and check the overhead tread. The four body samples approximate exposure. A visible sliver of clothing alone need not be a valid target.
