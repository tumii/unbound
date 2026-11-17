# Thruster slew leftovers

Area: render-3d, animation
Where: `animation/thruster_slew.hpp`, `animation/BUILD.bazel`, `tools/scene_viewer/scenes/thruster_slew_a_reversal.sh`, `tests/render_sim/thruster_slew_step_world_test.cc`

Seen by the art critic (`generated/sv/thruster-slew/{side,back}/`) and the reviewer. Done when each item is fixed or decided.

- [ ] (a) Decide: a thrust reversal draws no flame for about 200 ms (every flame and the backfire dome vanish in one frame at the reversal), since a flame lights only on an aimed pod. Keep, or light flames during the turn (P-REN-80).
- [ ] (b) The turn barely reads: from the side at 3 m the pods are small spheres behind hip and pack and the trunks are unreadable; MERC orbs show it only as the dish dot moving. The slew may only pay off once pods have a directional shape.
- [ ] (c) The reversal scene has no shot between 500 and 600 ms, so the moment a flame first lights is unphotographed; add close (1.2 m) back and side shots around 580-620 ms.
- [ ] (d) The scene header's Wrong sentence ("the jet-up pose still whole at 410") fails a correct result: one 10 ms frame turns a pod about 9 degrees. Only the complete jet-down pose at 410 is wrong.
- [ ] (e) `slewedAxis` takes its opposite-vectors branch also for nearly equal vectors (angle below about 1e-9 rad with a smaller reach), where it turns toward the fallback plane instead of `to`; the Doxygen names only the opposite case.
- [ ] (f) Tests: the demand-change test checks from the second jetting frame on, not the first; `expectOtherFieldsKept` compares only `torso.bones[k].up`; the smoke's 250 ms bound implicitly pins the rate to at least about 720 deg/s; the snap-limit boundary is untestable since rate times the limit exceeds pi.
- [ ] (g) `animation/BUILD.bazel`: the comment above `thruster_slew` belongs to `body_motion_drive`, which now has none; in `render/BUILD.bazel` the new dep breaks alphabetical order.
- [ ] (h) Every sharp change of thrust direction darkens every pod until its drawn axis reaches the new target (`slewedThrusterPodPoses`: `firing = poses.pods[i].firing && pod_aim.on_target`): releasing forward in flight swings the exhaust about 45 degrees and blacks out all flames, foot pods included, for about 50 ms (seen at 1200-1220 ms with `--do jet:3000@0,thrust_z:u:3000@0,move:f:1200@0`). Reads as the jet cutting out on every strafe flip or brake. Keep the flames lit while turning, or at least the pods already clear.
