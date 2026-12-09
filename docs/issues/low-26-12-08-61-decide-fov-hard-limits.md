# Decide: how far to widen the FOV hard limits

Area: config/front-end
Where: `src/unbound/config/game_config_fields.cpp` (fov_min_deg, fov_deg, fov_max_deg); `src/unbound/render/fov.hpp` `k_fov_hard_min_deg`, `k_fov_hard_max_deg`

ISSUE 26-09-07-14 asks to widen the FOV hard limits from 20..120 to 10..180 horizontal degrees. A horizontal FOV of 180 is degenerate for a perspective projection (`tan(90 deg)` is infinite), so `verticalFovRad` and the projection matrix cannot take it as written.
Options: (1) 10..180 in the config, with an internal clamp just below 180 where the projection is built; (2) 10..170 (recommended: every accepted value renders, and no hidden clamp makes two config values look the same); (3) keep 20..120.
