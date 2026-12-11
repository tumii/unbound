# Decide: hit marker legibility (predicted X on light ground, size, the predicted X under a confirmed hit)

Severity: low. Area: hud (hit marker). Seen in `tools/scene_viewer/scenes/hud_c_hit_marker.sh` (art critic).

- The thin white predicted X reads poorly on light backgrounds (a grey pillar in the 3d predicted shots): its arms merge with the crosshair brackets, which every arm crosses at a corner.
- The X is about 23 px across at 1280x720 and 29 px at 1920x1080, so it is relatively smaller at 1080p (2.7 % of the height against 3.2 %).
- When a predicted hit turns confirmed, the red X covers the white one exactly (the "both" shots equal the "confirmed" ones). Decide whether that is intended or whether the predicted stage should stay visible (a ring, an offset, a different shape).
- The confirmed red is fixed (colour overrides painting enemies red: see ISSUE 26-10-18-01).

Pointer: `drawHitMarkerArms`, `drawPredictedHitMarker` in `src/unbound/render/hud_common.cpp`.
