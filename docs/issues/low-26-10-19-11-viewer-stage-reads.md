# Viewer stage reads

Area: render-3d / tools
Where: `src/unbound/world/viewer_stage.hpp` (`viewerStageMap`, the `k_stage_*` colours), the palette's team roles (`src/unbound/world/team_palette.hpp`), `src/unbound/serve/model_shot_spec.hpp` (`effect_color` default)

- [ ] (a) Picking a team does not visibly change the armour: thigh pixels none (38,40,45), CORE (25,32,44), DEEP (29,30,33), all near black. The colour path works (team role reaches the armour); the team roles are too dark and too close. Playtest P-CFG-16's "the armour base changes to the team's colour" fails on sight. Related: 26-07-16-00.
- [ ] (b) The rolling hills do not read: the horizon is straight and the ground reads as a flat lawn (1.6 m of relief over 40-80 m, no height lines, little key-light shading).
- [ ] (c) Decide: a DEEP suit in the model tab keeps cyan glows (`effect_color` defaults to 00FFFF whatever the team); the art document gives DEEP yellow/orange glows.
- [ ] (d) Taste: dark armour against the 0.16 grey sky loses head and shoulders above the horizon; the blob shadow is a hard dark disc on the bright pillar top; the pillar shows about 16 flat facets.

Done when each item is fixed or decided.
