# Comments still say pose for the animation package

Area: docs
Where: physics/flag_standing_pose.hpp:8; suit_geometry.hpp:53,159; animation/BUILD.bazel:21,38; weapon_parts.hpp

Comments that still say "pose" for the package without a path: `physics/flag_standing_pose.hpp:8`, `unbound/modelling/suit/suit_geometry.hpp:53,159`, `animation/BUILD.bazel:21,38`; `animation/weapon_parts.hpp` still opens "... and a disc are drawn". Doxygen continuation fragments orphaned by reflow: `render/entity_effects.hpp:158`, `render/renderer.cpp:1438`, `animation/human_arm_pose.hpp:691`; two comment lines over 100 columns in `scripts/dependency_rules.txt:502,511`; `//src/unbound/animation:*` labels in the `render` and `app` BUILD dep lists sit where `pose` sorted. Older entries may name `src/unbound/pose/`.
