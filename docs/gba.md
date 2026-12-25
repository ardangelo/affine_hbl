# GBA memory and publication

## Time budget

One refresh takes 280,896 CPU cycles. A two-refresh interval gives 561,792 cycles for input, simulation, rendering, transfers and interrupts together. [video::waitForPublication](../system/Video.iwram.cpp) waits for VBlank and counts refreshes already spent on the frame. A late frame waits for the next available VBlank. The measured baseline is [here](testing.md).

## Buffer ownership

The multiboot payload and zero-fill share 256 KiB of EWRAM. The shop uses 230,964 bytes in total, including a 172,628-byte payload. The padded file occupies 172,640 bytes and 31,180 bytes of EWRAM remain free. The link audit measured 28,592 bytes of peak IWRAM, leaving 80 bytes within the project limit. The [earlier measurements](memory-results.md) cover the castle. The main allocations below include both slots where applicable.

| Storage | Bytes | Lifetime |
| --- | ---: | --- |
| `textures::storage` | 8,192 | Transposed shop elevations. |
| `frames::storage` | 36,412 | Packed graphics during boot. The same bytes hold the live pages after upload. |
| `frames::buffers` | 13,848 | Two affine, window and visibility pages. The displayed one remains read-only. |
| `frames::lightingBuffers` | 1,288 | Per-geometry-slot layer lighting. |
| Shop columns | 28,352 | 435 unique 64-byte columns plus a 512-byte counter. Includes 145 additional filtered columns. |
| Column offsets | 1,792 | 896 halfword offsets in the payload. The stage checker retains logical panel identity even when the samples match. |
| Visibility | 480 | Lintel, separate counter limits and room mask for each of 120 rays. |
| Projected sectors | 1,056 | Compiled edge pool and three cache records. Each slot reserves the longest boundary that can occupy it. |
| `workspace::storage` | 1,616 | Serial scratch for geometry, wall strips, portal columns and actor clipping. Extended maps can need extra path records. Never read by an interrupt. |

[Textures.cpp](../game/assets/Textures.cpp) extracts CPU textures before video setup. Profiles with software chamber copies reserve temporary character block and tilemap storage in that region. The shop needs no copies. The video driver uploads the remaining streams before enabling interrupts. Placement construction then starts the lifetime of `frames::storage.live`. A gameplay reset must retain the decoded data. A fresh boot reloads the image.

Doorway's live allocation contains two OBJ pages with reusable walls and apertures (20,608 bytes), two depth pages (2,576), two palette pages (7,084) and one fragment staging area (6,144). Budget the larger of packed graphics and live storage. When the live pages are larger, the linker includes the union's zero tail in the transmitted file. Keep this cost in the multiboot audit.

Extended profiles add an eye key and one 64-bit row mask per opening to each OBJ page. Each mask is two 32-bit words. Doorway uses the extended page. The current straight has at most one visible opening and needs no streamed views of distant rooms.

The geometry build slot and display slot alternate. If lighting matches the displayed geometry, the palette index stays put. Otherwise [Game::Render](../game/Game.iwram.cpp) updates the other palette page, comparing rows with that page's own history. A page's effects occupy part of the reserved palette space. [Frame.hpp](../game/render/Frame.hpp) asserts the row and page ABI. A copy of the 644-byte lighting history fits at an aligned address in each palette page's reserved space. The history follows the palette index independently of the geometry index.

The geometry and sprite code overlays also run sequentially. [RenderCode.hpp](../system/RenderCode.hpp) loads `.iwram0` or `.iwram1` into one address range. A stationary view can skip the geometry overlay. IRQ code, shared helpers and `World::Render` must remain callable during either pass. The trig tables reside in EWRAM. The shop keeps `appendWalls` resident to reduce the cost of pitched views near doors. The actor overlay contains the sprite writer and calls the resident scanline allocator. The project limits the peak address to 28 KiB above the IWRAM base, leaving the remaining region for the stack and system use.

