# Stow-fit depth check deferred on the medium

Area: arms/animation
Where: `src/unbound/animation/thruster_layout_check.hpp` (`stowFitDeferred`), `tests/render_sim/thruster_orbs_step_world_test.cc`

The stows follow one rule (`tubeStowKey` / `tubeStowKeyAt`) shared by the layout checks, and the orb-ball-versus-stow check is asserted on every suit. The stow-fit depth check is still logged `[measured]` on the medium: 147 mm.
Done when the medium's stow-fit depth is 0 and the check is asserted on every suit.
