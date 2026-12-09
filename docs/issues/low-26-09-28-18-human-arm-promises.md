# State human arm pose promises and re-measure rig numbers

Area: docs
Where: humanArmPoses \detail; body_motion_drive.hpp promise D; posedSkeleton zero-length segments

Done when headers state each promise below with numbers and tests back them.

- [ ] (a) No header promises that the right hand reaches the grip of a held gun: `humanArmPoses`' Steady paragraph states where the left hand steadies (`steadyPitchInterval`), but the right hand's reach (`body_motion_drive.hpp` promise D) is measured, not promised. Decide whether to promise it with a margin and back it with a test.
- [ ] (c) `posedSkeleton`'s claim that only the reload blend windows carry no segment-length bound (and `humanArmPoses`' "every non-ready arm outside the reload's elbow-blend windows" has exact segment lengths) has no test sweeping the non-reload holds.
