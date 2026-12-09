# A body killed by a wall impact rebounds metres back out

Area: physics
Where: `src/unbound/physics/impact_damage.hpp` (contact on a fatal wall hit); the dead body's contact response after it

In `generated/advent/03/dangerous_crossing_t2.mp4` (`tools/capture/advent/03/feature.sh`) a boom-blaster wave throws the light into the back wall of the flag house's left bay; it dies on the impact ("cratered") and the body then comes about 8 m back out across the corridor, landing beside the flag stand. A body killed by hitting a wall reads as a rubber ball.
Done when a body killed by a wall impact stays near the wall it hit (a short slide or slump, not a rebound of several metres).

Decided (plan-sized): a fatal impact zeroes the normal velocity and keeps a damped tangential slide.
