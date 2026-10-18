# Heavy silhouette and scene-viewer shot gaps

Area: render-3d, tools
Where: heavy suit render; `tools/scene_viewer/scene_viewer.cpp`

Done when each item is fixed or accepted.

- [ ] (a) At 50 m a lone heavy seen head-on reads like a large medium; the heavy's side profile is a stack of parts; the utility-arm rod runs up the back of the head; on the heavy's slot-2 switch the mortar swings into an upright slab behind the pack.
- [ ] (b) Scene-viewer gaps: `switch:2` on the light's default loadout shows no switch; throw shots end before the release; the capsule outline is never drawn; a 50 m line-up puts the camera outside the 16 m test room; `--suit medium --weapons melee,impaler_s --do switch:1@0,look:0,<p>@0,fire@300 --at 302,304,306` (and 304,308,312) writes no PNG at all.
