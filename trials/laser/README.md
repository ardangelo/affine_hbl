# Last Copy · Laser

Hold **R** to plant your feet and raise the equipped gun. The beam comes up from low ready, passes just above its resting point, then sways. Steer the dot with the D-pad and press **A** to fire. Hold A for repeat fire. Releasing R lowers the gun and restores movement. The laser remains visible when the informational HUD is off.

| Action | GBA | SDL | Offline browser |
| --- | --- | --- | --- |
| Start or reset | Start | Enter | Start or Restart |
| Aim | Hold R | Hold S | Hold C |
| Steer while aiming | D-pad | Arrows | Arrows or WASD |
| Fire | A | Z | Z |
| Reload | Tap B | Tap X | Tap X |
| Equip | Select, Left or Right, Select | Backspace, Left or Right, Backspace | Enter, Left or Right, Enter |

Stand at the starting rail, hold R, then steer left until the dot catches the Lookout. A fires along that line. Release R to walk. Enter cover with A and move left before aiming to shoot from the other shoulder. Watch the barrel rise into the shot and follow the small movement of the dot at rest.

The runner stays planted. The camera pans slightly and widens toward the extremes of the stick. Its horizontal bearing stays fixed. Down while aiming lowers the gun. Release R before pressing Down to leave cover.

## Reference and design

[Capcom’s original PS2 manual, Shooting](https://static.capcom.com/manuals/re4/RE4_PS2_DMNL_EN.pdf#page=7) describes holding the ready button and steering the laser with the stick or directional buttons. A [GameCube hands-on report](https://www.nintendoworldreport.com/hands-on-preview/3199/resident-evil-4-gamecube) describes the change from movement to aiming. A [contemporary GameCube review](https://gamefaqs.gamespot.com/gamecube/296304-resident-evil-4-preview-disc/reviews/84299) describes stationary manual aiming, slight instability and the absence of a target lock. Those sources informed the control scheme. The timing, sight movement and assist here are Last Copy tuning.

* The raise takes 12 simulation tics at 30 Hz. The trigger opens on tic 4. The three existing guns keep their firing intervals, ammunition and recoil poses.
* Steering slows from 48 to 16 horizontal slope units and from 26 to 8 vertical units per tic while the beam touches a live guard. A value of 1,024 corresponds to a 45° slope. Raising with the pad centered can align the initial horizontal slope within about nine degrees. Once raised, the sight stays under manual control.
* Each tic, the ray starts inside the player radius at the weapon shoulder. The [shared trace](../../game/shop/Folded.cpp) finds the closest intersection with the floor, ceiling, counters, walls or live guard volumes. Scenery wins ties. Three boxes approximate the head, torso and lower body. The bright spot shows the actual gameplay contact, which can differ slightly from the edge of the painted silhouette. Firing into scenery expends ammunition.
* The [display](../../system/Hud.cpp) anchors the visible line to the actual weapon pose and its affine transform. The line fades through four red shades. Scenery masks individual samples, and nearer actors hide the line wherever their sprites are opaque. A visible hit gets a small spot that changes with distance and target type. Raising aim above the parapet removes the spot while the line keeps its projected reach. The same sampler draws the beam in SDL and Wasm. The shoulder pose leans with aim where the scenery mask permits. The ordinary renderer keeps the same wall sampling at all aim angles. The [sight revision](../sight/README.md) uses the projected eye and grip to orient the whole weapon and barrel.

## Replays

From the project root run `make play-test` and `python3 trials/laser/verify.py`. The first compares the cartridge gameplay core compiled for native and browser. The second checks the beam from the projected socket to contact with each weapon, camera and HUD setting.

In [route](route.json) the first shot hits the Lookout. [Sweep](sweep.json) holds aim through horizontal and vertical limits. [Sky](sky.json) raises the beam over the left parapet and lowers it back onto the wall. [Gallery](gallery.json) crosses the first jamb and sweeps between two live guards. The [Cover route](../cover/route.json) uses both shoulders and the [recovery route](../cover/recovery.json) tests firing from the floor.

The original integrated laser cartridge measured these mGBA results. Every interval took two refreshes (29.86 Hz). A separate timing build measured preparation cycles.

| Route | Intervals | Peak OBJ row | Peak preparation |
| --- | ---: | ---: | ---: |
| Short | 118 | 1,028 | 472,832 |
| Sweep | 275 | 1,060 | 487,360 |
| Gallery | 395 | 1,166 | 522,752 |
