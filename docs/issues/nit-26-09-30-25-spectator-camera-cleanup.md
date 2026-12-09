# Spectator camera/HUD split, dead field and contract docs

Area: docs
Where: spectator HUD layout selection, timeline element; render:api, MouseOwners, audio listener pose

Done when each item below is fixed.

- [ ] (a) Layout selection has no pure seam; timeline labels draw outside the element rect.
- [ ] (c) render:api now carries render tuning aliases; `MouseOwners` has both `spectating` and `has_body` (one fact); the listener uses last frame's camera pose. Decided: if `spectating` and `has_body` are always inverse, drop one; if a dead-with-body state exists, keep both and document it.
