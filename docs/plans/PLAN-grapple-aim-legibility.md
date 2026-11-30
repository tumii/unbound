# PLAN-grapple-aim-legibility: grapple aim help starts at the launcher and shows a non-attaching cast

Status: ready
Pair: normal
Backlog source: none (developer request in the planning session, quoted here):
> fix the grapple drawing:
> * rope starts from before ego (I guess capsule border) rather than from the grappling arm => visual fix only, I guess
> * it is not instantly clear if a shot would hit from the current pre-visualization: draw it half-translucent and with a red X instead of the hitting ball at the end if it would NOT attach
> * investigate: how much effort would a grapple preview trajectory factoring in the ego movement make?

Developer decisions (planning session): the wrong start is seen in first person, and in third person while strafing left/right; "would NOT attach" means both `GrappleCastOutcome::k_ground` and `k_miss`; the ego-motion-aware preview is a separate follow-up plan (estimate under "Out of scope / follow-ups").
Concept sources: none. No `guidance/` row covers the grapple aim help (`grep -i grapple guidance/*.csv` finds no HUD or aim-aid row); `guidance/under-playtest-grapple-shot-count.md` is about shot counts and is not touched.
Owner of the plan: planner + developer.

## Goal

While a grapple charges, the aim help must answer one question at a glance: will this cast hold?
Today the line starts in mid-air in front of the camera in first person, and beside the launcher while strafing in third person. A ground hit shows as a dull grey orb, and an out-of-range cast just ends the line with nothing at the end.
After this plan, the line leaves the launcher as drawn this frame. An attaching cast keeps today's opaque line and pink orb. A cast that would not attach draws a half-translucent line ending in a red X.

## Scope

- In:
  - The aim line's first point is the drawn launcher's front face this frame, in every view, with no near-camera push.
  - The real rope's first leg (hook flying or attached) also loses the near-camera push, so in first person it starts at the launcher too (issue 26-09-13-01 item (b)).
  - The orb is drawn only for `k_attached`. `k_ground` and `k_miss` get no orb, a half-translucent line and a red screen-space X at the line's end.
  - The grey ground-orb colour `render::k_grapple_aim_ground_color` is removed.
- Out:
  - Any change to `previewGrappleAim` (the flight, its range rule, its sampling). In particular it still ignores the ego's motion during the flight. That is the follow-up below.
  - The cord's colour, width or team colouring (issue 26-09-13-01 (a), (c)); the launcher stow during a retract (issue 26-09-16-04).
  - The 2D renderer (`render/renderer.cpp`); it draws no grapple aim today.
  - `render/renderer_api.hpp` (`GrappleAimOverlay`). Its 222 dependents stay untouched: "would not attach" is carried by the existing empty `orb`.

## Current state

- `src/unbound/preview/grapple_aim.hpp` `previewGrappleAim(world, map, ego, held_aim_target)`: the hook flight a release this tick would launch. `origin` = `grappleLaunchBasis(...).origin` = `grappleMuzzlePoint(ego, aim.frame)` (`physics/action_gate.hpp:168`, `kinematics/weapon_pose.hpp:742`). `path` runs from origin to the end, `hit.outcome` is `k_attached`, `k_ground` or `k_miss`. The launch velocity already includes the ego's velocity (`hookLaunchVelocity`: `shooter_velocity + dir * launch_speed`, `physics/grapple.hpp:68`).
- `src/unbound/app/preview_overlays.cpp` `buildGrappleAimPart` (l. 141) turns the preview into a `GrappleAimOverlay` (`render/renderer_api.hpp:268`: `path_mm`, `path_color`, `optional<Orb>{center_mm, radius_mm, color, opaque}`):
  - `k_attached`: opaque orb in `k_grapple_line_color`.
  - `k_ground`: translucent orb in `render::k_grapple_aim_ground_color` (`render/entity_visual_tuning.hpp:220`).
  - `k_miss`: no orb.
  - Documented in `app/preview_overlays.hpp` around l. 106-111. Both `buildPreviewOverlays` (scene viewer) and `PreviewOverlayCache::update` (client) call it.
