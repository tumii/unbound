# State grapple/turret invariants and tidy constants

Area: docs
Where: turret gun, track_radius, grapple range headers; renderer3d_impl.cpp; grapple.cpp; grapple_step.cpp; grapple_pose.hpp

Done when headers state the relations and the constants below are tidied.

- [ ] (a) The relations (turret gun fires a projectile, `track_radius > radius`, grapple `range > flag_hit_radius`) are tested but not stated as invariants in the headers. State them.
- [ ] (b) `renderer3d_impl.cpp` has a derived render constant named `k_turret_tower_half_height_mm` only to pass a grep; grapple numbers are bound file-locally in `grapple.cpp`/`grapple_step.cpp` but read inline elsewhere (verbose `extension<weapon::Protector>(k_protector)->...`); `grapple_pose.hpp` spells `mm / mp_units::si::second` because a local `s` shadows the unit. Tidy.
