# Author once for cartridge and multiboot

Doorway has one map, collision model, encounter script and set of pose IDs. The GBA builds differ in how they encode and render that content. Start with full artwork, check both builds, and add a multiboot override only where it helps the image or the budget.

For character work, start with the [sprite art philosophy and workflow](sprite-art.md). It covers posing, lighting, PhotoCraft, indexing and in-game review.

For environment work, check the [shop route](../tests/routes/shop/early.json) from both targets. Look for shelf bands that shift with the camera, signs that obscure actors and cases whose visible edges disagree with cover.

## Shop materials

Edit `shop_materials` and `shop_finishes` in [the catalogue](../assets/catalog.json). The first maps material names to indexed sheets. The second assigns finishes by the fixture names in the Doorway sales floor. A case has a style. A wall has an ordered run of bays for each exposed face. Use `x0`, `x1`, `z0` and `z1` for the minimum and maximum planes of each axis. List the bays in order of increasing X for the Z faces and increasing Z for the X faces. Round the span to the nearest 12 world units per bay, with one to eight bays per run. Give a projecting end its own run so a shelf stops at the corner.

[The compiler](../tools/shop_materials.py) resolves those names to collision fixture IDs and validates the assignments. Change collision and layout in the map. Keep artwork, bay choices and case styles in the catalogue. The host solid controls visibility even when the visible material is a recessed display or sign.

[The prelight tool](../tools/prelight.cpp) bakes Spectrum ink ramps on the host and shares identical 128-sample columns across distances and materials. The resulting binary is private to each cartridge build. SDL and Wasm use the indexed sampler. Exposure and Longplay keep their compact packs.

## Rebuild and inspect

Run from the repository root. Use GNU Make 4.3+, a host C++17 compiler (`g++`), Python 3.10+, Pillow, NumPy, the GBA toolchain and the [project mGBA setup](testing.md). A normal build uses the exported PNGs. Blender is only needed to change 3D sources.

```sh
make generate
make longplay-assets
make character-test
make cartridge multiboot
make asset-report
make asset-compare
```

When the toolchain container lacks NumPy, run the first two commands on the host in the same checkout. The Make rules reuse these products until an input changes. `make all` builds both GBA releases and SDL when available. The normal cartridge uses Spectrum. `make cartridge LIGHTING=exposure` is a development comparison. It replaces the public cartridge output, so run `make cartridge` again before baseline tests.

| Output | What to check |
| --- | --- |
| `main.gba` | Audio cartridge, 8bpp Spectrum walls and lossless Armature |
| `build/longplay.gba` | Standalone silent multiboot, 4bpp Exposure walls and quantized poses |
| `build/assets/report.json` | Padded ROM sizes, link audits, runner data totals, data symbols by size and prop dimensions |
| `build/assets/props.png` | Sign, cabinet, rack and wall inputs on both targets |
| `build/assets/comparison.png` | Paired mGBA frames from the neon entrance to the market, including the effects of wall reuse and quantization |

The symbol list includes buffers and shared storage. Use the audited totals for memory decisions. A prop composited into a wall has no independent ROM allocation. Its cost depends on the other columns in the dictionary. Compare two reports across a single edit. Check the final frames even when the source sheets match.

## Character artwork

Edit the [indexed masters](../gfx/lava-castle/characters/) and their eye, muzzle, flash and contact guides together. The [sheet layout](sprite-art.md) describes the two costumes and the [pose names](../tools/character_poses.py) identify cells. Keep the complete pose readable at game size before reducing it.

1. [The shared Make rules](../tools/assets.mk) run [composition](../tools/character_art.py) once for all 24 sheets. The compiler validates transparency, palette and cell bounds, protects contact pixels, aligns strides and reuses compatible parts. Its output in `build/characters/` is disposable.
2. [Cartridge](../tools/runner_team.py) keeps 11,664 equipped poses across Lynch and Kane. The same rifle drawings supply the companion. [The packer](../tools/character_pack.py) preserves every pixel of the composed drawings, including separate weapon silhouettes at the shoulder.
3. [Multiboot selection](../tools/character_selection.py) reads the composed drawings before [tile reduction](../tools/runner_longplay.py). The [policy](../assets/profiles/multiboot.json) names walk and sprint views, reload beats, vault keys and crawl contacts in `character_poses`. Each weapon gets 80 slots, plus 80 for unarmed and 91 shared aiming keys. The rifle selected by `runner_aim_kit` supplies the aiming body. The compiler locates the grip and the renderer adds the equipped barrel. The reduced pack omits Kane.

An edit to a selected Lynch pose flows to both targets. A cartridge-only beat or costume has no multiboot slot. To change a reduced reload, choose another ordered beat in the policy. To change its drawing, edit the shared sheet. Never maintain a second set of reduced PNGs. The size and pixels can differ after quantization.

