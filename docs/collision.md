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
