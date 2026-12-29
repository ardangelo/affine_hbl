# Character sprite art

**Design the action as a sequence of complete silhouettes.** The player should see where the weight is, what the hands are doing and which way the character is going in the time it takes to glance away from a target. At game scale a clear gap between two shapes can say more than a dozen interior details.

## Stylized physical realism

Use a performance reference to learn the character's attitude, rhythm and order of contacts. Draw for the game camera. A subtle shift that reads over many frames in a close shot can disappear when reduced to four steps. Preserve the intent even when it takes a different shoulder angle, a wider stance or a stronger lean to convey it.

1. **Find the load.** Mark the supporting foot, hand or hip on each key. Draw a line from that support through the pelvis and chest. Push the pelvis over the support on a passing step, counterturn the shoulders and let the head lead the task. A free arm balances the motion. A loaded arm transfers force through the shoulder into the trunk.
2. **Choose the extremes.** Give compression, drive, release and settling distinct shapes. Let one knee lead and the other trail. Bend the elbow before reaching, move the shoulder with the reach and absorb recoil through the torso. Save a longer hold for the pose that explains the action. Keep the impact sharp.
3. **Protect the identifying shape.** Check each camera angle at native size. A small prop can disappear against a thigh, cuff or coat for an entire step. Turn the wrist, shift the shoulder or redirect the arc to recover its profile. Follow the hand into the next view to avoid an apparent change of side. Keep the same physical length and working contacts.
4. **Give exposed forms enough mass.** Inspect the indexed outline and the connected midtone inside it. A sleeve can have an intact outline and still look like a wire if the rim and shadow consume its width. Thicken locally across the limb, taper into the joint and keep a visible cuff, hand and grip. For a first proof, try 15–25% more forearm width and 10–20% more hand or small prop thickness where detail vanishes. Compare against the untouched shape at 1×. Use the smallest change that survives the reduction. Avoid inflating the entire figure or expanding a finished pixel mask.

### Choreograph contacts in the scene

For movement over scenery, draw the obstacle into the blocking pass. Mark the exact contact pixel on the palm or sole and follow it in **screen space**. As the body moves, the supporting hand stays on the same part of the projected surface until release. Check the leading knee, trailing toe and head against the obstacle and the screen edge. A landing needs a visible weight-bearing leg before the body rises again.

Write down the first and last simulation tic of each contact. Review the in-between tics too. The world and camera can keep moving while one drawing holds. Where necessary, apply a presentation offset using the visible surface, projected scale and authored contact. Keep collision, travel distance and input timing independent of that adjustment.

For a reach from cover, keep the head protected. Counterbalance the firing shoulder through the opposite hip and brace the free hand. Check the muzzle, hand and wrist against the actual edge at both heights. Inspect the flash with the effect hidden as well, so a bright burst cannot conceal a broken contact.

### Decide from a small proof

Before committing to a full sheet, compare the prior treatment, the reference-informed gesture and the proposed revision on the same inputs. Show the native image, a magnified nearest-neighbour view and the in-game frame. Watch at game speed first. Then slow the action down to check contact, weapon visibility, elbow bends and changes of support. Retain the strongest parts independently. A better arm swing need not replace a good stance, and a clearer raise can lead into an unchanged aimed hold.

## Plan the gesture

1. Write the action in verbs. Give each drawing one job. Decide which foot bears weight, what moves first and where the viewer should look. Sketch the extremes in a single dark value at final size. Check the outline from the side and from behind before adding detail.
2. Block the feet and pelvis first. At contact let the stride open. As the other foot passes, shift weight over the planted sole, flex the knee and let the free heel lift. Counter the pelvis with the shoulders. A heavy object draws the elbows in and changes the angle of the spine. Keep the head engaged with the task.
3. Separate important shapes with negative space or value. Open a triangle between elbow and coat. Let a hand cross the belt when the gesture calls for it. A bright sliver of metal should explain a contact. If a wrist disappears behind the chest, adjust the gesture in 3D and check the opposite view too. Respect genuine occlusion.
4. Time the drawings against the simulation. Hold anticipation long enough to read, cut sharply to impact, allow a short recoil and give recovery room to settle. Leave intentional gaps. Avoid interpolating finished limbs. A smooth sight correction during aimed fire is worthwhile. Keep aim continuous and transform its attachments with it.

Write down the required combinations of action key, view, gait, terrain and framing. Movement and hand activity have independent clocks. For simultaneous actions, hold one clock still while cycling the other. Include entering, interrupting and leaving the action. Directional movement faces travel. A side view still shows forward travel.

## Build the shot in Blender

- Work in a private output directory. Keep the authoring script, editable scene and a manifest mapping frame numbers to logical keys. Blender frames start at one. Sheet cells start at zero. Use descriptive timeline markers. Sample only the intended keys.
- Use [rig.py](../tools/runner/rig.py) for setup, skeleton, reach and camera, [skin.py](../tools/runner/skin.py) for binding and [weapons.py](../tools/runner/weapons.py) for prop sockets. Check the local packed source meshes before rendering. The rig faces +Y, with +Z up and +X to the character's right. Keep scale and origin fixed through the sequence.
- Key pelvis, chest, neck, head, shoulders, knees, feet, grip and support targets. Solve elbows with a consistent outward and downward bend pole. Check evaluated lengths with `check_reach`. Move a shoulder or bring the prop closer if the arm locks. Attach moving parts to their actual contact points. Check the spare hand before, during and after contact.
- Render the whole dressed figure with equipment in one depth-tested scene. Record projected grip, eye, muzzle, feet and any action contacts needed for placement or validation. Preserve a common ground plane. Tight bounding-box centering makes the figure swim.
- Use the view order in [runner_poses.py](../tools/runner_poses.py). Call `camera(angle, False)` for full figures, with orthographic scale 2.395 and centre height 1.09. Use `camera(angle, True)` only for shoulder framing. Keep the cool fill and three directional lights fixed in the scene while changing views. Use Standard colour, transparent film, Cycles with 16 samples, fixed seed, one bounce and no denoising. Export 240 × 240 RGBA cells for a 64 × 64 target.

