/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/map_view.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/spawn_zone_mesh.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Affine transform from world millimeters to screen pixels. Horizontal offset follows the
///   player (see followCamera), clamped so the view never shows past the map edges; scale is
///   mouse-wheel-adjustable.
struct Camera {
    double pixels_per_mm = 0.1;
    double origin_screen_x = 0.0;
    double origin_screen_y = 0.0;
};

/// \brief Closest-zoom bound.
inline constexpr double k_max_pixels_per_mm = 0.15;

/// \brief A default camera centered on the window with the closest-zoom scale.
Camera makeDefaultCamera(int window_width, int window_height);

// Slice (the playable 2D cut through the map) is defined in common/types.hpp
// and shared with physics, which uses it to *constrain* the player to
// the line, not just orient controls -- see step()'s doc comment for why.

/// \brief Signed distance along `slice` from its origin to world `(world_x, world_y)` -- the 2D
///   renderer's horizontal world coordinate.
double sliceCoordinate(Slice const& slice, double world_x, double world_y);

/// \brief Inverse of the main camera's world-to-screen transform: a screen pixel -> the world
///   point on the slice plane (`slice.origin + slice.direction * s`, at the corresponding world z)
///   that maps there.
/// \detail Used for aiming with the mouse cursor (e.g. picking a projectile's launch direction).
Vec3d screenToWorld(Camera const& camera, Slice const& slice, float screen_x, float screen_y);

/// \brief The range of slice coordinates (`[*s_min, *s_max]`, both signed distances from
///   `slice.origin`) for which the line stays inside the map's horizontal bounding square.
/// \detail Unlike just using `map.width_m`, this is exact for any origin/angle: a diagonal slice
///   generally exits through a different point (and at a different distance) than an axis-aligned
///   one would. Used to bound camera panning/zoom-out so the view can't show past where the slice
///   actually leaves the map.
void sliceVisibleRange(Slice const& slice, GameMap const& map, double* s_min, double* s_max);

/// \brief Furthest-zoom bound: the scale at which the slice's entire in-map segment fits in the
///   window.
double minPixelsPerMm(GameMap const& map, Slice const& slice, int window_width);

/// \brief The smallest on-screen radius, in pixels, the 2D backend draws a projectile's head and
///   trail at: half of `k_projectile_trail_min_px` (visuals.hpp), the same floor the 3D backend
///   keeps.
inline constexpr double k_min_slice_projectile_radius_px = k_projectile_trail_min_px / 2.0;

/// \brief The world radius the 2D backend draws a projectile of true radius `radius_mm` at:
///   max(radius_mm, k_min_slice_projectile_radius_px / pixels_per_mm). Pure.
/// \pre pixels_per_mm > 0.
[[nodiscard]] double sliceProjectileDrawRadiusMm(double radius_mm, double pixels_per_mm);

/// \brief Adjusts `camera->pixels_per_mm` by one mouse-wheel step (`wheel_y`, as from
///   `SDL_MouseWheelEvent::y`), clamped to `[min_pixels_per_mm, k_max_pixels_per_mm]`.
void applyZoom(Camera* camera, double wheel_y, double min_pixels_per_mm);

/// \brief Centers `*camera` on the player's position (projected onto the slice) and height.
/// \detail Horizontally, this is clamped so the visible window never extends past where the slice
///   leaves the map (locking to the midpoint of the slice's in-map segment once the whole thing
///   fits on screen); vertically there's no boundary, so it just follows.
void followCamera(Camera* camera, double target_slice_coord, double target_world_z,
                  GameMap const& map, Slice const& slice, int window_width, int window_height);

/// \brief Draws the map's solid volume along `slice` as seen by `camera`: every run of
///   sliceGroundColumns over the window's slice range at 160 samples as a vertical fill line (an
///   unbounded end reaching the window edge), and each matching run face of neighbouring samples
///   (same run count) joined in the outline colour.
/// \todo ISSUE 26-07-31-01 2D backend: layer volume and LayerStyle in ground/overview
void drawGround(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                Slice const& slice, int window_width, int window_height);

