#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/player_debug.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/map_view.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/spawn_zone_mesh.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/structure_primitive.hpp"
#include "unbound/common/suit/suit_type.hpp"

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

// Slice (the playable 2D cut through the map) is defined in core/types.hpp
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

/// \brief Draws the map's terrain curtain along `slice` as seen by `camera`.
void drawGround(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                Slice const& slice, int window_width, int window_height);

/// \brief Draws a vertical yellow (map.bounds_style) line with grid ticks at every crossing of
///   `slice` with `effectivePlayBounds(map)` (boundsLineCrossings: a rectangle's slab entry/exit
///   or a circle's two chord ends), faded by distance from the ego (or the camera's own
///   centre when it has no body) the same way the 3D faces fade.
/// \detail Up to two crossings (entry/exit); each independently faded and skipped once its alpha
///   drops to/below 0.01. A tick is drawn at every multiple of `map.bounds_style.grid_spacing_mm`
///   in world z within the window's visible z range, `k_bounds_2d_tick_mm` half-length. Call after
///   `drawGround`, before structures.
void drawPlayBounds2D(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                      Slice const& slice, int window_width, int window_height, bool ego_has_body,
                      double ego_x_mm, double ego_y_mm);

/// \brief Draws each of `structures`'s intersection with the vertical slice plane as a filled,
///   outlined cross-section (2D is a horizontal cut, so this is all it can honestly show of a
///   structure), in `fill_color`/`outline_color` at `outline_thickness_px`.
/// \detail Box cuts are exact rectangles, wedges exact trapezoids; arcs are approximated by their
///   bounding cross-section. `outline_thickness_px <= 1.0` draws a plain 1px loop; a larger value
///   grows the loop outward from its own centroid in ~0.5px steps. Call after drawGround so the
///   silhouettes sit over the terrain curtain. `drawDeployableSlices` (below) reuses this for a
///   single deployable's own solid, so its box cross-section is drawn identically to a map
///   structure's.
///   With `d` the horizontal distance from the slice line to a frustum's axis or a sphere's
///   centre and `s0` the slice coordinate of the foot of that perpendicular: a frustum draws the
///   straight-sided quad joining its bottom chord `s0 +- sqrt(r_b^2 - d^2)` at the bottom z to
///   its top chord `s0 +- sqrt(r_t^2 - d^2)` at the top z (the true section has hyperbolic sides;
///   this is the planned approximation), an end at or beyond its disc's radius collapsing to the
///   point `(s0, z*)` with `r(z*) = d`, nothing when `d >= max(r_b, r_t)`; a sphere draws a filled,
///   outlined circle at `(s0, center_z)` of radius `sqrt(R^2 - d^2)`, nothing when `d >= R`.
void drawStructureSlices(SDL_Renderer* renderer, Camera const& camera,
                         std::span<StructurePrimitive const> structures, Slice const& slice,
                         SDL_FColor fill_color, SDL_FColor outline_color,
                         float outline_thickness_px = 1.0f);

/// \brief Draws every deployable's box cross-section (via drawStructureSlices) plus a
///   hitpoint(+shield) bar 300mm above its top, spanning its own slice-cut width.
/// \detail Fill colour is `deployableColor(hitpoints / hitpoints_max)`. Outline is
///   `k_shield_border_color` while a shield remains and isn't mid-blink-off (`render::
///   shieldRegenerating`'s overload that takes the raw shield fields, gating the same
///   solid/blink rule `render::shieldDrawBorder` names -- deployables keep this always-on-or-
///   blinking shell unlike a suit's own shield, see `drawPlayer`), else
///   `k_structure_slice_outline`. The bar reuses drawCapsuleStatusBars' own frame/backing/fill
///   look (border, height, colors) with a shield overlay only when `shield_max > 0`. A deployable
///   whose footprint the slice line misses is skipped entirely (structure and bar alike), same as
///   a map structure. Call after drawStructureSlices, before agents.
void drawDeployableSlices(SDL_Renderer* renderer, Camera const& camera,
                          std::vector<DeployableState> const& deployables, Slice const& slice,
                          TickPoint now);