## Finish in PhotoCraft

Keep the full-resolution source and an editable `.pcraft` master. Lay out equal cells with clear outer margins. Keep a single scale across the sheet. The [sheet processor](../tools/runner/stride.py) exposes the following recipe through `refine`. Its `--edited` path reads the saved master without overwriting edits.

| Step | Setting | Look for |
| --- | --- | --- |
| Unsharp mask | Amount 96, radius 3, threshold 5 | Fingers and edges separate without a halo |
| Brightness and contrast | +3 and +9 | Fabric folds remain grouped into broad planes |
| Vibrance and saturation | +15 and +3 | Warm skin and cool metal separate |
| Image size | Bicubic Sharper, 64 px per cell | Clean contour and readable small contacts |

Index once with [bake.py](../tools/runner/bake.py) using `PALETTE`, `indexed` and then `finish` on each cell. Alpha below 110 becomes transparent index zero. Use the 4bpp palette without dithering. Group clothing into cool dark masses (1–5), reserve warm values for hair and flesh (7–10), and use bright accents sparingly. Keep a dark plane under bright steel. Small bright clusters draw attention to a hand, face or contact. Scattered dots flicker in motion.

Paint a **one-pixel reflected light inside the silhouette** on exposed upper and left edges. Dark fabric catches muted blue, lighter fabric catches cyan (13), and skin catches a warm highlight. Deepen the opposing right edge. Leave internal overlaps intact. Check the alpha mask before and after finishing. Correct a broken shape in the rig or master and rerun the finish. Avoid blurring or growing the outline.

## Review and integrate

- Inspect at 1× on a midtone and against light and dark scenery. Enlarge with nearest-neighbour for diagnosis. Sweep each direction at a fixed instant, then play at game speed and step through contacts. Read the silhouette again with colour removed.
- Follow one planted sole across a turn and onto a stair. Check the knee clears the tread, the coat follows the hips, the elbow clears the belt and reflected light continues around the moving outline. Watch for pops when the action starts or ends. Verify the impact drawing lands on the sound cue.
- Approve each visible combination as a whole. Sharing choreography, a lower body, crouch and low cover, or mirrored side cover is fine when the result reads correctly. Check handed contacts, lighting, muzzle and occlusion on both sides. Store identical tiles or regions together after review. Compare decoded pixels to the approved indexed cells.
- Reject empty or clipped full figures, palette drift, missing keys, stale attachment coordinates and accidental duplicate phases. Keep selection in the shared core. Test independent clocks, interruption and transitions in the actual game. Follow the [asset workflow](assets.md) and [target checks](testing.md) for packing, captures, parity and timing. Keep a reproducible input sequence and a review sheet with the change.

## Equipment and changes of view

Start with a small set of representative drawings. Include the ordinary rear view, a readable profile, the fastest stride, a low stance, a hand transfer and the closest framing. Check these at play size before committing to the full animation matrix.

- **Shape.** Give small props a recognizable profile and enough thickness to survive reduction. Widen a vulnerable cross-section in the model, keeping the functional length and contact points consistent. Verify the new silhouette in the hand. Moving an elbow a little can expose the identifying plane while preserving a natural grip.
- **Value.** Choose a common range of brightness across equipment. Give each item a distinct middle color drawn from the shared palette. Use one connected light plane, a quieter midtone and a dark underside. Check the actual indexed result against skin, clothing and scenery in each lighting condition. An authoring tint may map to a different hue at 4bpp.
- **Contact.** Mark the supporting hand, load-bearing shoulder and any hand that must be free. Use the same evaluated prop sockets for the rig, flash and sight. Follow the muzzle through the entire stride and every hand transfer. Check clearance against the animated body and a proxy for the obstacle. Review reflected views too.
- **Cover.** Keep the equipment on the protected side during entry, rest, movement and manipulation. Show the reach, exposure and return as separate gestures. Test the first exposed frame and the first protected frame against the actual scenery.
- **Framing.** Compare consecutive full and close drawings using the eye and hands as landmarks. Change framing only when the edge of a cropped drawing is offscreen. Test both directions and an interrupted raise. Keep an idle stance planted while a small aiming correction moves the sight. Intentional changes of bearing and recoil can still move the figure.

## Source ownership

Keep one indexed master per costume, action family and weapon in
`gfx/lava-castle/characters/`. Lynch uses the root and Kane uses `kane/`.
The weapon suffixes 1 through 4 mean pistol, rifle, shotgun and subgun.
`kit` holds movement, hand actions and shoulder views. `shelter` holds
cover and `traverse` holds obstacle contacts and ground actions.
The actors share the timing, `contacts.json` and `environment.json`.
Keep the original full silhouettes here even when the compiler can share parts.

To change a shared action, edit the master and its contacts together. Preview
the complete composition first, then check both profile outputs. A reduced
selection belongs in the multiboot policy. Never touch up a reduced sheet or
a packed header by hand.
