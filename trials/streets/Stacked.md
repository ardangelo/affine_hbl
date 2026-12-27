# Stacked cars on cartridge

This trial compares the [four-car build](Cars.md) with `a4fade5` on `scenery-materials`. The default Spectrum cartridge is 683,504 bytes. The silent multiboot ROM is byte-identical to the four-car release.

## Reviewing the turns

The videos pair the two cartridge releases in mGBA. Each pair uses the same input and displayed frame number. Matched.mp4 repeats the previous Cover.mp4 edit at quarter speed. At 00:20 both videos show Park frame 0672. Turns.mp4 isolates four approaches at quarter speed. Play.mp4 runs the street portions of all six comparisons at the game's native cadence. The comparisons are silent.

| Replay | Frame | What to watch |
| --- | --- | --- |
| [Park](park.json) | 0633 | The camera turns past the taillight. The trunk meets the rear window behind the bumper. |
| [Park](park.json) | 0672 | The trunk remains visible between the crouched runner and the rear glass. |
| [Front](front.json) | 0669 | The longer hood separates the headlights from the windshield while the runner aims. |
| [Row](row.json) | 0679 | The roof, window band and both decks are visible from the side. |
| [East](east.json) | 0699 | Watch the rear window as the runner moves to the shoulder. |

## Geometry and tradeoffs

The lower box reaches 2.5 units above the ground. The cabin reaches 4 units and sits two units in from the rear bumper and three from the front. These dimensions come from the existing shot trace. For each ray the renderer projects the body, finds the cabin entry and exit, then fills the visible hood, trunk and roof. A ray that misses the cabin sees the deck to its far edge. The glass uses a crop of the original paint. The flat panels use two paint tones and a contact shadow. The runner and guard masks use the top of the resulting column.

The cartridge chooses one detail level for each whole car. It draws both boxes when the center is within 12 units of the eye and its lateral offset is less than twice its forward distance. Distant and peripheral cars keep the old silhouette. A transition can be visible on approach. The same 60 rays cover the parking section, so edges still step by four screen pixels. Windows are opaque and each ray resolves one car. Movement, cover and shot rules are unchanged.

## Performance

The cartridge keeps the car loop and fixture painting in the turn overlay and reuses each ray's axis reciprocals across wall and rail intersections. The link audit checks the hot loops. Peak IWRAM headroom remains 36 bytes after reserves.

[Measurements](stacked.csv) cover 22 cartridge routes. All 11,521 release intervals took two refreshes in mGBA, or 29.86 fps. A separate probe peaked at 532,864 preparation cycles. The stress sweep recorded 20,884 two-refresh intervals across 96 paths. Status matched multiboot on 11,543 simulation ticks. Physical hardware was not tested.
