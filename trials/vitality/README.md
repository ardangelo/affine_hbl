# Last Copy · Vitality

Start at the Arcade rail. Hold Aim until the Lookout hits you. The scarlet arc points to where the shot came from. Turn around immediately and watch the arc follow the same spot behind you. Turn back, aim again, and wait for the second hit. When the shop loses all its color, release Aim and tap A to enter cover. The third shot should strike the rail. Stay low until color returns.

| Action | GBA | SDL | Offline browser |
| --- | --- | --- | --- |
| Start or reset | Start | Enter | Start or Restart |
| Cover or get up | A | Z | Z |
| Aim or peek | Hold R | Hold S | Hold C |
| Face back | B + Down | X + Down | X + Down |
| Shoot | R + A | S + Z | C + Z |
| Pause | Select | Backspace | Enter |

## What to watch

- The first hit drains half the color. At one HP, the room and actors go monochrome. The HUD retains color. The arc lasts 40 tics, about 1.3 seconds, and remains visible with the HUD off.
- The latest unblocked hit sets a fixed point in the shop. The direction tracks the runner and camera as they move, including during an about-face. The marker does not track a patrol after it fires.
- Every hit restarts the recovery timer. A blocked shot leaves it running. Health returns after 128 damage-free tics (about 4.3 seconds), then again after 20 more tics if needed. Color comes back in steps as each point recovers. Pausing freezes the timer.
- With Aim held, the Lookout hits at tics 52, 160 and 268. The third hit at one HP knocks the runner down and renews the arc. Health stays at one. After the fall, crawl with the D-pad or tap A with Aim released to stand. While down or getting up, the recovery countdown stops at 20 tics remaining so health and color stay at minimum.

## Reference and interpretation

The [Xbox 360 manual, page 5](https://www.videogamemanual.com/xbox360/Kane%20%26%20Lynch%202-%20Dog%20Days.pdf#page=4) describes a direction cue and a separate lens effect on a hit. [Destructoid’s hands-on preview](https://www.destructoid.com/preview-kane-lynch-2-dog-days/) describes recovering health while out of danger. This trial interprets those mechanics with an original tapered arc, palette desaturation and the shop’s existing three HP. The timing, colors and shape are design choices for this encounter.

## Verification

The JSON routes use GBA buttons and durations in simulation tics. They run with the default patrol.

- [counter.json](counter.json) takes two hits, with two about-faces between them. Tap A at tic 166. Cover blocks the shot at 268. Health returns at 288 and 308. The Lookout vaults the rail, so turn around again, aim right and fire twice.
- [route.json](route.json) follows the same opening and fires ahead after the Lookout has passed. Both shots miss.
- [exposed.json](exposed.json) holds Aim through the third hit and ends with the runner on the ground.

In mGBA the cartridge release published every two refreshes across all 382 intervals of the counterattack, 348 of the missed shots and 280 of the knockdown. Peak object row costs were 1060, 1044 and 1044 cycles respectively.

Run `make check`, `make play`, `bun tools/play/replay.mjs` and `make CART=1 check-gba-link` from the repository root. Open `build/shop/LastCopy.html` locally for the browser version.
