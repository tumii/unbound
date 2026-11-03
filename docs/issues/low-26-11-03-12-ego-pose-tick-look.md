# The ego's arms are posed from the tick's look, its lance from the frame's look

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` (the ego's `render::addSpeedLance` on `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)` outside side view; every other ego pose call on `s.ego`)

In first and third person the ego's hands hold the lance of the committed look (the sim's hit zone) while the drawn lance follows the frame's mouselook, so the hands trail the shaft by the look's motion since the last tick: nothing at rest, a little while turning fast. The ego's other pitch-dependent rules lag the camera by a tick the same way. Remote agents and side view are exact.

Done when every ego pose call in render (arms, guns, torso) carries the frame's look, so the hands sit on the drawn lance while turning (P-WPN-52's turning line).
