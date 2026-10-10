# Body smoke probes cannot catch a seam gap

Area: test
Where: tests/render_sim/mannequin_step_world_test.cc (waist and hip-ball probes)

The smoke scenario (a standing heavy and light stepped at look -89 and +89) checks the waist with a point 1.5 mm inside the side-profile line, placed in the abdomen's own frame at the middle of its joint span. It checks the hip ball with probes on the same bone as the thigh. Both points ride with the part that should contain them, so neither can leave it under any pose, and the test cannot catch the seam gap a look extreme would open. Body mode is also not drawn through the app path (`addSuitBody` needs an `EntityRenderer`; see issue 26-09-03-00).
Done when a probe is taken at `chest_joint_up` and `abdomen_joint_up` in the upper block's posed frame and asserted inside the union of the posed torso blocks at both look extremes.
