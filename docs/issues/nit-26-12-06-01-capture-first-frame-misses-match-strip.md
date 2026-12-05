# A replay capture's first frame lacks the match strip

Area: render-hud, capture
Where: `src/unbound/render/hud_common.cpp` the "Match" window (`ImGuiWindowFlags_AlwaysAutoResize`; ImGui does not draw an auto-resizing window on the frame it first appears, while it measures it); `app/capture_run.hpp` `CaptureRun` (frame 0 is the first frame the HUD is drawn)

In every `--capture` of `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` the "spectating | up next: tumi" strip is missing in `frame_000000.png` and present from frame 1 or 2 on, on `main` as well (`generated/capture/follow-fp-viewmodel/before-pov1-med-t/`, `after-pov1-med/`, `after-pov0-med/`). In a video it pops in after the first frame. Cause (medium confidence): the ImGui auto-resize first-frame hide; other auto-resizing HUD windows may show the same.

Done when a capture's first frame shows every HUD window its second frame shows, or the capture drops or pre-draws that first frame.
