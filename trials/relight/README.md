# Relight · Market elevations and pools of light

This patch builds on the merged Panorama map. Follow the standard controls. Cross the DVD doorway, look right at the merchandise stacked around the counter, and follow the aisle to the truck. Walk back past the other end to see the rear elevation. Check the crate faces in the cold room.

## Art pipeline

The 320 × 96 indexed sheet in gfx/lava-castle/market/lamps.png is sufficient to rebuild. Index zero preserves the backdrop painted behind each elevation. The Python compiler enforces the dimensions, palette range and opaque final wall samples.

To rebake, supply the original local L01.blend in build/kl2. From this checkout run the following.

```sh
blender -b build/kl2/L01.blend --python-exit-code 1 -P trials/relight/render.py
python3 -m trials.relight.reduce
make generate
make -j5 main.gba check-gba-link
make panorama-test
```

The temporary scene links the selected meshes from the supplied file into an orthographic light rig. Area lights simulate the overhead tubes, sign spill and a cooler rim. The reducer samples these passes in the aspect ratio used by the existing half-width wall columns. It reserves five cells for the truck front and rear, shelf, counter and crate. The extra Blender views are for art review. There is no Blender runtime dependency.

Three new plane tiles form a light pool across the walkway. The palette keeps a dark outline on actors and lifts cool highlights on fabric and skin. The same maps, texture density, run-time rendering, aim and animation code are used for both versions. This trial spends three of the five remaining common plane tiles.

## Reading the comparison

The left column in the review montage is Panorama and the right column is Relight. Both columns are release ROM captures from the same controller inputs. The changes improve the contrast of most actor edges, especially in the stalls. Some café details still compete with the jacket. The repeated planes can make the floor pattern quite regular.
