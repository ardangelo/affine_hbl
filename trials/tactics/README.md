# Last Copy · Crossfire

Press **Start** to begin or reset. On GBA, hold B while starting to have the Gallery guards patrol until alerted. The third exposed hit knocks the runner down at one HP. After the six-tic fall, release aim and tap A to get up. After clearing the shop, you can keep moving, reload or pause.

* **Beat the Lookout.** Move left about three units, tap A to take cover at the rail and stay low for the first shot. The cyan trail and BLOCKED message signal a hit on the rail. Aim and fire twice while he reloads. Release aim and A, then press Up + A to vault.
* **Break the pair.** The Mechanic takes the right side of the counter, ducks, then rises. The Chief holds farther back on the left. Tap A at the Gallery counter to get low. Shoot the Mechanic after he fires. Slide left, reload, then take the second shot window. Stay put too long with both still alive and the Chief can vault on the left while his partner falls back to cover him.
* **Run through.** At each counter tap A, release it, then press Up + A. Sprint into the Stockroom. Press B + Down to turn back. The Lookout holds the shutter and the others fan out. You can still kill all three here. A rear threat prompts B DOWN. A quick sidestep during the last twelve tics of a wind-up spoils the shooter's aim.

## Design sources

[DOOM's A_Look and A_Chase](https://github.com/id-Software/DOOM/blob/master/linuxdoom-1.10/p_enemy.c) separate alerting, reaction delay, movement decisions and post-attack recovery. [Valve's Combine soldier](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/game/server/hl2/npc_combine.cpp) coordinates squad attacks with strategy slots. The trial uses fixed clocks, separate roles and a shared 42-tic minimum between shots. This gives the player a 36-tic reload opportunity.

I used the local Steam installation path from [the KL2 reference reader](../kl2/reference.py). The L01 PC scene archive contains a .prp with named SubMarket enemy groups for early, rear and aggressive deployments, numbered run-to-cover tasks and a shooting task. These are authored labels. They do not reveal the runtime selection algorithm. The design here uses an original fixed three-person formation. No KL2 data is needed to run this trial.

## Reproduction

From the checkout root, run the focused native replay.

```sh
make -j4 -f trials/tactics/Makefile
build/tactics/replay
```

The replay checks cover, peeking, a 180-tic wait before the arch, and movement after the last guard falls. It also checks pausing, changing weapons and restarting. Every frame checks the renderer diagnostics, guard health and movement across room boundaries. The seven 240 × 160 RGBA samples go to `build/tactics/`. For controls, see the [cover guide](../cover/README.md).

Each JSON file lists button combinations and durations in simulation tics. A dash releases all buttons.

| Route | What to check |
| --- | --- |
| `clear.json` | Take cover at both counters. All three guards fall in seven shots by tic 356 with full health. |
| `flank.json` | Wait behind the Gallery counter. The Chief vaults while the Mechanic holds back. Turn around to see the Chief behind you. |
| `chase.json` | Sprint past the guards without shooting. Turn around in the Stockroom to watch them spread out and continue moving after the runner falls. |
| `return.json` | Get up in the Stockroom, regain health on the return through both bends, then cross both counters again and take a second fall. |

To measure publication intervals and preparation cycles separately with the shared mGBA recorder, run the following from the checkout root. Omit `--measure` on the first recorder command to save screenshots.

```sh
make -j4 CART=1 check-gba-link
make -j4 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
for route in clear flank chase return; do
    python3 tools/capture_route.py "trials/tactics/$route.json" build/gba-cart/main.gba "build/tactics/$route" --measure
    python3 tools/capture_route.py "trials/tactics/$route.json" build/gba-bench-cart/main.gba "build/tactics/$route" --measure
done
```

## Scope

The three guards reuse existing watch and reload art. Lowering behind cover offsets the billboard and hit samples together. A concealed guard loses its floating marker. Only the camera copy is clipped within two units of the eye. The live actor remains active until killed.

The routes use the two real door planes and vaultable rails. This is a shop-specific formation with no general navigation mesh or peer collision solver. On the return to the Arcade, one guard pursues while the others hold separate lanes near the Gallery rail. The next live guard pursues if the point man falls. Shots require the same chart, a stable view and clear combat traces. Evasion uses the existing blocked-shot cue. Other input combinations, especially overlapping close-up sprites, can have different frame costs.
