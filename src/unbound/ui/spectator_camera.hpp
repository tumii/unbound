/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/agent.hpp"

// The spectator's camera controller: a graceful free fly, a bounded
// fly-to glide, and the mode machine that live spectators, replays and (through FreeFly alone) the
// player's F5 debug fly share. Pure and SDL-free: the shell samples keys and mouse into FlyInput,
// computes the follow camera's destination pose with render/view_cameras.hpp and hands the result
// to the renderer as FrameScene::camera_override or a follow camera. Angles follow the
// render3d::Camera3D conventions (render/camera_pose.hpp); positions are world mm, speeds m/s.
namespace unbound {
struct GameMap;
}

namespace unbound::ui {

/// \brief Seconds free fly takes to reach its target speed from rest, and to stop.
inline constexpr double k_fly_ramp_s = 0.5;
/// \brief Fly-to arrival distance in mm.
inline constexpr double k_flyto_arrive_mm = 500.0;
/// \brief Fly-to arrival angle tolerance in radians, 2 degrees.
inline constexpr double k_flyto_arrive_rad = 0.034906585039886591;
/// \brief Factor one wheel notch multiplies the free-fly base speed by (engineering: about ten
///   notches span 5..60 m/s).
inline constexpr double k_fly_wheel_factor = 1.25;
/// \brief Lowest free-fly base speed the wheel (or the tuning) can set, m/s.
inline constexpr double k_fly_base_min_mps = 5.0;
/// \brief Highest free-fly base speed the wheel (or the tuning) can set, m/s.
inline constexpr double k_fly_base_max_mps = 60.0;
/// \brief How far from a click ray an agent's capsule centre may lie and still be picked, mm
///   (engineering: about a capsule plus the aim slop of a click on a small figure).
inline constexpr double k_pick_radius_mm = 2000.0;
/// \brief How far the free-fly camera keeps from terrain, region solids and structures, mm
///   (engineering: the third-person boom's k_camera_arm_clearance_mm, so the near plane never
///   cuts into a floor it approaches).
inline constexpr double k_free_fly_clearance_mm = 250.0;
/// \brief Extra room around the map in the top view (engineering: 5 %).
inline constexpr double k_top_view_margin = 1.05;

/// \brief Where a free-fly camera moving from `from` to `to` (world mm) ends when it may not
///   enter the map's solid volume.
/// \pre clearance_mm > 0; `map` passes validateLayerOrder (as cameraPointClear needs).
/// \detail When `from` is not clear (render3d::cameraPointClear(map, from, clearance_mm) is
///   false: the camera starts inside or too near a solid), the result is `to`, so a camera that
///   got inside can always fly out. Otherwise the move is cut into n = max(1, ceil(|to - from| /
///   clearance_mm)) equal steps d = (to - from) / n, applied in order to a current point c
///   starting at `from`: c + d when that is clear; else each axis in the order z, x, y, where c
///   takes that axis's part of d when the point with it is clear (a slide along a floor, wall
///   or ceiling); a step none of whose parts is clear leaves c. The result is the final c. So
///   from a clear start the result is always clear, a move that stays clear returns `to`
///   exactly, and a move into a floor keeps its horizontal parts. Pure.
[[nodiscard]] Vec3d clippedFlyMove(GameMap const& map, Vec3d const& from, Vec3d const& to,
                                   double clearance_mm);

/// \brief Sample step of a track eye's line test, mm (engineering: below the thinnest map wall).
inline constexpr double k_track_eye_step_mm = 50.0;

/// \brief A capture-track eye kept out of solids: `eye` pulled in toward `target` until the
///   whole segment from `target` to it keeps k_free_fly_clearance_mm from the map.
/// \pre `map` passes validateLayerOrder (as cameraPointClear needs).
/// \detail - `target` not clear (render3d::cameraPointClear(map, target,
///   k_free_fly_clearance_mm) false: the author aimed into a solid): returns `eye` unchanged.
///   - Otherwise: render3d::resolveCameraBoom(map, target, target, eye,
///   k_free_fly_clearance_mm, k_track_eye_step_mm): `eye` exactly when the segment is clear,
///   else a point on the segment, clear, nearer the target. Pure.
[[nodiscard]] Vec3d clippedTrackEye(GameMap const& map, Vec3d const& eye, Vec3d const& target);

/// \brief The live-tunable camera numbers (graphics config `spectator_*`).
struct CameraTuning {
    double fly_speed_mps = 15.0;
    double fly_boost = 4.0;
    // Fly-to glide: about 500 km/h top speed, reached after about 2.3 s (engineering).
    double flyto_max_speed_mps = 139.0;
    double flyto_accel_mps2 = 60.0;
    double flyto_turn_dps = 120.0;
};

/// \brief One frame's free-fly input: axes in {-1, 0, 1} (forward, right, up), boost, look deltas
///   in radians (already scaled by sensitivity; 0 when the mouse is not captured), wheel notches
///   (positive = up = faster).
struct FlyInput {
    int forward = 0;
    int right = 0;
    int up = 0;
    bool boost = false;
    double look_yaw_rad = 0.0;
    double look_pitch_rad = 0.0;
    double wheel_notches = 0.0;
};

/// \brief Graceful free fly: velocity ramps toward the input's target and position integrates it.
class FreeFly {
   public:
    /// \brief Advances `pose` by `dt_s` and returns it.
    /// \detail In order:
    ///   1. Look: yaw += `look_yaw_rad`; pitch += `look_pitch_rad`, clamped to
    ///      ±k_camera_pitch_limit_rad. Applied for every `dt_s`, 0 included (they are per-frame
    ///      deltas, not rates).
    ///   2. Base speed: when `tuning.fly_speed_mps` differs from the value the last step saw (or
    ///      this is the first step), the base becomes `tuning.fly_speed_mps` clamped to
    ///      [k_fly_base_min_mps, k_fly_base_max_mps]; then base *= k_fly_wheel_factor ^
    ///      `wheel_notches`, clamped to the same range. So the wheel's base persists until the
    ///      configured speed itself is edited.
    ///   3. Velocity, per axis of the (forward, right, up) frame: the target is axis × speed with
    ///      speed = base × (`boost` ? `tuning.fly_boost` : 1). Each axis latches |its velocity|
    ///      whenever its target differs from the one it had last step (a press, a release, a boost
    ///      toggle, a direction change, a wheel notch; the first step latches too), and moves
    ///      toward its target by at most max(speed, latched) / k_fly_ramp_s × `dt_s`: a linear
    ///      ramp. From rest the target is reached after exactly k_fly_ramp_s; after a release
    ///      (target 0) or a boost release the axis reaches its new target within k_fly_ramp_s,
    ///      whatever speed it had.
    ///   4. Position += (forward · (cos yaw, sin yaw, 0) + right · (sin yaw, −cos yaw, 0) +
    ///      up · (0, 0, 1)) × 1000 × `dt_s`, with the new yaw: forward and right stay horizontal
    ///      and up is world +z whatever the pitch.
    ///   With zero input the pose is unchanged once the velocity is 0; at `dt_s` = 0 velocity and
    ///   position do not change.
    /// \pre dt_s >= 0.
    [[nodiscard]] CameraPose step(CameraPose pose, FlyInput const& input,
                                  CameraTuning const& tuning, double dt_s);
    /// \brief Zero velocity, no remembered target and no latch (the base speed is kept): the
    ///   next step ramps from rest as the first step does.
    void stop();
    /// \brief The base speed in m/s: before the first step `CameraTuning{}.fly_speed_mps` clamped
    ///   to [k_fly_base_min_mps, k_fly_base_max_mps], after it as step() leaves it.
    [[nodiscard]] double baseSpeedMps() const;
    /// \brief The current velocity in m/s along (forward, right, up) of the camera's yaw frame
    ///   (x = forward, y = right, z = up).
    [[nodiscard]] Vec3d velocityMps() const;

