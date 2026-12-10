/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectator_camera.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "src/unbound/render/camera_arm.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"

namespace unbound::ui {

namespace {

constexpr double k_mm_per_m = 1000.0;

/// \brief `angle` wrapped into (-pi, pi].
[[nodiscard]] double wrapAngle(double angle) {
    double const two_pi = 2.0 * std::numbers::pi;
    double wrapped = std::remainder(angle, two_pi);
    if (wrapped <= -std::numbers::pi) wrapped += two_pi;
    return wrapped;
}

/// \brief `current` moved toward `target` by at most `max_step` (>= 0).
[[nodiscard]] double approach(double current, double target, double max_step) {
    return current + std::clamp(target - current, -max_step, max_step);
}

/// \brief The length of `v`.
[[nodiscard]] double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

/// \brief The spectatable agent with `id` in `agents`, or nullptr.
[[nodiscard]] PlayerState const* findSpectatable(std::vector<PlayerState> const& agents,
                                                 std::optional<std::uint64_t> id) {
    if (!id.has_value()) return nullptr;
    for (PlayerState const& agent : agents) {
        if (agent.spawn.agent_id == *id && spectatable(agent)) return &agent;
    }
    return nullptr;
}

/// \brief The agent's own look: yaw and pitch from its quantized look state.
[[nodiscard]] FollowLook agentLook(PlayerState const& agent) {
    return FollowLook{yawFromQuantum(agent.live.look.view_yaw),
                      pitchFromQuantum(agent.live.look.view_pitch)};
}

/// \brief The agent's look with the pitch clamped to the orbit bound.
[[nodiscard]] FollowLook orbitLook(PlayerState const& agent) {
    FollowLook look = agentLook(agent);
    look.pitch_rad = std::clamp(look.pitch_rad, -k_orbit_pitch_limit_rad, k_orbit_pitch_limit_rad);
    return look;
}

}  // namespace

CameraPose FreeFly::step(CameraPose pose, FlyInput const& input, CameraTuning const& tuning,
                         double dt_s) {
    pose.yaw_rad += input.look_yaw_rad;
    pose.pitch_rad = std::clamp(pose.pitch_rad + input.look_pitch_rad, -k_camera_pitch_limit_rad,
                                k_camera_pitch_limit_rad);

    if (!m_seen_tuning_mps.has_value() || *m_seen_tuning_mps != tuning.fly_speed_mps) {
        m_seen_tuning_mps = tuning.fly_speed_mps;
        m_base_mps = std::clamp(tuning.fly_speed_mps, k_fly_base_min_mps, k_fly_base_max_mps);
    }
    m_base_mps = std::clamp(m_base_mps * std::pow(k_fly_wheel_factor, input.wheel_notches),
                            k_fly_base_min_mps, k_fly_base_max_mps);

    double const speed = m_base_mps * (input.boost ? tuning.fly_boost : 1.0);
    Vec3d const target_mps{static_cast<double>(input.forward) * speed,
                           static_cast<double>(input.right) * speed,
                           static_cast<double>(input.up) * speed};
    auto const ramp_axis = [&](double current, double target, double previous_target,
                               double* latched) {
        if (!m_target_mps.has_value() || target != previous_target) *latched = std::abs(current);
        double const max_step = std::max(speed, *latched) / k_fly_ramp_s * dt_s;
        return approach(current, target, max_step);
    };
    Vec3d const previous_target = m_target_mps.value_or(Vec3d{});
    m_velocity_mps.x =
        ramp_axis(m_velocity_mps.x, target_mps.x, previous_target.x, &m_latched_mps.x);
    m_velocity_mps.y =
        ramp_axis(m_velocity_mps.y, target_mps.y, previous_target.y, &m_latched_mps.y);
    m_velocity_mps.z =
        ramp_axis(m_velocity_mps.z, target_mps.z, previous_target.z, &m_latched_mps.z);
    m_target_mps = target_mps;

    double const cos_yaw = std::cos(pose.yaw_rad);
    double const sin_yaw = std::sin(pose.yaw_rad);
    Vec3d const forward{cos_yaw, sin_yaw, 0.0};
    Vec3d const right{sin_yaw, -cos_yaw, 0.0};
    Vec3d const up{0.0, 0.0, 1.0};
    Vec3d const world_velocity_mps =
        forward * m_velocity_mps.x + right * m_velocity_mps.y + up * m_velocity_mps.z;
    pose.position_mm = pose.position_mm + world_velocity_mps * (k_mm_per_m * dt_s);
    return pose;
}

void FreeFly::stop() {
    m_velocity_mps = Vec3d{};
    m_target_mps.reset();
    m_latched_mps = Vec3d{};
}

double FreeFly::baseSpeedMps() const { return m_base_mps; }

Vec3d FreeFly::velocityMps() const { return m_velocity_mps; }

FlyTo::Step FlyTo::step(CameraPose const& current, CameraPose const& target,
                        CameraTuning const& tuning, double dt_s) {
    Vec3d const offset = target.position_mm - current.position_mm;
    double const distance_mm = length(offset);
    double const accel = tuning.flyto_accel_mps2;
    double closing_mps = 0.0;
    if (m_last_target_mm.has_value() && dt_s > 0.0) {
        double target_mps = 0.0;
        if (distance_mm > 0.0) {
            Vec3d const line = offset * (1.0 / distance_mm);
            target_mps = dot(target.position_mm - *m_last_target_mm, line) / (k_mm_per_m * dt_s);
        }
        closing_mps = std::max(target_mps, m_closing_mps - accel * dt_s);
    }
    m_closing_mps = closing_mps;
    m_last_target_mm = target.position_mm;
    double const brake_cap_mps =
        std::max(0.0, closing_mps) + std::sqrt(2.0 * accel * distance_mm / k_mm_per_m);
    m_speed_mps = std::min({m_speed_mps + accel * dt_s, tuning.flyto_max_speed_mps, brake_cap_mps});
    double const move_mm = std::min(m_speed_mps * k_mm_per_m * dt_s, distance_mm);

    Step result;
    result.pose.position_mm = distance_mm > 0.0
                                  ? current.position_mm + offset * (move_mm / distance_mm)
                                  : current.position_mm;
    double const max_turn = tuning.flyto_turn_dps * std::numbers::pi / 180.0 * dt_s;
    double const yaw_turn =
        std::clamp(wrapAngle(target.yaw_rad - current.yaw_rad), -max_turn, max_turn);
    double const pitch_turn = std::clamp(target.pitch_rad - current.pitch_rad, -max_turn, max_turn);
    result.pose.yaw_rad = current.yaw_rad + yaw_turn;
    result.pose.pitch_rad = current.pitch_rad + pitch_turn;

    double const remaining_mm = length(target.position_mm - result.pose.position_mm);
    double const remaining_yaw = std::abs(wrapAngle(target.yaw_rad - result.pose.yaw_rad));
    double const remaining_pitch = std::abs(target.pitch_rad - result.pose.pitch_rad);
    result.arrived = remaining_mm <= k_flyto_arrive_mm && remaining_yaw <= k_flyto_arrive_rad &&
                     remaining_pitch <= k_flyto_arrive_rad;
    return result;
}

void FlyTo::reset() {
    m_speed_mps = 0.0;
    m_closing_mps = 0.0;
    m_last_target_mm.reset();
}

Vec3d clippedTrackEye(GameMap const& map, Vec3d const& eye, Vec3d const& target) {
    render3d::Vec3 const base{target.x, target.y, target.z};
    if (!render3d::cameraPointClear(map, base, k_free_fly_clearance_mm)) {
        return eye;
    }
    render3d::Vec3 const clipped =
        render3d::resolveCameraBoom(map, base, base, render3d::Vec3{eye.x, eye.y, eye.z},
                                    k_free_fly_clearance_mm, k_track_eye_step_mm);
    return Vec3d{clipped.x, clipped.y, clipped.z};
}

double FlyTo::speedMps() const { return m_speed_mps; }

SpectatorCamera::SpectatorCamera(CameraPose start) : m_pose(start) {}

void SpectatorCamera::followInstant(std::uint64_t agent_id, FollowView view) {
    m_mode = SpectatorMode::k_follow;
    m_target = agent_id;
    m_view = view;
    m_flight_to_agent = false;
    m_awaiting = false;
    m_orbit.reset();
}

void SpectatorCamera::flyToAgent(std::uint64_t agent_id, FollowView view) {
    m_target = agent_id;
    m_view = view;
    m_awaiting = false;
    startFlight(true);
}

void SpectatorCamera::topView() {
    m_mode = SpectatorMode::k_top;
    m_target.reset();
    m_flight_to_agent = false;
    m_awaiting = false;
}

void SpectatorCamera::flyToTop() {
    m_target.reset();
    m_awaiting = false;
    startFlight(false);
}

void SpectatorCamera::freeFly() {
    m_mode = SpectatorMode::k_free_fly;
    m_target.reset();
    m_flight_to_agent = false;
    m_awaiting = false;
    m_free_fly.stop();
}

void SpectatorCamera::setFollowView(FollowView view) {
    if (m_mode == SpectatorMode::k_follow ||
        (m_mode == SpectatorMode::k_flying_to && m_flight_to_agent) || m_awaiting) {
        m_view = view;
        m_orbit.reset();
    }
}

void SpectatorCamera::cycleNext(std::vector<PlayerState> const& agents) {
    std::optional<std::uint64_t> const next = nextSpectateTarget(agents, m_target);
    if (!next.has_value()) return;
    bool const on_agent = m_mode == SpectatorMode::k_follow ||
                          (m_mode == SpectatorMode::k_flying_to && m_flight_to_agent) || m_awaiting;
    followInstant(*next, on_agent ? m_view : FollowView::k_first);
}

// ISSUE 26-12-06-11 a slowed capture's first-person view turns once per tick
FollowLook SpectatorCamera::followLook(PlayerState const& agent) const {
    switch (m_view) {
        case FollowView::k_first:
            return agentLook(agent);
        case FollowView::k_third:
            return orbitLook(agent);
        case FollowView::k_freelook:
            return m_orbit.value_or(orbitLook(agent));
    }
    return agentLook(agent);
}

void SpectatorCamera::startFlight(bool to_agent) {
    m_mode = SpectatorMode::k_flying_to;
    m_flight_to_agent = to_agent;
    m_fly_to.reset();
    if (to_agent) m_orbit.reset();
}

Vec3d clippedFlyMove(GameMap const& map, Vec3d const& from, Vec3d const& to, double clearance_mm) {
    // Every tested point lies between `from` and `to` on each axis; the 1 mm slack covers the
    // rounding of the accumulated steps.
    render3d::Vec3 const lo{std::min(from.x, to.x) - 1.0, std::min(from.y, to.y) - 1.0,
                            std::min(from.z, to.z) - 1.0};
    render3d::Vec3 const hi{std::max(from.x, to.x) + 1.0, std::max(from.y, to.y) + 1.0,
                            std::max(from.z, to.z) + 1.0};
    std::vector<render3d::CameraObstacle> const obstacles =
        render3d::cameraObstacles(map, lo, hi, clearance_mm);
    auto const clear = [&](Vec3d const& p) {
        return render3d::cameraPointClear(map, obstacles, render3d::Vec3{p.x, p.y, p.z},
                                          clearance_mm);
    };
    if (!clear(from)) return to;
    Vec3d const delta = to - from;
    double const length = std::sqrt(dot(delta, delta));
    double const count = std::max(1.0, std::ceil(length / clearance_mm));
    int const steps = static_cast<int>(count);
    Vec3d const d = delta * (1.0 / count);
    Vec3d c = from;
    bool whole = true;
    for (int i = 0; i < steps; ++i) {
        Vec3d const full = c + d;
        if (clear(full)) {
            c = full;
            continue;
        }
        whole = false;
        Vec3d const part_z{c.x, c.y, c.z + d.z};
        if (clear(part_z)) c = part_z;
        Vec3d const part_x{c.x + d.x, c.y, c.z};
        if (clear(part_x)) c = part_x;
        Vec3d const part_y{c.x, c.y + d.y, c.z};
        if (clear(part_y)) c = part_y;
    }
    return whole ? to : c;
}

SpectatorFrame SpectatorCamera::step(std::vector<PlayerState> const& agents,
                                     std::optional<CameraPose> const& agent_destination,
                                     CameraPose const& top_pose, FlyInput const& input,
                                     CameraTuning const& tuning, double dt_s, GameMap const* map) {
    PlayerState const* const target_agent = findSpectatable(agents, m_target);
    bool const on_agent = m_mode == SpectatorMode::k_follow ||
                          (m_mode == SpectatorMode::k_flying_to && m_flight_to_agent);
    if (on_agent && target_agent == nullptr) {
        m_awaiting = true;
        startFlight(false);
    } else if (m_awaiting && !on_agent && target_agent != nullptr) {
        startFlight(true);
    }

    SpectatorFrame frame;
    frame.view = m_view;
    switch (m_mode) {
        case SpectatorMode::k_free_fly: {
            CameraPose next = m_free_fly.step(m_pose, input, tuning, dt_s);
            if (map != nullptr) {
                next.position_mm = clippedFlyMove(*map, m_pose.position_mm, next.position_mm,
                                                  k_free_fly_clearance_mm);
            }
            m_pose = next;
        } break;
        case SpectatorMode::k_top:
            m_pose = top_pose;
            break;
        case SpectatorMode::k_flying_to: {
            std::optional<CameraPose> const destination =
                m_flight_to_agent ? agent_destination : std::optional<CameraPose>(top_pose);
            if (!destination.has_value()) break;
            FlyTo::Step const glide = m_fly_to.step(m_pose, *destination, tuning, dt_s);
            m_pose = glide.pose;
            if (!glide.arrived) break;
            if (m_flight_to_agent) {
                m_mode = SpectatorMode::k_follow;
                m_awaiting = false;
                m_pose = *destination;
            } else {
                m_mode = SpectatorMode::k_top;
                m_pose = top_pose;
            }
            break;
        }
        case SpectatorMode::k_follow:
            if (agent_destination.has_value()) m_pose = *agent_destination;
            if (m_view == FollowView::k_freelook && target_agent != nullptr) {
                FollowLook orbit = m_orbit.value_or(orbitLook(*target_agent));
                orbit.yaw_rad += input.look_yaw_rad;
                orbit.pitch_rad = std::clamp(orbit.pitch_rad + input.look_pitch_rad,
                                             -k_orbit_pitch_limit_rad, k_orbit_pitch_limit_rad);
                m_orbit = orbit;
            }
            break;
    }

    if (m_mode == SpectatorMode::k_follow && target_agent != nullptr) {
        FollowLook const look = followLook(*target_agent);
        frame.follow_id = m_target;
        frame.look_yaw_rad = look.yaw_rad;
        frame.look_pitch_rad = look.pitch_rad;
    } else {
        frame.camera_override = m_pose;
        frame.look_yaw_rad = m_pose.yaw_rad;
        frame.look_pitch_rad = m_pose.pitch_rad;
    }
    return frame;
}

bool SpectatorCamera::awaiting() const { return m_awaiting; }

SpectatorMode SpectatorCamera::mode() const { return m_mode; }

std::optional<std::uint64_t> SpectatorCamera::target() const { return m_target; }

FollowView SpectatorCamera::followView() const { return m_view; }

bool SpectatorCamera::flyingToAgent() const {
    return m_mode == SpectatorMode::k_flying_to && m_flight_to_agent;
}

CameraPose SpectatorCamera::pose() const { return m_pose; }

std::optional<std::uint64_t> nextInTeam(std::vector<PlayerState> const& agents, std::uint8_t team,
                                        bool teamless, std::optional<std::uint64_t> current,
                                        int direction) {
    std::vector<std::uint64_t> ids;
    bool current_on_team = false;
    for (PlayerState const& agent : agents) {
        bool const on_team = teamless || agent.spawn.team_id == team;
        if (on_team && agent.spawn.agent_id == current) current_on_team = true;
        if (!spectatable(agent) || !on_team) continue;
        ids.push_back(agent.spawn.agent_id);
    }
    if (ids.empty()) return std::nullopt;
    std::ranges::sort(ids);
    auto const found = current.has_value() ? std::ranges::find(ids, *current) : ids.end();
    if (found == ids.end() && current_on_team) {
        if (direction > 0) {
            auto const after = std::ranges::upper_bound(ids, *current);
            return after == ids.end() ? ids.front() : *after;
        }
        auto const before = std::ranges::lower_bound(ids, *current);
        return before == ids.begin() ? ids.back() : *std::prev(before);
    }
    if (found == ids.end()) return direction > 0 ? ids.front() : ids.back();
    if (direction > 0) return std::next(found) == ids.end() ? ids.front() : *std::next(found);
    return found == ids.begin() ? ids.back() : *std::prev(found);
}

std::optional<std::uint64_t> pickAgentAlongRay(Ray3d const& ray,
                                               std::vector<PlayerState> const& agents,
                                               double radius_mm) {
    std::optional<std::uint64_t> best;
    double best_along = 0.0;
    for (PlayerState const& agent : agents) {
        if (!spectatable(agent)) continue;
        double const half_height_mm =
            toMillimetersF64(suit::describe(agent.spawn.suit_type).height) / 2.0;
        Vec3d const centre{
            static_cast<double>(toMillimeters(agent.live.body.position.x)),
            static_cast<double>(toMillimeters(agent.live.body.position.y)),
            static_cast<double>(toMillimeters(agent.live.body.position.z)) + half_height_mm};
        Vec3d const to_centre = centre - ray.origin_mm;
        double const along = dot(to_centre, ray.direction);
        if (along <= 0.0) continue;
        double const off_ray = length(to_centre - ray.direction * along);
        if (off_ray > radius_mm) continue;
        if (!best.has_value() || along < best_along) {
            best = agent.spawn.agent_id;
            best_along = along;
        }
    }
    return best;
}

CameraPose topViewPose(double map_width_mm, double map_depth_mm, double max_terrain_mm,
                       double vertical_fov_rad, double aspect) {
    double const tan_half_v = std::tan(vertical_fov_rad / 2.0);
    double const tan_half_h = tan_half_v * aspect;
    double const height_mm =
        std::max(map_width_mm / 2.0 / tan_half_h, map_depth_mm / 2.0 / tan_half_v) *
        k_top_view_margin;
    double const tilt = (std::numbers::pi / 2) - k_camera_pitch_limit_rad;
    CameraPose pose;
    pose.position_mm = Vec3d{0.0, -height_mm * std::tan(tilt), height_mm + max_terrain_mm};
    pose.yaw_rad = std::numbers::pi / 2;
    pose.pitch_rad = -k_camera_pitch_limit_rad;
    return pose;
}

}  // namespace unbound::ui
