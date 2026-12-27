# Doorway scenery review

The five Spectrum cartridge builds are cumulative. Compare consecutive numbers to isolate one change. The controls are the starting cartridge and the unchanged silent multiboot from `da8ad8d`. Both controls use the same authored route as the trials.

| ROM | Commit | Bytes | Main change |
| --- | --- | ---: | --- |
| Original.gba | da8ad8d | 865,552 | Starting Spectrum cartridge |
| 01-Shutters.gba | c69022f | 648,912 | Align the shutter posts and direction plates to the 21 solid partitions. Remove the painted truck, stairs and café display. |
| 02-Sidewalls.gba | 3263e54 | 582,800 | Use four repeating 64 × 128 side elevations. Filter across the wall and down to 64 rows when receding. |
| 03-Fixtures.gba | 8fe38c5 | 588,432 | Project a lightbox on the kiosk and a condenser on the street meter wall. Both use the same clipped box renderer. |
| 04-Materials.gba | 0655f78 | 632,848 | Add baked timber, metal and concrete. Switch to the filtered wall earlier while keeping the arrow core intact. Simplify the courtyard exit. |
| 05-Roof.gba | ce7f00a | 633,072 | Double the square texel density on the near rooftop before the first bend. Includes the return-vault timing fix following 2aa5e6e. |
| Longplay.mb.gba | da8ad8d | 232,176 | Byte-identical multiboot control |

## Compare the same game frames

The silent review videos and sheets use numbered mGBA display flips on `wayfinding/avenue`. Each full replay has 839 frames at two refreshes per frame. The ROMs retain their normal audio settings.

| Avenue frame | What to check |
| --- | --- |
| 0032 | Compare 04 and 05 at the bottom edge. Rib spacing stays fixed while bevels and fasteners gain definition. |
| 0163–0175 | Compare 02 and 03 just below the health display on the left. The lightbox disappears quickly on a sprint. |
| 0195 and 0221 | Compare 02 and 04. The richer timber has clearer joints, but its grain competes with the silhouette more than the plain slats. |
| 0285 | Look for a readable left arrow and a clear opening at the former stair mural. |
| 0412 and 0546 | Check actor separation and the loss of local shop detail on the simplified walls. |
| 0720–0748 | Look above the lane for the condenser. Watch its return change width as the camera moves. |
| 0750 and 0828 | Check the former truck wall and the exit at close range. |

## Limits and measurements

- The facing walls keep the existing 192 × 128 source and 96 × 64 filtered level. The higher density is on the nearby sidewalls and roof. Repetition is more visible in long stretches of market and street.
- The sidewall bakes used Blender's fallback color management after a local OpenColorIO version mismatch. The final indexed images carry the ink values used by the engine. The source kit preserves the intermediate renders.
- The two fixtures have no gameplay state, collision or cover. They are small on the normal route. A closer sign and a roof condenser cost too much during turns.
- The high-density roof patch uses vacant map cells and the native ground bank. A scanline only switches when both endpoints fit. The pass covers at most the bottom 40 rows. Extending it through the bend missed the 4,000-cycle audio reserve test at return-vault tick 170.
- [Route timings](timings.csv) record 8,643 release intervals per trial on 18 routes. The independent instrumented runs supplied peak preparation cycles. The largest final peak was 531,328 cycles in laser/gallery. The link audit left 36 bytes of peak IWRAM margin. These are emulator measurements.
- The final cartridge and multiboot matched all 8,661 simulation ticks. The 96-path stress replay produced 20,884 two-refresh intervals. The two controls and all five trial ROMs have checksums in the review package.

To reproduce a stage, use its commit, regenerate the assets, then run `make cartridge multiboot`, `make test-cartridge` and `make test-parity`. Use the default Spectrum build for comparisons. Run `make shop-mgba` for the audio reserve and return-vault checks before accepting a placement or LOD change.
