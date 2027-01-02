# GBA memory and publication

## Time budget

One refresh takes 280,896 CPU cycles. A two-refresh interval gives 561,792 cycles for input, simulation, rendering, transfers and interrupts together. [video::waitForPublication](../system/Video.iwram.cpp) waits for VBlank and counts refreshes already spent on the frame. A late frame waits for the next available VBlank. See the [publication checks](testing.md#compare-the-two-targets).

## Where the image lives

[Build both targets](../README.md#run-it) and read the [link audit](../tools/check_gba_link.py). `payloadBytes` measures initialized image bytes. The file length is `paddedBytes`, rounded up to 16 bytes. `ewramBytes` measures through the end of zero-fill. `iwramPeakBytes` counts the highest occupied address including gaps, data and the largest live overlay. Check the actual ELF after every placement change.

| Target | Storage and lifetime |
| --- | --- |
| Cartridge | The load image lives in Game Pak ROM. Runtime state, copied code and working storage consume RAM. The audio and silent control builds have independent link maps. |
| Longplay multiboot | The unpadded image and zero-fill share 256 KiB of EWRAM. Count the overlay load images here too. The [private linker layout](../tools/longplay_link.py) gives scratch storage the resident code’s original load address after relocation to IWRAM. The 120 low face planes occupy 240 bytes of zero-filled EWRAM outside this region. Never overwrite an overlay source. |

Use `make cartridge` and `make multiboot` to obtain current memory totals. Compare each target with its own previous link report.

## Buffer ownership

[Textures.cpp](../game/assets/Textures.cpp) prepares textures at boot. Video uploads the remaining streams before enabling interrupts and constructing `frames::storage.live`. Budget the larger of packed boot graphics and live pages. Reset keeps decoded assets intact. Only a fresh boot restores the initial overlay sources and boot data.

* [Buffers.hpp](../game/render/Buffers.hpp) keeps paired object, depth and palette pages. GBA has a single 6,144-byte fragment staging area. A repeated VBlank preserves previously uploaded VRAM. Software targets keep page-local pixels.
* The two `RenderFrame` pages occupy 13,848 bytes. On Longplay they join the boot union after the skyline and wall streams retire. Longplay also fills unused background characters with packed strips, scale factors and sprite masks. Treat those slots as immutable.
* In folded gameplay with shared rays, `PortalFrame::words` holds 120 sets of six 32-bit words (2,880 bytes). The rasterizer writes the intersections, then the sprite pass consumes them. A streamed graph profile keeps writable aperture pixels per page.
* The two lighting pages total 1,288 bytes. Keep the [published ABI](../game/render/Frame.hpp) fixed even when a renderer does not use every field.

The geometry build slot and display slot alternate. If lighting matches the displayed geometry, the palette index stays put. Otherwise [Game::Render](../game/Game.iwram.cpp) updates the other palette page, comparing rows with that page's own history. A page's effects occupy part of the reserved palette space. [Frame.hpp](../game/render/Frame.hpp) asserts the row and page ABI. A copy of the 644-byte lighting history fits at an aligned address in each palette page's reserved space. The history follows the palette index independently of the geometry index.

[RenderCode.hpp](../system/RenderCode.hpp) loads code overlays sequentially at one execution address. Geometry uses `.iwram0`, sprites use `.iwram1`, and the [folded view](architecture.md#shop-turn) and [rolling turns](architecture.md#optional-rolling-turns-in-private-fixtures) use `.iwram2`. During cartridge play, the [linker](../tools/cartridge.py) places partner drawing and contact shadows in `.iwram9` over the inspection prefix of `.iwram1`. The shared actor code stays in place. The link audit checks the boundary and the order of the partner and contact routines. Longplay omits the inspection geometry pass and keeps its contact helpers resident. Reload the appropriate phase from resident code before entering its kernels. Keep IRQ code, shared helpers and `World::Render` callable during every pass. Keep the [tile reader’s](../system/TurnBackground.hpp) tilemap and character slots stable. The project limits the peak to 28 KiB above the IWRAM base to leave space for stack and system use.

### Spectrum overlays

The [linker](../tools/cartridge.py) divides the scenery kernels into ranges that share the cover address. The [dispatcher](../game/render/ElbowRaster.hpp) loads only the ranges needed by the current view. Each partial copy invalidates the previous code at those addresses.

| Phase | Live code and boundary |
| --- | --- |
| Affine rows | The cardinal path loads the suffix of `.iwram6` starting at `__flat_end`. Other headings start at `__detail_begin` to include near-floor selection and the general plane loop. |
| Box projection | On a scenery cache miss, restore the turn code and copy the prefix of `.iwram6` up to `__detail_begin`. Finish projection before reusing this storage. |
| Scenery | The common part of `.iwram3` starts at `__common_begin`. Include the shop code from `__shelf_begin` when the projecting sign or its hosts need it. The stair kernel occupies the leading range. The three exterior profile routines stay resident. |
| Actors | The gameplay prefix of `.iwram9` replaces inspection routines in `.iwram1`. Solo can skip the partner prefix. Always load the shared suffix from `__play_actors`. |
| Runner | Cartridge uses `.iwram5` for expansion and edge repair. Longplay keeps these routines in the turn overlay. |

Keep the linker symbols, [copy ranges](../system/RenderCode.hpp) and [link audit](../tools/check_gba_link.py) in sync. Code copies use interruptible CPU transfers so HBlank can publish the next scanline. Never call a displaced range before loading it again.

The optional `TURN_CROWD` profile runs sprite classification in the actor overlay. Portal clipping, path setup and screen-tile repair run from `.ewram.slow` and remain callable while the overlay is live. Pass `--crowd` to the link audit to verify these placements. Admission history belongs to the view and advances across alternating pages. Track intentional omissions separately from hardware drops.

## From pages to registers

VBlank installs the selected indices and programs row zero. The handler can rearm the displayed pages when a frame repeats. A new object page uploads active OAM attributes, extra interleaved matrix coefficients, streamed tiles, the portal page and active gate palettes. It disables leftover entries from the prior frame. DMA3 uploads the wall prefix and actor fragments consecutively before the window stream resumes. A repeated VBlank keeps the previous tiles in VRAM, so the next build can overwrite the fragment staging area. SDL and Wasm retain complete page-local copies.

| HBlank stream | Start register | Halfwords per row |
| --- | --- | ---: |
| DMA0 | BG2PA through BG3Y | 16 |
| DMA1 | BG2CNT and BG3CNT | 2 |
| DMA2 | BLDCNT, BLDALPHA, BLDY | 3 |
| DMA3 | WIN0H through WININ | 5 |

Longplay keeps WIN1 full-width and constant. It programs row zero and skips the DMA3 HBlank window stream. During VBlank, DMA3 copies the contiguous live OAM entries and tile streams in 16-bit units. The CPU writes any remaining affine matrix fields and hides stale entries. Skip empty transfers because a zero DMA3 count would request 65,536 units. This saves CPU time on crowded frames while the audio FIFOs are active. Both targets copy IWRAM code overlays with ARM block transfers. Long DMA3 copies during active display caused alternating affine rows in NO$GBA. For every active stream on visible row `vcount`, HBlank transfers slot `vcount + 1`. Slot 160 terminates the last transfer. Preserve 16-bit stores to VRAM. Use the [typed register facade](../register.hpp).

## OBJ budgets

There are 128 entries, 32 affine matrices and 1,210 OBJ cycles per row. Each affine entry costs 10 plus twice its width, and a plain entry costs its width. Matrix parameters occupy every fourth halfword of four consecutive entries.

Spectrum reserves 458 boot units (14,656 bytes) for the guards, player poses and shadow shapes. Its 8bpp wall page uses 304 units. Exposure and Longplay use 192 units for 4bpp walls. All retain the 192-unit fragment stream. Each unit is 32 bytes. The [HUD](../system/Hud.cpp) uses 68 tiles, leaving two of 1,024 units free on Spectrum. It reserves 64 OAM entries and 128 cycles per row. A four-strip backdrop limits HUD use to 104 cycles per row, allowing four doubled actor boxes. The folded view can borrow up to five 8-cycle slots on rows 16–131. Before drawing the HUD, the renderer charges back only the slots actually needed on each row. The palette and HUD allocation require a profile without joined strips. The neon sign lives in the BG gate, with its lettering driven by a single palette write on publication. Compare the [renderer reservations](renderer.md#sprites) with published OAM in `make shop-mgba`.

## Link contract

Use freestanding C++17. Keep allocation static, construct into existing storage and use fixed-point math. Avoid dynamic project initialization, heap allocation, exceptions, RTTI, iostreams, floating-point runtime and 64-bit compiler helpers. The link audit verifies symbol placement and overlay load and run ranges. Read `iwramPeakBytes` for the actual occupied address range including resident data. `iwramBytes` accounts for code and the larger overlay.

The [shop build](../Makefile) uses section garbage collection. Keep translation units that move their entire `.text` section through objcopy out of the split-section list. Follow the measured per-target compiler flags in the Makefile. Adding the HUD and follow camera to that list caused late frames on the west approach. Check that route and both turn exits after any compiler or placement change.

## Asset budgets

Run `python3 tools/renderer_budget.py` for a read-only report or `make generate` to rebuild and see each packed stream, boot and live page overlap, common BG tile IDs, static OBJ tiles, both streams and the HUD. Only the boot bytes exceeding the live pages increase the union size, rounded to its alignment. Boot spare space expires at video initialization. The generator rejects OBJ overflow before linking. The GBA build checks the reported page size, HUD count and stream capacity against the engine.

### Audio reserves

The [audio budget](../tools/audio_budget.py) protects space for 24,576 bytes of EWRAM, 1,152 bytes of peak IWRAM and 4,000 cycles per pair of refreshes. That leaves **237,568 EWRAM bytes** and **27,520 peak IWRAM bytes** for the silent cartridge control and for Longplay. `--audio` on the link checker means to reserve space. The multiboot target stays silent.

`make check-gba-link` on the default cartridge checks the release and the silent control, including the added [audio cost](audio.md#release-checks). `make longplay` audits its own addresses and reserves. Look for `afterReserve` and `iwramAfterReserve` on the silent builds. Keep both nonnegative. Use [separate timing checks](testing.md#audio-budget-checks) for publication under load. Private profiles default to zero reserves. Keep reserve overrides confined to diagnostics.

### Shop columns

The [column compiler](../tools/shop_walls.py) shares repeated vertical strips across panels. Filtered versions preserve their world period. The renderer chooses a source and distance band at each span. The logical panel identity remains available for Stage Designer checks. [Spectrum and Exposure](lighting.md#wall-and-actor-palettes) share authored art. Longplay uses a smaller dictionary and repeated shutters. Run `make asset-report` and `make asset-compare` after changing [artwork](../gfx/lava-castle/README.md#gameplay-walls).

### Gameplay player

The [64×64 runner](../gfx/lava-castle/README.md#gameplay-runner) uses the [shared composition](assets.md#character-artwork). [RunnerArt.hpp](../game/render/RunnerArt.hpp) selects an independently decodable map. Cartridge uses direct maps for unarmed and companion art, then two sparse half maps per equipped pose. Each sparse map stores an occupancy mask and an offset into a shared list of tile keys. Frequently used tiles stay native. Other tiles decode from a paged dictionary of rows. Both OBJ pages use the same dictionary across character and weapon changes.

Longplay has 982 half maps. It stores 80 slots per loadout and 91 shared aiming cells with eye and grip anchors. The shoulder crop begins at zoom seven and exits below six. The cartridge enters at five and exits below five. Both use the same camera zoom and world-space sight. The later Longplay transition keeps the crowded Gallery turn within two refreshes.

Longplay stores half maps sparsely, with one level of reflection aliases. In the tile dictionary bit 15 mirrors the tile. The low 15 bits address sparse records in bytes below `0x4800` and dense records in halfwords relative to `0x4800` above that boundary. Dense records can overlap wherever codes match. Key `0xffff` remains unavailable because the OBJ cache stores the key plus one.

Two 64-tile banks occupy OBJ slots 256–383. Keep the inspection spawn and all other actors outside these slots. The current projection uses one doubled OBJ costing 266 row cycles. The builder writes changed tiles to the inactive bank, then publishes that bank through OAM. One render per publication is required. On desktop and Wasm the folded view reuses the idle portal storage on each page.

Before actor admission, the folded renderer fills the ray array. The 120 columns use 80 rays on straights and 68 during turns. Adjacent peripheral columns share a midpoint ray for shading and clipping. The two outermost columns on each side remain independent to catch narrow jambs. Each column stores a wall stop with counts and up to five counter hits. Guards evaluate these hits and the two lintels at their own depths before the next scenery pass. On software targets the player tile stream then reuses the build page’s portal array. When aiming, the renderer saves the rays before that upload. On GBA they remain in place until HUD composition.

The [laser](../system/Hud.cpp) interpolates reciprocal camera depth from the muzzle to the projected aim. Each sample tests the wall stop, lintels, low cover and plane depth. Fragments split at actor depths and enter OAM beside the corresponding billboard, preserving transparent edges and affine matrix slots. The hit glyph tests its center. A sky miss uses the full fade range and skips the glyph. The shot trace remains independent of camera visibility.

Each of the 120 scenery columns records the visible vertical interval at the player's depth and the exposed rail or stair surface. The four-byte records occupy 480 bytes of zero-filled EWRAM and survive runner uploads. [Contacts](../game/render/Contacts.cpp) use these bounds to shade only the intersecting tile rows, after the raster has copied any shared stripe. A nearer wall closes the interval, a lintel lowers its upper edge and a counter raises its lower edge. If the counter extends behind the player, only the tread up to the player plane can mask it. The method supports floor-connected cover and overhead lintels with a single unobstructed interval per ray.

After actor sorting and mosaic alignment, the renderer loads the runner code and [projects those intervals](../game/render/RunnerClip.hpp) through the final OBJ matrix. The affine object omits any texel shared with a hidden pixel. The repair pass walks inward from each boundary until it meets an intact sample. It emits only the visible ink as 8×8 screen tiles, pairing pixels during a pan. [Sprite admission](../game/render/Sprites.cpp) charges the same row, OAM and tile budgets as the other actors and inserts these fragments next to the parent without shifting matrix coefficients. If a budget fills, any remaining edge pixels stay transparent. The plane pass assigns window halfwords directly to avoid a ten-byte library copy for every scanline.

The [tile stream](../system/RunnerTiles.hpp) caches complete and blank tiles by dictionary offset. Partially masked tiles must be rewritten. The maximum is 2,048 bytes per bank per frame. Measure actual uploads with the [release replays](testing.md#compare-the-two-targets). Each nonempty repair tile adds 32 bytes, one OAM entry and eight row cycles.
