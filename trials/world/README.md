# Last Copy · Roofline to DVD shop

The objective is to reach the back counter. The route is continuous in both directions. The rooftop lookout, mechanic and chief can be evaded. A fourth guard covers the café and a fifth covers the DVD rack. The screen says AREA CLEAR for a local fight and SHOP REACHED at the back counter. Your health can drop to one during testing. You can keep exploring after either message.

## Play

- Tap A near each ventilation unit to take cover. Release A and then hold Up+A to vault.
- Hold R to lean and aim. Steer with the D-pad, fire with A and release R to tuck back in. A in cover without R blind fires. Use Left or Right with A at a paired jamb to cross the opening.
- Keep right past the service fans. Use the café island for cover, then go left at the awning. Pass the market stall on its right and run down the center of the stairs. Follow the DVD sign right and pass either side of the center rack.
- B+Down turns around. Down exits cover. After a knockdown, crawl with the D-pad and press A to recover. Select pauses for weapon changes.

In the browser use Z for A, X for B, C for R, Shift for L and Enter to pause. The cartridge includes audio.

## Recordings

The inputs are unmodified controller presses, beginning at the title. The timing tool saves one picture per game tic. Run from the project root.

```sh
make -j4 CART=1 main.gba check-gba-link
make -j4 CART=1 BENCHMARK=1 build/gba-bench-cart/main.gba
for path in world/fullclear world/assault geometry/retrace; do
    python3 tools/capture_route.py "trials/$path.json" build/gba-cart/main.gba "build/review/$path"
    python3 tools/capture_route.py "trials/$path.json" build/gba-bench-cart/main.gba "build/review/$path" --measure
done
```

Fullclear takes the rooftop fights and uses both lower corners to aim from cover. Assault sprints past the first three guards. Retrace leaves all five alive and returns upstairs. The browser replay checks that the round trip visits all seven districts and preserves the five guards. The renderer tests check injured and defeated guards across both boundaries.

The two roof bends and 12-tic about-face retain the engine’s existing doubled sampling. During angled turns a slope uses the center ray and tread accents resume on the straight. The sky, signs, windows and shelf details are painted into surfaces. The vents, gates, seven partitions, slopes and stairs participate in combat and movement.
