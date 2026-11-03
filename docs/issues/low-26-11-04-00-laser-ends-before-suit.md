# A laser on a player ends in the air in front of the suit

Area: physics, render
Where: `src/unbound/physics/laser_ray.hpp` (`castLaserRay`, the agent hit on the capsule); `src/unbound/preview/marker_laser.cpp` (`castMarkerLaser`)

Wrist lasers and marker-turret beams that hit a player stop on the hit capsule, which is wider than the drawn suit mesh, so the beam ends about 0.4 m in front of the visible suit (medium suit, side camera). The wrist laser's hit dot now marks that point and makes the gap visible. Shots: `generated/sv/laser-hit-dot/shots.sh` `other_lasers_ego_side`, `marker_fix_a_beam_rests_on_enemy.sh` frames 1500 and 2600.

Done when a laser on a player ends on (or visibly at) the suit's surface for every suit, from the side and from behind.
