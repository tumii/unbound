# Look neck and hip leftovers

Severity: low
Area: animation

The look rig's neck pitch and hip shift (`kinematics/look_rig.hpp` `lookNeckPitch`, `lookHipOffset`; `k_look_hip_back_share` is nonzero) leave:

- [ ] (a) `levelStanceDrop` (`animation/body_motion.hpp`) does not account for the hip shift's drop or backward move. It is live: `k_look_hip_back_share` is nonzero.
