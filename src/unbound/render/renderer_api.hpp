/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/capture_frame.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/mesh_view.hpp"
#include "src/unbound/render/screenshot.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/spectator_list.hpp"

// The behavioural rendering seam: an abstract Renderer the app shell drives,
// with the concrete 2D (SDL_Renderer) and 3D (SDL_GPU) backends chosen at build
// time (see //src/unbound/render:backend). Everything here is SDL-free -- the
// shell hands the renderer plain view/scene data (this header + view_state.hpp
// + state + world) and gets back an aim point / spawn pick; no SDL,
// ImGui or GPU type ever crosses this boundary.

namespace unbound {

/// \brief SDL-free RGBA color (channels 0..1). The backends convert to SDL_FColor / SDL_Color at
///   their own call sites.
struct RenderColor {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

/// \brief `color` as a `RenderColor` (each channel / 255, alpha included).
[[nodiscard]] constexpr RenderColor renderColorOf(Color const& color) {
    return RenderColor{static_cast<float>(color.r) / 255.0f, static_cast<float>(color.g) / 255.0f,
                       static_cast<float>(color.b) / 255.0f, static_cast<float>(color.a) / 255.0f};
}

/// \brief An agent's three resolved colour roles, ready to draw: `team` (armour plates, deployable
///   body, 2D capsule), `player` (emissives, eye orbs, hands, lasers, nameplate), `effect`
///   (thrusters, shield, melee slabs, suit secondary).
struct RenderAgentColors {
    RenderColor team;    ///< the team role
    RenderColor player;  ///< the player role
    RenderColor effect;  ///< the effect role
};

/// \brief `colors` converted role by role with `renderColorOf`.
[[nodiscard]] constexpr RenderAgentColors renderAgentColorsOf(ResolvedColors const& colors) {
    return RenderAgentColors{renderColorOf(colors.team), renderColorOf(colors.player),
                             renderColorOf(colors.effect)};
}

/// \brief Presentation view: `k_side` is the 2D slice / 3D chase view; `k_third`/`k_first` are the
///   3D mouselook views.
/// \detail The shell owns this (it feeds the sim heading); the renderer only reads it to pick a
///   camera and gate the reticle overlays.
enum class ViewMode { k_side, k_third, k_first };

/// \brief One non-ego agent to draw, with its colors + nameplate text already resolved from the
///   roster by the shell (so both backends draw a plain list, no lookup), and its presentation
///   (the dash flash, shield flash, swap, barrel spin, ski and grapple-miss looks).
struct RenderAgent {
    PlayerState state;
    AgentPresentation presentation;
    /// The agent's resolved roles (`paletteAgent` of its roster identity, set by the shell).
    RenderAgentColors colors;
    std::string name;
    /// What the viewing side knows of this agent (`infoFor`, kinematics/knowledge.hpp); nullopt =
    /// unrestricted (a teammate, no knowledge, a spectator or a replay): name, bar and minimap
    /// glyph as always, no corner marker.
    std::optional<AgentInfo> info;
    /// The body the agent is drawn with: `agentGender` of the roster for its id (a bot without a
    /// roster entry: `botGender`), set by the shell. Presentation only.
    Gender gender = Gender::k_male;
};

/// \brief A spawn-selection marker on the map-select screen: the point + facing overlay (own
///   reserved spawn + every peer's server-synced one) plus, when `exclusion_radius_mm > 0`, a
///   thin ring of that world radius around it (a same-side reservation's minimum separation).
struct SpawnMarker {
    Vec3d origin;
    Vec3d direction;
    RenderColor fill;  // primary color
    RenderColor ring;  // secondary / effect color
    std::string name;
    double exclusion_radius_mm = 0.0;
};

/// \brief A map sign drawn in another colour this frame (3D only).
struct SignTint {
    /// Index into the map's signs; an index past the map's signs is ignored.
    std::size_t sign_index = 0;
    /// Replaces the sign's own colour for its strokes; alpha ignored (opaque).
    RenderColor color;
    /// True: the strokes glow at GlowLevel::k_bright; false: unlit like an untinted sign.
    bool glow = false;
};

/// \brief A tutorial checkpoint volume drawn as a see-through box the player passes through.
/// \detail Never solid and never in the sim: tutorial/course.hpp's own containment test
///   is the only truth. Axis-aligned, world millimetres. Drawn in 3D as a translucent box with its
///   twelve edges glowing in `color` (GlowLevel::k_bright, k_course_marker_edge_mm thick).
struct CourseMarker {
    Vec3d center_mm;
    Vec3d half_extents_mm;
    RenderColor color;
};

/// \brief A booth item turning in the world (3D only): `weapon` drawn as its figure
///   (render/course_prop.hpp's coursePropFigure), or, when `suit` is set, that suit's capsule
///   standing with its centre at `center_mm`; plus the booth's glowing floor outline. World
///   millimetres. Never solid and never in the sim.
struct CourseProp {
    Vec3d center_mm;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    std::optional<suit::SuitType> suit;
    /// \brief Half extents (x, y) of the booth's floor outline and the floor's z, world mm; the
    ///   outline is drawn only when both half extents are > 0.
    double outline_half_x_mm = 0.0, outline_half_y_mm = 0.0, floor_z_mm = 0.0;
};

/// \brief A glowing disc in the world (3D only): a flat cylinder 0.1 m high centred on
///   `center_mm` with `radius_mm`, drawn in `color` at GlowLevel::k_bright full alpha, so it
///   blooms. World millimetres. Never solid and never in the sim.
struct CourseGlow {
    Vec3d center_mm;
    double radius_mm = 0.0;
    RenderColor color;
};

/// \brief One flag's status for the `score` HUD element's side columns (render/hud.cpp's
///   drawScoreElement), one per `FrameScene::flags` entry, same order.
struct FlagStatusView {
    /// The flag's own team.
    std::uint8_t team_id = 0;
    FlagPhase phase = FlagPhase::k_home;
    /// `k_carried` only: the carrier's display name (roster name, "bot_<suit>" or "player N").
    std::string carrier_name;
    /// `k_carried` only: the carrier's own team; 0 if the holder is not in view.
    std::uint8_t carrier_team = 0;
    /// `k_flying`/`k_dropped` only: seconds until the flag returns home on its own.
    double return_remaining_s = 0;
};

/// \brief One number of the score element's row in a teamless match.
struct SoloScoreView {
    std::int64_t score = 0;
    /// The local player's own score (drawn white; the other number grey).
    bool own = false;
};

/// \brief The always-on match HUD (team scores + phase clock), the spectator's queue line, and
///   this frame's transient round banner -- all resolved by the shell from the server's own
///   broadcast, so a backend only lays them out.
/// \detail `show` false (roam, or before the first announcement) draws nothing at all.
struct MatchHudView {
    bool show = false;
    // The active mode -- what the scoreboard's drawScoreboard reads to decide whether CAP/RET
    // columns show (only k_ctf) alongside the always-present K/D/DMG/TAKEN/TOP/SCORE ones.
    ModeKind mode = ModeKind::k_roam;
    std::string phase_name;          // "warmup" / "live" / "intermission"
    double phase_remaining_s = 0.0;  // 0 = no clock running
    std::uint32_t round_index = 0;
    bool round_based = false;
    // The live phase is in overtime (MatchViewState::overtime != k_none while live): the phase
    // row reads "overtime m:ss" or "overtime" (render/score_clock.hpp's scorePhaseText).
    bool overtime = false;
    // Slice wars' own readout ("front: slice 3/5"), drawn under the score line when non-empty;
    // empty in every other mode (main.cpp only fills it for k_slice_wars).
    std::string front_label;
    // Per-team score, ordered team 1..team_count (the HUD colours each from the palette).
    std::vector<std::int64_t> team_scores;