- The client builds the preview from `preview_frame.ego = snapshot`, the tick's state (`app/main.cpp:2038`). The body, arm and launcher are drawn from `FrameScene::ego`, the sub-tick interpolated state, at `frame_tick = tickFromNanos(s.pose_ns)` (`render/renderer3d_impl.cpp:1574`, `1913-1918`). Strafing moves the drawn launcher by velocity × frame fraction away from the line's start: that is the third-person offset.
- `render/entity_effects.cpp` `addGrappleAim` (l. 1753) draws each path pair as `addMarkerBeam(MarkerBeam{a, b, path_color, nullopt, false})`. A beam without `wrist_agent` gets `markerBeamStartOffsetMm`: when its start is closer than `k_grapple_line_min_camera_distance_mm` (600 mm, `render/visuals.hpp:359`) to the camera, the start is pushed out along the beam. In first person the origin sits about at the eye, so the line starts 600 mm in front of you, in mid-air (old shot `generated/sv/grapple-aim-flight/sky_first_1280x720/900.png`). `addMarkerBeam` draws opaque glowing cylinders (`addOrientedCylinder`, glow `k_glow_peak_marker_beam`, colour `fullValueColor`).
- `render/entity_effects.cpp` `addGrappleLine` (l. 1629) already starts the real rope at the drawn launcher: `hand_mm = launcher.center + launcher.forward * launcher.half_extents.z` of `armWeaponBoxPose(state, aim, now, motion, presentation)`, through `grappleRopeGeometry` (`animation/grapple_pose.hpp`). But it pushes every leg's near end out to 600 mm from the camera, so in first person the rope also starts in mid-air (issue `low-26-09-13-01-grapple-cord-look.md` item (b)).
- `armWeaponBoxPose` (`animation/arm_pose.hpp:163`): `\pre state.live.arm.item` is `k_weapon` (slot occupied) or `k_grapple`. The held box is world-referenced, and at ready weight 1 (cast tick, hook flying, rope attached) its muzzle end is on `grappleMuzzlePoint(state, aim.frame)`.
- World-anchored ImGui marks (flag and knowledge markers) are drawn in `render/hud_overlays_3d.cpp` into the background draw list, at `render/renderer3d_impl.cpp` around l. 612-690. They are gated on `!hud.modal_open`, and the flag markers also on `playing = sceneShowsWorldState(s)`. Their pure geometry lives in the ImGui-free leaf `render/knowledge_marker.hpp`, and this plan's X follows the same split.
- First-person self view: `fp = render::selfViewDraws(s.self_view, s.suit_model)`. The held set, launcher included, is drawn iff `draw_held = !view_first || fp.held_items` (l. 2022).
- Status: `docs/status/presentation.md` l. 17 ("its aim help draws the hook's predicted flight to an orb (none on a miss)"). Playtest `P-WPN-57` describes today's look, grey orb and mid-air start included.
- Issues touched:
  - `low-26-09-13-01-grapple-cord-look.md`: item (b) is closed by this plan.
  - `low-26-09-28-04-aim-aid-art-taste.md`: its grey-orb sentence becomes obsolete. The orchestrator rewrites it; the beam and marker parts stay.
  - `nit-26-11-05-04`: unaffected.

## Design

Modules: `app` (`preview_overlays`), `render` (`entity_effects`, `hud_overlays_3d`, `renderer3d_impl.cpp`, new leaf `grapple_aim_mark`). No new cross-module edge: `app:preview_overlays` already depends on `render:api`, `render:entity_visual_tuning` and `render:visuals`. New edges inside `render`: `:entity_effects -> :grapple_aim_mark` and `:hud_overlays_3d -> :grapple_aim_mark` (a leaf on nothing but `<array>`; `render:*` to `render:*` edges are allowed). No sim, wire, thread, config or key change.