/// \brief Draws a vertical yellow (map.bounds_style) line with grid ticks at every crossing of
///   `slice` with `effectivePlayBounds(map)` (boundsLineCrossings: a rectangle's slab entry/exit
///   or a circle's two chord ends), faded by distance from the ego (or the camera's own
///   centre when it has no body) by `boundsGridFade(distance, draw_distance_mm)`, the same way the
///   3D faces fade; `draw_distance_mm <= 0` draws nothing.
/// \detail Up to two crossings (entry/exit); each independently faded and skipped once its alpha
///   drops to/below 0.01. A tick is drawn at every multiple of `map.bounds_style.grid_spacing_mm`
///   in world z within the window's visible z range, `k_bounds_2d_tick_mm` half-length. Call after
///   `drawGround`, before structures.
void drawPlayBounds2D(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                      Slice const& slice, int window_width, int window_height, bool ego_has_body,
                      double ego_x_mm, double ego_y_mm, double draw_distance_mm);

/// \brief The slice-coordinate range [s_min_mm, s_max_mm] a 2D view shows.
struct SliceWindowMm {
    double s_min_mm = 0.0;
    double s_max_mm = 0.0;
};

/// \brief The slice-coordinate range `camera` shows across a window `window_width` pixels wide:
///   [(0 - origin_screen_x) / pixels_per_mm, (window_width - origin_screen_x) / pixels_per_mm].
/// \pre camera.pixels_per_mm > 0.
[[nodiscard]] SliceWindowMm cameraSliceWindow(Camera const& camera, int window_width);

/// \brief The local x and z extent of the arc `(radius_mm * sin(a), -radius_mm * cos(a))` for a
///   in the closed sweep from `sweep_start_rad` to `sweep_start_rad + sweep_rad` (either sign).
struct ArcSliceExtent {
    double x_min_mm = 0.0;
    double x_max_mm = 0.0;
    double z_min_mm = 0.0;
    double z_max_mm = 0.0;
};

/// \brief The exact `ArcSliceExtent` of an arc: its two end points plus every multiple of pi/2
///   inside the sweep, where the curve reaches its x or z extreme (±radius_mm). Pure.
[[nodiscard]] ArcSliceExtent arcSliceExtent(double radius_mm, double sweep_start_rad,
                                            double sweep_rad);

/// \brief A plan radius about (center_x_mm, center_y_mm) holding everything drawStructureSlices
///   draws for `s` on any slice: a slice line farther than this from the centre draws nothing,
///   and every drawn point's slice coordinate lies within this of the centre's.
/// \detail Untilted, untapered boxes and wedges: the footprint half diagonal; untilted arcs:
///   hypot(|radius|, |length| / 2) (the drawn silhouette box); untilted bends: sqrt(2) times
///   (|bend_radius| + |radius| + max(0, thickness)) (the footprint box); frustum: the larger
///   radius; sphere: the radius; tilted structures, tapered boxes and capsules: the bounding
///   sphere radius (they draw their exact cut). Each grows by 1 mm for rounding. Pure.
[[nodiscard]] double structureSliceReachMm(StructurePrimitive const& s);