/// \brief Draws every flag stand (a disc + socket box pair, `k_flag_stand_radius_mm *2 x
///   k_flag_stand_radius_mm*2 x k_flag_stand_thickness_mm` and `k_flag_socket_radius_mm*2` cubed,
///   both centred on the objective's own point) and every flag (a pole box `k_flag_pole_radius_mm
///   *2` square by `k_flag_pole_height_mm` tall, a patch box `k_flag_patch_mm` square by
///   `k_flag_patch_half_thickness_mm*2` thick at yaw 0) via `drawStructureSlices`, at
///   `flagPoseAt(flag.position)` for a home/dropped/flying flag or `heldFlagPose(holder, flag,
///   aim frame, now)` for a `k_carried` one -- `holder` is `ego` (when `ego_has_body` and its id
///   matches), aimed with `ego_aim.frame` (the aim its held weapons and arm are drawn with), or the
///   matching entry of `agents`, aimed with `weaponAimOf(holder).frame`; a carried flag whose
///   holder is in neither is skipped. The held pose takes the holder's body motion
///   `heldBodyMotion(body_motion_hold, holder.agent_id)` (the motion its body is drawn with).
/// \detail The stand/socket/pole draw in the deployable grey at full hitpoints
///   (`deployableColor(1.0)`); the patch draws in `teamColor(flag.team_id).value_or(
///   k_spawn_zone_unbound_color)`. A stand or flag whose footprint the slice line misses is
///   skipped entirely, same as a map structure. Call after drawDeployableSlices, before agents.
///   `now` is the published world tick a carried flag's hand pose reads.
void drawFlagSlices(SDL_Renderer* renderer, Camera const& camera,
                    std::vector<MapObjective> const& flag_stands,
                    std::vector<FlagState> const& flags, Slice const& slice, bool ego_has_body,
                    PlayerState const& ego, WeaponAim const& ego_aim,
                    std::vector<RenderAgent> const& agents, TickPoint now,
                    BodyMotionHold const& body_motion_hold);

/// \brief Draws each `CourseMarker`'s box cross-section (PLAN-tutorial-3d-parcours) via
///   drawStructureSlices, filled at alpha 40/255 in the marker's own colour with a 2 px outline
///   at the colour's own alpha.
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
///   (animation/gripper_pose.hpp, PLAN-robot-grippers): a filled circle of `hub_radius` at
///   `hub_center` and each of its `count` digit boxes through the weapon-box rect projection; no
///   circle at the effector; colours as the 3D `addArm` (`effect_color` is unused, kept for the
///   same signature every other `draw*` function in this file shares).
/// \pre `aim.frame` is a unit vector.
///   `now` is the published world tick the swap animation reads.
void drawArm(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
             PlayerState const& state, WeaponAim const& aim, TickPoint now,
             std::span<FlagState const> flags, SDL_FColor const& body_color,
             SDL_FColor const& effect_color, BodyMotion const& motion);

