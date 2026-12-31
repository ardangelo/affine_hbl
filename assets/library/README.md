# Reusing the earlier scenery

The previous game, its renderer and its tests are pinned at `0710fbbd3c823dde564db249ca6da514ba657715`. The local branch `codex/last-copy-archive` points there. The Makefile uses the commit directly, so a full clone of `astra` can build it without that branch name.

| Command from the repository root | Result |
| --- | --- |
| `make last-copy` | Builds `build/last-copy/main.gba` and `build/last-copy/build/longplay.gba` |
| `make last-copy-cars` | Builds the original timing probe and replays row, park, front and east on the original cartridge |
| `make -C build/last-copy check` | Runs the earlier native test suite after export |
| `make check` | Validates the current game and the reusable cover art, silhouettes and bay layouts |

The export is a build directory. Keep source edits in version control. To work on the complete original implementation separately, use `git worktree add -b codex/car-work ../last-copy 0710fbb`.

## Where the work lives

- The [source sheets](../../gfx/lava-castle/scenery/), [catalog](../catalog.json), [cover packer](../../tools/side_art.py), [street renderer](../../game/render/StreetCover.hpp) and [car study](../../trials/streets/Cars.md) remain on this branch. The pinned version includes the matching car collision, navigation, line-of-sight, cover and rendering code.
- [Bays](bays.json) holds the placement fixtures for the previous shop, market and street. The [dressing list](../../maps/dressing.json) addresses these fixtures. The asset tests compile them separately. Marquee loads its gameplay geometry from `sales_floor` in [doorway.json](../../maps/doorway.json).
- Earlier material and test references remain available, including `streetlife.gen.hpp`, the stockroom and wall-stair fixtures, the old shop screenshots and `tools/play/replay.mjs`. Use the pinned export for their matching game. Marquee uses [its own reference images](../../tests/marquee/views/) and [browser replays](../../tools/play/market.mjs).