    // Spectator queue line (the HUD layout's `queue` element): 1-based place on the ladder
    // (0 = not queued) and who takes the next duelist slot. Names are already joined from the
    // roster.
    bool spectating = false;
    int queue_position = 0;
    std::string up_next_name;

    // Shootout intermission only: one row per team with a next-round line,
    // ui::shootoutLineText's format, ascending team id; drawn under "next round" in the match
    // strip. Empty in every other mode and phase.
    std::vector<std::string> shootout_line_rows;

    // Transient banner, resolved from the newest match announcement still
    // within its hold+fade window (render/visuals.hpp owns the selection).
    std::string banner_text;
    RenderColor banner_color;
    float banner_alpha = 0.0f;

    /// \brief One entry per `FrameScene::flags`, same order.
    std::vector<FlagStatusView> flags;

    /// \brief The match is a teamless free-for-all: the score element draws `solo_scores` and
    ///   `solo_flag` instead of `team_scores` and the per-team flag columns.
    bool solo = false;
    /// \brief Solo only: the numbers of the score row, left to right; 0, 1 or 2 entries, at most
    ///   one with `own`. Empty draws "0".
    std::vector<SoloScoreView> solo_scores;
    /// \brief Solo only: the flag shown in the left side column; unset draws none.
    std::optional<FlagStatusView> solo_flag;
};

/// \brief A predicted path drawn as a translucent tube: consecutive centres (mm, world) joined
///   by cylinders of `radius_mm`, both ends capped by spheres, in `color` (alpha is used).
struct TrajectoryTube {
    std::vector<Vec3d> centers_mm;
    double radius_mm = 0.0;
    RenderColor color;
};

/// \brief The marker laser: a straight beam from `start_mm` to `end_mm` (mm, world) in `color`.
/// \detail `wrist_agent`: set for an agent's wrist laser; the 3D renderer then starts the beam at
///   that agent's drawn wrist box instead of `start_mm` (`render::wristAnchoredBeam`); `start_mm`
///   is the fallback when that agent is not drawn. Empty for a marker turret's beam, which starts
///   at `start_mm` except that the 3D renderer skips its first part near the camera
///   (`render::markerBeamStartOffsetMm`); a set `wrist_agent` never skips any part.
struct MarkerBeam {
    Vec3d start_mm;
    Vec3d end_mm;
    RenderColor color;
    std::optional<std::uint64_t> wrist_agent;
    bool hit = false;  ///< a wrist laser that ends on what it hit; the 3D renderer draws the hit
                       ///< dot at end_mm (render::addLaserHitDot). False for turret beams.
};

/// \brief One agent whose current shoulder weapon (the large carrier's gun or the arm's weapon) is
///   drawn tilted onto its ballistic launch (the solve its next shot would fire along,
///   `ballisticLaunch` in physics/ballistic_aim.hpp).
/// \detail The renderer poses the agent with its usual aim (`frame` and `target` unchanged: body,
///   arms and laser keep facing the crosshair) and `launch_frame` from `withLaunchFrame` toward
///   `aim_point_mm + (drawn feet - agent_position_mm)`, so the current slot's gun, its muzzle and
///   its arm (the large carrier or the utility arm, `holdAimFrame`) are posed where the simulation
///   fires the shot from.
struct BallisticTilt {
    std::uint64_t agent_id = 0;
    /// The solved launch aim point, world mm (`BallisticLaunch::aim_point`).
    Vec3d aim_point_mm;
    /// The solved launch elevation, radians (`BallisticLaunch::elevation_rad`).
    double elevation_rad = 0.0;
    /// The agent's feet (tick state, world mm) the tilt was listed for. The renderer moves
    ///   `aim_point_mm` by the drawn (sub-tick blended) feet minus this, the same shift the frame
    ///   scene gives `look.aim_target`, so a moving agent's barrel does not jump each tick.
    Vec3d agent_position_mm;
    /// The launch passes through the laser mark (`BallisticLaunch::reaches`); false: the mark is
    ///   out of this weapon's reach and the launch is the max-range fallback.
    bool reaches = true;
};

/// \brief The launch aim point the renderer tilts `tilt`'s agent's barrel onto when that agent's
///   feet are drawn at `drawn_feet_mm` (world mm): `tilt.aim_point_mm` moved by `drawn_feet_mm -
///   tilt.agent_position_mm`, so the aim point keeps its offset from the drawn feet. Equals
///   `tilt.aim_point_mm` when the feet are drawn where the tilt was listed. Pure.
[[nodiscard]] constexpr Vec3d ballisticTiltDrawnAimPointMm(BallisticTilt const& tilt,
                                                           Vec3d const& drawn_feet_mm) {
    return {tilt.aim_point_mm.x + drawn_feet_mm.x - tilt.agent_position_mm.x,
            tilt.aim_point_mm.y + drawn_feet_mm.y - tilt.agent_position_mm.y,
            tilt.aim_point_mm.z + drawn_feet_mm.z - tilt.agent_position_mm.z};
}

/// \brief The grapple aim help drawn this frame: the hook's predicted flight and, when it holds or
///   lands, the hit orb.
struct GrappleAimOverlay {
    /// \brief The hit orb: a sphere at `center_mm` of `radius_mm`, opaque or translucent.
    struct Orb {
        Vec3d center_mm;
        double radius_mm = 0.0;
        RenderColor color;
        bool opaque = true;
    };
    std::vector<Vec3d> path_mm;  ///< the flight, launch first, mm world; at least two points
    RenderColor path_color;      ///< k_grapple_line_color, alpha 1
    std::optional<Orb> orb;
};

/// \brief Where a third-person camera sits relative to the body it frames.
/// \detail The 3D renderer maps a rig onto updateThirdPersonCamera (render/view_cameras.hpp) as:
///   height_mm = suit::describe(framed.suit_type).height + height_above_head_mm, where `framed` is
///   FrameScene::follow_state while follow_active and FrameScene::ego otherwise; dolly distance =
///   distance_mm × the renderer's shared wheel dolly scale (every third-person wheel notch
///   multiplies or divides it by k_chase_dolly_step, clamped to [k_third_dolly_scale_min,
///   k_third_dolly_scale_max], starting at 1); side_mm = side_mm.
struct ThirdPersonRig {
    double distance_mm = 3000.0;          ///< back along the heading
    double height_above_head_mm = 600.0;  ///< above the framed suit's head top (suit height)
    double side_mm = 0.0;                 ///< + to the body's right, - to its left
};

/// \brief The whole SDL-free per-frame scene the renderer turns into pixels. The shell fills it
///   from the sim snapshots + its own view state each frame.
struct FrameScene {
    // Timing (raw ns, render-side): the current snapshot's tick, the loop's
    // steady now, and when the current tick first arrived (sub-tick lerp).
    std::int64_t now_ns = 0;
    std::int64_t snapshot_ns = 0;
    std::int64_t snapshot_arrival_ns = -1;
    /// Wall-clock ns one sim tick takes to arrive at the current time scale
    /// (`app::tickWallPeriodNs`); the sub-tick blends divide by it. Defaults to the sim tick, so a
    /// caller without a time scale (scene_viewer) is unchanged.
    std::int64_t tick_wall_ns = k_physics_tick_ns;
    /// The time every pose and entity-effect call draws at: `snapshot_ns + llround(pose_frac *
    /// k_physics_tick_ns)` (app `FrameSceneInput::pose_frac`). Equals `snapshot_ns` when
    /// `pose_frac` is 0.
    std::int64_t pose_ns = 0;

