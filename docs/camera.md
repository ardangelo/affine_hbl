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

## Turning into the gallery

The shop follows a north, east, north route. The route is drawn folded in Stage Designer. The BSP stores distance along it as Z. X is lateral position and Y is elevation. The Arcade, Gallery and Stockroom floors are all at Y −3. The runner changes rooms by crossing a gate on foot.

| Outbound turn | Turn area Z | Door Z | Return turn |
| --- | --- | --- | --- |
| Right toward the Gallery | 11–15 | 18 | Left |
| Left toward the Stockroom | 35–39 | 42 | Right |

Forward input at the near end commits a single 16-tic pan. Holding forward moves the runner four units through the bend. Sprint resumes on the following tic. Aiming halves the stride. The pan finishes even if the player stops or backs up. A reverse crossing requires facing back and moving forward. Each bend ends at least three units before exposure. The Gallery guards only start their countdown when the runner reaches the archway.

B + Down reverses the local axes and snaps the trailing camera to the opposite side of the runner. The player stays at the same coordinates. A press during a quarter turn queues the reversal for the end. A second press cancels it.

[Corner.cpp](../game/shop/Corner.cpp) samples the [authored yaw and camera offsets](maps.md#camera-path) by elapsed tics. The first bend maps the runner’s actual distance onto the KL2 track. The shoulder and boom rotate with the eye. A side opening in the Arcade leads east. The two jambs, lintel, Gallery counter and live guards are in the same coordinate system throughout the approach and turn.

The local scenery uses a 90 × 60 projection and full-resolution sprites. The ordinary renderer takes over on the way through the doorway, so detail changes there. The shutter still uses a 120 × 80 projection from two cached views and can shift at the join. [Stage → Turn](stage-designer.md#turn-preview) runs the gameplay transition. Free Eye and the BSP viewer inspect the unfolded profile.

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