1. **Producer** (`app/preview_overlays.cpp` `buildGrappleAimPart`): the orb exists only for `k_attached`, unchanged otherwise (centre at `hit.anchor`, radius `grappleAimOrbRadiusMm(|anchor - origin|)`, `k_grapple_line_color` alpha 1, `opaque = true`). `k_ground` and `k_miss` both return the overlay with `orb` empty. `path_mm` and `path_color` (`k_grapple_line_color` RGB, alpha 1) stay as today for every outcome. Delete `k_grapple_aim_ground_color` from `render/entity_visual_tuning.hpp`; its only user is this function. The `:entity_visual_tuning` dep stays, because `k_trajectory_tube_alpha` still uses it.
2. **New leaf** `src/unbound/render/grapple_aim_mark.hpp` (header-only, constexpr, ImGui-free; target `//src/unbound/render:grapple_aim_mark`, `visibility = ["//visibility:public"]`, no deps). It holds the not-attaching look's constants and the X's screen geometry, see the API sketch. Numbers (all engineering choices):
   - `k_grapple_aim_no_attach_alpha = 0.5f` (the developer's "half-translucent");
   - `k_grapple_no_attach_mark_half_px = 9.0f`: the X spans 18 logical px, a bit larger than the 12 px minimum half width of the flag marker box, so it reads at 720p;
   - `k_grapple_no_attach_mark_thickness_px = 3.0f`;
   - `k_grapple_no_attach_mark_halo_px = 1.0f`;
   - `k_grapple_no_attach_mark_color = {1.0f, 0.15f, 0.15f, 1.0f}`, a `std::array<float, 4>` (RGBA), so the leaf needs no SDL include.

   Logical px are UI-scaled (the viewport the HUD overlays get is the logical UI viewport, `render/ui_scale.hpp`), so the X is the same apparent size at 720p and 1080p.
3. **Launcher front** (`render/entity_effects.hpp`): a new pure `grappleLauncherFront(state, presentation, aim, now, motion)`, the point `addGrappleLine` computes inline today. `addGrappleLine` calls it for `hand_mm`, with no behaviour change apart from item 5.
4. **Aim line drawing** (`addGrappleAim`, new parameter `start_mm`). The drawn polyline is `start_mm, path_mm[1], ..., path_mm.back()`. No segment gets a near-camera push. Factor `addMarkerBeam`'s piece loop into a file-local helper in `entity_effects.cpp` that takes the start offset and an opaque/translucent switch; `addMarkerBeam` calls it with `markerBeamStartOffsetMm(...)` and opaque, so its output is unchanged.
   - Orb set: each segment opaque, as `addMarkerBeam` draws it (glow, `fullValueColor`); then the orb as today.
   - Orb empty: each segment with the same piece lengths and radii, but `addTranslucentOrientedTube` in `fullValueColor(path_color)`'s RGB with alpha `k_grapple_aim_no_attach_alpha`, glow 0; no orb.

   The renderer (`renderer3d_impl.cpp`, at the `s.grapple_aim` call around l. 2104) passes `start_mm = render::grappleLauncherFront(s.ego, s.ego_presentation, ego_aim, frame_tick, ego_motion)` when `s.ego_has_body && s.ego.live.arm.item == ArmItem::k_grapple`, else `path_mm[0]`. The start is the drawn box's front face even when `fp.held_items` hides the launcher in first person: the line then starts where the launcher would be, near the lower right edge of the view. Without the push, nothing ever sits inside the camera, because the first piece's radius is floored at `k_grapple_line_min_radius_mm` (2 mm) and the launcher front lies a few hundred mm from the eye.
5. **Real rope** (`addGrappleLine`): the near-end push (`travelled = min(600, full_length / 2)` when the near point is closer than 600 mm) is skipped for the first leg (`i == 0`) while the phase is `k_flying` or `k_attached`. That leg starts at `grappleLauncherFront`, on the launcher at ready weight 1. `k_retracting` keeps the push on every leg: the launcher may swing back past the head then (issue 26-09-16-04 (c)). The other legs keep the push.
6. **The X** (`render/hud_overlays_3d.hpp`): a new `drawGrappleNoAttachMark3d(camera, viewport_w, viewport_h, end_mm)`. It projects `end_mm` with `worldToScreen` and returns when the point is `behind`. Otherwise it draws the two `grappleNoAttachMarkLines` segments into `ImGui::GetBackgroundDrawList()`, first in black at thickness `k_grapple_no_attach_mark_thickness_px + 2 * k_grapple_no_attach_mark_halo_px`, then in `k_grapple_no_attach_mark_color` at `k_grapple_no_attach_mark_thickness_px`. Being 2D, the X is never buried in the ground it hit.
   - Call site: `renderer3d_impl.cpp`, inside the existing `if (!hud.modal_open && playing) { ... }` block that holds the nameplates, knowledge markers and flag markers (opens at l. 629), right after the flag-marker loop (around l. 688). Its own condition is `s.ego_has_body && s.grapple_aim.has_value() && !s.grapple_aim->orb.has_value() && s.grapple_aim->path_mm.size() >= 2`. It uses `end_mm = path_mm.back()` and the same `cam`, `ui_w` and `ui_h` as the flag markers.

### Public API sketch

```cpp
// src/unbound/render/grapple_aim_mark.hpp  (new, header-only, ImGui- and SDL-free)
namespace unbound::render {

/// \brief Alpha of a grapple aim line whose cast would not attach (engineering choice: half
///   translucent).
inline constexpr float k_grapple_aim_no_attach_alpha = 0.5f;
/// \brief Half the side of the square the no-attach X's diagonals span, logical px.
inline constexpr float k_grapple_no_attach_mark_half_px = 9.0f;
/// \brief Line thickness of the no-attach X, logical px.
inline constexpr float k_grapple_no_attach_mark_thickness_px = 3.0f;
/// \brief Dark halo added on each side of the X's lines, logical px.
inline constexpr float k_grapple_no_attach_mark_halo_px = 1.0f;
/// \brief The X's colour, RGBA in [0, 1] (red).
inline constexpr std::array<float, 4> k_grapple_no_attach_mark_color{1.0f, 0.15f, 0.15f, 1.0f};

/// \brief One screen segment, pixels, y down.
struct MarkLine {
    float x0 = 0.0f;
    float y0 = 0.0f;
    float x1 = 0.0f;
    float y1 = 0.0f;
};

/// \brief The two diagonals of the no-attach X centred on (`cx`, `cy`): with
///   h = k_grapple_no_attach_mark_half_px, first (cx - h, cy - h) to (cx + h, cy + h), then
///   (cx - h, cy + h) to (cx + h, cy - h). Both pass through the centre at their midpoint and are
///   perpendicular. Any finite centre, on or off the viewport. Pure.
[[nodiscard]] constexpr std::array<MarkLine, 2> grappleNoAttachMarkLines(float cx, float cy);

}  // namespace unbound::render
```

```cpp
// src/unbound/render/entity_effects.hpp

/// \brief The front-face centre of the arm launcher as `addArmWeaponBox` draws it, mm world:
///   with pose = armWeaponBoxPose(state, aim, now, motion, presentation),
///   pose.center + pose.forward * pose.half_extents.z.
/// \pre `aim.frame` unit; `state.live.arm.item == ArmItem::k_grapple`; every field of `motion`
///   finite (armWeaponBoxPose's preconditions).
/// \detail At ready weight 1 (the hook flying or attached, or a cast tick) the launcher is its
///   held pose, so the result lies on `grappleMuzzlePoint(state, aim.frame)` within 1 mm; while
///   the arm readies or stows it follows the drawn box. Pure.
[[nodiscard]] unbound::render3d::Vec3 grappleLauncherFront(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::WeaponAim const& aim, unbound::TickPoint now, unbound::BodyMotion const& motion);

/// \brief Draws the grapple aim help from `start_mm` along the flight, and its end by outcome.
/// \detail The drawn polyline is `start_mm`, then `aim.path_mm[1..]` (path_mm[0], the sim's
///   launch origin from the tick state, is replaced by the caller's drawn launcher front). Each
///   consecutive pair is drawn in `addMarkerBeam`'s pieces (same piece lengths, radius
///   max(k_grapple_line_min_radius_mm, farthest camera distance * k_marker_beam_target_px / 2 /
///   viewport_px_per_radian)) but with NO near-camera push on any segment (start offset 0).
///   - `aim.orb` set (the cast attaches): opaque cylinders in fullValueColor(path_color) with glow
///     k_glow_peak_marker_beam, as addMarkerBeam; then the orb, `addSphere` when `orb.opaque`,
///     else `addTranslucentSphere`, at center_mm with radius_mm and its colour.
///   - `aim.orb` empty (the cast would not attach: ground hit or miss): uncapped translucent tubes
///     (`addTranslucentOrientedTube`) in fullValueColor(path_color)'s RGB at alpha
///     k_grapple_aim_no_attach_alpha, glow 0; no orb. The red X at the end is drawn by
///     drawGrappleNoAttachMark3d (hud_overlays_3d.hpp), not here.
///   Fewer than two path points: nothing. A zero-length pair is skipped, the rest still drawn.
/// \pre `viewport_px_per_radian > 0`.
void addGrappleAim(unbound::render3d::EntityRenderer& entity_renderer,
                   unbound::GrappleAimOverlay const& aim, unbound::render3d::Vec3 const& start_mm,
                   unbound::render3d::Vec3 const& camera_pos_mm, double viewport_px_per_radian);

// addGrappleLine: signature unchanged; its \detail (1) gains: "The first leg (i == 0) is never
// pushed while the phase is k_flying or k_attached: it starts at grappleLauncherFront, on the
// drawn launcher, in every view. k_retracting pushes every leg as above." Its hand point is
// documented as grappleLauncherFront(state, presentation, aim, now, motion).
```

```cpp
// src/unbound/render/hud_overlays_3d.hpp

/// \brief Draws the red X that marks where a non-attaching grapple cast ends: the two
///   grappleNoAttachMarkLines (grapple_aim_mark.hpp) around worldToScreen(end_mm), each first in
///   opaque black at k_grapple_no_attach_mark_thickness_px + 2 * k_grapple_no_attach_mark_halo_px,
///   then in k_grapple_no_attach_mark_color at k_grapple_no_attach_mark_thickness_px, into the
///   ImGui background draw list (under the HUD layout). Nothing when `end_mm` projects behind
///   the camera. A centre outside the viewport is drawn as is (clipped by ImGui).
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawGrappleNoAttachMark3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                               int viewport_h, unbound::render3d::Vec3 const& end_mm);
```

`app/preview_overlays.hpp`: the `grapple_aim` paragraph of `buildPreviewOverlays`' `\detail` (around l. 106-111) becomes:
> `grapple_aim` is set iff ego_has_body and previewGrappleAim(*world, *map, ego, held.aim_target) has a value: path_mm = the preview's path (mm doubles), path_color = k_grapple_line_color's RGB at alpha 1, for every outcome. `orb` is set iff the cast's outcome is k_attached: at hit.anchor with radius grappleAimOrbRadiusMm(|anchor - preview origin| in mm), in k_grapple_line_color (alpha 1), opaque. k_ground and k_miss leave `orb` empty, which means "would not attach" to the renderer (translucent line, X at the path's end). It is independent of show_path and L.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `render/entity_visual_tuning.hpp` (one constant deleted) | `//src/unbound/render:entity_visual_tuning` | 74 |
| `app/preview_overlays.hpp` (doc only) | `//src/unbound/app:preview_overlays` | 23 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |
| `render/hud_overlays_3d.hpp` | `//src/unbound/render:hud_overlays_3d` | 13 |
| `render/grapple_aim_mark.hpp` (new) | `//src/unbound/render:grapple_aim_mark` | 0 |
| `render/renderer_api.hpp` | `//src/unbound/render:api` | 222, **not edited** |