    Slice slice;
    /// The plane of the movement constraint the drawn world steps under
    /// (`SessionView::constraint.plane`), `nullopt` in a free-heading world. Every aim the
    /// renderers pose (`weaponAim`, `weaponAimOf`, `weaponAimForLook`) takes it, so steep aims in
    /// a clamped world stay in the slice exactly as the simulation poses them. Not the drawn
    /// slice: `slice` is set in every session.
    std::optional<Slice> aim_clamp;
    AppMode app_mode = AppMode::k_playing;
    ViewMode view_mode = ViewMode::k_side;
    /// How every suit body draws this frame (`graphics` config `suit_model`, applied live).
    /// Shield, overcharge and spawn shells, the ski dish and status bars are the same in every
    /// mode. 3D only: the 2D backend ignores it and always draws the capsule.
    render::SuitModel suit_model = render::SuitModel::k_body;
    /// How much of the first-person self's own suit its view draws this frame (`graphics` config
    /// `self_view`, applied live; render/self_view.hpp `selfViewDraws`). Read by the 3D backend
    /// for the first-person self (`render::firstPersonSubject`): the ego's own first-person
    /// view, or the agent a spectator camera follows in first person (replay, kill-cam,
    /// camera-track pov). Third person, chase, override cameras and the 2D backend ignore it.
    /// The grapple cord, the spawn-hold shell, marker beams and projectiles draw at every level.
    /// Default k_med.
    render::SelfView self_view = render::SelfView::k_med;
    /// Scene viewer only (`--mesh-armor off`): mesh-mode suits skip their armour layer. The game
    /// never changes it.
    bool mesh_armor = true;
    /// Scene viewer only (`--mesh-view`): how the 3D backend draws entity meshes
    /// (render/mesh_view.hpp). The game never changes it; the 2D backend ignores it.
    render::MeshView mesh_view = render::MeshView::k_shaded;
    /// Whether suit bodies move this frame (`graphics` config `body_motion`, applied live). When
    /// false every suit is posed with the zero `BodyMotion`: the head, torso and legs hold their
    /// rest pose and only the arms move. 3D only: the 2D backend poses every suit with the zero
    /// motion.
    bool body_motion = true;
    /// Whether a vanished suit falls into loose body parts this frame (`graphics` config
    /// `death_debris`, applied live). When false no debris is spawned or drawn. 3D only: the 2D
    /// backend draws no debris.
    bool death_debris = true;
    /// Whether debris is stepped on the drawing thread (`updateDebrisField`, the deterministic path
    /// screenshots need) instead of on the debris thread. Set by the scene viewer; false in play.
    bool debris_synchronous = false;
    /// Glow strength in percent for this frame (`graphics` config `glow_percent`, applied live);
    /// the 2D backend ignores it. 0 is fully off: the 3D backend skips the bloom passes and draws
    /// no emissive term.
    int glow_percent = 100;
    /// The most local lights (render/local_light.hpp) the 3D view draws this frame, clamped to
    /// [0, 128] by the renderer; 0 draws none, and terrain and structures then draw exactly as
    /// they do without local lights. The default equals `render::k_local_lights_default`.
    int local_lights = 32;
    /// How far from the focus the in-game boundary grid shows, in metres (`graphics` config
    /// `bounds_grid_distance_m`, applied live); the renderers clamp it to [0, 200] through
    /// render::boundsGridDrawDistanceMm. 0 draws neither the 3D faces nor the 2D side-view line;
    /// the map-select ring and the 2D bird's-eye outline draw at every value. The default equals
    /// `render::k_bounds_grid_distance_default_m`.
    int bounds_grid_distance_m = 50;
    /// How much of the ego's smoothed board roll of a ski lock its own first-person view rolls
    /// by, in percent (`graphics` config `first_person_tilt_percent`, applied live;
    /// render/view_cameras.hpp `firstPersonTiltRad`). Only the ego's own first-person camera
    /// rolls; third person, chase, override, map select and a spectator's follow never do. With
    /// `body_motion` false there is no board roll (the zero motion), so nothing rolls whatever
    /// this value, and the disc does not lean. The 2D backend ignores it.
    int first_person_tilt_percent = 33;
    /// Whether `camera_override` is set: the HUD gates that hide the crosshair, the attach
    /// indicator and the FOV wedge read it. The shell sets both together.
    bool fly_active = false;
    /// The free camera this frame (the player's fly, a spectator's free fly, top view or fly-to).
    /// When set and the frame is playing (not map select), the 3D backend draws through a
    /// perspective camera at this pose with this frame's FOV, ahead of any follow or view-mode
    /// camera; the 2D backend ignores it.
    std::optional<CameraPose> camera_override;
    bool debug_overlay = true;  // F3 / 2D debug-vector gate
    double look_heading_yaw = 0.0;
    double look_view_pitch = 0.0;
    /// \brief Horizontal FOV target in degrees (render/fov.hpp) for every perspective camera this
    ///   frame; the 3D backend glides its current FOV toward it, the 2D backend ignores it.
    double fov_target_deg = 90.0;
    /// \brief Glide time to reach `fov_target_deg` in milliseconds; 0 (the default, what
    ///   tools/scene_viewer relies on) snaps.
    double fov_transition_ms = 0.0;
    /// The third-person placement this frame (every third-person camera, ego or spectator follow);
    /// nullopt = the legacy placement (k_third_height_mm above the feet, no side offset, the
    /// wheel's own distance).
    std::optional<ThirdPersonRig> third_person_rig;
    // The ego's aim point (world mm) its held weapons, arm and thrusters aim at this frame, when it
    // must differ from the backend's own last `aimWorldPosition` result -- nullopt keeps the
    // ordinary game behaviour (the mouse/crosshair point the controls carry). tools/scene_viewer is
    // the one caller that sets this: it never calls `aimWorldPosition`, and its ego aims at the
    // scripted aim point instead.
    std::optional<Vec3d> ego_aim_point;

