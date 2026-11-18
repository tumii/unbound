# Look neck and hip leftovers

Severity: low
Area: animation

The look rig's neck pitch and hip shift (`kinematics/look_rig.hpp` `lookNeckPitch`, `lookHipOffset`; both shares 0 today) leave:

- [ ] (a) `levelStanceDrop` (`animation/body_motion.hpp`) does not account for the hip shift's drop or backward move. No effect while `k_look_hip_back_share` is 0; it matters once the look-down numbers set the share.
- [ ] (b) `lookPose`'s Doxygen qualifies its follow-range sentence with "with `S == D` (currently)", though the range holds for every `S <= D` (which the `static_assert` guarantees).
- [ ] (c) `applyLookPose`'s Doxygen repeats "for every `view_pitch`" and its parenthetical names `root_pitch == 0` only, weaker than the sentence it sits in (`root_roll == 0` as well).
