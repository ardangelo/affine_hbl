# Last Copy · Cover

Press **Start** to begin or reset. The runner starts standing beside a counter. Tap A once to take cover. Release A before choosing another action.

| GBA | Browser | Action |
| --- | --- | --- |
| A near a rail or jamb | Z | Enter cover. A held direction alone never vaults a rail. |
| Left or Right | Arrow keys | Slide along cover. At a doorway the runner stops at the edge. |
| Left + A or Right + A | Left + Z or Right + Z | Cross to the opposite jamb of a doorway at most four units wide. Press toward the opening. |
| A while tucked | Z | Fire one blind shot above the rail or around the corner. |
| Hold R, then A | C + Z | Rise or lean and aim. Hold fire for repeated shots. Release aim to tuck back. |
| Up + A while attached | Up + Z | Vault a clear counter from either side. |
| Down | Down | Leave cover. |
| Release B | X | Reload. |
| D-pad while down | Arrow keys | Crawl in eight directions. |
| R + A while down | C + Z | Shoot from the ground if the muzzle clears the obstacle. |
| Tap A while down | Z | Get up. A nearby rail or jamb becomes the recovery position. |

The runner keeps the last lateral facing while tucked at a rail. Aimed and blind shots use the same obstruction checks. Blind shots alternate wide and centered rounds. Moving across a doorway exposes the runner.

A third exposed hit knocks the runner down. Further hits still give feedback at one HP. After the six-tic fall, release aim and tap A to start an eight-tic recovery. The [Vitality rules](../vitality/README.md) govern recovery. The encounter continues after the last guard falls.

## Geometry and references

Both doorways are four world units wide. Each jamb anchor sits one unit outside the opening, with the runner's center half a unit in front of the wall. Crossing the six-unit distance between anchors takes twelve tics at a half-unit per tic. Crawling covers 24/256 units per tic along one axis or 17/256 on each axis diagonally.

A [contemporary hands-on report](https://store.steampowered.com/news/posts/?enddate=1277042399&feed=kotaku) describes button-based contextual posture and a chance to shoot or get up in cover after a knockdown. [Just Push Start](https://www.justpushstart.com/blog/2010/09/12/kane-lynch-2-dog-days-second-opinion/) also describes crawling toward cover and shooting from the floor. A [walkthrough](https://game.lhg100.com/Article/tvgame/allvideogametwo/201512/22846.html) describes blind fire around a corner. Last Copy keeps its original follow camera, encounter and three-round magazines. The button combinations, timing, alternating blind accuracy and health tuning are local design choices.

## Replay

Run from the repository root with the GBA and browser toolchains installed.

```sh
make -j4 CART=1 check-gba-link
make -j4 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
make play
node trials/cover/replay.mjs
for route in route recovery; do
    python3 tools/capture_route.py "trials/cover/$route.json" build/gba-cart/main.gba "build/cover/$route"
    python3 tools/capture_route.py "trials/cover/$route.json" build/gba-bench-cart/main.gba "build/cover/$route" --measure
done
```

Each JSON file gives buttons and durations in tics. Frame zero is Start. The embedded Wasm replay checks controls, selected poses, health, shot count and rendering diagnostics.

* In `route.json`, look for left-facing blind fire and aim on tics 8 and 64, then the right-facing versions on tics 122 and 140. The vault starts on tic 160. The runner slides to the left jamb and stops before crossing on tic 268. The return starts on tic 290.
* In `recovery.json`, the third hit lands on tic 268. Tics 275–338 exercise eight crawl directions. The rail blocks the attempted ground shot. The runner gets up in cover on tic 363 and has recovered to three HP by tic 458.

The original Cover cartridge replay in mGBA 0.10.5 published every interval in two refreshes. Preparation cycles come from the separate benchmark cartridge.

| Route | Intervals | Peak OBJ row cycles | Peak objects | Peak preparation cycles |
| --- | ---: | ---: | ---: | ---: |
| Rail and jambs | 313 | 1,028 | 54 | 451,840 |
| Knockdown and recovery | 458 | 1,092 | 53 | 439,168 |
| Gallery turnaround | 135 | 1,126 | 53 | 518,464 |