    // Spectator follow camera: a spectator has no body of its own, so the
    // third/first-person cameras frame `follow_state` (one of `agents`)
    // instead of the ego. Never set while the ego has a body.
    bool follow_active = false;
    bool follow_first_person = false;
    PlayerState follow_state;
    /// `follow_state`'s presentation.
    AgentPresentation follow_presentation;

    // Ego.
    bool ego_has_body = false;
    PlayerState ego;
    /// The ego's presentation (its swap, spin, dash, shield and damage-direction looks).
    AgentPresentation ego_presentation;
    /// The outward normal of the lock face the ego's attach arrow points at
    /// (physics/ski_field.hpp's `skiLockFaceNear` over the world's solids), empty when none or when
    /// the ego has no body.
    std::optional<Vec3<double>> ego_attach_face;
    /// The force breakdown of every simulated agent's step this tick, by agent id
    /// (`SessionView::agent_debug`): the debug overlays and the thruster flames look an agent up
    /// with `agentDebugOf`.
    std::vector<AgentDebugSample> agent_debug;
    /// The ego's resolved roles (`paletteAgent` of the local identity, set by the shell).
    RenderAgentColors ego_colors;
    std::string ego_name;
    /// The body the ego is drawn with (the local `player_gender`), set by the shell; read only
    /// while `ego_has_body`.
    Gender ego_gender = Gender::k_male;

    std::vector<RenderAgent> agents;
    /// Agents with a body in the world that this frame must not draw (a team watcher's unknown
    /// enemies), posed like `agents`. Read only to place a flag one of them carries and to drop
    /// what the renderer remembers of them (debris suits, jet trails). Empty for every other
    /// viewer.
    std::vector<PlayerState> withheld_agents;
    /// `DeployableSpawn::id` of every deployable in the world that this frame must not draw.
    /// \todo ISSUE 26-12-22-24 `FrameScene::withheld_deployables` has no reader
    std::vector<std::uint64_t> withheld_deployables;
    std::vector<ProjectileState> projectiles;
    /// Every round that ended within `k_trail_history_retention_ns` (`SessionView::ended_rounds`):
    /// both renderers complete or seed a trail from each (`mergeEndedRound`), so a round that
    /// never appeared in a rendered snapshot is still drawn.
    std::vector<EndedRound> ended_rounds;
    /// `SessionView::round_epoch`: when it differs from the value a renderer last saw, the
    /// renderer drops every projectile and beam trail before merging this frame's rounds, so
    /// trails from before a world reset never survive into the new clock.
    std::uint64_t round_epoch = 0;
    std::vector<Explosion> explosions;
    std::vector<DeployableState> deployables;
    /// The sim's rubber patches, copied straight through like `deployables`; each backend draws the
    /// ones alive at `pose_ns`.
    std::vector<RubberPatch> rubber_patches;
    // The sim's own flags (rides every snapshot) and the map's own flag-stand objectives (static
    // map data, copied once at map load, like show_spawn_zones' geometry).
    std::vector<FlagState> flags;
    /// Each flag's presentation (the grab pull-in), parallel to `flags`; shorter only when the
    /// publisher had none (a missing entry draws as never grabbed).
    std::vector<FlagPresentation> flag_presentation;
    std::vector<MapObjective> flag_stands;

