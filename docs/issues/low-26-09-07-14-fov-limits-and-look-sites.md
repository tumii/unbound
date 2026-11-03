# FOV limits, range messages and look-site consistency

Area: config/front-end
Where: config/game_config_fields.cpp:391-393 (fov_min_deg, fov_deg, fov_max_deg); IntField/FloatField; mouse look sites; normalizeFovRange; game_config.hpp mouse_fov_scaling

Widen and report FOV limits and make FOV handling consistent across look sites; done when each item below is resolved.

- [ ] (a) `fov_min_deg`/`fov_deg`/`fov_max_deg` hard limits are 20..120; widen to 10..180. The out-of-range report for every `IntField`/`FloatField` must name the hard limits, not only say the value was wrong. Done when the limits are 10..180 and range errors print them.
- [ ] (b) The spectator look site uses this frame's FOV target, the play and fly sites last frame's; `normalizeFovRange` is recomputed per look site. `game_config.hpp`'s comment on `mouse_fov_scaling` says `fovSensitivityScale(current FOV, fov_deg)`; the code uses the target and the normalised rest, and names no domain. Unify and fix the comment.
