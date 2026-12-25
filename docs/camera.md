# Following a world actor

[Follow](../game/play/Follow.hpp) keeps a damped anchor and velocity independent of the player's feet. Give each view its own state. Snap after binding or teleporting, then update once per gameplay tic after movement and combat. Doorway uses a right-shoulder follow camera during play and a free camera in inspection mode. The viewer and Stage Designer use explicit probe placement.

The two presets describe a trailing eye looking along +Z. Distances, offsets and lag limits use Q8. Angles use 65,536 units per turn. Positive shoulder offsets move the eye right. Pitch and FOV remain subject to the engine projection limits. The shop uses a five-unit moving boom on both sides of a corner. Its physical eye follows the signed Z axis on the current straight. The displayed heading includes the authored quarter turns.

| Default | Moving | Aiming |
| --- | ---: | ---: |
| Distance behind | 6 | 3.25 |
| Shoulder offset | 2.375 | 1.5625 |
| Eye above ground | 4.5 | 4.65625 |
| Pitch | −15° | −8° |
| Vertical FOV | 60° | 52° |

`Movement::zoomTicks` sets the blend duration. The default is eight tics. The horizontal gain and lag limits blend with the lens. The vertical anchor follows ground plus one quarter of the vault displacement. Small residual velocities settle exactly so stationary views can reuse geometry.

The boom searches behind the runner through incoming openings, or through the outgoing opening when facing back. A closed end wall stops it. It clamps the eye to the room and jambs, raises the eye and widens the lens as the boom shortens. A [segment test](collision.md) checks the full line to the subject at `targetHeight`. If blocked, the camera tries a centered view in the subject's sector and repeatedly halves its trailing distance. Clearance can override the configured minimum. If no position fits, `update` returns false and leaves the last world view intact.

`World::FollowView` preserves frame and stack transition counters. `World::SetView` resets diagnostic history. Camera placement never moves the actor. Last Copy separately constrains the rear stop, passage and approach to the nearest live guard in its [command adapter](../game/shop/Encounter.cpp).

## Stockroom end wall

The runner can move to within one body radius (0.5 units) of the shelves. At normal zoom the camera settles 8.25 units from the wall. [The encounter](../game/shop/Encounter.hpp) eases the follow target over four units of runner travel from 5.25 to 1.25 units of runner clearance. Tracking speed falls linearly with clearance. Walking backward reverses the curve. The spring follows this target and Handicam gait fades with the tracking speed. Aim and strafe remain available.

Use the eased focus for the horizon and lens limits. Use the real feet for collision, visibility and sprite projection. On B + Down at the shelves, the physical eye stays inside the room. The drawing eye can look through the back of the end wall to keep at least three units of viewing distance. This cutaway applies only near the end wall. Applying it during the return turn shifts the aimed runner sideways as the camera rotates.

## Turning into the gallery

The shop follows a north, east, north route. The route is drawn folded in Stage Designer. The BSP stores the forward coordinate on the active straight as Z. X is lateral position and Y is elevation. The Arcade, Gallery and Stockroom floors are all at Y −3. The runner changes rooms by crossing a gate on foot.

| Outbound turn | Turn area Z | Door Z | Return turn |
| --- | --- | --- | --- |
| Right toward the Gallery | 14.421875 outbound, 13.578125 returning | 19 | Left |
| Left toward the Stockroom | 36.796875 outbound, 35.953125 returning | 42 | Right |

Forward input at either pivot commits a ten-tic pan. Feet stay planted through the last tic even if you release Up or change direction. The next movement uses the new heading. A lateral offset becomes distance along the next aisle. Once facing the Gallery, you can [fire through the archway](collision.md#guard-visibility-and-combat). The guards start their countdown when you cross the exposure line or fire, whichever comes first.

B + Down reverses the local axes and snaps the trailing camera to the opposite side of the runner. The player stays at the same coordinates. A press during a quarter turn queues the reversal for the end. A second press cancels it.

[Corner.cpp](../game/shop/Corner.cpp) samples the [authored yaw](maps.md#camera-path) by elapsed tics. A constrained shoulder rotates about the actual runner. Both openings, the low displays and the guards have fixed positions in the folded level. The camera can swing above a low display. The body stops at its visible edge.

The same live projection continues through the arch and the shutter in either direction. Walls and counters use 120 × 80 samples. The floor and ceiling normally rotate at 240 × 160. During the nine intermediate frames of either turn, the plane samples cover 4 × 2 pixels, and the runner, guards and walls share a 2 × 2 grid. The HUD stays native. Upright billboards, aiming markers and the walls use the same focal length and horizon. The camera widens at short boom distances to keep the standing feet in frame. [Stage → Turn](stage-designer.md#turn-preview) runs the gameplay transition. Free Eye and the BSP viewer inspect the unfolded profile.

## Optional camera motion

[CameraMotion](../game/play/CameraMotion.hpp) mixes walk and sprint into a temporary Q8 displacement and binary pitch and FOV offsets. It uses the simulation tic for slow independent motion and the player's stride for footfall. The projection coefficients approximate pan and bank around an off-center subject. The horizon stays level across the screen.

Keep one zero-initialized mixer alongside each follow anchor. Advance it once per gameplay tic. Reset it on teleport, retry or bypass. Work on a fresh copy of the authored presets each time.

```cpp
auto view = baseView;
auto delta = mixer.advance(play::Motion(player.motion), tic, player.stride, play::rightShoulder);
delta.attenuate(zoomGainQ8, rearSpaceQ8);
delta.apply(view);
follow.update(world, player, movement, view);
```

- Choose the weights for the authored normal view. Use `rightShoulder` for the default +608 Q8 shoulder, `leftShoulder` for −608 or `centeredView` for zero. The caller sets the physical shoulder and distance separately. `MotionProjection` also accepts custom walk X, yaw and roll coefficients. See the [Sump mount comparison](../trials/sump07/rigs.md).
- Add effects that should fade with zoom before `attenuate`. Gain runs from 0 to 256. Free space behind the boom fades Z and FOV over the last 256 Q8 steps. Omit this argument for unrestricted movement. Add unscaled impulses after attenuation.
- `apply` changes both presets equally. It leaves the anchor, player, collision handling and base configuration alone. The caller owns event timers, map-specific limits and the decision to enable motion. The [Handicam adapter](../game/shop/Handheld.hpp) attenuates gait near the rear wall and while zooming, with separate impulses for vault landings, recoil, hits and reloading. The encounter limits sideways recovery as the eye clears each jamb.
