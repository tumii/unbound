# A first-person follow rebuilds the preview world every frame

Area: presentation
Where: src/unbound/app/preview_overlays.cpp `PreviewOverlayCache::update` (`want_grapple_aim`)

- [ ] `want_grapple_aim` is true whenever `PreviewFrame::first_person_follow` is set, so every first-person follow frame builds `previewWorld(frame)` only to find the followed agent, even when it is not charging a grapple; the ego path skips the build when the ego does not charge. Output is correct; the cost is client frame time while spectating or replaying.

Done when the followed agent's charge is checked before the preview world is built (and a frame-time measurement or a build-count test shows the skip).
