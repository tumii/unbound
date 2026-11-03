# The speed lance passes through the wielder's leg when looking steeply down

Area: kinematics/render-3d
Where: `unbound/kinematics/speed_lance.hpp` (`speedLanceAxis`: butt under the left arm, tip 3 m out on the view line), `src/unbound/animation/speed_lance_pose.hpp`

The axis is rigid to the view, so on a steep downward look (a dive onto a target) the shaft runs from under the left arm down the front of the left thigh and shin and out below the left foot; the foot is drawn over it. The drawn lance is the hit zone, so a fix moves the hit zone too: a decision on the series' rule "visuals identical to the hit zone" (tuck point, or how the axis bends away from the body below some pitch). The pitch where it starts is not measured (scene B at `pitch=-60` / `-75` with `--camera front` would settle it).

Done when the lance clears the wielder's body at every pitch, or the clip is accepted.