/// \brief Draws `state`'s suit on the slice: the primitive body when `suit_model == k_body` (the
///   default) or `k_mesh` (the slice has no mesh view: it draws exactly as `k_body`), or the
///   collision capsule when `k_capsule` (exactly the pre-PLAN-suit-body-model fill).
/// \pre `aim.frame` is a unit vector (it forwards to `weaponBoxPoses`, animation/weapon_motion.hpp,
///   which requires one).
/// \detail `color` defaults to the ego's green; uncontrolled bot agents pass a distinct color so
///   they read as "other players" on the same slice. `name` (optional) is drawn as a nameplate
///   ABOVE the health bar -- players show their configured name, bots "bot_<suit>".
///   `effect_color` tints the ski dish drawn under the feet while the agent is skiing
///   (`PlayerState::body.skiing`): the profile of the dish pose in the slice
///   (`render::skiDishSliceProfile` along `slice.direction`), a translucent cup, whose pose and
///   alpha are `render::resolveSkiDish(ski_dish_hold, state, map, now)` (held and faded briefly
///   after skiing stops; the caller prunes `ski_dish_hold` once per frame); `map` gives the ground
///   under the feet the dish lies on. `aim` feeds the held weapon box's pose (the ego passes the
///   `weaponAim` of its own cursor point, every other agent `physics/weapon_pose.hpp`'s
///   `weaponAimOf`) and the arm (`drawArm`, which also reads the world's `flags` for its reach and
///   pull-in, and `heldPlaceablePose` drawn like the arm-held box in `deployableColor(1.0)`); the
///   body faces `aim.frame`'s heading; the melee-swing
///   trail (`drawMeleeSwing`) does not use it, since `meleeBladeReachPose`, which it draws from, is
///   a function of `state` alone. The shield border itself only appears while
///   `render::shieldFlashAlpha(state)` (render/shield_flash.hpp) is > 0 -- i.e. for up to 600 ms
///   after the shield last blocked damage, at that alpha; an undamaged or merely-regenerating
///   shield draws nothing. Also draws a second, independent border in `render::k_overcharge_color`
///   while `render::overchargeBlinkOn(isOvercharged(state), now)` (overcharge_visual.hpp) --
///   unconditionally, regardless of whether the shield border above is currently drawing. `now` is
///   the published world tick those sim-timed cues read. `k_body` projects every
///   `posedBodyPartPoses(state, aim, now)` part into the slice (sphere: filled circle; capsule:
///   swept capsule; cylinder: segment rectangle; box: its forward x up face), in the tone rule of
///   `render::addSuitBody`; the far side (the side whose shoulder joint lies less toward the
///   viewer, `cross(slice.direction, world_up)`) draws first, further darkened by
///   `render::k_body_far_side_darken`, then the centre parts, then the near side; each side's hand
///   (the seven boxes of that side of `humanHandPoses(state, aim, now)`, animation/hand_pose.hpp,
///   each as its forward x up face in the `k_wrist_joint` tone) right after that side's parts; the
///   wrist laser box (`wristLaserBox`, animation/human_arm_pose.hpp) as its forward x up face in
///   `effect_color` right after the left hand (darkened likewise when the left side is far).
///   `k_capsule` draws no hand. The shield, overcharge and spawn shells, the ski dish and the
///   status bars are the same in both modes. `motion` (PLAN-body-motion) is the body's motion,
///   passed to every pose call above (body, hands, laser box, weapon boxes, arm-held box, held
///   placeable, arm); the backend passes `heldBodyMotion` of the agent, the zero motion with the
///   graphics setting `body_motion` off.
void drawPlayer(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                GameMap const& map, PlayerState const& state, WeaponAim const& aim, TickPoint now,
                std::span<FlagState const> flags, render::SkiDishHold& ski_dish_hold,
                BodyMotion const& motion,
                SDL_FColor const& color = SDL_FColor{0.3f, 0.8f, 0.5f, 1.0f},
                char const* name = nullptr, SDL_FColor const& effect_color = k_ego_trail_color,
                render::SuitModel suit_model = render::SuitModel::k_body);

/// \brief Draws every piece of `pieces` (render/debris.hpp, PLAN-death-debris) into the slice at
///   pose time `pose_ns`: its `part` projected as `drawPlayer` projects a posed body part (sphere:
///   filled circle; capsule: swept capsule; cylinder: segment rectangle; box: its forward x up
///   face), in the piece's `color` with its alpha multiplied by `debrisAlpha(pose_ns - born_ns)`;
///   a piece at alpha 0 draws nothing.
void drawDebris(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                std::span<render::DebrisPiece const> pieces, std::int64_t pose_ns);

// TrailEntry (one historical ego or projectile position) now lives in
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
/// \detail Call once per active (or recently-gone) projectile trail. Every non-beam segment's
///   alpha is also multiplied by the newest entry's `out_of_map_fade` (visuals.hpp's
///   `TrailEntry`), so a round that left the map fades out with its trail; beam trails keep their
///   own hold-and-fade.
void drawProjectileTrail(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                         std::deque<TrailEntry> const& trail, std::int64_t now_ns);

/// \brief Draws the gravity/ground-friction/air-drag/thrust/net force vectors and the
///   ground-normal vector as labeled arrows over the player, via ImGui's foreground draw list.
/// \detail `debug` is `state`'s force breakdown of the current tick (`FrameScene::agent_debug`).
/// \pre Call between `ImGui::NewFrame()` and `ImGui::Render()`.
void drawDebugVectors(Camera const& camera, Slice const& slice, PlayerState const& state,
                      PlayerDebugInfo const& debug);

