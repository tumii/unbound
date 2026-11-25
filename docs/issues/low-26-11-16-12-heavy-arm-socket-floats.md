# The heavy's shoulder trunk roots inside the arm pad

Area: render-3d, suits
Where: `src/unbound/render/mount_mesh.hpp` (`buildArmPadMesh`), `src/unbound/render/thruster_root.hpp` (`k_shoulder` roots)

The heavy's arm pads now sit on the ridge's anvil, but the shoulder thruster trunk still roots inside the anvil right beside each pad and is drawn through the pad's rim, so the rim's stripe breaks there (`generated/sv/backside-anvil/t{1,2}_empty_quarter`, `_top`). A corrected picture shows the shoulder trunk leaving the ridge's top corner beside the pad. PLAN-backside-shoulder-waist-roots moves these roots. On light and medium the pad's top band still reaches past the ridge's rear edge by about half its width.
Done when no trunk is drawn through a pad.
