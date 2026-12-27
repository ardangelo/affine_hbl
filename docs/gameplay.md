# Gameplay and time

## One tic

`Game::Simulate` drains input events, then passes held buttons and new presses to [the encounter](../game/shop/Encounter.cpp) for each due tic. Two elapsed refreshes pay for a tic. The clock starts with one refresh of rounding credit so the initial view shows the spawn. A pair of three-refresh publications advances the next simulations by two tics and one tic. Long frames preserve elapsed game time.

Held directions repeat during catch-up. Start and Select are edge-triggered and consumed once. In inspection mode the shoulder chord toggles shadows and cancels vertical motion. Shadows start enabled and survive a world reset. Start respawns the player and all map things and ends that tic.

## Last Copy

`shop::Session` owns title, pause, gameplay and inspection modes. The title advances the palette clock. Pause freezes it and the active turn. Longplay omits inspection. Start resets the encounter. All guards can react to the runner. Incoming hits cost one health point down to the development minimum of one. Clearing the last guard leaves movement and aiming active. Follow the [two corners](camera.md#turning-into-the-gallery), descend to the DVD shop and continue through the market to the courtyard.

B + Left or Right requests an [eight-tic quarter-turn](turns.md). B alone reloads on release. B + Down requests a [12-tic about-face](camera.md#about-face). A turn, vault, reload or recoil finishes first. Release B and repeat the chord to cancel a queued request. During the orbit the same chord queues a return.

The runner stays planted during a turn. Movement, aim, fire and reload resume on the next tic. Guards and combat timers keep running. Select pauses the orbit and Start clears both the orbit and any queued return.

On a straight, the body follows actual movement after collision. Holding Down turns the runner toward the camera without reversing the view. Sideways and diagonal movement work at either speed. Letting go freezes the current angle, even partway through a reversal. The next step turns along the shorter arc, by up to 22.5° per walk tic or 45° per sprint tic. An exact half-turn continues the last turn direction. Aim and its zoom blend, cover, vault, recoil, reload, turns and explicit about-faces take over from free facing. Lowering the weapon at rest leaves the runner facing down the aisle. As the camera settles, it can reveal a different side of the same stationary pose.

## Equipment

Start resets the runner to a pistol. In pause, each Left or Right press selects one of four loadouts. A change refreshes the pose without advancing the simulation. [Status](../game/shop/Encounter.hpp) keeps the equipped magazine in the existing replay field and saves its remaining rounds when switching. Each gun starts with three rounds. Unarmed suppresses aiming, lock, firing, ammunition and reload while preserving the vault and B + Down reversal.

| Weapon | Tics between shots while holding Aim and Fire | GBA effect |
| --- | ---: | --- |
| Pistol | 10 | Shot |
| Rifle | 6 | Rifle |
| Shotgun | 18 | Scatter |

For an aimed shot, hold R until the muzzle rises and press A. Blind fire from cover uses the extended arm and alternates wide and centered shots. Both require ammunition and an unobstructed trace. Reload and cooldown timers must both be clear. Only an accepted shot triggers the flash and four-tic recoil. The three guns use the same muzzle trace and damage. Release B to reload. The 36-tic action divides into reach, lift and seat, with 12 tics per pose. The magazine refills on completion. Pausing freezes the action. Equipping another weapon cancels the reload and retains the cooldown.

The two high bits of the 1,024-unit stride select four leg poses per pace. Walking advances 64 units per tic and sprinting advances 112. The weapon-specific upper body stays fixed within each carry view. Aiming, firing, reload, cover and vault use dedicated poses.

## Combat

Start with three rounds behind the rail. Holding aim raises the muzzle. Tap A at the vent to enter cover. Release A and then press Up+A to vault. A alone in cover blind fires, and Left or Right with A crosses a short doorway gap. Down leaves cover. Incoming shots test the runner’s current height. A shot against a guard checks alignment and [exposed body points](collision.md#guard-visibility-and-combat). After the turn you can shoot through the doorway before reaching the exposure line. Firing early alerts the guards. The Lookout and Mechanic take two hits each and the Chief takes three. Reloading takes 36 tics. Defeating all guards leaves the shop open for exploration.

For [parked cars](../trials/streets/Cars.md), face an accessible side or bumper within two units. Release R and tap A when **A COVER** appears. The runner moves to a free shoulder and crouches. Hold R to lean out and aim, or tap A again after settling to blind fire. Down detaches. The hood and trunk stop low shots. A standing runner can still be hit above them.

Three active guard slots serve **eleven persistent opponents**. [Tactics.cpp](../game/shop/Tactics.cpp) swaps two upper guards with the café and shop defenders behind partitions. Each crossing into the market or street swaps all three slots with the group on the other side of the doorway. Stored guards retain their actor, health, fire timer, tactics and last impact. Defeated guards stay dead. `Won` means the current group is clear. `Status::defeated()` counts casualties in all eleven records.

A hit at one HP can knock the runner down. Crawl with the D-pad, release aim and tap A to rise. Incoming fire can interrupt recovery. The vendor ducks when nearby combat breaks out and has no guard slot.

[Itinerary.hpp](../game/shop/Itinerary.hpp) tracks landmarks and lane hints. Within the last four units of the market or street, approach the center of the exit within three lateral units. MARKET END sets `delivered` and COURT END sets `arrived`. Both are independent of kills. Combat and exploration continue. Start resets progress.

`Status::advance` calls the player overload of `World::Tick`, resolves combat, updates the follow camera and chooses poses. `Status::project` derives HUD positions after rendering. The browser uses the same status and software sampler. The SDL and GBA HUD shares a 64-entry reserve and up to 128 cycles per row. The local doorway view reserves 104 cycles per row. On rows 16–131 the HUD can lend up to 40 cycles to sprite edge repair. See the [controls](../README.md#controls).

## Free inspection

Hold Select and press Start on cartridge, or hold Backspace and press Enter on SDL. L/R move vertically, A/B pitch, Select cycles FOV and L+R toggles shadows. Start returns to play. A deterministic inspection test needs only the world and the commands.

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

Each tic visits active slots in order. Enemies reflect lateral velocity and facing at the current sector's X limits. An optional `patrol_half_width` narrows the lane around X zero. Alerted guards pursue the runner, cover different lanes, and reserve separate firing windows. Props skip patrol.

Both kinds apply velocity, update sector membership and count down the current state. A YZ step outside all sectors or a crossing beyond the destination lane cancels lateral and vertical motion, reverses Z and turns the object around. A zero timer holds indefinitely. A positive timer enters `next_state` when it expires.

## Grounded player

Use the [shop encounter](../game/shop/Encounter.cpp) as a working example. The client owns a zero-initialized `play::Player`, `play::Follow`, and immutable movement, view and character settings.

1. Reset the world, then resolve a named map thing with `play::findNamed(level::runtime.mapThings,"Runner")`. Call `player.bind(world, slot, movement)`. Check its return value. A missing, inactive, floating or obstructed spawn fails. Binding initializes stance without ticking other actors. Rebind after a reset.
2. Map held controls to `play::PlayerCommand`. Supply signed unit axes, sprint, aim, action and a busy flag to inhibit vaults. Set an optional forward limit and position predicate for encounter restrictions.
3. Call `world.Tick(player, movement, command)` once per due tic. This overload skips ordinary velocity and state timers for the controlled slot. Other active actors advance once. Aim overrides sprint. Diagonal intent uses 181/256 speed per axis. Backpedaling reverses the gait. Holding action through aim release cannot start a vault.
4. Resolve combat using [world-space traces](collision.md). Update the [follow camera](camera.md) with `follow.update(world, player, movement, view, snap)`. Use `snap=true` for the initial view.
5. Set the target and overlay reservations in `world.spritePlan`. Call `play::animate` with the bound character, reload flag and recoil timer. The selected pose and optional crop affect only presentation. Render, then project HUD markers using the final drawing eye.

The two Tick overloads are alternative drivers for the same world. The free-camera call remains the default. Use one driver per tic.