    // Cursor (pixels): the map-select direction preview + hit-marker placement.
    float mouse_x = 0.0f;
    float mouse_y = 0.0f;

    // Respawn / map-select overlay. There is no client-side preview camera or countdown any
    // more (confirm spawns immediately) -- the held shell/capsule draw is driven straight off each
    // agent's own AgentLive::vitals.spawn_hold_remaining_ns instead.
    std::vector<SpawnMarker> spawn_markers;
    bool have_live_pick = false;  // the drag anchor is live (mouse down on the map screen)
    Vec3d live_pick_point;        // the anchor a live drag would confirm from

    // The tutorial course's own active checkpoint, main.cpp-owned like spawn_markers --
    // buildFrameScene leaves this empty. Usually zero or one entry (one target on screen at a
    // time); tools/scene_viewer leaves it empty too.
    std::vector<CourseMarker> course_markers;
    // The tutorial's booth items, main.cpp-owned like course_markers -- buildFrameScene and
    // tools/scene_viewer leave it empty. Only the 3D backend draws them.
    std::vector<CourseProp> course_props;
    // The tutorial's glowing discs (the crater floor), main.cpp-owned like course_props --
    // buildFrameScene and tools/scene_viewer leave it empty. Only the 3D backend draws them.
    std::vector<CourseGlow> course_glows;
    /// Signs drawn in a tint this frame; a sign not listed draws in its own colour, unlit. When an
    /// index is listed more than once the last entry wins. main.cpp-owned like course_markers;
    /// buildFrameScene and tools/scene_viewer leave it empty.
    std::vector<SignTint> sign_tints;
    // False: the 3D backend skips the flag highlights (the flags themselves still draw). The
    // shell clears it while a tutorial hides flags; true everywhere else.
    bool show_flag_markers = true;

    // The trajectory preview's tubes and the marker beams: the ego's V laser first when on, then
    // one per live marker turret. main.cpp- and scene-viewer-owned like course_markers --
    // buildFrameScene leaves both empty. Only the 3D backend draws them, and only while the frame
    // shows the world.
    std::vector<TrajectoryTube> trajectory_tubes;
    std::vector<MarkerBeam> marker_beams;
    // The grapple aim help, owned like trajectory_tubes: the predicted flight and hit orb while the
    // ego, or the agent a spectator camera follows in first person, charges a grapple. 3D only.
    std::optional<GrappleAimOverlay> grapple_aim;
    /// The agents (ego or not) whose current shoulder weapon (large carrier or arm) is drawn tilted
    /// onto its ballistic launch this frame, at most one entry per agent id
    /// (`app::ballisticTilts`); main.cpp- and scene-viewer-owned like `trajectory_tubes`. Only the
    /// 3D backend reads it: an agent listed here is posed with `aim.launch_frame` set toward its
    /// moved `aim_point_mm` (see `BallisticTilt`).
    std::vector<BallisticTilt> ballistic_tilts;
    /// \todo ISSUE 26-12-14-03 The ballistic crosshair pops when the X appears
    /// The launch elevation of the crosshair's owner (the ego, or the agent followed in first
    /// person) when it has a `ballistic_tilts` entry, else nullopt
    /// (`app::crosshairLaunchElevation`). While set, the 3D backend draws the crosshair
    /// horizontally centred and moved vertically to where that elevation projects under the drawing
    /// camera's pitch (`crosshairOffsetYPx`).
    std::optional<double> crosshair_launch_elevation_rad;
    /// Whether the crosshair's owner's tilt is out of reach (`app::crosshairOutOfReach`); false
    ///   when `crosshair_launch_elevation_rad` is nullopt. 3D only: the HUD draws an X at the
    ///   screen centre instead of the centre tick.
    bool crosshair_out_of_reach = false;
    /// The level max-range elevation of the crosshair owner's crosshair weapon
    ///   (`app::crosshairMaxRangeElevation`), radians; nullopt when the owner has none or the
    ///   weapon has no ballistic aim. 3D only: sets how far an `extend=max_range` line reaches
    ///   down.
    std::optional<double> crosshair_max_range_elevation_rad;

    // Spawn-zone overlay on the map/spawn-picking screen: the map's authored
    // zones, painted in their teams' colours (an unowned flag zone in grey,
    // render3d::spawnZoneEffect) so the server's relocation
    // (selectSpawn) is never a surprise. The GEOMETRY is static map data both
    // backends build once at construction -- the shell only says whether the
    // overlay shows and which team's zones light: only zones render3d::spawnZoneShown accepts
    // are drawn; of those, the ones serving this team read at full strength unless
    // spawn_zone_own_dimmed (see render/visuals.hpp).
    bool show_spawn_zones = false;
    std::uint8_t spawn_zone_team = 0;
    // A mode's live per-zone ownership, resolved to the team each `map.spawn_zones` entry
    // currently serves (effectiveSpawnZoneTeam), one entry per spawn zone; set in every frame of a
    // map with spawn zones. Empty = every fill dims by its own SpawnZoneFill::team_id: the authored
    // owners, which hold before the first announcement, so a flag zone reads as neutral. The
    // dimming sites read it only through render3d::teamOfFill, never SpawnZoneFill::team_id alone.
    // Also colours marked structures (render/team_outline.hpp); empty = their own outline.
    std::vector<std::uint8_t> spawn_zone_effective_teams;
    // Draw the picking team's own zones dimmed like every other zone at both dimming sites (the off
    // phase of the refused-exit blink); nothing else changes.
    bool spawn_zone_own_dimmed = false;
    // The veil over the map view, 0 = none, alpha in [0, 1]: the refused-pick veil (at most
    // ui::k_spawn_veil_max_alpha) or the inactive-map dim (ui::k_map_inactive_veil_alpha). Both
    // backends draw it over everything of the map view except the spawn-zone fills, the symbols and
    // the live pick, which draw on top. Read only while show_spawn_zones.
    float spawn_zone_veil = 0.0F;

