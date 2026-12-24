# Affine HBlank · Lava Castle

A freestanding C++17 first-person engine for Game Boy Advance. Doorway is the playable test map. Walk through four connected rooms with animated enemies, props, sector lighting and optional floor shadows. The renderer targets one complete 240×160 view every two refreshes.

![Gatehouse](tests/baseline/doorway.png) ![Portal chain](tests/baseline/chain.png) ![Throne room](tests/baseline/d.png)

These mGBA captures are part of the [regression baseline](docs/testing.md).

## Run it

From the repository root, use a C++17 compiler, GNU Make, Python 3.10+ with Pillow, and SDL2 development files for the desktop build.

```sh
make main-sdl.exe
./main-sdl.exe
```

For the GBA build install devkitARM, libgba and the devkitPro tools. The Makefile defaults to `DEVKITPRO=/opt/devkitpro` and `DEVKITARM=$DEVKITPRO/devkitARM`.

```sh
make main.gba check-gba-link
```

Open `main.gba` in mGBA. Plain `make` also builds SDL when `sdl2-config` is available. Generated content is checked in. Run `make generate` after editing art, map data or generators.

| Action | GBA | SDL |
| --- | --- | --- |
| Move along view | Up / Down | Up / Down |
| Strafe | Left / Right | Left / Right |
| Descend / rise | L / R | A / S |
| Look down / up | A / B | Z / X |
| Toggle shadows | L + R | A + S |
| Cycle vertical FOV | Select | Backspace |
| Reset spawn and actors | Start | Enter |

## Play the separate Sump 07 trial

The engine also supports an [actor-controlled player](docs/gameplay.md#grounded-player), [terrain collision and cover](docs/collision.md), and a [third-person follow camera](docs/camera.md). Sump 07 exercises these systems with its own character and encounter.

Run `make -C trials/sump07 gba` and open `build/sump07/Sump07.gba` in mGBA. The [encounter guide](trials/sump07/README.md) covers controls, art sources and the timed replay. The trial links the engine with its own entry point and generated assets. Doorway stays the default build.

## Edit maps in Blender

Run `make stage-designer` for the product map or set `STAGE_MAP=path/to/map.json` to edit another level with a live 240×160 engine preview. The [Stage Designer guide](docs/stage-designer.md) covers Open Map, Save As, shared art packs and the same operations for agents. Run `make stage-test` to exercise the workflow in background Blender on a temporary checkout.

## Inspect the map

With Bun and Emscripten on PATH, run the following from the root. Set `EMCC` to override the compiler path.

```sh
(cd tools/bsp-viewer && bun install)
make viewer-test viewer
python3 tools/bsp-viewer/serve.py --map maps/doorway.json --assets maps/demo-assets.json
```

Open the HTTP address printed by the server. **Structural 3D** shows the authored world, partitions and things. **Engine Preview** runs the shared renderer in Wasm. Use arrows to move, Page Up / Down to change height and Shift for larger steps. Click the preview tab to return keyboard focus after editing a field. The white line marks the selected row.

## Work on the engine

| Goal | Start here |
| --- | --- |
| Follow a frame through the engine | [Architecture](docs/architecture.md) |
| Change movement or actor behavior | [Gameplay](docs/gameplay.md) |
| Add a sprite, state, placement or texture | [Maps and assets](docs/maps.md) |
| Understand visibility, sprites or lighting | [Renderer](docs/renderer.md) · [Lighting](docs/lighting.md) |
| Check memory and DMA ownership | [GBA](docs/gba.md) |
| Reproduce image and timing checks | [Testing](docs/testing.md) |
| See why the engine targets 30 FPS | [Decisions and measurements](docs/history/README.md) |