/// \brief Draws each of `structures`'s intersection with the vertical slice plane as a filled,
///   outlined cross-section (2D is a horizontal cut, so this is all it can honestly show of a
///   structure), in `fill_color`/`outline_color` at `outline_thickness_px`.
/// \detail Plain box cuts are exact rectangles; a tapered box (`boxIsTapered`) and a tilted box
///   or wedge (`structureTilted`) draw the exact convex polygon of their `structureSlicePoints`
///   (world/structure_section.hpp; ordered around their centroid), nothing when fewer than three
///   points exist; wedges are exact trapezoids; arcs are approximated by their
///   bounding cross-section (arcSliceExtent), a sloped arc's lifted by slope * local y at each end
///   of the span (a parallelogram); a bend is approximated by its bounding cross-section's z extent
///   over the span where the slice crosses its plan-view footprint rectangle (structureFootprint).
///   `outline_thickness_px <= 1.0` draws a plain 1px loop; a larger value grows the loop outward
///   from its own centroid in ~0.5px steps. Call after drawGround so the silhouettes sit over the
///   terrain curtain. `drawDeployableSlices` (below) reuses this for a single deployable's own
///   solid, so its box cross-section is drawn identically to a map structure's. With `d` the
///   horizontal distance from the slice line to a frustum's axis or a sphere's centre and `s0` the
///   slice coordinate of the foot of that perpendicular: a frustum draws the straight-sided quad
///   joining its bottom chord `s0 +- sqrt(r_b^2 - d^2)` at the bottom z to its top chord `s0 +-
///   sqrt(r_t^2 - d^2)` at the top z (the true section has hyperbolic sides; this is an
///   approximation), an end at or beyond its disc's radius collapsing to the point `(s0, z*)` with
///   `r(z*) = d`, nothing when `d >= max(r_b, r_t)`; a sphere draws a filled, outlined circle at
///   `(s0, center_z)` of radius `sqrt(R^2 - d^2)`, nothing when `d >= R`; a capsule draws the
///   polygon of its `structureSlicePoints` (support points on its exact cut, refined until each
///   edge lies within `k_capsule_slice_gap_mm` of it), nothing when the plane misses it.
///   A structure farther from the slice line than `structureSliceReachMm`, or (with `visible`)
///   whose reach about its slice coordinate misses `visible` padded by the outline width, is
///   skipped before any per-kind work; those draw nothing on screen anyway.
/// \pre Every capsule has radius_mm > 0 and half_z_mm >= 0.
void drawStructureSlices(SDL_Renderer* renderer, Camera const& camera,
                         std::span<StructurePrimitive const> structures, Slice const& slice,
                         SDL_FColor fill_color, SDL_FColor outline_color,
                         float outline_thickness_px = 1.0f,
                         std::optional<SliceWindowMm> visible = std::nullopt);

/// \brief Draws each map structure's slice cross-section (drawStructureSlices, 1px outline) in
///   its own resolved style: `sliceStructureColors(s.style)` (overview/overview_structures.hpp),
///   fill and outline, structure by structure in order. `visible` culls as in
///   drawStructureSlices.
void drawStyledStructureSlices(SDL_Renderer* renderer, Camera const& camera,
                               std::span<StructurePrimitive const> structures, Slice const& slice,
                               std::optional<SliceWindowMm> visible = std::nullopt);

/// \brief Draws every deployable's box cross-section (via drawStructureSlices) plus a
///   hitpoint(+shield) bar 300mm above its top, spanning its own slice-cut width.
/// \detail With `owner = sceneAgentColors(scene, palette, d.spawn.owner, d.spawn.team_id)`: fill
///   colour is `deployableColor(owner.team, hitpoints / hitpoints_max)` (a mine:
///   `mineBodyColor(d, now, owner.team)`). Outline is `owner.effect` (opaque) while a shield
///   remains and isn't mid-blink-off (`render:: shieldRegenerating`'s overload that takes the raw
///   shield fields, gating the same solid/blink rule `render::shieldDrawBorder` names --
///   deployables keep this always-on-or- blinking shell unlike a suit's own shield, see
///   `drawPlayer`), else `mineCoreColor(payload)` for a mine (its payload accent), else
///   `k_structure_slice_outline`. The bar reuses drawCapsuleStatusBars' own frame/backing/fill look
///   (border, height, colors) with a shield overlay only when `shield_max > 0`. A deployable whose
///   footprint the slice line misses is skipped entirely (structure and bar alike), same as a map
///   structure. Call after drawStructureSlices, before agents.
void drawDeployableSlices(SDL_Renderer* renderer, Camera const& camera,
                          std::vector<DeployableState> const& deployables, Slice const& slice,
                          TickPoint now, FrameScene const& scene, ColorPalette const& palette);

/// \brief Draws each rubber patch alive at `now_ns` (`0 <= now_ns - toNanos(spawn_tick) <
///   k_rubber_patch_lifetime_ns`) whose burst sphere meets the slice (`rubberPatchSliceCircle`) as
///   a filled circle at alpha `k_rubber_2d_fill_alpha` plus a 2 px rim ring at alpha
///   `k_rubber_2d_fill_alpha + (1 - k_rubber_2d_fill_alpha) * rubberPatchBlink(age)`, both in the
///   rubber payload colour. A patch the slice misses draws nothing.
/// \pre `slice.direction` has a non-zero xy part; every patch's `source_weapon` has a
///   `weapon::Explosion`.
void drawRubberPatches(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                       std::vector<RubberPatch> const& patches, std::int64_t now_ns);

