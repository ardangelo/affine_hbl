# Last Copy · Geometry trial

Based on the reviewed sights build. This cartridge tests the shape of the route on the existing materials and flat floor. The retail art, height changes and encounter progression are separate stages.

At each low rail press A to take cover, release it, then press Up+A to vault. Head through both bends. Beyond the shutter stay right of the service building and café island, then cut left before the wall ahead. Pass between the market stalls and stair enclosure. The shop entrance is on the right. Try both aisles around the freestanding rack. B+Down turns around.

At a corner press A to tuck in, slide with the D-pad and hold R to lean out. Release R before tapping A for blind fire. Down detaches. A cross-gap move is available only at the paired doorway. In the browser use Z for A, X for B, C for R and Shift for L.

## Replaying the trial

Run these commands in the repository with the cartridge and mGBA toolchain available.

```sh
make -j4 CART=1 main.gba check-gba-link
python3 tools/capture_route.py trials/geometry/retrace.json build/gba-cart/main.gba build/review/retrace
python3 tools/capture_route.py trials/geometry/kiosk.json build/gba-cart/main.gba build/review/kiosk
```

The retrace input reaches the end wall and comes back to the second rail. The kiosk input tests cover at both corners of one island, a turn and incoming fire. The test suite also exercises both approaches to every solid, sight lines along open edges, pursuing guards and camera clearance.

The geometry build targets a cartridge. The full sprite bank, audio and rendering code exceed the multiboot memory limit.
