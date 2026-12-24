# Doorway authoring

## Source of truth

| Edit | File |
| --- | --- |
| Profile, sector lights, layer stacks, surfaces, connections, spawn, probes and things | [maps/doorway.json](../maps/doorway.json) |
| Patch rectangles, pivots, rotations, states, types and source sheet references | [maps/actors.json](../maps/actors.json) |
| Indexed artwork | [gfx/lava-castle/](../gfx/lava-castle/README.md) |
| Surface extraction, palettes, packing and generated outputs | [generate_demo_assets.py](../tools/generate_demo_assets.py) |
| Geometry and asset validation | [compile_map.py](../tools/compile_map.py) |
| Diagnostics names and halfword order | [diagnostics.py](../tools/diagnostics.py) |

Run `make generate` from the root. It combines the authored actor layers with the environment to create `maps/demo-assets.json`, writes the tile sheet, palette, tileset and viewer atlas, then compiles the level and assets once. The same result feeds the canonical JSON, analysis, C++ header and packed texture banks. The final step emits C++ and TypeScript diagnostics. Generated files are replaced on every run.

The compiler validates the complete map in Python and emits `static_assert(bsp::validateMap(map))`. The runtime view omits source linedefs, BSP nodes, segments and camera probes so they can drop out of the linked image. The canonical JSON still contains them. Doorway's four ordered rooms and three gates are deliberate constraints.

## Place an existing actor

1. In the `things` layer of Doorway, duplicate an object such as `gate-watch` and give it a unique name. Preserve the Tiled property structure.
2. Set its `type` to an existing name in `thing-types`. Tiled object X becomes world Z, negative Tiled Y becomes world Y and the custom property `x` supplies lateral X. The pivot must belong to exactly one sector.
3. Set `angle_deg` in [0, 360) and optional `velocity_x`, `velocity_y`, `velocity_z` in world units per tic. For example, `velocity_x = 0.03125` adds eight raw units per tic. Avoid a shared edge at spawn.
4. Regenerate and inspect the structural view, preview and crowd probe. The pool holds 32 things. A busy scanline can limit visible actors sooner.

## Add a type or state

Work through these layers of `maps/actors.json` in order.

1. Add indexed art to `actors.png`. A `sprite-patches` rectangle is an 8, 16 or 32 pixel square aligned to eight pixels. Keep it disjoint from other patches. Set `pivot_x` and `pivot_y` at the foot position. Transparent index zero determines the trimmed bounds and per-row opacity masks.
2. Add a `sprite-frames` record. Use `rotation0` alone for a prop. Five rotations numbered 0–4 mirror 3, 2, 1 to fill the remaining directions. Eight rotations supply all directions explicitly.
3. Add a `sprite-states` record with `frame`, `tics` and `next_state`. For a two-frame loop, point the two states at each other. The sentry changes frame every six tics. A static state can point to itself with zero tics.
4. Add a `thing-types` record with `kind` set to `enemy` or `prop`, positive `size_x` and `size_y` in world units and a valid `spawn_state`. Place an instance as above.

## Change a surface

Follow the [sheet layout](../gfx/lava-castle/README.md). Keep 15 opaque colors and transparent zero. A and C span 16 world units at four texels per unit, giving a 64-pixel gate. B and D span 32 units at the same density. Preserve the portal openings and material bounds when changing the art. Check the sidedef's layer, material and V interval together. Changes to the extraction layout also affect [texture loading](../game/assets/Textures.cpp).

Run `make generate` twice and check that the second run produces no additional differences. Run [the checks](testing.md), review the generated changes and commit the source and outputs together. Intentional content changes require a reviewed baseline update.
