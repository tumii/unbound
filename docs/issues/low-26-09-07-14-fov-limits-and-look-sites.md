# FOV hard limits

Area: config/front-end
Where: config/game_config_fields.cpp (fov_min_deg, fov_deg, fov_max_deg); render/fov.hpp k_fov_hard_min_deg, k_fov_hard_max_deg

Widen the FOV hard limits; done when the item below is resolved.

- [ ] (a) `fov_min_deg`/`fov_deg`/`fov_max_deg` hard limits are 20..120; widen to 10..180. Waits on ISSUE 26-12-08-61 (180 is degenerate for a perspective projection).
