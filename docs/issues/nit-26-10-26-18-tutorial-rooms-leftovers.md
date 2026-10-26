# Tutorial rooms: leftovers from review

Area: tutorial
Where: `src/unbound/tutorial/steps.hpp`, `course.hpp`, `director.{hpp,cpp}`, `course_test.cc`, `map_test.cc`; `src/unbound/app/main.cpp` (score element gate)

- (a) `CompletionRule::k_in_zone_after_dash`, `k_in_zone_after_wall_ride`, `k_in_zone_at_speed`, `k_speed_gate_min_mm_s` and the director's dash and wall-ride latches remain, but no row uses them and their only test was deleted with the parcours phases. Reuse them in a later lesson (PLAN-tutorial-legs) or delete them.
- (b) `course_test` physics checks (a), (b), (d) hard-code world coordinates (x -32 m, z 24.1 m, lip x >= 16 m, x 58..168 m, start x 60 m z 7 m) that `course.hpp` does not promise; (d) only asserts the ego never passes the near face, so an ego stuck at x 60 m passes. Rewrite as relations to the map's zones.
- (c) No test pins that the doorway blocks fill `entry_1..4` and that `grenade_targets` sit behind the room 3 wall (the deleted old map test checked "rests on the plate" and "under the ceiling").
- (d) The HUD score element's gate on `show_teams` lives in `main.cpp` with no header contract and no test; pull it into a tested helper if it grows.
- (e) Texts: `k_disc`'s message still says "destroy that block" while the other rows say "box"; `k_fire`'s "There is a pistol in this room" appears while the player still stands in the first doorway.

Done when each item is fixed or consciously dropped.
