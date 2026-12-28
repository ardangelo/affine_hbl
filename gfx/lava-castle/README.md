# Last Copy artwork

The directory name is the engine’s product art path. `shop.png` and `neon.png` contain the original indexed shop and lamp poses from the KL2 study. `actors.png` supplies the two henchmen and the small inspection poses of Lynch. Gameplay uses the local sheets and the indexed panels below.

Run `python3 gfx/lava-castle/pack.py` after editing the shop or sign, then `make generate` at the repository root. The packer also cuts the two Gallery doors and the aisle gates into `branches.png` using the station palette. Check in `station.png` and `branches.png` together with the sources and generated map artifacts.

In free inspection the visible sign occupies 32 × 14 pixels in each source pose. Its placement on the lintel uses 36 × 15 texels, nine world units wide. The gate spans ten vertical units across 64 texels. The animation changes the lettering for 5, 7 and 12 tics in sequence. The generator maps marker 15 inside the flipped gate rectangle to a reserved background color. See `lighting.cycle` in [surfaces.json](../../maps/surfaces.json). The sign costs no OBJ entries and leaves the actor poses and HUD intact.

## Source layout

The [surface manifest](../../maps/surfaces.json) gives each crop in source pixel order. The generator flips the gate and floor vertically and the right wall horizontally. Keep index zero transparent and put foreground accents inside the reserved sign rectangle.

## Gameplay walls

The [wall compiler](../../tools/shop_walls.py) combines the [shopfront](../../tools/shopfront.py), [market](../../tools/market_art.py) and [street](../../tools/street_art.py) artwork. [Side elevations](market/sides.png) use a 512×192 indexed sheet with 24 opaque 64×64 cells. Keep their order in [side_art.py](../../tools/side_art.py) and use indices 1–15. The compiler prepares near and filtered versions before sharing repeated columns.

The Streetlife prop sheet and crop manifest live in `gfx/lava-castle/props/`. Keep index zero transparent. Edit placements in `maps/dressing.json`. The [prop compiler](../../tools/street_props.py) places fixed scenery before filtering and emits both vendor poses into `streetlife.gen.hpp`. Painted props leave collision unchanged. Longplay reuses some storefronts and omits the painted van.

