# Manual quarter-turn trial

This separate trial starts at `97bee70`. Start the game and hold **B + Left** or **B + Right** for a quarter-turn. Release B between commands. **B + Down** still turns 180° and tapping B alone reloads. In the browser use **X** for B, **Z** for A, **C** for R and **Shift** for L.

Press A for cover at the vent, release, then Up + A to vault. Sprint straight for about half a second after landing. At the opening on your right, turn right to face east, then go forward through the arch. Vault the second vent. Sprint for about 0.8 seconds and turn left to face north toward the service landing. The compass shows the new bearing. If you pass a door, back up or strafe to line up with it.

## Behavior and limits

Quarter-turns plant the feet for eight simulation tics. They finish facing the new direction. About-faces retain their twelve-tic camera swing and planted stance. The four D-pad directions, laser, hit indicator and stereo panning follow the view. Steering or stopping at a former trigger leaves the heading alone. The simulation changes local coordinates on the flat approach to a doorway, preserving physical position and compass direction. Guards keep their route, alert and damage state.

Turning releases cover. Face along the aisle to use the existing rail, jamb and kiosk actions. Turns wait for vaults, reloads and recoil and are disabled while down, getting up or transferring cover. The aisle guidance arrows are hidden while facing across the aisle. Tight camera positions use a drawing cutaway, including up to 2.5 units of extra visible space at the end shutter when facing along it. Collision and bullet contacts still use the authored planes. The existing turn-only mosaic ends with the swing. No art, map, frame publication or hardware budget changes are required.

The supplied routes exercise the new controls. Mainline recordings and tests that expect automatic corners still describe the mainline build. They have not been converted here. The stage editor's authored curve preview does not control the manual camera.

## Checks

From this checkout run the following commands.

```sh
python3 trials/manual/check.py
make play
node trials/manual/check.mjs
make main.gba check-gba-link
make BENCHMARK=1 build/gba-bench-cart/main.gba
python3 tools/capture_route.py trials/manual/shot.json build/gba-cart/main.gba build/review/shot
python3 tools/capture_route.py trials/manual/shot.json build/gba-bench-cart/main.gba build/review/shot --measure
```

Each JSON step is a held button combination and a count in simulation tics. Substitute the other filenames to replay them. The native checks use the actual Session input path. The browser checks extract the embedded Wasm and run both cameras. For visual inspection open `build/shop/LastCopy.html`.

| Route | Observation | Release intervals, all two refreshes | Peak cycles in timing build |
|---|---|---:|---:|
| spin | Hold one chord, turn back, then overrun the old bend | 122 | 481,088 |
| walls | Turn at both sides of the roof | 129 | 509,568 |
| doors | Turn right, then left and enter the landing | 143 | 501,504 |
| return | Reverse course through both doors and vault both vents again | 297 | 503,360 |
| street | Turn, aim and cross the service landing | 275 | 506,688 |
| shot | Hit the guard facing west and take return fire | 131 | 457,024 |
| exit | Run along the end wall in both directions | 712 | 501,504 |
| passage | Reach the EXIT shutter and return through the DVD doorway | 814 | 501,504 |

The longer `turnwalk.json` adds sixty quarter-turns with aim to the passage. The host and browser checks cover all 2,255 tics. On the shot route, compare release capture 0056 for the hit, 0078 for the guard's response, 0091 for two remaining rounds after the right turn, and 0096 for the reload after B alone. The release link audit reports 172 bytes of IWRAM and 90,960 bytes of EWRAM free. The audio IWRAM increment uses the entire 1,152-byte reserve.
