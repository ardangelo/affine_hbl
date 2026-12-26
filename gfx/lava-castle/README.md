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

Both builds retain all 994 upper and lower pose parts. Armature packs the indexed source losslessly, keeping frequently used close aiming tiles native for the cartridge. Longplay trades some shading and silhouette detail for space. In two carry views the rifle and shotgun share torso pixels. Keep sight anchors, flashes and weapon behavior distinct. Review rapid shoulder changes, the rails and the backward vault.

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

To rebuild only the aim poses with the original packed assets in `build/kl2/`, run

```sh
OCIO="$PWD/build/kl2/L01/native.ocio" blender -b --factory-startup -t 8 --python-exit-code 1 -P tools/runner/aim.py
python3 tools/runner/bake.py --aim
make generate
python3 -m unittest tools.test_assets.AssetTests.test_runner_atlas
```

### Guards and inspection

The front guard camera is offset 14° to keep the muzzle visible beside the face. The close player camera uses a higher 34° view to separate the barrel from the rail. These are bake angles. The game keeps its existing view selectors.

The first two rows of [actors.png](actors.png) hold Roof-01 (Lookout and Chief) and Electro-04 (Mechanic). Each row has five watch views and three reload views. The rear angles reuse the watch art where the hands are hidden. [actors.json](../../maps/actors.json) mirrors the opposite angles. Each pose fits a 32×32 patch, with its soles ending at the shared pivot (16, 30). The bake filters the 45° and profile renders at 34×34 for weapon clearance and the other views at 38×34 for a stronger silhouette, then trims the transparent borders.

The next 17 logical patches describe Lynch’s poses. Spectrum omits the unused boot images after the inspection cover pose. Keeping the guard rows at 16 patches leaves the player stream at tile 256 and the inspection cover pose at tile 400. Both sheets share one 16-color palette.

### Cell contract

The shared [pose layout](../../tools/runner_poses.py) enumerates each manifest row as `[angle, kit, index]` in sheet order, eight cells across. Kits 0–3 are unarmed, pistol, rifle and shotgun. The camera uses nine directions including the sprint-only rear view.

- Index 0 supplies each carry torso. Kit 2 supplies the legs from row 32 down. Walk uses 1–4, sprint 5–8. Secondary views reuse sprint passes 6 and 8 when walking. The straight rear view stores only four sprint cells at 0–3.
- The main view adds actions 9–14 for every kit. Armed kits add the raise at 15, close sight, fire and reload at 16–18 and 22–23, and standing fire and reload at 32–35. [The compiler](../../tools/runner_art.py) derives the three shifted aim crops and validates the pose set, palette, shared seams, flash index and offsets.
- [The bake](../../tools/runner/bake.py) box-filters 160-pixel renders with alpha cutoff 110. Tiles can share a previous tile at the same coordinate and framing if silhouettes and accent colors match and total squared RGB error stays within 30,000. Only indices 1–5 and 13 can change.
- The reference bake used Blender 5.2.4 CPU Cycles, 16 samples and seed zero. This workstation uses `OCIO="$PWD/build/kl2/L01/native.ocio" make runner-bake` to load a compatible Blender configuration with OpenColorIO 2.4. Compare indexed colors and packed size after changing color management or renderer versions.