The 74-dependent edit is one deleted line in step 1. Size: about 11 files (`preview_overlays.hpp/.cpp`, `preview_overlays_test.cc`, `entity_visual_tuning.hpp`, `grapple_aim_mark.hpp`, `entity_effects.hpp/.cpp`, `hud_overlays_3d.hpp/.cpp`, `renderer3d_impl.cpp`, `render/BUILD.bazel`) plus the issue file, in two modules, about 60-90 coder turns.

### Derived data

None. No sim state, snapshot version, kernel hash, hold table, layout or baked map changes. `previewGrappleAim` and its tests are unchanged.

## Acceptance criteria

- `buildPreviewOverlays` and `PreviewOverlayCache::update`: `grapple_aim->orb` is set iff the preview's outcome is `k_attached`; for `k_ground` and `k_miss` it is empty; `path_mm` equals the preview's path and `path_color` is `k_grapple_line_color` RGB, alpha 1, for all three outcomes (`app:preview_overlays_test`).
- `grep -rn k_grapple_aim_ground_color src tools` finds nothing.
- `grappleLauncherFront` exists as sketched, and `addGrappleLine` uses it for its hand point (diff).
- `addGrappleAim` takes `start_mm`, draws its first segment from it, and passes start offset 0 for every segment. `addMarkerBeam`'s own output is unchanged: the shared helper gets `markerBeamStartOffsetMm` and opaque from it (diff).
- `renderer3d_impl.cpp` passes `grappleLauncherFront(s.ego, s.ego_presentation, ego_aim, frame_tick, ego_motion)` as `start_mm` when the ego has a body and holds the grapple, and calls `drawGrappleNoAttachMark3d` inside the `!hud.modal_open && playing` block, under the condition in Design 6 (diff).
- `addGrappleLine` skips the near push for leg 0 in `k_flying` and `k_attached` only (diff, and its updated Doxygen).
- The scene-viewer shots below show, for light, medium and heavy and at 1280x720 and 1920x1080:
  - in first person, the line starts at the launcher or at the lower right edge of the view, never as a floating start in front of the crosshair;
  - in side view, the line starts on the launcher;
  - wall hits: opaque line and pink orb;
  - ground and sky: translucent line, no orb, and a red X with a dark halo at the end that reads at both sizes.