Run `make generate`, inspect the [asset comparison](../../docs/assets.md), then check both [GBA builds](../../docs/testing.md). Use ordinary indexed source art for both. The renderer selects [Spectrum or Exposure](../../docs/lighting.md#wall-and-actor-palettes) when it draws the walls.

## Gameplay Runner

[armory.png](armory.png) and [armory.json](armory.json) supply carry and action poses. Keep [cover.png](cover.png) and the [directional aim assets](#directional-aim) in sync. The 512×1,280 indexed sheet contains 157 cells of 64×64 pixels. Index zero stays transparent. Keep the actor palette, the 17 original patch bindings and the inspection cover at tile 400. Run `make generate` after editing. Commit inputs and regenerated assets together.

[sprint.png](sprint.png) has 16 columns per view in [ANGLES order](../../tools/runner_poses.py). Each kit has four full-body phases. The wrists can cross the belt, so the pose bank selects both halves on each step. Walking reuses the carry torso. Both targets use all nine sprint and eight crawl views. Reflecting whole poses here would switch the weapon hand.

[motion.png](motion.png) has one row per kit and four columns each for vaulting, stepping left and stepping right. All kits share the legs of each phase. Each lateral cycle also shares a hold. The [bake](../../tools/runner/motion.py) checks silhouettes before sharing either half. The vault plants the left palm and keeps the weapon in the right hand. The vault and blind-fire exporters measure arm lengths against the rest pose and reject locked elbows.

Run `make runner-stride` after a base cover or aim bake. It renders sprint and crouch, then calls `make runner-motion` for the vault, side steps, cover actions and crawl. The full `make runner-bake` includes both passes. Set `PHOTOCRAFT` to the PhotoCraft CLI path if needed. Save manual edits separately because these recipes recreate the Blender scenes and PhotoCraft documents in `build/runner`. To index edited PhotoCraft documents, run `python3 tools/runner/stride.py --edited` and then `python3 tools/runner/motion.py --edited`. Finish with `make generate longplay-assets`.

Armature packs both players and support sprites losslessly on cartridge. Longplay packs Lynch alone, reduces shading and shares the rifle aiming body across all firearms. The [multiboot profile](../../assets/profiles/multiboot.json) selects this body with `runner_aim_kit`. Its eye and grip travel together. The HUD draws each weapon separately. Check shoulder switches, cover, backward vaults and the pistol grip with [the action replays](../../docs/testing.md#compare-the-two-targets).

### Build and edit the rig

Use Blender 5.2 and Python with Pillow. Place the original packed A-poses in `build/kl2/` as `L01-Lynch.blend`, `L01-Roof-01.blend` and `L01-Electro-04.blend`. The source files and editable scene stay local. The [skin binding](../../tools/runner/skin.py) reads their mesh IDs, verifies the triangle counts and fits each character to the same joints. It weights the original textured meshes, curls the fingers around the grip and widens heads and shoulders for the final pixel sizes.

Put the individual weapon files alongside the A-poses. The [weapon importer](../../tools/runner/weapons.py) appends just the numbered prop collection from each file, checks the mesh and keeps the source UVs and packed textures. It converts the side profiles to the rig’s +Y axis and thickens thin surfaces for the 32 and 64 pixel sprites.

| File | Character | Sight frame | Reload frames |
| --- | --- | ---: | --- |
| `KL2-M9.blend` | Lynch, pistol | 41 | 43, 47, 48 |
| `KL2-AK-74.blend` | Lynch, rifle | 65 | 67, 71, 72 |
| `KL2-Hawk.blend` | Lynch, shotgun | 89 | 91, 95, 96 |
| `KL2-AK-74.blend` | Roof-01 | 97 | 98 |
| `KL2-MPi-69.blend` | Electro-04 | 99 | 100 |

From the repository root run

```sh
make runner-rig
```

Open `build/runner/runner.blend`, select **Runner controls** and enter Pose Mode. Timeline markers identify the poses. Lynch’s four equipment blocks start at frames 1, 25, 49 and 73. Visibility keys switch characters automatically. The engine controls timing independently of Blender interpolation.

- Move **Pelvis**, **Chest**, **Knee.L/R**, **Foot.L/R** and **Elbow.L/R**. Stretch constraints drive the weighted limbs.
- Move **Grip** to position the weapon and primary glove. Local +Y points downrange. Each prop has support, muzzle, sight, port and magazine markers. The AK and MPi also have stock markers. The left glove follows the support socket, changes to **Plant** on vault contact and uses **Support** for unarmed and reload poses.
- Scrub to the sight frame and check from the side and above. The exporter checks the right eye against the sight axis and the AK stock against the shoulder. Use **Neck** and **Head** for cheek placement. Keep the M9 two-handed and the stockless Hawk clear of the shoulder.
- Move **Spare** with **Support** through reach, lift and seating. The AK, Hawk and MPi use magazine geometry separated from their own meshes. The M9 grip includes the base plate, so its handheld spare is a separate prop.
- Key controls at the desired marker. Preserve the names used by [the exporter](../../tools/runner/rig.py). Flash and loading parts have visibility keys.
- Save edits under another name. Both `make runner-rig` and a default `make runner-bake` rebuild the procedural master. To bake a saved edit instead, run

```sh
make runner-bake RUNNER_SCENE=build/runner/edit.blend
```

For a reproducible change to the poses, update [rig.py](../../tools/runner/rig.py) or [runner_poses.py](../../tools/runner_poses.py) and run `make runner-bake`. It renders both framings, writes both indexed sheets and the pose manifest, and runs `make generate`. Review `build/runner/contact.png`, run `python3 tools/renderer_budget.py`, then verify with `make check play-test` and `make main.gba check-gba-link shop-mgba`. Compare the faces, hands, weapon tips and planted feet in `build/shop/Armory.html` and the gate, jamb and display captures in each camera directory. Run `python3 tools/regression.py --gba --stress` after changing the silhouette. A single pixel at the rail or a pitched screen edge can change the cost of clipping. Normal game builds require no Blender installation.

### Directional aim

[aim.png](aim.png) contains 273 indexed 64×64 poses, 16 per row. [aim.json](aim.json) records each cell as `[kit, view, fire, angle, grip_x, grip_y, eye_x, eye_y]`. Each shoulder, standing, rail, lean and ground view has nine sight angles from 0° to 88° in 11° steps, then nine matching recoil frames. The angle runs upward from screen right before mirroring. A separate 33° rail rise bridges the transition from cover.

The [exporter](../../tools/runner/aim.py) poses the sighting eye, cheek, shoulders and both arms in 3D. The [rig](../../tools/runner/rig.py) places the right eye at `(.055, .187, .194)` in Head bone coordinates. The skinned eyelashes span 1.737–1.751 m in the rest pose, behind the sunglass lens. Their center is 0.194 m above the 1.55 m head pivot. Applying the evaluated Head matrix keeps this eye position attached as the head turns. The close camera centers the projected eye on texel (32, 26).

The sight runs from the eye through the top of the gripping hand. As the projected angle rises, the arm reaches farther downrange, shortening the projected eye-to-grip distance. The [bake](../../tools/runner/bake.py) chooses a nearby hand pixel to minimize the angular error from quantization. It preserves the measured eye. The generated `eyes` and `sockets` arrays pack X in the low byte and Y in the high byte. One OBJ transform carries both anchors and the character when changing shoulders.

[Barrels.hpp](../../game/render/Barrels.hpp) stores the pistol, rifle and shotgun profiles from the grip to the muzzle. Each column packs seven 4-bit palette indices with the top at bits 0–3. The center row in bits 12–15 follows the same line as the laser. Keep index zero transparent and each center pixel opaque.

To rebuild the aim sheet and restore its crouched rise with the original packed assets in `build/kl2/`, run

```sh
OCIO="$PWD/build/kl2/L01/native.ocio" blender -b --factory-startup -t 8 --python-exit-code 1 -P tools/runner/aim.py
python3 tools/runner/bake.py --aim
OCIO="$PWD/build/kl2/L01/native.ocio" make runner-stride longplay-assets
python3 -m unittest tools.test_assets.AssetTests.test_runner_atlas
```

### Guards and inspection

The front guard camera is offset 14° to keep the muzzle visible beside the face. The close player camera uses a higher 34° view to separate the barrel from the rail. These are bake angles. The game keeps its existing view selectors.

The first two rows of [actors.png](actors.png) hold Roof-01 (Lookout and Chief) and Electro-04 (Mechanic). Each row has five watch views and three reload views. The rear angles reuse the watch art where the hands are hidden. [actors.json](../../maps/actors.json) mirrors the opposite angles. Each pose fits a 32×32 patch, with its soles ending at the shared pivot (16, 30). The bake filters the 45° and profile renders at 34×34 for weapon clearance and the other views at 38×34 for a stronger silhouette, then trims the transparent borders.

The next 17 logical patches describe Lynch’s poses. Spectrum omits the unused boot images after the inspection cover pose. Keeping the guard rows at 16 patches leaves the player stream at tile 256 and the inspection cover pose at tile 400. Both sheets share one 16-color palette.

### Cell contract

The shared [pose layout](../../tools/runner_poses.py) enumerates each manifest row as `[angle, kit, index]` in sheet order, eight cells across. Kits 0–3 are unarmed, pistol, rifle and shotgun. The camera uses nine directions including the sprint-only rear view.

- Index 0 supplies each carry torso. Kit 2 supplies the legs from row 32 down. Walk uses 1–4 in the main view and 1, 6, 3, 8 in secondary views. The legacy armory sprint cells remain in the source layout for compatibility. The gameplay sprint uses the separate sheet.
- The main view retains actions 9–14 for every kit. The runtime uses 11–12 for cover and rise. Only the vault cycle from `motion.png` is packed. Sideways movement turns the body and uses the directional walk or sprint cycle. Armed kits add the raise at 15, close sight, fire and reload at 16–18 and 22–23, and standing fire and reload at 32–35. [The compiler](../../tools/runner_art.py) derives the three shifted aim crops and validates the pose set, palette, shared seams, flash index and offsets.
- [The bake](../../tools/runner/bake.py) box-filters 160-pixel renders with alpha cutoff 110. Tiles can share a previous tile at the same coordinate and framing if silhouettes and accent colors match and total squared RGB error stays within 30,000. Only indices 1–5 and 13 can change.
- The reference bake used Blender 5.2.4 CPU Cycles, 16 samples and seed zero. This workstation uses `OCIO="$PWD/build/kl2/L01/native.ocio" make runner-bake` to load a compatible Blender configuration with OpenColorIO 2.4. Compare indexed colors and packed size after changing color management or renderer versions.

## Incline

The [incline sheet](incline.png) has 64-pixel cells at 22°, −26°, 0°, 157° and −158° in row order. Each row has four walk-up, four walk-down, four run-up and four run-down phases. Leave the first eight cells of the sprint-only 0° row transparent. The bake preserves the original first 40 rows. To rerender the sheet with the packed rig and PhotoCraft, run `make runner-incline` after `make runner-motion`, then `make generate longplay-assets`.

Grade selection uses the player's displacement in route coordinates. It spans the entire length of each flight, including the level section of each tread. Flat ground, the landing and dedicated actions use their existing maps. The four profile angles keep the original gait. The sprint compiler follows connected weapon differences through the seam, so the gun remains attached to the authored hand. Cartridge builds use the additional legs and 72 matching contact records. Multiboot omits both and uses the ordinary directional walk and sprint on all grades.

Use `python3 -m unittest tools.test_runner_longplay` for the reduced decoder check. Dense map keys now count complete 32-tile parts. Keep the generated header and the decoder together.

## Kane and Lynch

The cartridge and Exposure builds load the six indexed [Kane sheets](kane/) and the original Lynch sheets. Both use [armory.json](armory.json) and [aim.json](aim.json). The [team compiler](../../tools/runner_team.py) checks player bones, deduplicates tiles across both players, then shares matching 32-tile rows. A cache key always identifies the same native 4bpp tile across character switches.

The [Kane support sheet](kane/kane.png) has eight columns in `WALK_ANGLES` order. Its nine rows are ready, four walking phases, sight, recoil, reload and down. [Kane cover](kane/kane-cover.png) adds crouch. [Lynch support](lynch-support.png) supplies his reload, down and crouch rows. The other support poses come from the player sheets. At compile time, the standing rifle poses receive a depth-tested barrel from [Barrels.hpp](../../game/render/Barrels.hpp) in three projected lengths. Keep all sheets in the common actor palette with transparent index zero.

### Rebuild from the rig

Normal builds need only the indexed inputs. For a full rebake, first [build the runner rig](#build-and-edit-the-rig). Use a local PC installation, Blender, NumPy, Pillow and the PhotoCraft CLI. Set `KL2_ROOT` for a custom install directory and `PHOTOCRAFT` for a custom CLI path. The extractor reads the L01 archive and places the editable model in `build/kane/L01-Kane.blend`. The commands below recreate working documents and overwrite the nine team sheets. To preserve an edited `build/kane/Kane.pcraft` master, use `bake.py --edited`.

```sh
set -e
python3 tools/kane/blender/extract.py
art=tools/kane/photocraft
blender -b build/runner/runner.blend --python-exit-code 1 -P "$art/render.py"
python3 "$art/bake.py"
blender -b build/kane/Kane-rifle.blend --python-exit-code 1 -P "$art/cover.py"
python3 "$art/cover.py"
blender -b build/runner/runner.blend --python-exit-code 1 -P "$art/player.py"
blender -b --factory-startup --python-exit-code 1 -P "$art/player.py" -- --motion
python3 "$art/player_bake.py"
for kit in 1 2 3; do
    blender -b --factory-startup --python-exit-code 1 -P "$art/player_aim.py" -- "$kit"
done
python3 "$art/player_aim.py"
blender -b build/runner/runner.blend --python-exit-code 1 -P "$art/lynch_support.py"
python3 "$art/lynch_support.py"
make generate
python3 -m unittest tools.test_assets.AssetTests.test_runner_atlas tools.test_runner_longplay
```
