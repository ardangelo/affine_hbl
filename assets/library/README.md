# Asset library

## Individual character references

These Blender 5.2 files use the meshes, textures and skin weights from the PC version of *Kane & Lynch 2: Dog Days*. Each opens in Pose Mode with packed textures. To reuse a rig in another scene, append its numbered character collection. The game builds do not read these files.

| Characters | Blender files |
| --- | --- |
| L01 leads | [Kane](characters/L01/Kane.blend) · [Lynch](characters/L01/Lynch.blend) |
| L01 chase | [Brady](characters/L01/Brady.blend) · [Girlfriend](characters/L01/Girlfriend.blend) |
| L01 civilians | [F04](characters/L01/Civilian-F-04.blend) · [M03](characters/L01/Civilian-M-03.blend) · [F03](characters/L01/Civilian-F-03.blend) |
| L01 enemies | [Apartment 04](characters/L01/Apartment-04.blend) · [Street 02](characters/L01/Street-02.blend) |
| L02 | [Glazer in the double-breasted suit](characters/L02/Glazer.blend) |

Move the wrist rings and foot boxes with **G**. Rotate controls with **R**. Enable **Fingers** or **Face** in Bone Collections for finer adjustments. Frames 1–5 show the full figure and frames 6–9 show the head.

The girlfriend's white shorts replace the in-game censor effect. F03's skirt follows her legs, so check the hem in wide stances.

## Kane and Lynch sprite rig

Use the individual [Kane](characters/L01/Kane.blend) and [Lynch](characters/L01/Lynch.blend) rigs for close-ups, expressions, finger placement and scenes where the two characters pose independently. They preserve the original proportions and skin weights.

Use [Kane and Lynch Runner](characters/L01/Kane-Lynch-Runner.blend) for sprite generation. Both meshes use one 52-bone armature, with proportions adjusted for small sprites. Shared keys keep strides, hand contacts and weapon sockets aligned so the two characters can reuse as much sprite data as possible. Check each silhouette at play size before sharing parts.

1. Open the scene at frame 49 with Kane selected for display. To switch to Lynch, uncheck **Kane** and check **Lynch** in the Outliner. Use the collection checkboxes so the viewport and render agree. Keep one character checked.
2. Pose **Runner controls**. Moving **Grip** moves the weapon and primary hand. The left hand follows the weapon socket, **Plant** or **Support**. **Key your changes before switching characters.** Both characters share the keys, and switching collections can reset unkeyed edits.
3. Use the timeline markers. Unarmed poses start at frame 1, pistol at 25, rifle at 49 and shotgun at 73. Compare rifle cover at 60, sight at 65, fire at 66, reload at 67, 71 and 72, and down at 100.

This packed scene contains the two leads from the [Runner workflow](../../gfx/lava-castle/README.md#build-and-edit-the-rig). The game builds consume the [indexed character artwork](../../docs/assets.md#character-artwork). Saving a Blender pose does not update those sheets.

## Reusing the earlier scenery

The previous game, its renderer and its tests are pinned at `0710fbbd3c823dde564db249ca6da514ba657715`. The local branch `codex/last-copy-archive` points there. The Makefile uses the commit directly, so a full clone of `astra` can build it without that branch name.

| Command from the repository root | Result |
| --- | --- |
| `make last-copy` | Builds `build/last-copy/main.gba` and `build/last-copy/build/longplay.gba` |
| `make last-copy-cars` | Builds the original timing probe and replays row, park, front and east on the original cartridge |
| `make -C build/last-copy check` | Runs the earlier native test suite after export |
| `make check` | Validates the current game and the reusable cover art, silhouettes and bay layouts |

The export is a build directory. Keep source edits in version control. To work on the complete original implementation separately, use `git worktree add -b codex/car-work ../last-copy 0710fbb`.

### Where the work lives

- The [source sheets](../../gfx/lava-castle/scenery/), [catalog](../catalog.json), [cover packer](../../tools/side_art.py), [street renderer](../../game/render/StreetCover.hpp) and [car study](../../trials/streets/Cars.md) remain on this branch. The pinned version includes the matching car collision, navigation, line-of-sight, cover and rendering code.
- [Bays](bays.json) holds the placement fixtures for the previous shop, market and street. The [dressing list](../../maps/dressing.json) addresses these fixtures. The asset tests compile them separately. Marquee loads its gameplay geometry from `sales_floor` in [doorway.json](../../maps/doorway.json).
- Earlier material and test references remain available, including `streetlife.gen.hpp`, the stockroom and wall-stair fixtures, the old shop screenshots and `tools/play/replay.mjs`. Use the pinned export for their matching game. Marquee uses [its own reference images](../../tests/marquee/views/) and [browser replays](../../tools/play/market.mjs).
