# Spectator camera/HUD split, dead field and contract docs

Area: docs
Where: shownListRows, parseSceneArgs, config_server, playbackClockText, playbackLabel; ui/spectator_camera.hpp; FrameScene::allow_camera_input; render:api, ui/spectator_camera.cpp, MouseOwners

Done when each item below is fixed.

- [ ] (a) `shownListRows` does not say the followed row is searched within the team's rows; the 3-digit `team=` limit is in the .cpp only; `parseSceneArgs` \detail omits the new flags' errors; the both-layout save report (`config_server`) is untested; layout selection has no pure seam; timeline labels draw outside the element rect; `playbackClockText` duplicates `playbackLabel` m:ss; the `on_agent` expression in main.cpp appears twice.
- [ ] (b) `ui/spectator_camera.hpp` mixes plain data (`CameraTuning`, `FlyInput`, `FollowView`, `SpectatorMode`, `FollowLook`, `SpectatorFrame`) with the algorithms (GUIDELINES data/algorithm split). Split.
- [ ] (c) `FrameScene::allow_camera_input` is read by no renderer any more. Remove.
- [ ] (d) render:api now carries render tuning aliases; the pitch static_assert lives in `ui/spectator_camera.cpp`; `MouseOwners` has both `spectating` and `has_body` (one fact); the listener uses last frame's camera pose.
