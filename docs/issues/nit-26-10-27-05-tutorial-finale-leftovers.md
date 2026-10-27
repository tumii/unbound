# Tutorial finale: leftovers from review and art critique

Area: tutorial/render/maps
Where: `src/unbound/tutorial/director.{hpp,cpp}` (`ensureFlagArm`, `k_flag_arm_line`), `src/unbound/tutorial/steps.hpp` (`weaponsForPhase` k_done), `maps/tutorial_source/gen_tutorial.py` (`objectives`, `DEEP_STAND`), `src/unbound/render` (flag stand, minimap flag icons)

- (a) Stale doc: `k_flag_arm_line`'s comment names `EntryEffect::k_flag_arm`, which no longer exists (`ensureFlagArm` queues it).
- (b) `weaponsForPhase`'s "k_done: the grapple set again (free play)" is the row a respawn without stored tools uses; after the booths a respawn returns the player's last booth or pick, and the live body entering k_done keeps the default throw from the capture. Say so, or restore the grapple on entering k_done if that was the intent.
- (c) Test gaps: the flag-arm swap is tested after completion but not before k_grab (k_tunnel/k_volcano), nor for a booth giving the grapple back during k_grab/k_capture; acceptance 5's timed flag return (`flag_return_s`) is untested; the swap path's `setAgentWeapons` refills magazines (a small free reload).
- (d) The CORE stand sits in the rim's NW pocket where the map edges clip the rim (only ~0.5 m strips along the rim; a knife-edge rim fin stands right behind it); reachable from the shaft, not a trap; almost touches the inner crater lip.
- (e) A grab before k_grab (reaching the rim early with a flag-capable arm) stalls k_grab until the flag is thrown and grabbed again; no tutor guidance.
- (f) Only the 3D flag highlights hide before k_grab; the minimap/overview flag icons do not.
- (g) The shared flag-stand art is one neutral grey-blue disc for both teams: at the finale neither stand reads as a team's goal until the flag markers show.
- (h) Flag stands use absolute z because `ground_relative` objectives sample the heightmap only (wrong on this map: crater floor under the CORE stand, buried layer 0 under the DEEP stand; issue 26-10-11-14).

Done when each item is fixed or consciously dropped.
