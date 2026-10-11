# Decide: corners and bowls look faceted at the 15° step

Area: render
Where: src/unbound/render/structure_mesh.hpp (`k_bend_step_rad`)

Observed on `pipe_park`: the U corner's outer wall (R 30 m) shows flat bands about 9.5 m wide with hard shading steps and kinked rims every 15°; the corners read coarser than the straights' cross-section. Seen from above and behind at a grazing angle, a bowl's outer grid stair-steps near its lowest point and one ring line kinks on the centre line (inside and eye-level views are clean). The step was set by the plan.
Decide: a finer constant, a step from arc length (outer radius x step under the cross-section's chord), or accept. Done when decided and, if changed, `pipe_park` shots show smooth rims at 10-40 m.