- Issue `docs/issues/low-26-09-13-01-grapple-cord-look.md` no longer lists item (b), and items (a) and (c) remain.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

Shots for the art critic, after the step-2 build, from the worktree root. `--hud default` makes sure the background ImGui list is drawn; shot time 900 ms, a 10 ms multiple:

```sh
V=bazel-bin/tools/scene_viewer/scene_viewer
O=generated/sv/grapple-aim-legibility
shoot() { "$V" --out "$O/$1" --map flat --suit "$2" --arm-item grapple --hud default \
    --structure "box:$3,0,3000,500,8000,3000" --camera "$5" $7 \
    --do "look:0,$4@0,throw_hold:2000@300" --at 900 --size "$6"; }
for size in 1280x720 1920x1080; do for suit in light medium heavy; do
  shoot "wall20_${suit}_first_$size"  "$suit" 20000 0   first "$size" ""
  shoot "ground_${suit}_first_$size"  "$suit" 90000 -10 first "$size" ""
  shoot "sky_${suit}_first_$size"     "$suit" 90000 30  first "$size" ""
  shoot "wall20_${suit}_side_$size"   "$suit" 20000 0   side  "$size" "--distance 30000"
  shoot "sky_${suit}_side_$size"      "$suit" 90000 30  side  "$size" "--distance 30000"
done; done
```