Run `make character-test` on the host. It puts a temporary mark on a master, rebuilds both banks and reads the pixels through the production C++ selectors and tile decoders. It also verifies that multiboot can pack with the Kane folder absent. Use `make -n -W gfx/lava-castle/characters/kit1.png longplay-assets` to inspect the rebuild path without touching the master. A change to `assets/profiles/multiboot.json` alone should run only the multiboot packer.

## Guard artwork

Keep [guards.png](../gfx/lava-castle/characters/guards.png) and [combat.png](../gfx/lava-castle/characters/combat.png) in the indexed cast palette with transparent index zero. Update the matching JSON cell bounds when a silhouette changes. Each 32 × 32 cell has a foot pivot at (16, 30). The [packer](../tools/guard_art.py) checks the drawing, builds its coverage mask and measures the contact footprint.

- Spectrum, cartridge Exposure, SDL and browser play share `build/guard_art.hpp`. The two costumes each have five views and 28 beats. Each changed drawing streams 512 bytes into one of three guard slots.
- Longplay bakes the `guards` selection from the [multiboot policy](../assets/profiles/multiboot.json) into the boot assets and writes `build/longplay/guard_art.hpp` alongside them. The current selection keeps 25 Roof-01 drawings in OBJ tiles 0–255 and 384–527. BG0 holds the masks and a 140-entry lookup. Each alias names a retained beat. Ties between the nearest views use the first listed view.

Run `make guard-test` to compare both C++ selectors, pixels, coverage, pivots and contacts with the masters. Both `make check` and `make character-test` include this test. For mGBA readback, `make verify-guards` checks cartridge uploads and writes `build/guard_uploads.json`. `make verify-resident` checks the Longplay banks before and after a camera pan past a fallen guard. The corresponding release tests include these checks.

## Shop scenery

The [scenery directory](../gfx/lava-castle/scenery/) holds the indexed entrance, Middle Hall, second shop and approach sheets. Both builds retain the canopy hem, sign silhouette, case geometry and tread shading. Multiboot uses 48 × 32 display faces, packs the fabric in pairs and reuses wall materials. Cartridge packs both orientations of the neon and stock walls at full and filtered resolution.

The [earlier scenery library](../assets/library/README.md) retains the car models, cover samplers, props, placement fixtures and reduction profiles. The following cover and prop authoring sections describe that library. Its street assets are excluded from the product ROMs.

[shop_planes_art.py](../tools/shop_planes_art.py) draws the cartridge floor at 16 × 16 per tile and samples the matching regular level from the same origin. Bank 1 holds four 112 × 64 close patches. Keep their origins in sync with `nearFloor` and run `test_near_floor_regions` after moving a joint.

## Paint shared cover in the scenery library

The `cover` entries in [the catalog](../assets/catalog.json) select indexed faces in [scenery](../gfx/lava-castle/scenery/). The sedan uses a 192 × 80 long view and two 96 × 80 ends. Keep transparent index zero above the roof. [side_art.py](../tools/side_art.py) fits the window band to the inset cabin and closes any holes below the deck with dark ink. Check the East, Front, Park, Row and Approach replays after editing the paint.

The produce counter uses a 64 × 64 front, a 32 × 64 end and a 32 × 32 top. All three require opaque inks 1–15 with no transparency metadata. Each vertical face also supplies its opposite side. Keep the rolled lip and the two bays aligned with the top drawn by [StreetCover.hpp](../game/render/StreetCover.hpp).

Cartridge stores all five upright faces in column order at full width and 64 rows. [Multiboot](../assets/profiles/multiboot.json) uses quarter widths and 32 rows. In `coverInk`, each pair of adjacent Longplay columns shares 32 bytes, one per row. Even columns use the low nibble and odd columns the high nibble. This preserves every reduced sample in 1,536 bytes for the sedan and 384 bytes for the counter. The separate row-major `counterTop` keeps 32 × 32 bytes on cartridge. Longplay pairs adjacent X samples of the 16 × 16 top in the same nibble order for 128 bytes. Both paths read directly from the pack.

Use the same lighting as the surrounding architecture. The hit position selects the aisle light and the ray depth selects distance fade. Spectrum uses the side palette banks for end faces. Exposure uses the wall and partition light tables. The top and car decks retain overhead illumination during a turn. Each doubled row of the countertop uses the floor distance curve at the height of the lip.

## Add a painted prop to the library

The dressing catalog still feeds the multiboot shutter, rental landmark, retained side cells and courtyard exit. Cartridge uses separate artwork for the replacement elevations. A valid entry alone does not guarantee that either profile will display it.

1. Export a tightly cropped indexed PNG under `gfx/lava-castle/props/`. Reuse the ink indices in [props.png](../gfx/lava-castle/props/props.png). Index zero is transparent, and visible ink uses indices 1–15. The compiler reads the indices directly. Keep art files in the art root or one directory below it so [the dependency rules](../tools/assets.mk) see edits.
2. Give it a stable ID in the `props` object in [the catalog](../assets/catalog.json). For example, a new 20 × 28 source could use this entry.

```json
{"parcel": {"image": "props/parcel.png", "size": [20, 28]}}
```