/// \brief Draws every flag stand (a disc + socket box pair, `k_flag_stand_radius_mm *2 x
///   k_flag_stand_radius_mm*2 x k_flag_stand_thickness_mm` and `k_flag_socket_radius_mm*2` cubed,
///   both centred on the objective's own point) and every flag (a pole box `k_flag_pole_radius_mm
///   *2` square by `k_flag_pole_height_mm` tall, a patch box `k_flag_patch_mm` square by
///   `k_flag_patch_half_thickness_mm*2` thick at yaw 0) via `drawStructureSlices`, at
///   `flagPoseAt(flag.live.position)` for a home/dropped/flying flag or `heldFlagPose(holder, flag,
///   aim frame, now)` for a `k_carried` one -- `holder` is `ego` (when `ego_has_body` and its id
///   matches), aimed with `ego_aim.frame` (the aim its held weapons and arm are drawn with), or the
///   matching entry of `agents`, aimed with `weaponAimOf(holder, aim_clamp).frame`; a carried flag
///   whose holder is in neither is skipped. The held pose takes the zero body motion
///   (`BodyMotion{}`): the 2D view resolves no body motion.
/// \detail The stand/socket/pole draw in a neutral grey (a stand has no owner); the patch draws
///   in `paletteTeam(palette, flag.spawn.team_id).effect` (opaque). A stand or flag whose footprint
///   the slice line misses is skipped entirely, same as a map structure. Call after
///   drawDeployableSlices, before agents. `now` is the published world tick a carried flag's hand
///   pose reads.
/// \detail `flag_presentation` is parallel to `flags` (FrameScene::flag_presentation).
/// \detail `aim_clamp` is passed to `weaponAimOf` for every holder other than the ego (the ego's
///   aim comes in as `ego_aim`).
void drawFlagSlices(SDL_Renderer* renderer, Camera const& camera,
                    std::vector<MapObjective> const& flag_stands,
                    std::vector<FlagState> const& flags,
                    std::vector<FlagPresentation> const& flag_presentation, Slice const& slice,
                    bool ego_has_body, PlayerState const& ego, WeaponAim const& ego_aim,
                    std::vector<RenderAgent> const& agents, TickPoint now,
                    ColorPalette const& palette, std::optional<Slice> const& aim_clamp);

/// \brief Draws each `CourseMarker`'s box cross-section via drawStructureSlices, filled at alpha
///   40/255 in the marker's own colour with a 2 px outline at the colour's own alpha.
/// \detail A marker whose footprint the slice line misses is skipped entirely, same as a map
///   structure. Call after drawDeployableSlices, before agents. An empty `markers` draws nothing.
void drawCourseMarkerSlices(SDL_Renderer* renderer, Camera const& camera,
                            std::vector<CourseMarker> const& markers, Slice const& slice);
/// \brief The 2D utility arm: `armPose(state, aim, now, flags, motion)` projected into the slice
///   -- per segment `i < segment_count` a filled circle at `joint[i]` (`segment_radius *
///   k_arm_root_joint_radius_scale` at the root, `segment_radius * k_arm_elbow_joint_radius_scale`
///   at the others) and a rect of half width `segment_radius` from `joint[i]` to `joint[i+1]`
///   (joint centre to joint centre), the last one ending at the gripper's `hub_center` instead;
///   then the gripper `utilityGripperPose(state, aim, now, flags, motion)`
///   (animation/gripper_pose.hpp): a filled circle of `hub_radius` at `hub_center` and each of its
///   `count` digit boxes through the weapon-box rect projection; no circle at the effector; colours
///   as the 3D `addArm` (`effect_color` is unused, kept for the same signature every other `draw*`
///   function in this file shares).
/// \pre `aim.frame` is a unit vector.
///   `now` is the published world tick the swap animation reads.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \detail `flag_presentation` is parallel to `flags` (FrameScene::flag_presentation).
void drawArm(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
             PlayerState const& state, AgentPresentation const& presentation, WeaponAim const& aim,
             TickPoint now, std::span<FlagState const> flags,
             std::span<FlagPresentation const> flag_presentation, SDL_FColor const& body_color,
             SDL_FColor const& effect_color);

