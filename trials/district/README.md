# District cartridge trial

The DVD shop now leads through a marked doorway to the middle hall, Submarket stalls, market center and fish hall. Walk between the two blue jambs behind the rental rack, following the chevron. The opening is four world units wide. Walk toward the EXIT sign between the fish counters to finish the delivery. You can still explore the route in either direction.

## Replays

Both recordings begin at the title screen. Each row pairs held GBA buttons with a count of gameplay tics. One tic spans two refreshes.

* [Passage](passage.json) takes both rooftop vaults, runs to the DVD shop, crosses the threshold, reaches the exit, and backs through the same door to the DVD shop. The first crossing falls on tic 358 and the end wall on tic 575, counting Start as tic zero.
* [Counter](counter.json) follows the same outward path to Middle Hall. The player fires twice at the produce guard, takes cover on the counter and leans out. Two B + Down turns take the player back into DVD and then into the market again. The produce guard stays down and the pistol still has one round.

The native test checks movement, guard positions, reserve state, collisions, delivery, camera clearance and object budgets. Run these commands from the repository root with the usual [test prerequisites](../../docs/testing.md).

```sh
make generate
make -C tests renderer_tests.exe
mkdir -p build/shop
tests/renderer_tests.exe market
make main.gba check-gba-link
python3 tools/capture_route.py trials/district/passage.json main.gba build/review/passage
python3 tools/capture_route.py trials/district/counter.json main.gba build/review/counter
```

## How the doorway works

The second section reuses the Stockroom YZ profile and its signed Q8 coordinates. The compiler validates a separate list of seven XZ solids in the same Doorway source. The crossing changes the local origin under a short dip in exposure. Both sides have a centered opening, and the player keeps the same lateral position, facing, equipment, health and ammunition. A one-unit landing prevents an unintended repeat crossing.

A single active bank selects the solid panels for movement, cover, camera clearance, traces and wall projection. The new near and filtered elevations are read directly from the cartridge. The second floor and roof use a shifted portion of the existing affine tilemap. Three actor slots are shared across the door. Each inactive guard retains its state until the player returns.
