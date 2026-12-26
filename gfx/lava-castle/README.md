# Last Copy artwork

The directory name is the engine’s product art path. `shop.png` and `neon.png` contain the original indexed shop and lamp poses from the KL2 study. `actors.png` supplies the Sump 07 guard and runner poses. Gameplay uses the local sheets and the indexed panels below.

Run `python3 gfx/lava-castle/pack.py` after editing the shop or sign, then `make generate` at the repository root. The packer also cuts the two Gallery doors and the aisle gates into `branches.png` using the station palette. Check in `station.png` and `branches.png` together with the sources and generated map artifacts.

In free inspection the visible sign occupies 32 × 14 pixels in each source pose. Its placement on the lintel uses 36 × 15 texels, nine world units wide. The gate spans ten vertical units across 64 texels. The animation changes the lettering for 5, 7 and 12 tics in sequence. The generator maps marker 15 inside the flipped gate rectangle to a reserved background color. See `lighting.cycle` in [surfaces.json](../../maps/surfaces.json). The sign costs no OBJ entries and leaves the actor poses and HUD intact.

## Source layout

The [surface manifest](../../maps/surfaces.json) gives each crop in source pixel order. The generator flips the gate and floor vertically and the right wall horizontally. Keep index zero transparent and put foreground accents inside the reserved sign rectangle.

## Gameplay walls

Edit the three facing bays in [shopfront.py](../../tools/shopfront.py) and the jambs, lintels and counter in [shop_walls.py](../../tools/shop_walls.py). Coordinates run from the top of the panel downward. Use opaque indices 1–15 from the shop palette. The compiler derives the opening edges from the map and builds the 96×64 filtered level from each 384×128 panel. The side walls reuse the packed inspection elevations.

Run `make generate` and check `make main.gba check-gba-link` after editing. Repeated vertical strips share storage. A new pair of distinct full-height columns costs 128 bytes before boot compression.

## Gameplay Runner

[armory.png](armory.png) and [armory.json](armory.json) are the gameplay inputs. The 512×1,280 indexed sheet contains 157 cells of 64×64 pixels. Index zero stays transparent. Keep the actor palette, the 17 original patch bindings and the inspection cover at tile 400. Run `make generate` after editing. Commit both inputs and regenerated assets together.

### Build and edit the rig

Use Blender 5.2 and Python with Pillow. From the repository root run

```sh
make runner-rig
```

Open `build/runner/runner.blend`, select **Runner controls** and enter Pose Mode. Timeline markers identify the poses. The four equipment blocks start at frames 1, 25, 49 and 73. The engine controls timing independently of Blender interpolation.

- Move **Pelvis**, **Chest**, **Knee.L/R**, **Foot.L/R** and **Elbow.L/R**. Bone parents and stretch constraints drive the segmented meshes.
- Move **Grip** to position the weapon and primary glove. Local +Y points downrange. Each weapon collection has stock, support, muzzle and loading port markers. The left glove follows the support socket, changes to **Plant** on vault contact and uses **Support** for unarmed and reload poses.
- Key controls at the desired marker. Preserve the names used by [the exporter](../../tools/runner/rig.py). Flash and loading parts have visibility keys.
- Save edits under another name. Both `make runner-rig` and a default `make runner-bake` rebuild the procedural master. To bake a saved edit instead, run

```sh
make runner-bake RUNNER_SCENE=build/runner/edit.blend
```

For a reproducible change to the procedural character, update [rig.py](../../tools/runner/rig.py) or [runner_poses.py](../../tools/runner_poses.py) and run `make runner-bake`. It renders both framings, writes the indexed PNG and JSON, and runs `make generate`. Review `build/runner/contact.png`, run `python3 tools/renderer_budget.py`, then verify with `make check play-test` and `make main.gba check-gba-link shop-mgba`. Normal game builds require no Blender installation.

### Cell contract

The shared [pose layout](../../tools/runner_poses.py) enumerates each manifest row as `[angle, kit, index]` in sheet order, eight cells across. Kits 0–3 are unarmed, pistol, rifle and shotgun. The camera uses nine directions including the sprint-only rear view.

- Index 0 supplies each carry torso. Kit 2 supplies the legs from row 32 down. Walk uses 1–4, sprint 5–8. Secondary views reuse sprint passes 6 and 8 when walking. The straight rear view stores only four sprint cells at 0–3.
- The main view adds actions 9–14 for every kit. Armed kits add the raise at 15, close sight, fire and reload at 16–18 and 22–23, and standing fire and reload at 32–35. [The compiler](../../tools/runner_art.py) derives the three shifted aim crops and validates the pose set, palette, shared seams, flash index and offsets.
- [The bake](../../tools/runner/bake.py) box-filters 160-pixel renders with alpha cutoff 110. Tiles can share a previous tile at the same coordinate and framing if silhouettes and accent colors match and total squared RGB error stays within 30,000. Only indices 1–5 and 13 can change.
- The reference bake used Blender 5.2.4 CPU Cycles, 16 samples and seed zero. The installed OpenColorIO 2.4 library used fallback color management with the 2.5 configuration. Compare indexed colors and packed size after changing color management or renderer versions.
