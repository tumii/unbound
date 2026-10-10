# Fix arm joint, cap and hand sphere art

Area: render-3d
Where: k_arm_root_joint_radius_scale, k_arm_elbow_joint_radius_scale, suitOffsetScale; hand sphere / forearm cylinder; first utility-arm segment root; arm rendering

Utility arm segment/joint rendering. Done when each item below is fixed or decided.

- [ ] (a) [k_arm_root_joint_radius_scale, k_arm_elbow_joint_radius_scale, suitOffsetScale] The Heavy's arm joint spheres still scale with the suit while the segments do not, so its arm reads as a bead chain. Slim the joints on the Heavy (`k_arm_root_joint_radius_scale` / `k_arm_elbow_joint_radius_scale` times `suitOffsetScale`).
- [ ] (b) [hand sphere / forearm cylinder] The cyan hand sphere renders as a crescent where the forearm cylinder passes through it. Enlarge the sphere or shorten the cylinder.
- [ ] (c) [first utility-arm segment root] The first arm segment's flat cylinder cap at the root floats about 0.1 m off the back. Needs visual iteration.
- [ ] (d) [arm rendering] The light's 12 mm pairs read as beaded threads and vanish at range; the pack reads through shading more than silhouette; from behind the idle arm is a rod up the centre of the head. Taste items.
