# Mains blocked between jets by an orb of their own cluster

Area: animation
Where: src/unbound/animation/thruster_firing.hpp thrusterPodAllows

Within 45° of straight down, `thrusterPodAllows` refuses some exhausts that are open in the clearance table because a main of the same cluster sits in the flame (per twin pod, of 3240 directions): medium `k_main_upper` 510 (deepest 34.5 mm, blocked by `k_main_lower`); heavy `k_main_upper` 225 (17.7 mm, `k_main_lower_outer`); heavy `k_main_rear` 56 (24.0 mm, `k_main_lower_outer`). Recorded as measured residuals in `thrusterPodAllows`' Doxygen.
Slide rows cannot clear them: one row per role or pairs, up to 200 mm, either leave refusals (heavy `k_main_rear`) or clear a role only by adding refusals on other pods and losing open directions (probe rf-4, `generated/probe/rf-4/`). In play a refused orb only stays dark; the cluster's other orbs still fire along the exhaust.
Done when tilting the main cluster's orb plane (backlog) clears them, or the developer accepts them as they are.
