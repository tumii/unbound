#ifndef UNBOUND_APP_VIEW_TUNING_HPP
#define UNBOUND_APP_VIEW_TUNING_HPP

#include <SDL3/SDL.h>

// Camera/view tuning for the 3D path: the debug fly camera, the gameplay chase
// camera, the third/first-person mouselook cameras, and the top-down map-select
// (respawn) camera plus its spawn-pick raymarch and preview markers. All numbers
// are plain millimetres/radians -- render3d is untyped. Hand-edited knobs, not
// gameplay balance. Data leaf: no algorithm, so both the camera helpers and the
// main loop can name it without a cycle.
namespace unbound::render {

// Debug fly-camera tuning: hand-edited knobs for the free-fly debug camera in
// the 3D path -- not gameplay balance. World units are millimetres; the
// rolling-hills map is ~800 m across.
constexpr double k_fly_speed_mm_per_s = 120'000.0;    // 120 m/s base glide
constexpr double k_fly_boost = 4.0;                   // Left Shift multiplier
constexpr double k_fly_mouse_sensitivity = 0.0025;    // radians per pixel of look
constexpr double k_fly_pitch_limit = 1.5533;          // ~89 deg, avoids gimbal flip
constexpr double k_free_camera_far_mm = 3'000'000.0;  // FrameScene::camera_override's far plane

// Gameplay chase-camera tuning: the camera sits OFF the slice plane,
// perpendicular to slice.direction, and looks back at the ego -- turning the
// 2D side view into a real 3D angle while keeping movement/aiming semantically
// identical. Hand-tuned knobs (world millimetres/radians), not gameplay
// balance. The rolling-hills players are ~1.8 m tall.
//   * Placed on the (slice.direction.y, -slice.direction.x) side so world
//     +slice.direction runs LEFT-TO-RIGHT on screen, matching the 2D view;
//     the other side would mirror the A/D mental map.
//   * Perpendicular distance is the mouse-wheel dolly (replacing 2D applyZoom),
//     clamped to [min, max].
constexpr double k_chase_distance_default_mm = 6'000.0;  // 6 m off the slice
constexpr double k_chase_distance_min_mm = 2'000.0;      // 2 m (closest dolly)
constexpr double k_chase_distance_max_mm = 20'000.0;     // 20 m (furthest dolly)
constexpr double k_chase_dolly_step = 1.15;              // per wheel notch (matches 2D zoom step)
constexpr double k_chase_height_mm = 1'800.0;     // camera height above the ego's feet anchor
constexpr double k_chase_look_height_mm = 900.0;  // look-at height above the ego's feet (mid-body)
constexpr double k_chase_near_mm = 100.0;         // 0.1 m
constexpr double k_chase_far_mm = 3'000'000.0;    // 3 km: see across the ~800 m map through fog

// Third-person mouselook camera. The mouse-wheel dolly shares the chase
// camera's step/clamps (k_chase_dolly_step, k_chase_distance_min/max) so the
// wheel feels identical in both views. Look sensitivity is NOT a knob here --
// it is a player setting (GameConfig's mouse_dpi/mouse_cm_per_360, converted
// by app/mouse_sensitivity.hpp).
constexpr double k_third_pitch_limit = 1.2;              // rad (~69 deg): camera tilt clamp
constexpr double k_third_distance_default_mm = 5'000.0;  // 5 m behind the ego
constexpr double k_third_height_mm = 1'400.0;  // camera height above the ego's feet anchor
// The wheel's dolly scale on a third-person port rig's distance: the legacy wheel range relative
// to the legacy default distance (0.4 .. 4.0).
constexpr double k_third_dolly_scale_min = k_chase_distance_min_mm / k_third_distance_default_mm;
constexpr double k_third_dolly_scale_max = k_chase_distance_max_mm / k_third_distance_default_mm;

// Third-person aim: the CENTER crosshair ray -> first terrain hit (same
// coarse raymarch step as the map picker -- terrain features are ~90 m wide,
// so 0.5 m cannot tunnel); a miss (sky) falls back to a far point along the
// ray at the max distance, which matches the 3 km far plane.
constexpr double k_third_aim_max_distance_mm = 3'000'000.0;
constexpr double k_third_aim_step_mm = 500.0;

// First-person mouselook: no chase camera to protect here, so the only real
// bound at vertical is the forward-vector gimbal flip the fly camera also
// avoids -- reuse its value rather than inventing a second "near vertical"
// number.
constexpr double k_first_pitch_limit = k_fly_pitch_limit;  // ~89 deg

// Respawn "map select" camera: a static, true top-down ORTHOGRAPHIC look at
// the whole terrain -- parallel projection removes the perspective error a
// tilted/foreshortened view would add to spawn placement. The mouse
// raymarches against the heightfield (parallel rays, see camera3d.hpp) to
// place a spawn point and slice direction.
constexpr double k_map_cam_pitch = -1.5707963267948966;  // -pi/2: straight down (true top-down)
constexpr double k_map_cam_yaw = 1.5707963267948966;     // +pi/2: look toward +y, so world +x runs
                                                      // left->right on screen (matches the 2D view)
constexpr double k_map_cam_vertical_fov = 1.0;  // rad (~57 deg); unused (camera is orthographic)
// Frame the map's full diagonal into the ortho half-height with slack -- the
// diagonal is the largest on-ground span, so fitting it guarantees the whole
// map clears the viewport at any reasonable aspect ratio. Playtest-tunable.
constexpr double k_map_cam_fit_margin = 1.2;
constexpr double k_map_cam_near_mm = 100.0;        // 0.1 m
constexpr double k_map_cam_far_mm = 3'000'000.0;   // 3 km: covers the far corner from the high eye
constexpr double k_map_cam_height_mm = 500'000.0;  // 500 m: camera altitude, straight down

// Spawn-pick raymarch. gen_rolling_hills features vary on a ~90 m horizontal /
// ~16 m vertical scale, so a 0.5 m coarse step cannot tunnel through a hill;
// the library then bisection-refines the hit. Max distance spans the full
// elevated-eye-to-far-corner diagonal (~2.3 km on the 1600 m map) with margin.
constexpr double k_map_pick_step_mm = 500.0;
constexpr double k_map_pick_max_distance_mm = 3'000'000.0;

// Preview marker sizes at map scale (the map is ~800 m across, so a few-metre
// marker reads without dominating the view).
constexpr double k_map_marker_radius_mm = 4'000.0;     // spawn point dot (~4 m)
constexpr double k_map_dir_dot_radius_mm = 1'500.0;    // slice-direction polyline dots (~1.5 m)
constexpr int k_map_dir_dot_count = 32;                // dots along the spawn->cursor preview line
constexpr double k_map_preview_z_offset_mm = 1'000.0;  // lift markers ~1 m so they aren't buried
// Yellow, matching the 2D birds-eye crosshair (255,220,60); the direction line
// is translucent like its 2D counterpart (alpha 160/255).
constexpr SDL_FColor k_map_spawn_marker_color{1.0f, 0.863f, 0.235f, 1.0f};
constexpr SDL_FColor k_map_dir_line_color{1.0f, 0.863f, 0.235f, 0.627f};
// Neither spawn marker is a depth-tested 3D sphere any more: the remembered/
// selected one is render/hud_overlays_3d.cpp's drawSpawnMarker3d (ring + heading
// arrow, PRIMARY fill / SECONDARY ring + name), and the live in-progress pick
// (render/renderer3d_impl.cpp's drawMapSelectPreviewOverlay) draws this dot +
// trail in screen space too -- both exempt from the depth test that would
// otherwise let an upper terrain slab on a multi-layer map bury them, same as
// the zone overlay (spawn_zone_renderer.cpp). 2D's birds-eye view has no depth
// buffer at all, so it never had this problem.
// "Spawning in" ghost shell: a translucent, secondary-colored render3d sphere
// enclosing a translucent preview capsule at a player's spawn point during
// their respawn countdown (own + others') -- the capsule stays visible
// through the shell for the whole countdown, standing in for the live body
// that does not exist in the world yet. Radius and center are DERIVED from
// the suit's own capsule (render/suit_render.hpp's capsuleCenterUpMm /
// spawnGhostShellRadiusMm), never a hardcoded radius -- see ISSUES.md "Spawn
// sphere must ENCLOSE the capsule, not sit next to it". A first-person
// preview puts the camera inside the shell; render/entity_renderer.hpp's
// ghost-shell pipeline (cull NONE) is what keeps it from rasterizing to
// nothing in that case.
constexpr float k_spawn_ghost_sphere_alpha = 0.35f;
// Shell radius is this multiple of the suit's own tight bounding-sphere
// radius (spawnGhostShellRadiusMm) -- >1 so the shell clears the capsule
// surface with daylight instead of grazing it. Playtest-tunable.
constexpr double k_spawn_ghost_shell_margin_scale = 1.35;
// Preview capsule: translucent (never full-strength opaque) so it reads as
// "materializing," not as an already-spawned, shootable target -- a higher
// alpha than the shell so the body reads as the denser element and the shell
// as the thin membrane around it.
constexpr float k_spawn_preview_capsule_alpha = 0.6f;

// Map-select ImGui overlays: the loadout picker is anchored by its top-right
// corner to the viewport's top-right, and the "Spawn Here" confirm button by
// its bottom-center to the viewport's bottom-center. Same margin for both.
constexpr float k_loadout_panel_margin_px = 16.0f;

// The join funnel's fixed dialog column (main.cpp's Loadout panel + join
// prompt, ISSUES.md's ship-gating playtest 2026-08-09): both live at a FIXED
// width in the top-right corner, stacked with k_loadout_panel_margin_px as
// the gap between them, instead of the prompt floating over the map. The map
// overview (both backends' makeBirdsEyeCamera/makeMapSelectCamera) shrinks and
// re-centers into what's left of the window so the column never overlaps it.
constexpr float k_funnel_dialog_width_px = 320.0f;
constexpr float k_funnel_dialog_reserved_width_px =
    k_funnel_dialog_width_px + 2.0f * k_loadout_panel_margin_px;

// The team/loadout steps' prompt draws centred just above the viewport's own centre instead of in
// the dialog column (PLAN-minimap-again): this is the gap between the prompt window's bottom edge
// and that centre point.
constexpr float k_join_prompt_centre_gap_px = 24.0f;

// Top-left corner margin shared by the always-visible ping/fps readout
// (render/hud.cpp) and the chat panel stacked directly under them -- one
// number so the three never drift out of alignment.
constexpr float k_hud_corner_margin_px = 12.0f;

// PLAN-ctf-hud: drawMatchHud's own top-centre window (front label, spectator strip, banner --
// the scores/phase clock moved to the `score` HUD element) sits below the default `score`
// element's own resolved rect (offset 8 + height 56 + an 8px gap).
constexpr float k_match_hud_top_px = 72.0f;

// Chat overlay (top-left, stacked under the fps/ping readout so it never
// competes with the bottom-left status bars): how long a delivered line
// stays fully opaque and how long it then takes to fade out. A line older
// than the sum is not drawn at all -- unless the input field is open, which
// shows the whole ring opaque.
constexpr double k_chat_line_hold_s = 12.0;
constexpr double k_chat_line_fade_s = 3.0;
constexpr float k_chat_panel_width_px = 520.0f;

// Chase/third-person spring arm (render/camera_arm.hpp's resolveSpringArm,
// ISSUES.md "Third-person / chase camera clips through terrain"): shortens
// the dolly-controlled arm toward the ego when solid volume blocks the line
// of sight, so a hill or cave ceiling never cuts the view.
//   * Clearance keeps the eye from grazing a surface once stopped -- bigger
//     than k_chase_near_mm so the near plane never clips it, small enough not
//     to read as an exaggerated pull-back.
//   * Minimum distance is the hard floor the arm can shrink to even wedged
//     into a tight corner -- clears the heaviest suit's capsule radius
//     (the heavy suit's row of the suit table, 700 mm) with margin, so the eye never sits
//     inside the ego's own body.
//   * Step is the coarse marching increment (bisection-refined on a hit, see
//     k_camera_arm_refine_iterations) -- well under the smallest feature the
//     arm should never tunnel through, matching the third-person aim probe's
//     own step at this world scale.
constexpr double k_camera_arm_clearance_mm = 250.0;
constexpr double k_camera_arm_min_distance_mm = 1'000.0;
constexpr double k_camera_arm_step_mm = 250.0;

}  // namespace unbound::render

#endif  // UNBOUND_APP_VIEW_TUNING_HPP