/// \brief Draws each projectile as a filled circle, colored and sized per its own kind (see
///   colorForProjectileKind/weapon::describe).
/// \detail A `k_grenade` whose weapon hovers (`ContactRule::hovers`, physics/projectile.hpp
///   -- today only `weapon::ImpactBehavior::k_hover`) is the one exception
///   (PLAN-night6-hover-mine-model): it draws at the settled hover mine deployable's own size,
///   matching the deployable it becomes, plus a payload-hued spin cue through its centre
///   (renderer.cpp's own `hoverMineSpinLineHalfLengthMm`, driven by `render::hoverMinePose(now_ns,
///   p.id)`'s `vertical_yaw_rad`). `now_ns` is the sim tick's own raw nanoseconds
///   (`core/units.hpp`'s `toNanos`, never wall-clock) that pose derives from. The body's (and
///   the spin cue's) alpha is multiplied by `outOfMapFade(p, tickFromNanos(now_ns))`
///   (physics/projectile.hpp), so a round that left the map fades out.
void drawProjectiles(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                     std::vector<ProjectileState> const& projectiles, std::int64_t now_ns);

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
BirdsEyeCamera makeBirdsEyeCamera(GameMap const& map, int window_width, int window_height);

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

/// \brief Draws the map's once-per-map overview shading (`terrain`, world/overview_terrain.hpp)
///   from above, `structures`' footprints (null = none), the live agents/shots/blasts/flags from
///   `overview` (the same symbols the HUD minimap draws, render/hud.cpp's drawMinimapElement),
///   plus the live in-progress spawn pick (if any) as a yellow crosshair with a preview line out
///   to the current mouse position. North-up: world +y draws UP the screen, matching every other
///   overview drawer.
/// \detail The remembered/selected spawn marker (and other players') is a screen-space overlay
///   drawn by the caller, so it is NOT drawn here. `spawn_point` is null when no pick is in
///   progress. `zones` (null = none) paints the map's spawn zones over the terrain, under the pick
///   crosshair -- see drawSpawnZonesBirdsEye. `effective_teams` rides straight through to it. No
///   ground sampling happens here any more -- the
///   caller builds `terrain` once, at construction (the same grid the HUD minimap and the
///   browser watch view draw). `overview` is null when there is no live world to show (a fresh
///   connection before the first snapshot) -- then only terrain/structures/zones/pick draw. After
///   the map extent's own border, strokes `effectivePlayBounds(map)` in `map.bounds_style.color`
///   (full alpha, 1px; a circle as a closed polyline of k_bounds_circle_segments segments) --
///   absent play_bounds draws exactly over the extent border. The overview
///   camera still frames the map's own extent, not the (possibly inset) play area. Terrain,
///   border, play bounds, zones, structures, symbols and the live pick all go through ONE
///   `render::OverviewView` (birdsEyeOverviewView), so every element agrees pixel for pixel.
void drawBirdsEyeView(SDL_Renderer* renderer, BirdsEyeCamera const& camera,
                      OverviewTerrain const& terrain, GameMap const& map, Vec3d const* spawn_point,
                      float mouse_x, float mouse_y,
                      std::vector<render3d::SpawnZoneFill> const* zones = nullptr,
                      std::uint8_t viewer_team = 0, OverviewFrame const* overview = nullptr,
                      OverviewStructures const* structures = nullptr,
                      std::span<std::uint8_t const> effective_teams = {});

/// \brief Paints each authored spawn zone's plan-view footprint over the birds-eye terrain: an
///   OPAQUE fill in its team's colour (render/visuals.hpp's palette, dimmed for a zone
///   `viewer_team` may not use) plus its outline.
/// \detail `fills` is the SAME geometry the 3D path drapes over the ground
///   (render/spawn_zone_mesh.hpp -- one tessellation for both paths), built once per map by the
///   caller; only its plan-view x/y is read here, mapped through `view` (north-up). Each fill's
///   dimming colour is `render3d::teamOfFill(fill.team_id, effective_teams, fill.zone_index)` --
///   `effective_teams` empty (every non-slice-wars mode, or before the first k_match_state) keeps
///   the fill's own authored `team_id`; non-empty (a mode with live per-zone ownership) overrides
///   it per zone, so a closed slice's zones dim for every viewer regardless of their authored
///   team. Call after
///   drawBirdsEyeView's terrain, before the screen-space markers: this view has no depth buffer, so
///   draw ORDER is what makes the zones an always-on-top overlay (the 3D path's own pipeline turns
///   depth off for the same reason). Picker screen only, like that pass.
void drawSpawnZonesBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                            std::vector<render3d::SpawnZoneFill> const& fills,
                            std::uint8_t viewer_team,
                            std::span<std::uint8_t const> effective_teams = {});

}  // namespace unbound
