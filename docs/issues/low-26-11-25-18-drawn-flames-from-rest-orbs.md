# Drawn flames and trunks still start at the rest orbs

Area: render-3d
Where: render thruster flames and trunks; src/unbound/render/thruster_root_test.cc EveryTrunkOfEveryAllowedJetStaysAheadOfItsRootAtRest

Firing and clearance use slid orb centres (`thrusterSlideMm`), but the drawn orbs, flames and trunks still use the rest centres. As a result:
- Drawn flames can cross another orb: the heavy upper main along (-1,-1,-1) crosses the outer lower orb (`flameClearsOrb` from the rest centres is false).
- `thruster_root_test` `EveryTrunkOfEveryAllowedJetStaysAheadOfItsRootAtRest` still loops over slid jets, although the root header's "ahead" clause now covers only zero-slide jets. It must change when slid trunks are drawn.
- The heavy `k_main_rear` trunk exception along (1,-1,1) (`thruster_root.hpp`) belongs to the same work.

Done when the render draws the slid orbs, flames and trunks, and the trunk test follows the narrowed clause.
