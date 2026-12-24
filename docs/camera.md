# Following a world actor

[Follow](../game/play/Follow.hpp) keeps a damped anchor and velocity independent of the player's feet. Give each view its own state. Snap after binding or teleporting, then update once per gameplay tic after movement and combat. Doorway uses the free camera. The viewer and Stage Designer use explicit probe placement.

The two presets describe a trailing eye looking along +Z. Distances, offsets and lag limits use Q8. Angles use 65,536 units per turn. Positive shoulder offsets move the eye right. Pitch and FOV remain subject to the engine projection limits. There is no yaw.

| Default | Moving | Aiming |
| --- | ---: | ---: |
| Distance behind | 6 | 3.25 |
| Shoulder offset | 2.375 | 1.5625 |
| Eye above ground | 4.5 | 4.65625 |
| Pitch | −15° | −8° |
| Vertical FOV | 60° | 52° |

`Movement::zoomTicks` sets the blend duration. The default is eight tics. The horizontal gain and lag limits blend with the lens. The vertical anchor follows ground plus one quarter of the vault displacement. Small residual velocities settle exactly so stationary views can reuse geometry.

The boom searches backward through incoming openings, preferring the closest vertical interval at a merge. It clamps the eye to the room and jambs, raises the eye and widens the lens as the boom shortens. A [segment test](collision.md) checks the full line to the subject at `targetHeight`. If blocked, the camera tries a centered view in the subject's sector and repeatedly halves its trailing distance. Clearance can override the configured minimum. If no position fits, `update` returns false and leaves the last world view intact.

`World::FollowView` preserves frame and stack transition counters. `World::SetView` resets diagnostic history. Camera placement never moves the actor. Sump separately constrains the rear stop, passage and approach to the nearest live guard in its [command adapter](../trials/sump07/player.cpp).
