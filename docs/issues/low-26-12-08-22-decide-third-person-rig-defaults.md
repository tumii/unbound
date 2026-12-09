# Decide: ThirdPersonRig's member defaults repeat GameConfig's port-1 rig

Area: render/config
Where: `src/unbound/render/renderer_api.hpp` `ThirdPersonRig`; `src/unbound/config` `third_1_distance_m`, `third_1_height_m`, `third_1_side_m`; `src/unbound/shell/cameras.hpp` `thirdPortRig`

`ThirdPersonRig`'s member defaults (3000 mm back, 600 mm above the head, 0 mm side) repeat the port-1 numbers `GameConfig` owns, and render cannot depend on config, so the two can drift apart unnoticed. The port-to-rig conversion itself exists once (`thirdPortRig`).
Options: (1) remove the member defaults so every caller has to set the rig; (2) keep them and add a test (in shell, which sees both) that a default `ThirdPersonRig` equals `thirdPortRig(GameConfig{}, 1)` (recommended: no caller changes, drift fails a test); (3) leave as is.
