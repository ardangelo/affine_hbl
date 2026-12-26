# Last Copy · Descent trial

The first two turns lead to a service ramp, a second ramp into the café and a flight of ten steps to the shop. Stay on the right at first, cut left past the café, then run down the center of the stair. Sprint over the first lip to drop onto the landing, or walk across it to follow the ramp. The walkable floor drops 5½ world units in total. You can come back up along the same path.

Hold R and look downhill, then press B+Down after releasing aim to see the upper landing. The laser intersects the inclined floor and the vertical risers. To test the reverse crossing, run the geometry trial’s retrace input against this cartridge.

```sh
make -j4 CART=1 main.gba check-gba-link
python3 tools/capture_route.py trials/elevation/descent.json build/gba-cart/main.gba build/review/descent
python3 tools/capture_route.py trials/geometry/retrace.json build/gba-cart/main.gba build/review/retrace
```

The floor profile, guards, sight lines, physical camera and radio share the same world height. This stage keeps the earlier wall art so the floor projection can be reviewed separately.