    // Predicted-hit marker this frame (a joined client's prediction saw an own hit): the thin
    // white X (render::drawPredictedHitMarker) at the aim point, drawn under the hit marker.
    bool show_predicted_hit_marker = false;
    // Hit-confirmation marker this frame (placed at the aim point).
    bool show_hit_marker = false;
    // The hit marker draws in render::hitMarkerColor(true): the confirmed hit was blocked
    // (HitConfirmation::blocked). Read only while show_hit_marker.
    bool hit_marker_blocked = false;

    // Tab scoreboard (already joined + sorted by the shell).
    bool show_scoreboard = false;
    std::vector<ScoreRow> scoreboard;
    /// Who watches the match: the group under the scoreboard's teams. Read only while
    /// show_scoreboard; total 0 draws no group.
    SpectatorList spectators;
    /// The scoreboard takes mouse input: false while the window holds the mouse in relative mode,
    /// and while a click also reaches the local player's weapon.
    bool scoreboard_clickable = false;
    /// The spectators group starts open the first time a run draws it (scene viewer only).
    bool spectators_start_open = false;

    // Always-on match HUD + this frame's round banner.
    MatchHudView match;
};

/// \brief The presentation of the agent `agent_id` drawn in `scene`: `scene.ego_presentation` when
///   it is the ego (`ego_has_body` and the ego's `agent_id`), else the `presentation` of the first
///   `scene.agents` entry with that id, else a default `AgentPresentation`. Pure.
[[nodiscard]] inline AgentPresentation scenePresentationOf(FrameScene const& scene,
                                                           std::uint64_t agent_id) {
    if (scene.ego_has_body && scene.ego.spawn.agent_id == agent_id) return scene.ego_presentation;
    for (RenderAgent const& agent : scene.agents) {
        if (agent.state.spawn.agent_id == agent_id) return agent.presentation;
    }
    return AgentPresentation{};
}

/// \brief The drawn roles of agent `agent_id`, the first that applies:
///   1. `scene.ego_colors` when `scene.ego_has_body` and `agent_id == scene.ego.spawn.agent_id`;
///   2. else the `colors` of the first `scene.agents` entry with that id;
///   3. else `scene.ego_colors` when `palette.viewer.agent_id == agent_id` (the bodiless local
///      agent's own turret, protector, mines and beams; a nullopt viewer id never matches, and id
///      0 matches only a viewer whose id is 0);
///   4. else (an agent not in the scene, e.g. a departed owner) `paletteTeam(palette, team_id)`
///      converted with `renderAgentColorsOf`.
/// \detail The local agent is the one `palette.viewer` names, the same one `colorRelation`
///   treats as own; an agent drawn in `scene.agents` keeps its own colours even when its id
///   equals the viewer's. Pure.
[[nodiscard]] inline RenderAgentColors sceneAgentColors(FrameScene const& scene,
                                                        ColorPalette const& palette,
                                                        std::uint64_t agent_id,
                                                        std::uint8_t team_id) {
    if (scene.ego_has_body && scene.ego.spawn.agent_id == agent_id) return scene.ego_colors;
    for (RenderAgent const& agent : scene.agents) {
        if (agent.state.spawn.agent_id == agent_id) return agent.colors;
    }
    if (palette.viewer.agent_id == agent_id) return scene.ego_colors;
    return renderAgentColorsOf(paletteTeam(palette, team_id));
}

/// \brief The presentation of `scene.flags[index]`: `scene.flag_presentation[index]` when it
///   exists, else a default `FlagPresentation` (never grabbed). Pure.
[[nodiscard]] inline FlagPresentation sceneFlagPresentationOf(FrameScene const& scene,
                                                              std::size_t index) {
    return index < scene.flag_presentation.size() ? scene.flag_presentation[index]
                                                  : FlagPresentation{};
}

/// \brief Whether the frame's WORLD state (agents, projectiles, explosions, trails) draws at all
///   -- gated only on being in actual gameplay, never on `ego_has_body`: a spectator watches the
///   same world as a player, just without the ego-linked capsule/HUD widgets layered on top of it
///   (each render path gates those separately, per-widget, on `ego_has_body`).
/// \detail Both backends share this one check so a future edit can't silently re-couple the two.
[[nodiscard]] constexpr bool sceneShowsWorldState(FrameScene const& scene) {
    return scene.app_mode == AppMode::k_playing;
}

/// \brief One named step of building a renderer onto a map (Renderer::mapStages).
struct RendererMapStage {
    std::string_view name;      ///< what the step builds, one of Renderer::mapStageNames()
    std::function<void()> run;  ///< builds it; reads the map passed to mapStages
};

/// \brief The behavioural rendering seam the app shell drives: an abstract interface with the
///   concrete 2D (SDL_Renderer) and 3D (SDL_GPU) backends chosen at build time (see
///   //src/unbound/render:backend). The deliberate exception to "no runtime polymorphism"
///   (GUIDELINES.md): a genuine runtime backend choice.
class Renderer {
   public:
    virtual ~Renderer() = default;

    /// \brief Marks that the next `drawFrame`/backend frame should also capture a screenshot,
    ///   retrievable afterward via `takeScreenshot`.
    void requestScreenshot() { m_screenshot_requested = true; }
    /// \brief Moves out the most recently captured screenshot, if any; null if none is ready
    ///   (never requested, or the request has not yet been serviced by a frame).
    ScreenshotPtr takeScreenshot() { return std::move(m_screenshot_result); }

