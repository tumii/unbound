# Scene viewer first-person shots at spawn show the flag stand and a body column

Area: tools/scene_viewer
Where: `tools/scene_viewer/scene_script.hpp` `SceneCamera::k_first` (spawn pose with `--match`)

With `--match --camera first` (flat and katabatic_t2 alike), the lower centre of the frame is filled by a large blue slab (the flag stand) and a grey wedge, with a dark body column right in front of the camera behind the key hints. The third-person shots of the same scenes are clean, so first-person shots of HUD elements lose the lower centre of the frame.

Done when a `--match --camera first` shot at spawn shows an unobstructed view (camera at the eye, no own-body intrusion beyond what `self_view` promises), or the scene viewer documents where to place the agent for clean first-person shots.
