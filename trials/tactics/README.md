# Last Copy · Crossfire

Press **Start** to begin or reset. On GBA, hold B while starting to have the Gallery guards patrol until alerted. Hits drain health down to one. After clearing the shop, you can keep moving, reload or pause.

* **Beat the Lookout.** Move left about three units and stay low for the first shot. The cyan trail and BLOCKED message signal a hit on the rail. Aim and fire twice while he reloads. Vault with A when you release aim.
* **Break the pair.** The Mechanic takes the right side of the counter, ducks, then rises. The Chief holds farther back on the left. Shoot the Mechanic after he fires. Slide left, reload, then take the second shot window. Stay put too long with both still alive and the Chief can vault on the left while his partner falls back to cover him.
* **Run through.** Vault both counters and sprint into the Stockroom. Press B + Down to turn back. The Lookout holds the shutter and the others fan out. You can still kill all three here. A rear threat prompts B DOWN. A quick sidestep during the last twelve tics of a wind-up spoils the shooter's aim.

## Design sources

[DOOM's A_Look and A_Chase](https://github.com/id-Software/DOOM/blob/master/linuxdoom-1.10/p_enemy.c) separate alerting, reaction delay, movement decisions and post-attack recovery. [Valve's Combine soldier](https://github.com/ValveSoftware/source-sdk-2013/blob/master/src/game/server/hl2/npc_combine.cpp) coordinates squad attacks with strategy slots. The trial uses fixed clocks, separate roles and a shared 42-tic minimum between shots. This gives the player a 36-tic reload opportunity.

I used the local Steam installation path from [the KL2 reference reader](../kl2/reference.py). The L01 PC scene archive contains a .prp with named SubMarket enemy groups for early, rear and aggressive deployments, numbered run-to-cover tasks and a shooting task. These are authored labels. They do not reveal the runtime selection algorithm. The design here uses an original fixed three-person formation. No KL2 data is needed to run this trial.

## Reproduction

From the checkout root run

```sh
make -j3 -f trials/tactics/Makefile
build/tactics/replay
make -j3 CART=1 check-gba-link
make -j3 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
make play
```

The native replay checks cover and peeking, a safe 180-tic wait before the arch, the seven-shot full-health win at tic 356, a flanking vault with return fire, and a pursuit through both bends. It also checks pursuit at one HP, pausing after clearing the shop, weapon switching and restarting. Each frame checks actor life against health and bounds each guard's physical movement across chart changes. It writes seven raw 240 × 160 RGBA samples to `build/tactics/`. Open `build/shop/LastCopy.html` for the standalone game.

The JSON files give buttons and durations in tics for mGBA. With the shared trial recorder, substitute the desired route and build in this command.

```sh
python3 trials/fieldwork/capture.py trials/tactics/chase.json build/gba-cart/main.gba build/film
```

## Focused mGBA measurements

The cartridge published every measured interval in two refreshes in mGBA 0.10.5. The separate benchmark build supplied the preparation timer peaks for the same Handicam inputs.

| Route | Intervals | Peak OBJ row cycles | Peak objects | Peak preparation cycles |
| --- | ---: | ---: | ---: | ---: |
| clear.json | 386 | 1,158 | 59 | 499,328 |
| chase.json | 295 | 1,150 | 66 | 490,368 |
| flank.json | 411 | 1,158 | 56 | 483,456 |
| return.json | 1,677 | 1,142 | 56 | 523,904 |

The cartridge link audit passed with 166,468 EWRAM bytes and 224 IWRAM bytes free. The native Handicam renderer run passed 8,734 checked frames.

## Scope

The three guards reuse existing watch and reload art. Lowering behind cover offsets the billboard and hit samples together. A concealed guard loses its floating marker. Only the camera copy is clipped within two units of the eye. The live actor remains active until killed.

The routes use the two real door planes and vaultable rails. This is a shop-specific formation with no general navigation mesh or peer collision solver. On the return to the Arcade, one guard pursues while the others hold separate lanes near the Gallery rail. The next live guard pursues if the point man falls. Shots require the same chart, a stable view and clear combat traces. Evasion uses the existing blocked-shot cue. Other input combinations, especially overlapping close-up sprites, can have different frame costs.