/// \brief Draws `state`'s suit on the slice as its collision capsule (the 2D view is a capsule
///   world: no body, mesh, hands or debris -- TARGET.md "2D slice view"), with the shield,
///   overcharge and spawn shells, the ski dish, the melee swing, the weapon boxes floating at their
///   `weaponBoxPoses`, the arm-held box, the held placeable, the utility arm and its gripper, the
///   grapple line and the status bars, every pose taken with the zero body motion (`BodyMotion{}`).
/// \pre `aim.frame` is a unit vector (it forwards to `weaponBoxPoses`, animation/weapon_motion.hpp,
///   which requires one).
/// \detail `colors` are the agent's resolved roles: `colors.team` fills the capsule and the held
///   placeable (`deployableColor(colors.team, 1.0)`), `colors.player` draws the nameplate text and
///   the utility arm, `colors.effect` the shield border, the melee swing, the spawn shell and the
///   ski dish. `name` (optional) is drawn
///   as a nameplate ABOVE the health bar -- players show their configured name, bots
///   "bot_<suit>". The effect colour tints the spawn shell and the ski dish drawn under the feet
///   while the agent is skiing (`AgentLive::body.skiing`): with `d =
///   render::resolveSkiDish(ski_dish_hold, state, map, now)` (held and faded briefly after skiing
///   stops; the caller prunes `ski_dish_hold` once per frame), the profile
///   `render::skiDishSliceProfile(render::skiDiscOverGround(d.pose, map), slice.direction)`, a
///   translucent lens of two mirrored caps at `d.alpha`, its top at the feet raised by
///   `d.lift_mm` (the capsule itself is not raised); `map` gives the ground the lens is fitted to.
///   `aim` feeds the held weapon box's pose (the ego passes the `weaponAim` of its own cursor
///   point, every other agent `kinematics/weapon_pose.hpp`'s `weaponAimOf`) and the arm (`drawArm`,
///   which also reads the world's `flags` for its reach and pull-in, and `heldPlaceablePose` drawn
///   like the arm-held box in `deployableColor(colors.team, 1.0)`); the melee-swing trail
///   (`drawMeleeSwing`) does not use it, since `meleeBladeReachPose`, which it draws from, is a
///   function of `state` alone. The shield border itself only appears while
///   `render::shieldFlashAlpha(state, presentation)` (render/shield_flash.hpp) is > 0 -- i.e. for
///   up to 600 ms after the shield last blocked damage, at that alpha; an undamaged or
///   merely-regenerating shield draws nothing. Also draws a second, independent border in
///   `render::k_overcharge_color` while `render::overchargeBlinkOn(isOvercharged(state), now)`
///   (overcharge_visual.hpp) -- unconditionally, regardless of whether the shield border above is
///   currently drawing. `now` is the published world tick those sim-timed cues read.
/// \detail `presentation` is the agent's (kinematics/presentation_fold.hpp), passed to every pose
///   call that reads it.
/// \detail `flag_presentation` is parallel to `flags` (FrameScene::flag_presentation). `name`,
///   when non-null, is drawn as the agent's label; the 2D backend passes it for remote agents
///   only, never for the ego.
void drawPlayer(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                GameMap const& map, PlayerState const& state, AgentPresentation const& presentation,
                WeaponAim const& aim, TickPoint now, std::span<FlagState const> flags,
                std::span<FlagPresentation const> flag_presentation,
                render::SkiDishHold& ski_dish_hold, RenderAgentColors const& colors,
                char const* name = nullptr);

// TrailEntry (one historical ego or projectile position) lives in
// render/visuals.hpp: both backends need it (the 3D path's own projectile
// streak tracking, not just this 2D path's own trail draw below).