The [shop turn](architecture.md#shop-turn) and profiles using [rolling turns](architecture.md#optional-rolling-turns-in-private-fixtures) load a third overlay, `.iwram2`, at the same execution address. The [tile reader](../system/TurnBackground.hpp) reads the immutable tilemap and character data directly from VRAM after upload. Keep both regions stable for the lifetime of the cache. Only the uncached comparison builds copy the data into EWRAM. The shop prepares texture columns at startup. A 4 KiB constant table maps each triple of vertical palette indices to the nearest opaque wall color. The additional plane tiles use free slots in character blocks 0 to 2 with common tile IDs. They require no extra VRAM or per-frame uploads. Both bends, all three rooms and the live actors use the same projection every frame. Rolling turns can also sample the pending page's portal words and actor fragments. Reload the correct phase from resident code before calling its kernels. Run the link audit with `--turn-overlay` for these builds. The peak IWRAM calculation uses the largest overlay, while all three load images count towards EWRAM.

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

Doorway reserves 570 boot tiles (18,240 bytes) for the guards, player poses and shadow shapes. Wall and actor streams reserve 192 tiles each. The [HUD](../system/Hud.cpp) uses 68 tiles, leaving two of 1,024 tiles free. It reserves 64 OAM entries and 128 cycles per row. A four-strip backdrop limits HUD use to 104 cycles per row, allowing four doubled actor boxes. The palette and HUD allocation require a profile without joined strips. The neon sign lives in the BG gate, with its lettering driven by a single palette write on publication. Compare the [renderer reservations](renderer.md#sprites) with published OAM in `make shop-mgba`.

## Link contract

Use freestanding C++17. Keep allocation static, construct into existing storage and use fixed-point math. Avoid dynamic project initialization, heap allocation, exceptions, RTTI, iostreams, floating-point runtime and 64-bit compiler helpers. The link audit verifies symbol placement and overlay load and run ranges. Read `iwramPeakBytes` for the actual occupied address range including resident data. `iwramBytes` accounts for code and the larger overlay.

## Asset budgets

Run `python3 tools/renderer_budget.py` for a read-only report or `make generate` to rebuild and see each packed stream, boot and live page overlap, common BG tile IDs, static OBJ tiles, both streams and the HUD. Only the boot bytes exceeding the live pages increase the union size, rounded to its alignment. Boot spare space expires at video initialization. The generator rejects OBJ overflow before linking. The GBA build checks the reported page size, HUD count and stream capacity against the engine.

The product target `make check-gba-link` requires 24 KiB free for future audio. Set `EWRAM_RESERVE` in bytes to test another allowance. Private profiles default to zero. This budget leaves bytes free without allocating a placeholder buffer. The audit also checks the padded image and the peak IWRAM overlay independently.

### Multiboot savings with the existing artwork

| Release build | Before (50691bc) | Shared columns | Bytes saved |
| --- | ---: | ---: | ---: |
| Padded file | 159,504 | 155,952 | 3,552 |
| Payload before alignment | 159,504 | 155,940 | 3,564 |
| Zero-fill | 87,844 | 58,336 | 29,508 |
| Total EWRAM | 247,348 | 214,276 | 33,072 |
| Peak IWRAM | 28,528 | 28,528 | 0 |

The compiler filters the terminal and side elevations vertically, then shares identical columns across all faces and distances. It preserves all 64 sample positions. Each extra distinct column costs 64 live bytes. Each logical column costs two bytes for its offset. The far band now adds 9,280 bytes of samples and 704 bytes of offsets. Previously it required 22,528 sample bytes and a 4,096-byte filter table. The floor and ceiling still use 10 common IDs, leaving 51 available.

The boot decoder unpacks the columns and counter directly into their final storage. Their 6,372-byte stream brings packed graphics to 23,702 bytes. Another 12,710 bytes of startup data fit before the union grows. Only assets consumed before video initialization can use that space. The compressed size depends on the art.

Before the player upgrade this left 23,292 bytes of persistent EWRAM after the audio allowance. The 32 KiB OBJ area has only two spare tiles after 570 static tiles, 384 stream tiles and 68 HUD tiles. The 64×64 player reuses existing slots. The reserve covers memory only. Recheck timing when adding a mixer or new uploads.

### Gameplay player

The [64×64 player](../trials/runner64/README.md) adds 16,880 bytes to the linked build including 13,536 bytes of shared tiles and 2,432 bytes of pose maps. The shared column sampler subsequently saved 192 bytes of code, leaving 6,604 bytes after the audio allowance. Two 64-tile banks occupy OBJ slots 256–383. Keep the inspection spawn and all other actors outside these slots. The current projection uses one doubled OBJ costing 266 row cycles. The builder writes changed tiles to the inactive bank, then publishes that bank through OAM. One render per publication is required. On desktop and Wasm the folded view reuses the idle portal storage on each page.

The separate [facing wall trial](../trials/wall-detail/README.md) uses the same player. The revised 384×128 panels and 96×64 distance mip use packed columns and reuse the inspection elevations. This leaves 9,276 bytes after the audio reserve.
