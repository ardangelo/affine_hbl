# Kitchen alley stairs

Walk past the green arrow on the third Stock partition and turn right at the foot of the stairs. Line up with the opening, face east and hold **Up**. At the landing press **B + Down** to turn around, then walk back down. You can also back down without turning. The landing door stays closed. The aisle on the left remains the route through the level.

Both releases use the same six-unit incline and one-and-a-half-unit landing. The runner rises three units continuously beneath eight painted tread bands. Enter through the foot. The long edge stops sideways movement, but a shot can pass above the slope. The landing door and back wall stop shots. The camera can look out across the open side.

Cartridge uses the amber handrail, return wall and landing door. Multiboot reuses the market shutter and arrow on the same recessed planes. Both pair nearby wall rays and floor samples. Looking straight along the incline, all columns share one projected set of tread rows.

The camera stays at least 3/16 of a world unit inside the landing door and the wall beside the rail. Looking downhill, the view shifts toward the open side to leave 2¼ units beside the rail. This extra clearance eases in during the turn and tapers off over the last 2¼ units of camera travel past the foot. If there are fewer than three units behind the runner, only the foreground sprite uses the three-unit framing distance. Wall visibility and the aiming point use the constrained viewpoint.

## Replays

Start each replay from the title. Captures are numbered from zero under `build/preview/<profile>/stairs/`.

```sh
make preview PROFILE=cartridge ROUTE=stairs/climb
make preview PROFILE=multiboot ROUTE=stairs/climb
```

* [Climb](climb.json) walks up, turns on the landing and walks down. Check entry at 0275, ascent at 0288, the landing at 0311 and descent at 0344.
* [Turn](turn.json) shows the side at 0232, the corner at 0256 and the view uphill at 0277.
* [Close](close.json) passes the cheek at 0238, brings a guard into view at 0263 and aims up the flight at 0278.
* [Sprint](sprint.json) runs up, then backs down without turning around.
* [Look](look.json) aims mid-climb, looks across the open side and turns back downhill.
* [Landing](landing.json) turns at the door, aims downhill and rotates under fire. The wall on the right should stay solid through frames 0323–0346.
* [Combat](combat.json) repeatedly turns and aims. Frame 0773 has two guards, the runner and the stairs in view.

Check the monitored gameplay fields on each tic after both release builds.

```sh
python3 tools/verify_status.py main.gba build/gba-silent-longplay/main.gba stairs/turn stairs/close stairs/climb stairs/combat stairs/look stairs/sprint stairs/landing
```

The native market tests in `tests/renderer_tests.exe market` also check the support height, end stop, side clearances, shots, sight lines, cutaways and projected wall samples.
