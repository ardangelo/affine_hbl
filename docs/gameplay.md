# Gameplay and time

## One tic

`Game::Simulate` drains input events, then consumes one `TicCommand` for each due tic. Two elapsed refreshes pay for a tic. The clock starts with one refresh of rounding credit so the initial view shows the spawn. A pair of three-refresh publications advances the next simulations by two tics and one tic. Long frames preserve elapsed game time.

Held directions repeat during catch-up. Start and Select are edge-triggered and consumed once. The shoulder chord changes a presentation setting and cancels vertical motion. Shadows start enabled and survive a world reset. Start respawns the player and all map things and ends that tic.

A deterministic movement test needs only the world and the commands.

```cpp
World world;
TicCommand walk{};
walk.forward = 1;
for (int i = 0; i < 8; ++i) world.Tick(walk);
```

From Doorway's level spawn this moves two units along +Z. `World::SetView` places a probe directly and resets its diagnostic history without advancing simulation.

## Coordinates

| Quantity | Representation |
| --- | --- |
| X right, Y up, Z forward | Signed fixed point with eight fractional bits. Raw 256 is one world unit. |
| Facing and vertical FOV | Binary angles with 65,536 units per turn. FOV cycles through 30°, 60°, 90°. |
| Pitch | Signed binary angle, positive up, limited to ±30°. |
| Camera basis | Direction components with 18 fractional bits. |

[Player.cpp](../game/play/Player.cpp) samples pitch and forward displacement twice per tic to preserve rounding. Each half-step turns by 91 angle units and moves by 32 raw units when requested. Strafe and vertical movement each use 64 raw units per tic. Forward movement follows pitch. The camera is a free inspection camera and can leave the map.

A one-raw-unit probe in the direction of motion gives shared edges to the sector ahead. The renderer separately probes along the view direction so a gate on the eye plane can hand off to the next room.

## Map objects

```text
MapThing → ThingType → spawn state → SpriteState → SpriteFrame → SpritePatch
    └───→ Mobj holds the live pose, velocity, sector, facing and state timer
```

[SpawnMapThings](../game/play/Mobj.cpp) creates objects in map order in a 32-slot array. `SpawnMobj` validates the requested slot's placement and type. `SetMobjState` assigns a frame timer. An invalid state or frame deactivates the slot. `RemoveMobj` clears its active flag.

Each tic visits active slots in order. Enemies reflect lateral velocity and facing at the current sector's X limits. An optional `patrol_half_width` narrows the lane around X zero. Doorway uses four units for its moving enemies. Props skip patrol.

Both kinds apply velocity, update sector membership and count down the current state. A YZ step outside all sectors or a crossing beyond the destination lane cancels lateral and vertical motion, reverses Z and turns the object around. A zero timer holds indefinitely. A positive timer enters `next_state` when it expires.

This is the current movement model. Collision, combat and AI can extend the play code without changing the renderer. For content-only changes see [maps and assets](maps.md).