A sheet entry uses `sheet`, `region` and `size` instead. Each sheet has an image, its expected size and a regions file with rectangles in `[x, y, width, height]` order. [The Blender kit](../gfx/lava-castle/props/Streetlife.blend) and [its exporter](../gfx/lava-castle/props/props.py) live beside the current sheet. The exporter procedurally rebuilds the scene and overwrites its outputs. Preserve any manual scene edits first. Run it in Blender with Pillow and NumPy installed in Blender's Python.

```sh
blender --background --factory-startup --python-exit-code 1 --python gfx/lava-castle/props/props.py
```

3. Add an entry to [dressing.json](../maps/dressing.json). For example, this places the parcel with its bottom edge at row 126.

```json
{"surface": "compact/shutter", "prop": "parcel", "x": 8, "foot": 126, "width": 20, "height": 28, "flip": true}
```

Coordinates are pixels on the authored elevation, before filtering. The origin is at the upper left. The occupied rectangle starts at `(x, foot - height)`. Later entries paint over earlier ones. Use positive sizes. `flip` is optional and mirrors horizontally. The compiler paints the shadow and prop before producing mip levels.

| Surface | Size | Where the name comes from |
| --- | --- | --- |
| `shop/<id>`, `market/<id>`, `street/<id>` | 192 × 128 | The exact partition ID from `partitions`, `market` or `street` in [Doorway](../maps/doorway.json) |
| `side/<cell>` | 64 × 64 | The catalog's 24 side cells in sheet order |
| `terminal/exit` | 192 × 128 | Courtyard exit elevation |
| `compact/shutter` | 192 × 128 | Repeated Longplay shutter |

The visible part of a partition can be narrower than the source panel. Check the game camera before deciding on placement. Static props are scenery. To change cover, traversal or collision, edit the shared map and test the route. The vendor and hiding images have fixed sizes and use a separate visibility-tested draw path.

## Reduce library art for multiboot

Edit [the multiboot policy](../assets/profiles/multiboot.json). Empty `props` keeps each source as drawn before the wall packer runs. The packer still substitutes the common shutter for most front panels. To make a detail survive, put it on a retained side cell or the compact shutter. The six `side_pairs` select left and right cells in travel order. A changed pair affects every surface using that slot.

These example entries illustrate the supported overrides. Use only IDs present in the catalog.

```json
{
  "ac": {"scale": 0.5, "max_colors": 6},
  "boxes": {"substitute": "stools"},
  "van": {"omit": true}
}
```

Substitution resolves one original source by ID. This also permits a hand-drawn replacement registered as a separate prop. Scaling reduces source resolution before the usual placement resize. The placement footprint stays fixed. Color reduction retains the most common opaque inks and maps other colors to their nearest retained RGB values. Omission must be used alone. The vendor poses are protected. No rule can remove a guard, a weapon or a gameplay state.

Keep the near and far column limits within the fixed VRAM slots. Lowering a limit can remove details even when file size changes little. The packer checks the decoded shutter arrows and EXIT mask. The runner error limit may be lowered for closer matches, at the cost of more storage. Test the compiled decoder and inspect aiming, cover, crawling and recovery.

```sh
python3 -m unittest tools.test_catalog
make character-test
make preview PROFILE=cartridge ROUTE=shop/early
make preview PROFILE=multiboot ROUTE=shop/early
make test-cartridge
make test-multiboot
make test-parity
```

Previews go to `build/preview/<profile>/<route>/`. Compare the same frame number. Run the additional [verification commands](testing.md) for engine changes, including `make shop-mgba` and the native and browser checks.

## Maintain the pipeline

- [build_assets.py](../tools/build_assets.py) selects the binding directory. [generate_demo_assets.py](../tools/generate_demo_assets.py) compiles the shared world, atlas, lighting and actors. The cartridge publishes the canonical files listed in [assets.mk](../tools/assets.mk). Use `make generate` and commit the corresponding tracked outputs as a set.
- The private Exposure and Longplay include roots override only `demo_assets.gen.hpp`, `runner_art.gen.hpp` and `profile.gen.hpp`. Map and vendor bindings stay shared. Do not commit private headers or copy them into `game/generated/`.
- [TurnTiles.hpp](../system/TurnTiles.hpp) selects the wall writer. `SHOP_EXPOSURE` selects the 4bpp lighting representation. `SHOP_LONGPLAY` also selects the reduced atlas, boot storage reuse, compact sprite decoder and separate linker layout. The [linker and video constraints](gba.md) still apply to the timing probes.
- Keep new packer inputs in the dependency graph. To check an incremental build without modifying a file, run `make -n -W maps/dressing.json longplay-assets`. Expect both cartridge and multiboot generation. A change to the reduction policy should only regenerate multiboot.
- Never relax a budget or update reference images to clear a failure. Inspect the actual render, then regenerate addresses and review any intended baseline changes. The [test guide](testing.md) describes the release, timing and renderer checks.
