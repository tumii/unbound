# A stopped lock rider holding a side key swings around the mirror gate

Area: movement
Where: `skiLockSteeredLine` in `src/unbound/physics/ski_field.cpp`, the mirror test on `k_ski_min_speed`

`skiLockSteeredLine` mirrors the tilt at `dot(velocity, level) <= -k_ski_min_speed`, with no hysteresis. A rider that stops and keeps holding the toward key slides back down the line to the gate, the tilt mirrors, it climbs along its travel, falls below the gate, and the tilt mirrors back. Traced on a plumb wall, medium suit, at rest from z 60 m, key held 15 s: period about 2 s, vz between -7.5 and +2.5 m/s, heading swinging with it, z rising 0.4 to 0.6 m each swing and falling about 5 m per cycle. Any climb held until the speed is spent ends here, so it is ordinary play. No energy is created (potential energy pays). Below the gate a slow backward rider's keys are also inverted: toward falls along travel, away rises (documented in the header).

Done when a held key on a stopped lock gives a steady slide, the behaviour has a test starting high enough to reach the gate (`AtRestTheTowardKeyNeverRaisesTheRider` starts at floor height and does not), and the rule still holds "toward climbs" at speed. The gate is the plan's own design, so the fix needs a decision: hysteresis needs state or a rule on the heading.