    /// \brief Tags the next drawFrame for the capture tap: that frame is read back without
    ///   stalling the caller and delivered later by takeCaptureFrames with this tag. A second call
    ///   before that drawFrame replaces the tag (the first tag is dropped, not counted as skipped).
    ///   drawLoadingFrame leaves the tag pending.
    void requestCaptureFrame(std::uint64_t tag) { m_capture_tag = tag; }
    /// \brief Every tagged frame completed since the last call, in increasing tag order; empty
    ///   when none. 3D delivers a frame at the start of a later drawFrame (usually the next or
    ///   the one after); 2D during the drawFrame itself.
    [[nodiscard]] std::vector<CaptureFramePtr> takeCaptureFrames() {
        std::vector<CaptureFramePtr> frames;
        frames.reserve(m_capture_ready.size());
        for (CaptureFramePtr& frame : m_capture_ready) frames.push_back(std::move(frame));
        m_capture_ready.clear();
        return frames;
    }
    /// \brief The next drawFrame waits for every tagged frame still in flight, including the one
    ///   it draws itself, so after it takeCaptureFrames returns all of them. 2D has nothing in
    ///   flight (it delivers during drawFrame), so there it is a no-op.
    void finishCaptureFrames() { m_capture_finish = true; }
    /// \brief Tagged frames that were drawn but not read back (3D: no free download slot or a
    ///   screenshot in the same frame; either backend: a frame the backend skipped or could not
    ///   read back), since construction.
    [[nodiscard]] std::uint64_t captureFramesSkipped() const { return m_capture_skipped; }

    /// \brief True only for a backend that has the 3D mouselook cameras. The shell gates the
    ///   third/first-person view toggles on this.
    [[nodiscard]] virtual bool supportsMouselook() const = 0;

    /// \brief Switches vertical sync for this backend's presentation: 3D picks
    ///   render::presentModeFor(vsync, mailbox supported, immediate supported) for its swapchain;
    ///   2D sets its SDL_Renderer's vsync (1 or disabled). A failure prints one line and keeps the
    ///   previous mode.
    /// \pre Called outside a frame (before beginFrame or after drawFrame returned).
    virtual void setVsync(bool vsync) = 0;

    /// \brief Sets the ImGui mouse position (UI logical px) that every later beginFrame queues
    ///   after the SDL backend's own frame step and before ImGui::NewFrame, so it is the last
    ///   mouse-position event that frame applies (over the backend's global-mouse fallback and its
    ///   mouse-leave event); nullopt queues nothing. Starts as nullopt.
    virtual void setUiMouseOverride(std::optional<std::pair<float, float>> ui_mouse) = 0;

    /// \brief Starts the ImGui/backend frame (NewFrame lifecycle), queueing the
    ///   setUiMouseOverride position, if any, between the backend's frame step and ImGui::NewFrame.
    /// \pre Call before the shell draws its own ImGui (settings menu, loadout, respawn) and before
    ///   drawFrame.
    virtual void beginFrame() = 0;

    /// \brief Updates this frame's cameras from `scene`, draws the HUD overlays + world, then
    ///   presents; every team, round and owner colour is looked up in `palette`.
    /// \detail Runs `ImGui::Render()` internally (after the shell's own ImGui is already
    ///   submitted this frame) and composites the HUD over the world.
    virtual void drawFrame(FrameScene const& scene, HudState const& hud,
                           ColorPalette const& palette) = 0;

    /// \brief Mouse pixel -> world aim point, using the given view mode and last frame's cameras
    ///   (one-frame lag -- the sim derives launch direction from this point minus the ego, so the
    ///   camera never leaks into the sim). In the side view with `fly_active` the 3D backend casts
    ///   through last frame's `camera_override` camera instead of the chase camera.
    [[nodiscard]] virtual Vec3d aimWorldPosition(ViewMode view_mode, bool fly_active,
                                                 Slice const& slice, float mouse_x,
                                                 float mouse_y) = 0;

    /// \brief Mouse pixel -> spawn point on the map, clamped to the map half-extents, through the
    ///   map camera as zoomed/panned by the LAST drawn frame (one-frame lag, same as
    ///   aimWorldPosition).
    /// \detail nullopt only when the pick can't be resolved at all (never, in practice -- both
    ///   backends fall back to a clamped point).
    [[nodiscard]] virtual std::optional<Vec3d> pickSpawnWorld(float mouse_x, float mouse_y) = 0;

    /// \brief The world ray under pixel (x, y) (top-left origin, y down) through last frame's
    ///   active camera (render3d::screenRay); nullopt on a backend without 3D cameras (2D).
    /// \detail Before the first drawn frame the 3D backend answers through its seeded chase
    ///   camera.
    [[nodiscard]] virtual std::optional<Ray3d> cursorRay(float x, float y) const = 0;

    /// \brief The factor the mouse wheel has scaled every third-person rig distance by
    ///   (`FrameScene::third_person_rig`'s `distance_mm` is drawn at `distance_mm` times this);
    ///   1 on a backend without 3D cameras (2D), and before any wheel notch.
    /// \detail Lets the shell compute the exact pose the third-person follow camera will take
    ///   (the fly-to destination).
    [[nodiscard]] virtual double thirdPersonDistanceScale() const = 0;

    /// \brief Applies one mouse-wheel notch: 2D zoom, or dolly the active 3D gameplay camera.
    /// \detail The shell does not call this in first person -- the unbound notch steps the FOV
    ///   there instead (app/main.cpp), never reaching the renderer.
    virtual void onMouseWheel(float wheel_y, ViewMode view_mode) = 0;

    /// \brief The active slice changed (respawn / leaving a mouselook view): re-clamps any
    ///   slice-dependent camera state (the 2D zoom floor). No trail reset.
    virtual void onSliceChanged(Slice const& slice) = 0;

    /// \brief Drops the presentation-only motion/projectile trail history (on respawn).
    virtual void clearTrails() = 0;

    /// \brief One wheel notch on the map/spawn screen: zooms the map view (render/map_view.hpp's
    ///   zoomMapView) about the current centre. The shell calls this INSTEAD of onMouseWheel while
    ///   `AppMode::k_birds_eye_select_spawn`.
    virtual void onMapWheel(float wheel_y) = 0;
    /// \brief A right-button drag of (`dx_px`, `dy_px`) on the map/spawn screen pans the map view
    ///   (panMapView with this backend's fit pixels-per-mm and the map half extents).
    virtual void onMapDrag(float dx_px, float dy_px) = 0;
    /// \brief Resets the map view to the whole-map fit (`MapViewState{}`). The shell calls it on
    ///   every entry into `k_birds_eye_select_spawn`.
    virtual void resetMapView() = 0;

