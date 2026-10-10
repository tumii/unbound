# Time-scale keys in text fields and time-scale nits

Area: config/front-end
Where: app/main.cpp time keys; runPhysicsThread time_scale_buffer; scripts/dependency_rules.txt; sub_tick_test; time_scale_test; time_scale comments

Fix the dev time-scale keys and tidy the time-scale code; done when each item below is resolved.

- [ ] (a) The dev time-scale keys also fire while an ImGui text field in the settings or loadout menu has focus. Gate them on `WantTextInput`.
- [ ] (b) `runPhysicsThread`'s `time_scale_buffer` has an unrequested `nullptr` default. `app -> pose` in `scripts/dependency_rules.txt` is redundant under `app -> *`. `sub_tick_test` reaches `game:arm`/`game:arm_item` only through `:pose`. Plain comments sit over `time_scale` in `main.cpp`, `game_config.hpp`, `sub_tick.hpp`, `time_scale.hpp` (should be `///`). `time_scale_test` repeats the tick as `k_tick_ns` instead of `k_physics_tick_ns`.