   private:
    Vec3d m_velocity_mps{};
    std::optional<Vec3d> m_target_mps;
    Vec3d m_latched_mps{};
    double m_base_mps = CameraTuning{}.fly_speed_mps;
    std::optional<double> m_seen_tuning_mps;
};

/// \brief A bounded glide toward a (possibly moving) target pose.
class FlyTo {
   public:
    /// \brief One step of the glide.
    struct Step {
        CameraPose pose;
        bool arrived = false;
    };
    /// \brief The next pose from `current` toward `target`.
    /// \detail With d the distance from `current` to `target` (mm) at the start of the step and
    ///   u the unit line from `current` to `target`: v_t is (this step's target position − the
    ///   previous step's target position) · u / (1000 × dt) in m/s; the closing speed c is
    ///   max(v_t, c_prev − accel × dt) when a previous target is remembered and dt > 0, else 0
    ///   (c_prev the last step's c, 0 after reset), remembered for the next step, so a target
    ///   that stops lowers c by at most accel × dt per step. At d = 0 there is no line u, v_t is
    ///   0 and c (with a remembered target and dt > 0) decays as max(0, c_prev − accel × dt). speed
    ///   = min(previous speed + accel × dt, `flyto_max_speed_mps`, max(0, c) + sqrt(2 × accel × d /
    ///   1000)) in m/s (accel = `flyto_accel_mps2`), remembered for the next step; for a stationary
    ///   target the brake cap is sqrt(2 × accel × d / 1000), so the glide brakes into it; a target
    ///   moving away is chased at up to its own speed on top. Speed never exceeds
    ///   `flyto_max_speed_mps`. The position moves min(speed × 1000 × dt, d) mm along u, so it
    ///   never passes the target. The target position is remembered for the next step. Yaw turns
    ///   along the shorter arc (the difference wrapped into (−π, π]) and pitch turns directly, each
    ///   by at most `flyto_turn_dps` (converted to radians) × dt; the returned yaw is
    ///   `current.yaw_rad` plus that turn (not re-wrapped). `arrived` is true when the new distance
    ///   is <= k_flyto_arrive_mm and both remaining angle differences (yaw wrapped) are
    ///   <= k_flyto_arrive_rad. A target that moves slower than the max speed is still reached.
    /// \pre dt_s >= 0; tuning speeds, acceleration and turn rate positive.
    [[nodiscard]] Step step(CameraPose const& current, CameraPose const& target,
                            CameraTuning const& tuning, double dt_s);
    /// \brief Speed and closing speed back to 0, remembered target cleared (a new flight).
    void reset();
    /// \brief The speed the last step moved at, m/s (0 after reset or before any step).
    [[nodiscard]] double speedMps() const;