    /// \brief Live profiles of the threads this renderer owns, in a fixed order (3D: "debris"
    ///   while debris is active and not synchronous, once its first step was collected; 2D: none).
    ///   Null entries are never returned.
    [[nodiscard]] virtual std::vector<std::shared_ptr<profile::LiveProfile const>> workerProfiles()
        const = 0;
    /// \brief Captures of the threads this renderer owns now (3D: "debris" while debris is active
    ///   and not synchronous; 2D: none), each taken after waiting for it to go idle. A thread that
    ///   ended earlier is not among them.
    [[nodiscard]] virtual std::vector<profile::ThreadCapture> captureWorkers() = 0;

    /// \brief Drops everything this renderer built from its current map and every per-session
    ///   presentation state (trails, motion holds, debris and its worker thread, cameras, map
    ///   view, FOV transition, dolly distances), leaving the renderer mapless.
    /// \detail Afterwards the map this renderer was built on may be replaced or destroyed. The
    ///   device (with its vsync setting), the ImGui backend and the suit meshes are kept. A mapless
    ///   renderer allows only beginFrame, drawLoadingFrame, setVsync, supportsMouselook,
    ///   releaseMap, mapStageNames, mapStages, workerProfiles, captureWorkers, requestScreenshot,
    ///   takeScreenshot and its destructor; any other member is undefined until every stage of a
    ///   mapStages run has run. Calling it on a mapless renderer changes nothing.
    /// \pre Called outside a frame (before beginFrame or after drawFrame/drawLoadingFrame).
    virtual void releaseMap() = 0;

    /// \brief The names of this backend's map stages, in run order; the same list every call.
    /// \detail 3D: "terrain mesh", "structure mesh", "sun shadow", "sky, zones and signs".
    ///   2D: "overview and zones". Non-empty, pairwise distinct.
    [[nodiscard]] virtual std::vector<std::string_view> mapStageNames() const = 0;

    /// \brief The stages that build this renderer onto `map`; their names equal mapStageNames(),
    ///   element by element.
    /// \detail Returning the stages builds nothing; each stage reads `map` only when it runs.
    ///   After the last stage the renderer has `map` and draws exactly as a renderer freshly
    ///   created on `map` with the same window, size, UI scale and mesh quality. The ImGui
    ///   context is the caller's and outside the reset, so the equality holds given the same
    ///   ImGui history (an auto-resizing window is hidden on the first frame it appears).
    /// \pre The renderer is mapless (releaseMap ran, or it came from a factory without a map)
    ///   when the first stage runs; the stages run in order, each once, outside a frame; `map`
    ///   stays alive and unchanged from the first stage until the renderer is released or
    ///   destroyed. A stage that throws leaves the renderer mapless; only releaseMap and the
    ///   destructor are defined after that.
    [[nodiscard]] virtual std::vector<RendererMapStage> mapStages(GameMap const& map) = 0;

    /// \brief Presents a frame of the shell's ImGui windows over black, without world or HUD.
    /// \detail Runs ImGui::Render() itself. Allowed with or without a map. Never services a
    ///   screenshot request: a pending request stays pending for the next drawFrame.
    /// \pre beginFrame was called this frame and neither drawFrame nor drawLoadingFrame since.
    virtual void drawLoadingFrame() = 0;

   protected:
    bool m_screenshot_requested = false;
    ScreenshotPtr m_screenshot_result;
    /// \brief The tag for the next drawFrame's capture; nullopt when none was requested.
    std::optional<std::uint64_t> m_capture_tag;
    /// \brief Whether the next drawFrame waits for every capture still in flight.
    bool m_capture_finish = false;
    /// \brief Completed captures not yet taken, in increasing tag order.
    std::deque<CaptureFramePtr> m_capture_ready;
    /// \brief Tagged frames not read back since construction.
    std::uint64_t m_capture_skipped = 0;
};

// Backend factories. Each is DEFINED only in its own backend library, so a
// single-backend build links exactly one; the shell guards the unlinked call
// behind the matching UNBOUND_HAVE_2D / UNBOUND_HAVE_3D define.

/// \brief Creates the 2D (SDL_Renderer) backend without a map, sized `width` x `height`, its UI
///   laid out at render::uiViewport(width, height, ui_scale_percent): mapless (see
///   Renderer::releaseMap) until every stage of a mapStages run has run. `window` is the native
///   SDL window handle as an opaque pointer (kept SDL-free here).
/// \pre width > 0 && height > 0 && ui_scale_percent > 0.
std::unique_ptr<Renderer> create2dRenderer(void* window, int width, int height,
                                           int ui_scale_percent);
/// \brief Creates the 2D backend for `map`: create2dRenderer without a map, then every stage of
///   mapStages(map) run in order. `map` stays alive while the renderer has it.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0.
std::unique_ptr<Renderer> create2dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent);
/// \brief Creates the 3D (SDL_GPU) backend without a map; mapless as create2dRenderer without a
///   map. Every generated suit and helmet mesh is built here at `mesh_quality`; no map stage and
///   no later call rebuilds one.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0; `mesh_quality` a declared enumerator.
std::unique_ptr<Renderer> create3dRenderer(
    void* window, int width, int height, int ui_scale_percent,
    render::MeshQuality mesh_quality = render::MeshQuality::k_high);
/// \brief Creates the 3D backend for `map`: create3dRenderer without a map, then every stage of
///   mapStages(map) in order. `map` stays alive while the renderer has it.
/// \pre width > 0 && height > 0 && ui_scale_percent > 0; `mesh_quality` a declared enumerator.
std::unique_ptr<Renderer> create3dRenderer(
    void* window, GameMap const& map, int width, int height, int ui_scale_percent,
    render::MeshQuality mesh_quality = render::MeshQuality::k_high);

}  // namespace unbound