/// \brief Draws the ego's jet trail as one continuous suit-radius tube (swept capsules between
///   consecutive entries), anchored at the capsule center, fading from `k_trail_start_alpha` at
///   the head to 0 at `k_ego_trail_window_ns` old -- the same logic and windows as the 3D streaks
///   (render/visuals.hpp).
/// \detail `suit_type` sizes the tube -- a single value for the whole trail, not per-entry, since
///   `trail` is always cleared on respawn (the only point a suit change can happen), so every
///   entry in it already shares one suit. `color` defaults to `k_ego_trail_color` (the fallback
///   tint); the ego passes its configured effect color so the trail matches the ski dish.
void drawTrail(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
               std::deque<TrailEntry> const& trail, std::int64_t now_ns, suit::SuitType suit_type,
               SDL_FColor const& color = k_ego_trail_color);

/// \brief Draws one projectile's trail as the same continuous tube, but colored/sized per
///   `entry.kind` and faded over that kind's own window (trailWindowNsForProjectile).
///   A non-beam tube's radius is `sliceProjectileDrawRadiusMm(projectileHeadRenderRadiusMm(kind),
///   camera.pixels_per_mm)`, so it is never narrower on screen than the head's floor; a beam
///   trail (`isBeamTrailProjectile`) keeps `projectileHeadRenderRadiusMm(kind)`.
/// \detail The tube's colour is `roundColor(palette, trail.back().owner, trail.back().owner_team,
///   entry.weapon)`. Call once per active (or recently-gone) projectile trail. Every non-beam
///   segment's
///   alpha is also multiplied by the newest entry's `out_of_map_fade` (visuals.hpp's
///   `TrailEntry`), so a round that left the map fades out with its trail; beam trails keep their
///   own hold-and-fade.
void drawProjectileTrail(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                         std::deque<TrailEntry> const& trail, std::int64_t now_ns,
                         ColorPalette const& palette);

/// \brief Draws the gravity/ground-friction/air-drag/thrust/net force vectors and the
///   ground-normal vector as labeled arrows over the player, via ImGui's background draw list.
/// \detail `debug` is `state`'s force breakdown of the current tick (`FrameScene::agent_debug`).
///   `camera` projects to window pixels; every projected point is divided by `ui_scale` to land in
///   the logical UI viewport ImGui draws in (render/ui_scale.hpp).
/// \pre Call between `ImGui::NewFrame()` and `ImGui::Render()`; ui_scale > 0.
void drawDebugVectors(Camera const& camera, Slice const& slice, PlayerState const& state,
                      PlayerDebugInfo const& debug, float ui_scale);

/// \brief Draws each projectile as a filled circle, sized per its own kind (weapon::describe) and
///   coloured `roundColor(palette, p.spawn.owner, p.spawn.owner_team, p.spawn.weapon)`.
/// \detail A `k_grenade` whose weapon hovers (`ContactRule::hovers`, physics/projectile.hpp
///   -- today only `weapon::ImpactBehavior::k_hover`) is the one exception: it draws at the settled
///   hover mine deployable's own size, matching the deployable it becomes, plus a payload-hued spin
///   cue through its centre (renderer.cpp's own `hoverMineSpinLineHalfLengthMm`, driven by
///   `render::hoverMinePose(now_ns, p.spawn.id)`'s `vertical_yaw_rad`). `now_ns` is the sim tick's
///   own raw nanoseconds (`common/units.hpp`'s `toNanos`, never wall-clock) that pose derives from.
///   The body's (and the spin cue's) alpha is multiplied by `outOfMapFade(p,
///   tickFromNanos(now_ns))` (kinematics/projectile.hpp), so a round that left the map fades out.
void drawProjectiles(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                     std::vector<ProjectileState> const& projectiles, std::int64_t now_ns,
                     ColorPalette const& palette);

/// \brief Draws each explosion as an expanding, fading filled circle (colored by its
///   `source_weapon`) over a short visual lifetime -- purely cosmetic; the one-shot force
///   has already been applied (see explosion.hpp).
void drawExplosions(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                    std::vector<Explosion> const& explosions, std::int64_t now_ns);

