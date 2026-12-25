# Following a world actor

[Follow](../game/play/Follow.hpp) keeps a damped anchor and velocity independent of the player's feet. Give each view its own state. Snap after binding or teleporting, then update once per gameplay tic after movement and combat. Doorway uses a right-shoulder follow camera during play and a free camera in inspection mode. The viewer and Stage Designer use explicit probe placement.

The two presets describe a trailing eye looking along +Z. Distances, offsets and lag limits use Q8. Angles use 65,536 units per turn. Positive shoulder offsets move the eye right. Pitch and FOV remain subject to the engine projection limits. The physical eye remains aligned with +Z. The shop adds yaw in the rendered view on each authored bend.

| Default | Moving | Aiming |
| --- | ---: | ---: |
| Distance behind | 6 | 3.25 |
| Shoulder offset | 2.375 | 1.5625 |
| Eye above ground | 4.5 | 4.65625 |
| Pitch | −15° | −8° |
| Vertical FOV | 60° | 52° |

`Movement::zoomTicks` sets the blend duration. The default is eight tics. The horizontal gain and lag limits blend with the lens. The vertical anchor follows ground plus one quarter of the vault displacement. Small residual velocities settle exactly so stationary views can reuse geometry.

The boom searches backward through incoming openings. It follows the selected arm at a shop merge and otherwise prefers the closest vertical interval. It clamps the eye to the room and jambs, raises the eye and widens the lens as the boom shortens. A [segment test](collision.md) checks the full line to the subject at `targetHeight`. If blocked, the camera tries a centered view in the subject's sector and repeatedly halves its trailing distance. Clearance can override the configured minimum. If no position fits, `update` returns false and leaves the last world view intact.

`World::FollowView` preserves frame and stack transition counters. `World::SetView` resets diagnostic history. Camera placement never moves the actor. Last Copy separately constrains the rear stop, passage and approach to the nearest live guard in its [command adapter](../game/shop/Encounter.cpp).

## Turning into the gallery

[Corner.cpp](../game/shop/Corner.cpp) evaluates the [map curves](maps.md#camera-path) after the normal follow update. The runner’s Z selects a right turn from 16.25 to 19.75 and a left turn from 19.75 to 23.25. A straight sprint covers this distance in 16 tics, a walk in 28 and aimed movement in 56. Stopping holds progress. Backing up retraces both bends. Neither depends on rendering frequency.

The damped eye’s X blends a wide swing on the left with a tighter path on the right. Aiming changes the shoulder, pitch and lens over the usual eight tics. Handicam still moves the eye and responds to hits and recoil. Height, lateral displacement, pitch and FOV are clamped for the room image. The runner draws at native resolution with the live follow camera. Physical collision, cover, projectiles and movement continue along the unfolded level.

Adjacent turns share an image and meet with zero local slope. The view eases each limit toward the intersection of all ranges meeting at the endpoint over one world unit on either side. This preserves input, stride, follow velocity and Handicam impulses across the join. At the shared point the next bend owns the view, even when backing up.

On a [forked profile](stage-designer.md#preview-a-fork), the runner's room and the selected walk disambiguate turns at the same Z. Free Run picks the upper opening for positive X and the lower one otherwise. The choice locks at the first branching turn or the start of the approach, whichever comes first. The runner follows a six-unit ramp to the raised aperture in Free Run. The passage still checks body clearance. Combat uses grounded movement. Blender sets the route directly so Runner X can sample either rail independently. Reversing through a merge keeps the last arm until the runner returns to the approach.

The shop locks the aisle at Z 29.5, just beyond the second counter. Stay within 1.5 units of center to fit through either door. The Stockroom turns left then right. The Mezzanine turns right then left. Both start at Z 33.5, cross the split at 36, change turns at 39 and enter Returns at 42. The shared exit image sits at 43. Ordinary follow resumes at 48.5. On the descent the boom can shorten to keep the lintel clear of the runner.

Each turn projects two cached room images using KL2’s common depth approximation. Detail drops to 120 × 80 in the scenery during the turn and nearby surfaces can shift when live rendering resumes. Inspection and the editor’s Free Eye show the underlying profile. [Stage → Turn](stage-designer.md#turn-preview) previews the rendered crossing. The shop uses seven cached views and two stationary gallery guards.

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
- `apply` changes both presets equally. It leaves the anchor, player, collision handling and base configuration alone. The caller owns event timers, map-specific limits and the decision to enable motion. The [Handicam adapter](../game/shop/Handheld.hpp) attenuates gait near the rear wall and while zooming, with separate impulses for vault landings, recoil, hits and reloading. The encounter shortens the boom during the crossing and limits sideways recovery as the eye clears the jamb.
