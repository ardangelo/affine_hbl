# Main face and explicit far LOD

Both trials use the rectangular glass band from the original sedan artwork. The near view projects an inset cabin, two decks and a roof. The multiboot texture now uses 96 × 32 samples across the three faces, up from 48 × 16. The two builds share the compact wall loop and reuse both axis reciprocals per ray.

| Comparison | Cartridge | Multiboot | Multiboot EWRAM left after reserves |
| --- | ---: | ---: | ---: |
| Previous | 683,680 B | 233,792 B | 1,292 B |
| A · Angular | 683,328 B | 234,912 B | 164 B |
| B · Facing | 683,104 B | 234,704 B | 372 B |

The previous releases are [Smooth](Smooth.md) and the [four-car multiboot](Cars.md). A is the explicit far LOD at `1985160`. Its review multiboot was rebuilt with the same light level as B (124 instead of 112). A paints both visible faces at distance and uses a separate outline table. Its depth weight depends on radial distance, zoom and view angle.

B is `c04c640`. All four parked cars run across the road. At 18 units or more along the street, only the main long face is painted. The end grows from the visible corner over the next four units. The same weight moves the roof, glass and deck edges. At 14 units the car has full depth, even when looking sideways or passing the edge of the frame. This removes the outline table and avoids collapsing a nearby roof during a turn. A can show more of the end at a distant diagonal. B can look narrower there. Both still use four-pixel steps in the parking area.

## Review

Compare.mp4 shows all six releases at quarter speed. Play.mp4 runs at native cadence. Trials.mp4 enlarges the two experiments. Each panel uses the same displayed frame number from the same mGBA input sequence. These are silent comparisons. Cartridge ROMs retain their audio.

- [Approach](approach.json) walks toward the first bay, backs away and returns. Compare frames 620, 632, 679 and 690. All six releases took two refreshes for each of the 759 intervals.
- [Park](park.json) frame 633 shows the trunk and rear glass. Compare the previous multiboot with either trial.
- [Row](row.json) frames 709–715 show the close peripheral pass. Watch the roof on the right.

[Timing data](facing.csv) cover 22 routes for each of the four trial ROMs. Each recorded 11,521 two-refresh intervals in mGBA, or 29.86 fps. Separate probes peaked at 530,880 cycles on A cartridge, 530,944 on B cartridge and 530,816 on both multiboot builds. Both multiboot builds leave 88 bytes of fast RAM after reserves.

B matched gameplay status between targets for 11,543 ticks. Relative to the previous cartridge, the six street comparisons changed only guard marker coordinates and visibility as the painted edges moved. The actor mask follows the visible geometry. Shot traces and cover rules are unchanged. Both B builds passed the 96-path stress sweep with 20,884 two-refresh intervals each. Physical hardware was not tested.
