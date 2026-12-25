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

Fire uses the endpoints of the shot. For each room, the trace compares linear heights at the ends of each overlapping edge and checks the ray against side walls and the actual aperture. Touching floor or ceiling blocks a shot. Gate X uses a left-inclusive, right-exclusive interval. Sump supplies a different body height for incoming fire and muzzle height for outgoing fire. Neither the reticle nor a cover flag decides whether a shot hits.

## Guard visibility and combat

The shop answers three different questions. The camera determines what the player sees. The muzzle determines what a round can reach. Encounter rules determine who can fight. The first two can legitimately differ with an offset camera. The last one can override a clear shot.

| Decision | Current implementation | Consequence |
| --- | --- | --- |
| Enemy pixels | [Opening](../game/render/ElbowRaster.hpp) finds the contiguous aperture containing the guard pivot. [cutGuard](../game/render/Sprites.cpp) clips to this rectangle using one top and bottom at the pivot. | A covered pivot can hide an exposed shoulder. A sloping counter can cross the sprite differently on the two sides. A magnified guard texel can extend beyond the rectangle. |
| Player pixels | [RunnerClip](../game/render/RunnerClip.hpp) uses the visible interval of every ray at the runner's depth, then restores the visible portions of split texels. | The runner can be partly or entirely hidden by a jamb or low display. |
| Player shots | [Encounter](../game/shop/Encounter.cpp) filters by engagement, forward range, lateral alignment, previous lock and muzzle clearance. The folded [targetVisible](../game/shop/Corner.cpp) checks the current leg and turn state. | A shot damages only the locked guard. Alignment and a clear muzzle can still spend a round without damage if the encounter has excluded the target. |
| Enemy shots | Each engaged guard counts down to a shot and checks a segment from the guard target point to the player's current body height. | A blocked shot can trigger a warning. A guard behind the camera can hit the player. The [HUD](../system/Hud.cpp) draws a stylized trail toward the center rather than projecting the traced impact. |

The [segment query](../game/level/SpatialQuery.cpp) checks compiled side bounds, tread heights, floors, ceilings and the aperture when crossing a sector boundary. It does not intersect the extra folded side displays or west return. Their visibility and movement checks live in the folded scene. Only the authored transverse rails supply automatic crouch and vault behavior. A nearby display between the eye and the runner need not lie between a guard and the runner. The current layout does not establish that a round passes through a solid display.

### Reproducing the threshold

Use Steady combat and the [native clear](../tests/renderer_tests.cpp) inputs through tic 141. Sprint forward for 21 tics to finish the first rotation, walk right for 12, aim for eight and fire once. Keep aiming while walking forward for 19 tics, then fire once more. Tics count completed simulation steps. The probe compared composed pixels with each guard switched off in turn, leaving the player and other guards in place.

| Tic | Player Z in Q8 | Mechanic pixels | Clear muzzle segment | Lock and damage |
| ---: | ---: | ---: | --- | --- |
| 183 | 4,308 | 481 | Yes | One round spent, no lock, two health remaining |
| 200 | 4,852 | 699 | Yes | No lock |
| 201 | 4,884 | 699 | Yes | Lock acquired |
| 203 | 4,916 | 699 | Yes | One round spent, one health remaining |

The authored exposure line is at 4,864. It protects the planted turn but also gates both sides after the turn. During the regular Steady clear, both guards were already visible with clear segments on tics 162–166. The first engagement was tic 167. Comparing the Lookout's composed pixels against scenery intervals evaluated at his depth also found 40 pixels beyond the rail limit on tic 60. The comparison used the shared scenery rays, so it diagnoses differences in sprite masking and does not independently validate the map.

On the regular route, stop at tic 176 and walk right for 46 tics. The runner disappears behind the near jamb. Both guards are in the same room as the runner and their shots still connect on tics 234 and 266. In a separate run, turn around at tic 177 and stand still. Both guards leave the screen and the same shots still connect. At the second rail the crouching player blocks the frontward shot on the approach. Vaulting it puts both guards on the player's side of the rail, where crouching alone no longer protects the player.

### Recommended changes

1. Give each billboard its own depth when intersecting scenery spans. Share the edge repair and row admission budget. Avoid assuming a guard always stands between a particular pair of counters.
2. Derive bounded walls, apertures and counter boxes from the same authored geometry for simulation, drawing and editor checks. Trace from the actual muzzle or guard to a small set of exposed body points. Keep the simulation independent of frame publication and camera shake.
3. Preserve protection during the planted pan. Once controls resume, allow a clear aligned shot through the doorway. Track enemy awareness and reaction delay separately from player eligibility. Use the selected hit point for the reticle and the first obstructing surface for impact feedback.
4. Replay approach and reverse lanes with an exposed shoulder, blocked muzzle, crouch, rise and vault. Check target selection, damage and projected impact independently, then remeasure both cameras on mGBA before adopting the extra per-guard work.
