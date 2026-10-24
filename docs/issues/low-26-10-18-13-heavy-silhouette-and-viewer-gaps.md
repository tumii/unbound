# Heavy silhouette and scene-viewer shot gaps

Area: render-3d, tools
Where: heavy suit render; `tools/scene_viewer/scene_viewer.cpp`

Done when each item is fixed or accepted.

- [ ] (a) At 50 m a lone heavy seen head-on reads like a large medium; the heavy's side profile is a stack of parts; the utility-arm rod runs up the back of the head; on the heavy's slot-2 switch the mortar swings into an upright slab behind the pack.
- [ ] (b) Scene-viewer gaps: `switch:2` on the light's default loadout shows no switch; throw shots end before the release; the capsule outline is never drawn; a 50 m line-up puts the camera outside the 16 m test room; `--at` times off the 10 ms tick are dropped without a word (`--at 302,304,306` writes no PNG and exits 0); reject or round them.
- [ ] (c) [heavy chin guard] The two chin plates read faintly: same primary tone as the helmet and a 16 mm standoff that does not break the outline, so the heavy's helmet still reads round from front and side at 1.2, 3 and 5 m (`generated/sv/armor-9-heavy-head/r0/heavy/front_1200`, `r1/heavy/front_5000`); they read only from below or three-quarter, and the two-handed hold covers their lower half. The posts never show. Fix needs a design call: plates stepped proud of the dome, a different tone or a lit edge.