## Test contract

- `buildPreviewOverlays` (grapple part); `PreviewOverlayCache::update` is the same through its own entry:
  - Classes: an aim at a structure (`k_attached`), at the ground near by (`k_ground`) and at the sky (`k_miss`); not charging, and no body (`grapple_aim` empty; unchanged behaviour).
  - Assert: orb present iff attached. The attached orb keeps its existing relations (centre at the anchor, radius rule, colour, opaque). Ground and miss have an empty orb. The path equals the preview's path in all three.
  - `AGroundCastGivesATranslucentGroundColouredOrb` is rewritten by the coder to assert the empty orb (see Sequencing). The tester audits it.
- `grappleLauncherFront`:
  - Classes: each suit (light, medium, heavy) with the arm item `k_grapple`, in two states: charging, and a hook `k_flying` (ready weight 1).
  - Assert: the result equals `armWeaponBoxPose(...).center + forward * half_extents.z` of the same arguments (within 1e-6 mm). In the flying state it lies within 1 mm of `grappleMuzzlePoint(state, aim.frame)`.
  - Precondition violation (an arm item other than `k_grapple`) is undefined; do not test it.
- `grappleNoAttachMarkLines`:
  - Classes: a centre inside a 1280x720 viewport, the origin (0, 0), and a centre off-screen (negative and beyond the width).
  - Assert relations: each segment's midpoint is the centre; each segment's |dx| and |dy| are equal to each other and to `2 * k_grapple_no_attach_mark_half_px`; the two segments are perpendicular (dot product of directions 0); the first runs down-right, the second up-right (screen y down).
- Not unit-testable: `addGrappleAim`, `addGrappleLine` and `drawGrappleNoAttachMark3d`. `EntityRenderer` has no headless seam (issue 26-09-03-00) and ImGui draws need a context. They are covered by the shots above.
- Do not test: the values of `k_grapple_aim_no_attach_alpha` or the X's size, thickness, halo or colour; the renderer's call-site gating; `previewGrappleAim` (unchanged).
- Smoke: the scene-viewer shot list above (sky and ground: translucent line plus X; wall: opaque line plus orb), driven through `buildPreviewOverlays`, which the app uses too.

## Playtest steps

- P-WPN-93 Grapple aim reads hold/no-hold (`./play` local on `testbed`, grapple on the arm, each suit; first person then third person; 1280x720 then 1920x1080). Hold the throw key aimed at:
  - a structure 20 m away: an opaque pink line from the launcher to a pink orb on it;
  - the ground 10 m ahead: a half-translucent line ending in a red X on the ground;
  - the sky: a half-translucent line ending in a red X at the end of the grapple's reach.

  Then strafe left/right while charging, in third person: the line stays on the launcher's muzzle, and in first person it starts at the launcher or the lower right edge of the view. Release at a structure: the rope also leaves the launcher in first person.
  - Wrong: the line starts in mid-air in front of the crosshair; it lags beside the launcher while strafing; an X shows on a structure hit; an orb shows on a ground hit; the X is buried in the ground.
  - Over-corrected: the X is so large or bright that it hides the target; the translucent line vanishes on the dark sky at 40 m.
  - The orchestrator rewrites `P-WPN-57`'s ground-orb and "Known: mid-air start" lines to match.