   private:
    double m_speed_mps = 0.0;
    double m_closing_mps = 0.0;
    std::optional<Vec3d> m_last_target_mm;
};

// ISSUE 26-12-06-06 the spectator follow camera is not clipped and loses a bot inside a base
/// \brief How the follow camera frames the followed agent.
enum class FollowView : std::uint8_t { k_first, k_third, k_freelook };
/// \brief The spectator camera's mode.
enum class SpectatorMode : std::uint8_t { k_free_fly, k_top, k_follow, k_flying_to };

/// \brief A follow camera's look: yaw and pitch in radians.
struct FollowLook {
    double yaw_rad = 0.0;
    double pitch_rad = 0.0;
};

/// \brief What the renderer should show this frame.
struct SpectatorFrame {
    /// Set in k_free_fly, k_top and k_flying_to (the camera pose); nullopt in k_follow.
    std::optional<CameraPose> camera_override;
    /// Set exactly in k_follow: the followed agent.
    std::optional<std::uint64_t> follow_id;
    FollowView view = FollowView::k_first;
    /// k_follow: the follow camera's look (see SpectatorCamera::followLook); otherwise the
    /// override pose's yaw and pitch.
    double look_yaw_rad = 0.0;
    double look_pitch_rad = 0.0;
};

/// \brief The spectator's camera mode machine.
/// \detail Modes: k_free_fly (FreeFly from the current pose), k_top (the fixed top-view pose),
///   k_follow (the follow camera on `target()` in `followView()`), k_flying_to (a FlyTo glide
///   toward the top-view pose or toward `target()`'s destination pose). `target()` names the agent
///   followed, flown to, or awaited.
/// \todo ISSUE 26-08-04-02 2D backend gaps: spectator camera and marker beams
/// \todo ISSUE 26-09-30-25 Spectator camera/HUD split, dead field and contract docs
class SpectatorCamera {
   public:
    /// \brief Starts in k_free_fly at `start`, no target, view k_first, not awaiting.
    explicit SpectatorCamera(CameraPose start);
    /// \brief k_follow on `agent_id` in `view` at once; clears the wait.
    void followInstant(std::uint64_t agent_id, FollowView view);
    /// \brief k_flying_to toward `agent_id`'s destination pose in `view`, from the current pose at
    ///   speed 0; clears the wait. Arrival switches to k_follow in `view`.
    void flyToAgent(std::uint64_t agent_id, FollowView view);
    /// \brief k_top at once, no target; clears the wait.
    void topView();
    /// \brief k_flying_to toward the top-view pose from the current pose at speed 0, no target;
    ///   clears the wait. Arrival switches to k_top.
    void flyToTop();
    /// \brief k_free_fly from the current pose with zero velocity, no target; clears the wait.
    void freeFly();
    /// \brief While in k_follow, or in k_flying_to toward an agent: switches the view (instant in
    ///   k_follow; the flight retargets). Otherwise (free fly, top view, a flight to the top view,
    ///   awaiting) ignored entirely: nothing changes, the wait included.
    void setFollowView(FollowView view);
    /// \brief F7: k_follow on the spectatable agent after `target()` in agent-id order, wrapping
    ///   (ui::nextSpectateTarget), in the current view when following, flying to an agent or
    ///   awaiting, else k_first; clears the wait. When nobody is spectatable nothing changes.
    void cycleNext(std::vector<PlayerState> const& agents);
    /// \brief The look the follow camera uses on `agent` in the current view: k_first the agent's
    ///   own look (`yawFromQuantum(look.view_yaw)`, `pitchFromQuantum(look.view_pitch)`); k_third
    ///   the same with the pitch clamped to ±k_orbit_pitch_limit_rad; k_freelook the spectator's
    ///   own orbit once it has been seeded, else the k_third look.
    /// \detail The shell builds the destination pose it passes to step() from this look.
    [[nodiscard]] FollowLook followLook(PlayerState const& agent) const;
    /// \brief Advances one frame and says what to draw.
    /// \detail `agents` decides presence (`ui::spectatable` with `target()`'s id).
    ///   `agent_destination` is this frame's pose of the camera the follow view of `target()` would
    ///   have (computed by the caller from followLook(); nullopt when the agent is absent);
    ///   `top_pose` is the top-view pose. First the presence rules:
    ///   - k_follow, or k_flying_to toward an agent, whose target is not spectatable: the camera
    ///     awaits it (`awaiting()` true, id and view kept) and starts a flight to `top_pose` at
    ///     speed 0;
    ///   - awaiting while in k_top or flying to the top view, and the awaited agent is spectatable
    ///     again: a flight to it starts (speed 0) in the remembered view; the wait lasts until that
    ///     flight arrives.
    ///   Then the mode:
    ///   - k_free_fly: FreeFly::step with `input`; when `map` is not null its position change is
    ///     clippedFlyMove(*map, the previous pose's position, the stepped position,
    ///     k_free_fly_clearance_mm) (look and velocity as FreeFly left them);
    ///   - k_top: the pose becomes `top_pose`;
    ///   - k_flying_to: FlyTo::step toward `top_pose` or `agent_destination` (when that is nullopt
    ///     the pose stays); on arrival at the top view the mode becomes k_top (a wait continues),
    ///     at an agent k_follow in the requested view (the wait ends), and that frame is already a
    ///     follow frame;
    ///   - k_follow: the pose becomes `agent_destination` when given; in k_freelook the orbit is
    ///     seeded from the agent's k_third look the first time, then turned by `input`'s look
    ///     deltas, its pitch clamped to ±k_orbit_pitch_limit_rad. The frame carries `follow_id`,
    ///     the view and followLook().
    ///   A flight to an agent unseeds the orbit, as do followInstant and setFollowView. Only
    ///   k_free_fly reads the axes, boost and wheel of `input`; only k_follow + k_freelook reads
    ///   its look deltas.
    /// \pre dt_s >= 0.
    [[nodiscard]] SpectatorFrame step(std::vector<PlayerState> const& agents,
                                      std::optional<CameraPose> const& agent_destination,
                                      CameraPose const& top_pose, FlyInput const& input,
                                      CameraTuning const& tuning, double dt_s,
                                      GameMap const* map = nullptr);
    /// \brief Whether the camera is waiting for a dead or departed target to return.
    [[nodiscard]] bool awaiting() const;
    /// \brief The current mode (k_free_fly initially; see step() and the operations).
    [[nodiscard]] SpectatorMode mode() const;
    /// \brief The agent followed, flown to or awaited; nullopt in free fly, top view and flights to
    ///   the top view that do not await anyone.
    [[nodiscard]] std::optional<std::uint64_t> target() const;
    /// \brief The follow view last requested (kept through free fly and top view; k_first
    ///   initially).
    [[nodiscard]] FollowView followView() const;
    /// \brief Whether the flight in progress heads to an agent (false outside k_flying_to).
    [[nodiscard]] bool flyingToAgent() const;
    /// \brief The pose the camera had at the end of the last step (the start pose before any), for
    ///   the sound listener and as the start of free fly and flights.
    [[nodiscard]] CameraPose pose() const;

