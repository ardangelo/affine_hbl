# Aiming down the sights

Review patch based on the integrated laser build at `18714b8`. Hold R, steer left past center, and bring the aim back to the right. Use A to fire. On the browser build, use C for aim, arrows to steer, Z to fire and Enter to change equipment while paused.

The Blender export records the projected sighting eye and the grip after posing. Each gun has nine angles from 0 to 88 degrees in the image plane, with separate recoil poses. There are five views plus a single rail rise. The close crop keeps the sighting eye at the same source pixel as the pose changes. The camera moves across the shoulder over eight tics. The sprite reflects as the projected shot crosses the eye.

The engine selects a pose by the projected contact angle. A small affine correction takes up the remaining angle. It is capped at about 10.6 degrees, and a silhouette clipped by scenery uses the closest pose alone so the occlusion mask stays valid. Very close contacts shorten the drawn weapon. Both gun and laser advance along a single line to the existing gameplay hit. The shot simulation, aim controls and stationary movement rules are unchanged.

## Captures

The four boards use actual 240×160 mGBA frames at 2× integer magnification. Frame numbers start at zero. The comparison uses the same inputs on both builds. Color fades as damage accumulates.

The eleven release replays recorded 2,391 consecutive two-refresh intervals across the runs. The highest preparation time on the separate timing build was 532,864 cycles in the Gallery. A GBA refresh lasts 280,896 cycles. The cartridge is 368,928 bytes, down from 492,336. The complete build still exceeds the multiboot memory limit.

## Reproduction

Run `make generate`, `make check`, `make main.gba check-gba-link`, `make shop-mgba` and `python3 trials/laser/verify.py`. The shot tests check the projected grip, bore, red beam and terminal dot in the actual object data with the HUD on and off.

For each JSON here, run `python3 tools/capture_route.py trials/sight/pistol.json build/gba-cart/main.gba build/review/pistol` with the appropriate name. Also capture `trials/laser/gallery.json` as gallery. Repeat the three weapon recordings on the parent cartridge with its ELF, storing them under old-pistol, old-rifle and old-shotgun. Run `python3 trials/sight/boards.py` with ImageMagick and Fontconfig installed to assemble the comparisons under `build/boards`.