## Sequencing

1. **Producer.** In `app/preview_overlays.cpp` `buildGrappleAimPart`, set the orb only for `k_attached`. Rewrite the `grapple_aim` paragraph in `app/preview_overlays.hpp` as quoted above. Delete `k_grapple_aim_ground_color` from `render/entity_visual_tuning.hpp`. Retarget `app/preview_overlays_test.cc` `AGroundCastGivesATranslucentGroundColouredOrb` (around l. 655-671) to assert `orb` is empty, rename it `AGroundCastGivesThePathWithoutAnOrb` and list it under "Tests I rewrote or deleted". Green on its own: ground and miss now show an opaque line without an end mark until step 2.
2. **Renderer, one commit.**
   - Add `render/grapple_aim_mark.hpp` and its `cc_library` (`:grapple_aim_mark`, hdrs only, no deps).
   - Add `":grapple_aim_mark"` to the deps of `:entity_effects` and `:hud_overlays_3d`.
   - `entity_effects.hpp/.cpp`: add `grappleLauncherFront`, the file-local piece helper (addMarkerBeam unchanged), `addGrappleAim(..., start_mm, ...)`, and the leg-0 rule in `addGrappleLine` with its Doxygen.
   - `hud_overlays_3d.hpp/.cpp`: add `drawGrappleNoAttachMark3d`.
   - `renderer3d_impl.cpp`: the `start_mm` argument and the X call site (Design 4 and 6).
   - Check every existing `addGrappleAim` caller with `grep -rn addGrappleAim src tools` (today only `renderer3d_impl.cpp`).
   - Remove item (b) from `docs/issues/low-26-09-13-01-grapple-cord-look.md`.
3. Render the shot list into `generated/sv/grapple-aim-legibility/` for the art critic (not committed).

Disjoint from plans that do not touch `entity_effects.*`, `hud_overlays_3d.*`, `renderer3d_impl.cpp` or `preview_overlays.*`. Do not run it beside a plan that edits `renderer3d_impl.cpp`'s overlay phase.

## Out of scope / follow-ups

- **Ego-motion-aware grapple preview** (the developer's third question, a separate plan, `normal`).
  - Today's error: the hook inherits the ego's velocity (`hookLaunchVelocity`), so the arc is right at release. But the sim retracts the hook when the rope path from the moving owner end grows past `Grapple::range` (40 m, `grapple_step.cpp` around l. 692), while the preview measures straight distance from the frozen origin. With the row's 80 m/s launch speed and 1 s lifetime: flying at 30 m/s toward a wall, the hook moves at about 110 m/s, and the real rope reaches 40 m only after about 0.5 s, about 55 m out. So the preview says "miss" for walls 40-55 m away that would catch. Flying away, it shows catches that retract. Rope wrapping and snapping during the flight are also ignored.
  - Shape: a new `preview/` function that steps a copy of the ego through `step()` with the held keys, as `predictTrajectory` does, for up to `lifetime / tick` = 100 ticks. It advances the hook in lockstep and applies the sim's rope-length rule against the ego's muzzle each tick (optionally `updateRopePivots` for wrap and snap).
  - Cost: up to 100 `step()` calls per frame while charging; the path tube already runs 200 per rebuild. About 4-5 files in `preview/` and `app/`.
  - Probe first: the miss/hit disagreement rate and the frame cost over a set of jetting and skiing approaches (`runScripted`).
- Issue 26-09-28-04 keeps its beam and marker-beam points; its grey-orb sentence is obsolete (orchestrator).
- The 2D renderer could get the same aim help; nobody asked for it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [ ] Geometric premises carry a probe result. Not run: the claim that the launcher front sits in front of the first-person camera (and on screen or just below it) for all three suits rests on the `armWeaponBoxPose` contract and the `draw_held` rule, not on a measurement. The shot list checks it.
- [x] Playtest ID P-WPN-93 is free; issue IDs exist; the shot time 900 ms is a 10 ms multiple; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the 222-dependent `renderer_api.hpp` is not edited; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
