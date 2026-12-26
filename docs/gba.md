# GBA memory and publication

## Time budget

One refresh takes 280,896 CPU cycles. A two-refresh interval gives 561,792 cycles for input, simulation, rendering, transfers and interrupts together. [video::waitForPublication](../system/Video.iwram.cpp) waits for VBlank and counts refreshes already spent on the frame. A late frame waits for the next available VBlank. The measured baseline is [here](testing.md).

## Buffer ownership

The [sight trial](../trials/sight/README.md) uses 273 directional aim cells. The complete runner atlas uses 994 half-pose IDs, a 115,685-byte tile dictionary and 30,113 bytes of maps and selectors. A tile reference below 0xb000 selects a compressed halfword offset. References from 0xb000 to 0xbfff select native 4bpp tiles, avoiding decompression during rapid aim changes. Higher references mirror compressed tiles in scratch space. A compressed tile can patch at most one plain tile. Tile expansion runs in the turn overlay alongside clipping and repair.

The [Chromatic audio cartridge](../trials/chromatic/README.md) uses an 865,488-byte file, 207,060 bytes of live EWRAM and a peak of 28,636 IWRAM bytes. The original multiboot figures below are retained as a reference.

The multiboot payload and zero-fill share 256 KiB of EWRAM. The audio release uses 256,692 bytes, including a 202,548-byte payload and 54,144 bytes of zero-fill. The file pads to 202,560 bytes. The remaining margins are 5,452 bytes of EWRAM and 232 bytes below the 28 KiB IWRAM ceiling. The [silent control](#audio-reserves) measures what remains for the shared engine. The [earlier measurements](memory-results.md) cover the castle. The main allocations below include both slots where applicable.

| Storage | Bytes | Lifetime |
| --- | ---: | --- |
| `textures::storage` | 8,192 | Transposed shop elevations. |
| `frames::storage` | 37,436 | Packed graphics during boot. The same bytes hold the live pages after upload. |
| `frames::buffers` | 13,848 | Two affine, window and visibility pages. The displayed one remains read-only. |
| `frames::lightingBuffers` | 1,288 | Per-geometry-slot layer lighting. |
| Shop columns | 20,608 | Packed facing panels, filtered sides and a 512-byte counter. |
| Column IDs | 3,040 | One byte per logical column. The stage checker retains logical panel identity even when the samples match. |
| `PortalFrame::words` | 2,880 | One shared array for folded scenery intersections in zero-filled EWRAM. |
| Visibility | 1,200 | Two lintel depths and edges per ray (960), plus a pair of player row limits per ray (240). |
| Runner cache | 260 | Two banks of 64 tile IDs and the bank selector. |
| Projected sectors | 1,056 | Compiled edge pool and three cache records. Each slot reserves the longest boundary that can occupy it. |
| `workspace::storage` | 1,616 | Serial scratch for geometry, wall strips, portal columns and actor clipping. Extended maps can need extra path records. Never read by an interrupt. |

[Textures.cpp](../game/assets/Textures.cpp) extracts CPU textures before video setup. Profiles with software chamber copies reserve temporary character block and tilemap storage in that region. The shop needs no copies. The video driver uploads the remaining streams before enabling interrupts. Placement construction then starts the lifetime of `frames::storage.live`. A gameplay reset must retain the decoded data. A fresh boot reloads the image.

Doorway's live allocation contains two OBJ pages with reusable walls and aperture metadata (21,632 bytes), two depth pages (2,576), two palette pages (7,084) and one fragment staging area (6,144). Budget the larger of packed graphics and live storage. When the live pages are larger, the linker includes the union's zero tail in the transmitted file. Keep this cost in the multiboot audit.

Extended profiles add an eye key and one 64-bit row mask per opening to each OBJ page. Each mask is two 32-bit words. Doorway uses the extended page. The current straight has at most one visible opening and needs no streamed views of distant rooms.

The [asset compiler](../tools/generate_demo_assets.py) selects shared ray storage only for folded shop profiles with a noncompact layout and zero writable portal tiles. Each GBA page retains its own view, masks and cache key. Replacing two 3,072-byte pixel arrays with one 2,880-byte scratch array saves 3,264 bytes of storage. Compact layouts can upload tiles independently of the graph tile count, so they keep both arrays. Streamed graph profiles, SDL and Wasm also keep page-local pixels.

The geometry build slot and display slot alternate. If lighting matches the displayed geometry, the palette index stays put. Otherwise [Game::Render](../game/Game.iwram.cpp) updates the other palette page, comparing rows with that page's own history. A page's effects occupy part of the reserved palette space. [Frame.hpp](../game/render/Frame.hpp) asserts the row and page ABI. A copy of the 644-byte lighting history fits at an aligned address in each palette page's reserved space. The history follows the palette index independently of the geometry index.

The geometry and sprite code overlays also run sequentially. [RenderCode.hpp](../system/RenderCode.hpp) loads `.iwram0` or `.iwram1` into one address range. A stationary view can skip the geometry overlay. IRQ code, shared helpers and `World::Render` must remain callable during either pass. The trig tables reside in EWRAM. The folded shop keeps `appendWalls` resident. The strip writer and both column samplers execute from the geometry overlay when inspecting the unfolded profile. Maps without joined strips omit the seam calculation and drawing code. The actor overlay contains the sprite writer and calls the resident scanline allocator. The project limits the peak address to 28 KiB above the IWRAM base, leaving the remaining region for the stack and system use.

The [shop turn](architecture.md#shop-turn) and profiles using [rolling turns](architecture.md#optional-rolling-turns-in-private-fixtures) load a third overlay, `.iwram2`, at the same execution address. The [tile reader](../system/TurnBackground.hpp) reads the immutable tilemap and character data directly from VRAM after upload. Keep both regions stable for the lifetime of the cache. Only the uncached comparison builds copy the data into EWRAM. The shop prepares texture columns at startup. The asset compiler filters distant colors in RGB555 before packing the columns. The additional plane tiles use free slots in character blocks 0 to 2 with common tile IDs. They require no extra VRAM or per-frame uploads. Both bends, all three rooms and the live actors use the same projection every frame. Rolling turns can also sample the pending page's portal words and actor fragments. Reload the correct phase from resident code before calling its kernels. Run the link audit with `--turn-overlay` for these builds. The peak IWRAM calculation uses the largest overlay, while all three load images count towards EWRAM.

The optional `TURN_CROWD` profile runs sprite classification in the actor overlay. Portal clipping, path setup and screen-tile repair run from `.ewram.slow` and remain callable while the overlay is live. Pass `--crowd` to the link audit to verify these placements. Admission history belongs to the view and advances across alternating pages. The [crowd tests](../trials/kl2/README.md#sixteen-actors-in-the-first-room) measure intentional omissions separately from hardware drops.

## From pages to registers

VBlank installs the selected indices and programs row zero. The handler can rearm the displayed pages when a frame repeats. A new object page uploads active OAM attributes, extra interleaved matrix coefficients, streamed tiles, the portal page and active gate palettes. It disables leftover entries from the prior frame. DMA3 uploads the wall prefix and actor fragments consecutively before the window stream resumes. A repeated VBlank keeps the previous tiles in VRAM, so the next build can overwrite the fragment staging area. SDL and Wasm retain complete page-local copies.

| HBlank stream | Start register | Halfwords per row |
| --- | --- | ---: |
| DMA0 | BG2PA through BG3Y | 16 |
| DMA1 | BG2CNT and BG3CNT | 2 |
| DMA2 | BLDCNT, BLDALPHA, BLDY | 3 |
| DMA3 | WIN0H through WININ | 5 |

For visible row `vcount`, HBlank transfers slot `vcount + 1`. Slot 160 terminates the last transfer. Preserve 16-bit stores to VRAM. Use the [typed register facade](../register.hpp).

## OBJ budgets

There are 128 entries, 32 affine matrices and 1,210 OBJ cycles per row. Each affine entry costs 10 plus twice its width, and a plain entry costs its width. Matrix parameters occupy every fourth halfword of four consecutive entries.

Doorway reserves 458 boot units (14,656 bytes) for the guards, player poses and shadow shapes. [Chromatic](../trials/chromatic/README.md) uses 304 units for 8bpp scenery and preserves the 192-unit actor stream. Each unit is 32 bytes. The [HUD](../system/Hud.cpp) uses 68 tiles, leaving two of 1,024 tiles free. It reserves 64 OAM entries and 128 cycles per row. A four-strip backdrop limits HUD use to 104 cycles per row, allowing four doubled actor boxes. The folded view can borrow up to five 8-cycle slots on rows 16–131. Before drawing the HUD, the renderer charges back only the slots actually needed on each row. The palette and HUD allocation require a profile without joined strips. The neon sign lives in the BG gate, with its lettering driven by a single palette write on publication. Compare the [renderer reservations](renderer.md#sprites) with published OAM in `make shop-mgba`.

## Link contract

Use freestanding C++17. Keep allocation static, construct into existing storage and use fixed-point math. Avoid dynamic project initialization, heap allocation, exceptions, RTTI, iostreams, floating-point runtime and 64-bit compiler helpers. The link audit verifies symbol placement and overlay load and run ranges. Read `iwramPeakBytes` for the actual occupied address range including resident data. `iwramBytes` accounts for code and the larger overlay.

The [shop build](../Makefile) uses section garbage collection. Keep translation units that move their entire `.text` section through objcopy out of the split-section list. Size optimization is limited to the measured units in `SHOP_SIZE_UNITS`. Adding the HUD and follow camera to that list caused late frames on the west approach. Check that route and both turn exits after any compiler or placement change.

## Asset budgets

Run `python3 tools/renderer_budget.py` for a read-only report or `make generate` to rebuild and see each packed stream, boot and live page overlap, common BG tile IDs, static OBJ tiles, both streams and the HUD. Only the boot bytes exceeding the live pages increase the union size, rounded to its alignment. Boot spare space expires at video initialization. The generator rejects OBJ overflow before linking. The GBA build checks the reported page size, HUD count and stream capacity against the engine.

### Audio reserves

[The audio budget](../tools/audio_budget.py) applies to the silent control. `make check-gba-link` builds it alongside the release, checks both reserves and measures the actual [audio cost](audio.md#release-checks) against them. The IWRAM check uses the highest occupied address across the overlays, including gaps and data. Using just the section sizes would overstate available space by 180 bytes on this build.

| Resource | Product limit after reserving audio | Current use | Remaining for other changes |
| --- | ---: | ---: | ---: |
| EWRAM | 237,568 B | 232,552 B | 5,016 B |
| IWRAM below the 28 KiB ceiling | 27,520 B | 27,292 B | 228 B |

Keep 24,576 bytes of EWRAM, 1,152 bytes of IWRAM and 4,000 cycles per two refreshes available for audio. `make shop-mgba` checks the preparation peak and replays a separate ROM that spends the cycle allowance before every flip. See [the timing checks](testing.md#audio-budget-checks). Private profiles default to zero reserved bytes. The `EWRAM_RESERVE` and `IWRAM_RESERVE` Make variables override the respective byte counts for experiments.

### Shop columns

The [wall compiler](../tools/shop_walls.py) shares repeated vertical strips across panels. Five 384×128 panels use 184 unique columns (11,776 bytes). Their 96×64 filtered versions use 114 (3,648 bytes). Unfiltered side walls share the 8,192-byte inspection storage. The three-row side filter produces 145 unique columns (4,672 bytes including one unused nibble per row in the final pair). The hot counter loop uses another 512 unpacked bytes. Together both distance filters cost 9,056 bytes including 736 byte IDs.

The generator validates every packed ID against the original offset. The sampler reconstructs a 64-byte aligned address from the selected bank and the column pair. IDs from 192 upward in the two facing banks select the radio overlay in the audio release. The side elevations retain all 256 IDs. Each projection reciprocal from index 2 through 512 reuses the scale at twice that index. The compiler verifies the rounding, including the exceptional values for 0 and 1.

The low three bits of a reconstructed offset select 128 rows, the upper nibble and inspection storage respectively. In the audio release, bit 15 selects the separate radio texture. The unfiltered and distant facing addresses are consecutive in each panel table. Facing panels switch to the filtered level below four wall samples per unit, or below 3.2 at the Stockroom end. Side elevation thresholds are independent. There is no per-frame decompression.

The 7,546-byte column stream brings packed boot graphics to 24,354 bytes. Another 5,914 bytes fit before the live page union grows. That spare space expires at video initialization. The floor and ceiling use 58 common tile IDs, leaving 3 available.

| Silent build | Multiboot file | Total EWRAM | Free after 24 KiB audio reserve | Peak IWRAM | IWRAM margin |
| --- | ---: | ---: | ---: | ---: | ---: |
| Before changes (`50e8ef2`) | 182,192 | 233,856 | 3,712 | 28,612 | 60 |
| Wall specialization and overlay placement | 181,328 | 233,000 | 4,568 | 25,916 | 2,756 |
| Shared ray storage | 175,184 | 229,720 | 7,848 | 25,908 | 2,764 |
| Linker garbage collection | 173,648 | 228,192 | 9,376 | 25,936 | 2,736 |
| Selective size optimization | 167,360 | 221,904 | 15,664 | 25,936 | 2,736 |
| Moderate with doorway transfer and contacts | 169,024 | 223,576 | 13,992 | 26,348 | 2,324 |
| Handicam and directional runner | 182,640 | 236,712 | 856 | 28,108 | 564 |
| HUD batching and smaller actor overlay | 182,528 | 236,600 | 968 | 27,280 | 1,392 |
| Compact columns and counter spans | 177,632 | 231,704 | 5,864 | 27,280 | 1,392 |
| Four-phase runner and equipment | 181,488 | 235,560 | 2,008 | 27,292 | 1,380 |
| Lynch and two henchmen | 178,704 | 232,784 | 4,784 | 27,292 | 1,380 |
| Modeled weapon props | 177,248 | 231,328 | 6,240 | 27,292 | 1,380 |
| About-face orbit | 178,464 | 232,552 | 5,016 | 27,292 | 1,380 |

In the silent control, resident code occupies 13,432 bytes. Data and alignment add 180 bytes, including the 160-byte wall ink table. The sprite overlay sets the peak at 13,680 bytes. Geometry occupies 13,632 and the turn overlay occupies 13,124. All three load images count toward multiboot. The loader copies ten words per ARM burst and finishes with individual words up to the exact linker boundary. The rarely used repair for pitched masks extending past a doubled sprite runs from EWRAM.

The GBA HUD stores repeated glyph rows once and expands them on upload. Consecutive glyphs at the same Y share one scan of the available row budget. Changing Y commits the previous run before checking the next, so overlapping labels still compete for the same slots. The link audit checks that placement, publication and common labels stay in resident IWRAM. Menu, results and guard indicators execute from EWRAM.

The [worst measured preparation](testing.md#last-copy-on-mgba-0105) on the standard routes leaves 28,416 cycles for transfers, interrupts and audio. After the audio allowance, transfers and other interrupts share the remaining 24,416 cycles. The release audio uses 1,148 additional IWRAM bytes and peaked at 3,883 measured audio cycles per pair. Recheck publication timing with the player active whenever code placement or interrupt timing changes.

### Gameplay player

The [64×64 runner](../gfx/lava-castle/README.md#gameplay-runner) uses 157 source cells and 190 half-pose IDs. The packed dictionary uses 21,407 bytes and the sparse maps and selectors use 5,787 bytes. Carry poses combine a weapon torso with the current leg phase. Baked actions select both halves together. [RunnerArt.hpp](../game/render/RunnerArt.hpp) expands one map at a time. Row masks skip blank tiles and a second mask skips transparent groups of four pixels. The dictionary encodes frequent groups in one byte. Two 64-tile banks occupy OBJ slots 256–383. Keep the inspection spawn and all other actors outside these slots. The current projection uses one doubled OBJ costing 266 row cycles. The builder writes changed tiles to the inactive bank, then publishes that bank through OAM. One render per publication is required. On desktop and Wasm the folded view reuses the idle portal storage on each page.

Before actor admission, the folded renderer fills the ray array. The 120 columns use 80 rays on straights and 68 during turns. Adjacent peripheral columns share a midpoint ray for shading and clipping. The two outermost columns on each side remain independent to catch narrow jambs. Each column stores a wall stop with counts and up to five counter hits. Guards evaluate these hits and the two lintels at their own depths before the next scenery pass. On software targets the player tile stream then reuses the build page’s portal array.

Each of the 120 scenery columns records the visible vertical interval at the player's depth. A nearer wall closes the interval, a lintel lowers its upper edge and a counter raises its lower edge. If the counter extends behind the player, only the tread up to the player plane can mask it. The method supports floor-connected cover and overhead lintels with a single unobstructed interval per ray.

After actor sorting and mosaic alignment, the renderer reloads the turn overlay and [projects those intervals](../game/render/RunnerClip.hpp) through the final OBJ matrix. The affine object omits any texel shared with a hidden pixel. The repair pass walks inward from each boundary until it meets an intact sample. It emits only the visible ink as 8×8 screen tiles, pairing pixels during a pan. [Sprite admission](../game/render/Sprites.cpp) charges the same row, OAM and tile budgets as the other actors and inserts these fragments next to the parent without shifting matrix coefficients. If a budget fills, any remaining edge pixels stay transparent. The overlay remains loaded for the next scenery pass. The plane pass assigns window halfwords directly to avoid a ten-byte library copy for every scanline.

The [tile stream](../system/RunnerTiles.hpp) caches complete and blank tiles by dictionary offset. Partially masked tiles must be rewritten. The maximum is 2,048 bytes per bank per frame. The regular replay recorded uploads on 1,330 frames totaling 705,024 bytes with Handicam and 1,336 frames totaling 714,656 bytes with Steady. Both modes peaked at 1,600 bytes. The measured pass took up to 27,008 cycles with Handicam and 27,072 with Steady. The additional weapon routes peaked at 1,664 bytes and 27,904 cycles. These totals exclude direct combat from boot and the separate fragment DMA stream. Each nonempty repair tile adds 32 bytes, one OAM entry and eight row cycles.