   private:
    void startFlight(bool to_agent);

    SpectatorMode m_mode = SpectatorMode::k_free_fly;
    CameraPose m_pose;
    FreeFly m_free_fly;
    FlyTo m_fly_to;
    std::optional<std::uint64_t> m_target;
    FollowView m_view = FollowView::k_first;
    bool m_flight_to_agent = false;
    bool m_awaiting = false;
    std::optional<FollowLook> m_orbit;
};

/// \brief The spectatable agent after (`direction` = +1) or before (−1) `current` in agent-id
///   order among those with `team_id == team`, wrapping; with `teamless` true every spectatable
///   agent qualifies regardless of team. An absent or unqualified `current` starts at the lowest
///   (+1) or highest (−1) qualifying id. A qualifying `current` that is the only one returns
///   itself. nullopt when nobody qualifies. Independent of `agents`' order.
/// \pre direction is +1 or −1.
[[nodiscard]] std::optional<std::uint64_t> nextInTeam(std::vector<PlayerState> const& agents,
                                                      std::uint8_t team, bool teamless,
                                                      std::optional<std::uint64_t> current,
                                                      int direction);

/// \brief The spectatable agent whose capsule centre (feet position plus half its suit's height)
///   lies within `radius_mm` of the line of `ray` and in front of its origin (positive distance
///   along the ray), nearest to the origin along the ray; nullopt when none.
/// \pre `ray.direction` is unit length.
[[nodiscard]] std::optional<std::uint64_t> pickAgentAlongRay(Ray3d const& ray,
                                                             std::vector<PlayerState> const& agents,
                                                             double radius_mm);

/// \brief The fixed top view of a map centred on the world origin: pitch
///   = −k_camera_pitch_limit_rad, yaw = +π/2 (world +y up the screen), height z = H +
///   `max_terrain_mm` with H = max((width/2) / tan(hfov/2), (depth/2) / tan(vfov/2)) ×
///   k_top_view_margin and tan(hfov/2) = tan(vfov/2) × `aspect`.
/// \detail The camera sits at x = 0 and y = −H × tan(π/2 − k_camera_pitch_limit_rad) (a few metres
///   south of the centre), so its view axis, tilted 1° off vertical, meets the map centre at
///   height `max_terrain_mm` and the margin is spent evenly on both sides.
/// \pre map extents, fovs and aspect positive; vertical_fov_rad < π.
[[nodiscard]] CameraPose topViewPose(double map_width_mm, double map_depth_mm,
                                     double max_terrain_mm, double vertical_fov_rad, double aspect);

}  // namespace unbound::ui