// --- Birds-eye view (map-select mode, used by the respawn flow) ---

/// \brief A top-down (world x,y -> screen x,y) camera fitting the whole map into the window.
struct BirdsEyeCamera {
    double pixels_per_mm = 0.0;
    double origin_screen_x = 0.0;
    double origin_screen_y = 0.0;
};

/// \brief A birds-eye camera fitting the whole of `map` into a `window_width` x `window_height`
///   window.
/// \detail The reserved dialog column is `k_funnel_dialog_reserved_width_px * ui_scale` drawable
///   pixels (the column is laid out in logical px, render/ui_scale.hpp); with ui_scale 1 the
///   result equals the unscaled column's. With usable width `U = window_width -
///   k_funnel_dialog_reserved_width_px * ui_scale`, the map's origin sits at `(U / 2,
///   window_height / 2)` (centred in the usable width) and `pixels_per_mm` fits the whole map
///   inside `U` x `window_height` less a 40 px margin on every side. With
///   `reserve_funnel_column` false (no funnel column on screen, as while connecting) the reserved
///   column is 0 px, so `U = window_width`.
/// \pre ui_scale > 0.
BirdsEyeCamera makeBirdsEyeCamera(GameMap const& map, int window_width, int window_height,
                                  float ui_scale, bool reserve_funnel_column = true);

/// \brief The bird's-eye camera for `view`: `pixels_per_mm = fit.pixels_per_mm * view.zoom`,
///   `origin_screen_x = fit.origin_screen_x - view.center_x_mm * pixels_per_mm`,
///   `origin_screen_y = fit.origin_screen_y + view.center_y_mm * pixels_per_mm`. Pure.
/// \pre view.zoom >= 1.
[[nodiscard]] BirdsEyeCamera applyMapView(BirdsEyeCamera const& fit,
                                          render::MapViewState const& view);

/// \brief The OverviewView drawBirdsEyeView and the 2D marker/pick overlays share for `camera`
///   over a `map_width_mm` x `map_depth_mm` map: rect = the map extent's screen box (centered on
///   the camera's own origin, sized by the camera's own pixels_per_mm), `pixels_per_mm` =
///   camera's, centre = (0, 0) -- the map's own centre, which is exactly the rect's centre by
///   construction. Pure.
[[nodiscard]] render::OverviewView birdsEyeOverviewView(BirdsEyeCamera const& camera,
                                                        double map_width_mm, double map_depth_mm);

/// \brief Inverse of the birds-eye camera transform, north-up (the same convention every overview
///   drawer uses): `x = (screen_x - origin_screen_x) / pixels_per_mm`, `y = (origin_screen_y -
///   screen_y) / pixels_per_mm`, z = 0. Pure.
Vec3d birdsEyeScreenToWorld(BirdsEyeCamera const& camera, float screen_x, float screen_y);

/// \brief The arm length of the birds-eye live-pick crosshair, in pixels; also the marker radius
///   the 2D backend hands `render::drawSpawnDragArrow` for the live pick's heading arrow.
inline constexpr float k_birds_eye_live_pick_arm_px = 8.0f;

