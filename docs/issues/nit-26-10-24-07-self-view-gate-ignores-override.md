# self_view gate checks only view_mode, its doc also excludes follow and override

Area: render-3d
Where: `src/unbound/render/renderer3d_impl.cpp` ego block (`view_first`); `src/unbound/render/renderer_api.hpp` `FrameScene::self_view`

`FrameScene::self_view` is documented as read only while the ego's own first-person view is active ("view_mode k_first, no follow, no override"). The ego block gates on `s.view_mode == ViewMode::k_first` alone, not on `drawFrame`'s `ego_first_person`, which also excludes `camera_override` and `follow_active`. With a camera override, a body and `view_mode == k_first`, the level would change what the override camera sees. No game path producing that state is known (spectator follow sets k_third; kill-cam clears `ego_has_body`; the viewer's free camera is k_third).

Done when the gate and the doc agree: gate on the stricter condition, or narrow the doc.
