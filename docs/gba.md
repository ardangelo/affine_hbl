# GBA memory and publication

## Time budget

One refresh takes 280,896 CPU cycles. A two-refresh interval gives 561,792 cycles for input, simulation, rendering, transfers and interrupts together. [video::waitForPublication](../system/Video.iwram.cpp) waits for VBlank and counts refreshes already spent on the frame. A late frame waits for the next available VBlank. The measured baseline is [here](testing.md).

## Buffer ownership

The GBA multiboot image and zero-initialized storage share 256 KiB of EWRAM. These Doorway sizes include both slots where applicable. Each distinct pair of transposed side elevations costs 8,192 bytes. Joined strips require their own remaps. Reserve at least 20,480 bytes for the temporary boot block and tilemap when copying software faces. Each cached software chamber adds 192 bytes per texel of face width. A joined jamb adds its own transposed copy. The compiler sorts copies by character block so boot decodes each needed block once. Each projected sector costs 800 bytes. Four slots suffice even for a longer chain. A cached projection must match the sector, entrance, clip range and camera projection.

| Storage | Bytes | Lifetime |
| --- | ---: | --- |
| `textures::storage` | 77,824 | Boot unpacking scratch becomes persistent sidewall and portal textures. |
| `frames::objBuffers` | 32,840 | Two OAM pages with wall, actor and aperture payloads. Retain the wall prefix for reuse. |
| `frames::buffers` | 13,848 | Two affine, window and visibility pages. The displayed one remains read-only. |
| `frames::depthBuffers` | 2,576 | Geometry slot depth for actor clipping, including reused views. |
| `frames::lightingBuffers` | 1,288 | Per-geometry-slot layer lighting. |
| `frames::paletteBuffers` | 7,084 | Two independent palette pages containing BG controls, gate shades and blend effects. |
| `frames::paletteLightingBuffers` | 1,288 | Previous lighting keys for each palette slot. A palette can outlive a geometry swap. |
| Projected sectors | 3,200 | Cross-frame geometry cache. |
| `workspace::storage` | 1,600 | Doorway shares space between geometry, wall strips, portal columns and actor clipping. Extended maps can need extra path records. Never read by an interrupt. |

Extended profiles add an eye key and one 64-bit row mask per opening to each OBJ page. Each mask is two 32-bit words. Doorway uses the compact page.

The geometry build slot and display slot alternate. If lighting matches the displayed geometry, the palette index stays put. Otherwise [Game::Render](../game/Game.iwram.cpp) updates the other palette page, comparing rows with that page's own history. A page's effects occupy part of the reserved palette space. [Frame.hpp](../game/render/Frame.hpp) asserts the row and page ABI. The remaining padding is still reserved.

The geometry and sprite code overlays also run sequentially. [RenderCode.hpp](../system/RenderCode.hpp) loads `.iwram0` or `.iwram1` into one address range. A stationary view can skip the geometry overlay. IRQ code, shared helpers and `World::Render` must remain callable during either pass. The project limits the peak address to 28 KiB above the IWRAM base, leaving the remaining region for the stack and system use.

## From pages to registers

VBlank installs the selected indices and programs row zero. The handler can rearm the displayed pages when a frame repeats. A new object page uploads active OAM attributes, extra interleaved matrix coefficients, streamed tiles, the portal page and active gate palettes. It disables leftover entries from the prior frame. DMA3 is available for tile uploads before the window stream resumes.

| HBlank stream | Start register | Halfwords per row |
| --- | --- | ---: |
| DMA0 | BG2PA through BG3Y | 16 |
| DMA1 | BG2CNT and BG3CNT | 2 |
| DMA2 | BLDCNT, BLDALPHA, BLDY | 3 |
| DMA3 | WIN0H through WININ | 5 |

For visible row `vcount`, HBlank transfers slot `vcount + 1`. Slot 160 terminates the last transfer. Preserve 16-bit stores to VRAM. Use the [typed register facade](../register.hpp).

## OBJ budgets

There are 128 entries, 32 affine matrices and 1,210 OBJ cycles per row. Each affine entry costs 10 plus twice its width, and a plain entry costs its width. Matrix parameters occupy every fourth halfword of four consecutive entries.

The 32 KiB OBJ tile region starts with 13,632 bytes of actor art and shadow shapes. Wall and actor streams reserve up to 6,144 bytes each, leaving 6,848 bytes outside these reservations. BG aperture tiles use a separate area. [Objects.hpp](../game/render/Objects.hpp) checks the end of the streamed region.

## Link contract

Use freestanding C++17. Keep allocation static, construct into existing storage and use fixed-point math. Avoid dynamic project initialization, heap allocation, exceptions, RTTI, iostreams, floating-point runtime and 64-bit compiler helpers. The link audit verifies symbol placement and overlay load and run ranges. Read `iwramPeakBytes` for the actual occupied address range including resident data. `iwramBytes` accounts for code and the larger overlay.