/// \brief Draws the map's once-per-map overview shading (`terrain`, world/overview_terrain.hpp)
///   from above, `structures`' footprints (null = none), the live agents/shots/blasts/flags from
///   `overview` (the same symbols the HUD minimap draws, render/hud.cpp's drawMinimapElement; agent
///   rings and flag symbols in `paletteTeam(palette, team).effect`),
///   plus the live in-progress spawn pick (if any) as a yellow crosshair of
///   `k_birds_eye_live_pick_arm_px` arms (its heading arrow to the cursor is an ImGui overlay the
///   2D backend submits itself, before ImGui::Render). North-up: world +y draws UP the screen,
///   matching every other overview drawer.
/// \detail The remembered/selected spawn marker (and other players') is a screen-space overlay
///   drawn by the caller, so it is NOT drawn here. `spawn_point` is null when no pick is in
///   progress. `zones` (null = none) paints the map's spawn zones over the terrain, under the pick
///   crosshair -- see drawSpawnZonesBirdsEye. `effective_teams` and `own_dimmed` ride straight
///   through to it. No
///   ground sampling happens here -- the
///   caller builds `terrain` once, at construction (the same grid the HUD minimap and the
///   browser watch view draw). `overview` is null when there is no live world to show (a fresh
///   connection before the first snapshot) -- then only terrain/structures/zones/pick draw. After
///   the map extent's own border, strokes `effectivePlayBounds(map)` in `map.bounds_style.color`
///   (full alpha, 1px; a circle as a closed polyline of k_bounds_circle_segments segments) --
///   absent play_bounds draws exactly over the extent border. The overview
///   camera still frames the map's own extent, not the (possibly inset) play area. Terrain,
///   border, play bounds, zones, structures, symbols and the live pick all go through ONE
///   `render::OverviewView` (birdsEyeOverviewView), so every element agrees pixel for pixel.
///   Draw order: terrain, border, play bounds, structures, veil, zones, symbols, live pick.
///   `veil_alpha` > 0 fills the map extent's screen rect in k_spawn_veil_rgb at that alpha after
///   the terrain, border, play bounds and structures and before the zones, symbols and live pick;
///   0 draws no veil.
/// \todo ISSUE 26-07-31-01 2D backend: layer volume and LayerStyle in ground/overview
void drawBirdsEyeView(SDL_Renderer* renderer, BirdsEyeCamera const& camera,
                      OverviewTerrain const& terrain, GameMap const& map, Vec3d const* spawn_point,
                      ColorPalette const& palette,
                      std::vector<render3d::SpawnZoneFill> const* zones = nullptr,
                      std::uint8_t viewer_team = 0, OverviewFrame const* overview = nullptr,
                      OverviewStructures const* structures = nullptr,
                      std::span<std::uint8_t const> effective_teams = {}, bool own_dimmed = false,
                      float veil_alpha = 0.0F);

/// \brief Paints each authored spawn zone's plan-view footprint over the birds-eye terrain: a
///   multiplicative fill (`SDL_BLENDMODE_MUL`, vertex colour `spawnZoneTint(effect, serves)`, so
///   the overview pixel under the zone becomes that pixel times the tint per channel) plus its
///   `spawnZoneOutlineColor(effect, serves)` outline drawn with the caller's draw blend mode.
///   Every fill is drawn before any outline, so no zone's fill tints another zone's outline.
///   A fill for which `render3d::spawnZoneShown(team, viewer_team)` is false (team as below) is
///   drawn neither as fill nor as outline.
///   `effect` is `opaqueSdlColor(paletteTeam(palette, team).effect)`: each of r, g, b is the
///   palette byte / 255, alpha 1 whatever the palette's alpha. `serves` is false for a zone
///   `viewer_team` may not use, which tints weaker and outlines darker.
/// \detail `fills` is the SAME geometry the 3D path drapes over the ground
///   (render/spawn_zone_mesh.hpp -- one tessellation for both paths), built once per map by the
///   caller; only its plan-view x/y is read here, mapped through `view` (north-up). Each fill's
///   dimming colour is `render3d::teamOfFill(fill.team_id, effective_teams, fill.zone_index)` --
///   `effective_teams` empty (every non-slice-wars mode, or before the first k_match_state) keeps
///   the fill's own authored `team_id`; non-empty (a mode with live per-zone ownership) overrides
///   it per zone, so a closed slice's zones dim for every viewer regardless of their authored
///   team. `own_dimmed` (FrameScene::spawn_zone_own_dimmed) draws the zones `viewer_team` may use
///   dimmed like the rest. Call after
///   drawBirdsEyeView's terrain, before the screen-space markers: this view has no depth buffer, so
///   draw ORDER is what makes the zones an always-on-top overlay (the 3D path's own pipeline turns
///   depth off for the same reason). Picker screen only, like that pass.
///   The renderer's draw blend mode on return equals the one on entry.
void drawSpawnZonesBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                            std::vector<render3d::SpawnZoneFill> const& fills,
                            ColorPalette const& palette, std::uint8_t viewer_team,
                            std::span<std::uint8_t const> effective_teams = {},
                            bool own_dimmed = false);

}  // namespace unbound
