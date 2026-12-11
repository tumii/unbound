# Decide: what should the `local_lights` default be?
Area: render-3d, config
Where: `configs/default.graphics.cfg` `local_lights`; `src/unbound/config/game_config.hpp` `GameConfig::local_lights`; `src/unbound/render/local_lights.hpp` `packLocalLights`, `k_max_local_lights`

Explosions, rounds and jetting suits light the terrain and structures around them. Each extra light costs fragment time, most on an integrated GPU, so the default count decides how a fight looks and how it runs on a low-end machine.
The default is 32 (`configs/default.graphics.cfg`, `GameConfig::local_lights`), set without a measurement; `packLocalLights` keeps the brightest `local_lights` lights per frame, clamped to `k_max_local_lights`. P-PERF-13 measures the added frame time at 0, 16, 32, 64 and 128 on both GPUs.
Options: (1) the largest count whose added frame time at 1920x1080 on the iGPU machine is under 0.5 ms (recommended: the rule the measurement was built for); (2) if even 16 is over 0.5 ms there, default 0 and give the per-fragment loop a cheaper form before entities are lit; (3) keep 32 whatever the figures.
