# Decide: Should coasting with forward held swing the legs back into a skydiver pose?
Area: arms/animation
Where: `src/unbound/animation/leg_swing.hpp` (`legSwingOf`), `src/unbound/animation/body_motion_drive.hpp` (`flightTuck`); docs/status/animation.md "with no jet and forward held in open air the legs swing back"

A player flying between jets holds W for most of their airtime, so other players see them falling with the legs swung back like a skydiver most of the time, and the seated tuck only when no key is held.
With no jet and forward held in open air the legs swing back (the same swing as a flat jet, up to 55 degrees); near the ground (within 1.5 m below, or 0.4 s along the velocity) the legs come down for the landing.
Options: (1) keep the skydiver pose whenever W is held in open air; (2) swing the legs only while a jet burns and keep the seated tuck while coasting; (3) a smaller coasting swing (for example half the flat-jet angle). Judged at P-ARM-85.
