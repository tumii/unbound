# MERC back blades are not checked against the arms

Area: render-3d, animation
Where: `src/unbound/render/helmet_style_mesh.hpp` `k_merc_blade_reach_share`, `src/unbound/animation/arm_layout.hpp` `idleTiltViolations`, `k_arm_head_margin_mm`

The blades reach 1.75 `head_reach`, past the sphere the arm layout keeps the idle arm off (`head_reach + r + 20`). Nothing measures the arms against them, at rest or pitched; only stows and guns were measured. At aim, pitch 0, one medium held gun box reaches the blade at -0.3 mm, not visible in shots; the head's pitch was not measured, so that is no upper bound. The clause "less than 5 mm deeper" on the chin in `helmet_style_mesh.hpp` also has no test.

Done when the arm layout's head clearance knows the blades, or a playtest clears them in every pose.
