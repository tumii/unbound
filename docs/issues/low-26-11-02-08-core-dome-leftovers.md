# CORE dome shells: what the art review left open

Area: render-3d, suits
Where: `src/unbound/render/dome_shell_mesh.hpp`, `src/unbound/render/suit_mesh.cpp` `coreDomeShape`, `src/unbound/render/entity_visual_tuning.hpp` `k_core_dome_*`, `src/unbound/render/shaders/entity.frag` (milk branch)

(c) The chin dome reads as an open mouth, brightest at the centre of the face, and competes with the eyes. It waits for the chin tentacle ring in `core.md`, which must cover or break up the glow.
(d) From behind almost no shell shows, the sites face front.
(f) Posed clearance was never measured: raised arm against the shoulder dome, boot against shin in dorsiflexion. The first-person shoulder shell was not shot.
(g) On debris the chest shell shows as a hard-edged wedge cut by the torso's outline, then a jagged zigzag at 16 s (`generated/sv/core-domes-feet/r2/debris/`). The end of the fade and eyes on debris were never seen. `addDebris` has no test: see 26-09-03-00.
(h) No frame-time reading of the heavy exists.
(i) Saturated player colours go matte in daylight: chest core about two thirds of the player colour, orange reads as clay, red as dried blood (`r2/shells_orange/100.png`, `r2/shells_red/100.png`). White stays below clipping; cyan at night reads lit. Judge at P-REN-46: "glowing" taken literally needs one more shader round.
(j) In first person looking down 60 degrees with `self_view high` the chest shell shows as two wavy pale lines with crisp stepped edges and a grey veil over the arm (`r2/first_down/900.png`). Belongs with the look-down of 26-10-24-05. A corrected picture shows one soft swell or nothing.
(k) `k_milk_*` and `k_orb_*` have no CPU definition, so the two shader branches are untested; the skin's cap now takes the specular on every rough-skin fragment, so top surfaces lose the wet glint from raised cameras.
(l) `k_core_dome_right_share` is tested only as a bound.
(m) In the scene viewer's default palette the heavy's shells read as white specular blotches to the art critic (three reports); judged at P-REN-46.

Done when (f) is measured or confirmed in play and the rest are accepted or retuned.
