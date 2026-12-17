# The airborne reach margin in body_motion_drive's file comment is stale

Area: animation
Where: src/unbound/animation/body_motion_drive.hpp file comment, promise D measurements ("223 mm airborne (C)")

The file comment says the right hand reaches the grip with at least 223 mm to spare airborne (C). The airborne sweep in `weapon_clearance_test` (`AirborneWithTheLegsSwungNoGunEntersTheBody`, which logs reach) and the leg-swing planning probe measure about 73 mm on the light and 71 mm on the medium; the legs do not change the reach rows. The B reach margins in the same comment are stale too (242 mm stated, -64.80 measured). Done when the sentences carry the measured figures (or the measurement it quotes is identified and rerun) and the code link is removed.
