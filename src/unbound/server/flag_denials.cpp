/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/flag_denials.hpp"

#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/flag_line.hpp"
#include "src/unbound/rules/enemy.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief One tied candidate: its agent and the time of its predicted touch.
struct Contender {
    PlayerState const* agent = nullptr;
    NanosecondI64 margin = 0 * ns;
};

/// \brief `base + rate * t`, rounded to the nearest whole mm.
ExactLength advanced(ExactLength base, ExactSpeed rate, NanosecondI64 t) {
    double const base_mm = static_cast<double>(toMillimeters(base));
    double const rate_mm_per_s = static_cast<double>(rate.numerical_value_in(mm / s));
    double const seconds = static_cast<double>(t.numerical_value_in(ns)) * 1e-9;
    return exactLengthFromMm(std::llround(base_mm + rate_mm_per_s * seconds));
}

/// \brief `position + velocity * t` per axis, each rounded to the nearest whole mm.
Vec3Point<ExactLength> advancedPoint(Vec3Point<ExactLength> const& position,
                                     Vec3<ExactSpeed> const& velocity, NanosecondI64 t) {
    return {advanced(position.x, velocity.x, t), advanced(position.y, velocity.y, t),
            advanced(position.z, velocity.z, t)};
}

/// \brief Whether `agent` touches `flag` at time `t` (findFlagDenials rule 4, `dt` = after.tick
///   - before.tick).
bool touchesAt(GameMap const& map, PlayerState const& agent, FlagState const& flag,
               NanosecondI64 dt, NanosecondI64 t) {
    Vec3Point<ExactLength> const feet =
        advancedPoint(agent.live.body.position, agent.live.body.velocity, t);
    Vec3Point<ExactLength> const base =
        flag.live.phase == FlagPhase::k_flying
            ? advancedPoint(flag.live.position, flag.live.velocity, dt + t)
            : flag.live.position;
    double const dx = static_cast<double>(toMillimeters(feet.x) - toMillimeters(base.x));
    double const dy = static_cast<double>(toMillimeters(feet.y) - toMillimeters(base.y));
    double const dz = static_cast<double>(toMillimeters(feet.z) - toMillimeters(base.z));
    if (std::hypot(dx, dy) > k_flag_denial_radius_mm.numerical_value_in(mm)) return false;
    if (std::abs(dz) > k_flag_grab_half_height_mm.numerical_value_in(mm)) return false;
    PlayerState moved = agent;
    moved.live.body.position = feet;
    return flagLineClear(map, moved, base);
}

/// \brief The flag index of `event` (findFlagDenials rule 2), empty when there is none; never a
/// zone
///   flag.
std::optional<std::size_t> flagIndexOf(FlagEvent const& event, WorldState const& before,
                                       WorldState const& after) {
    std::optional<std::size_t> first;
    std::optional<std::size_t> matching;
    for (std::size_t i = 0; i < after.flags.size(); ++i) {
        FlagState const& flag = after.flags[i];
        if (isZoneFlag(flag) || flag.spawn.team_id != event.flag_team) continue;
        if (!first.has_value()) first = i;
        bool const matches =
            event.kind == FlagEventKind::k_grabbed
                ? flag.live.phase == FlagPhase::k_carried && flag.live.holder == event.agent
                : flag.live.phase == FlagPhase::k_home;
        if (matches) {
            matching = i;
            break;
        }
    }
    std::optional<std::size_t> const index = matching.has_value() ? matching : first;
    if (!index.has_value() || *index >= before.flags.size()) return std::nullopt;
    return index;
}

/// \brief Whether `agent` is a candidate against `actor` on `flag` (findFlagDenials rule 3).
bool isCandidate(PlayerState const& agent, std::uint64_t actor, FlagState const& flag,
                 MatchState const& match) {
    std::uint64_t const id = agent.spawn.agent_id;
    if (id == actor || !isEnemy(match, actor, id)) return false;
    if (agent.live.vitals.armor <= 0) return false;
    if (agent.live.vitals.spawn_hold_remaining_ns != 0 * ns) return false;
    if (isOvercharged(agent) || !armCanHandleFlag(agent.live.arm.item)) return false;
    return flag.live.phase == FlagPhase::k_flying || flagHandleable(flag, agent.spawn.team_id);
}

}  // namespace

std::vector<FlagDenial> findFlagDenials(GameMap const& map, WorldState const& before,
                                        WorldState const& after, WorldStepEvents const& events,
                                        MatchState const& match) {
    NanosecondI64 const dt = after.tick - before.tick;
    NanosecondI64 const tie_step = k_physics_tick_ns * ns;
    std::vector<FlagDenial> denials;
    for (FlagEvent const& event : events.flags) {
        if (event.zone_index != k_flag_no_zone) continue;
        FlagDenialKind kind = FlagDenialKind::k_denial;
        if (event.kind == FlagEventKind::k_returned && event.origin != FlagEventOrigin::k_timer) {
            kind = FlagDenialKind::k_clutch_return;
        } else if (event.kind != FlagEventKind::k_grabbed) {
            continue;
        }
        std::optional<std::size_t> const index = flagIndexOf(event, before, after);
        if (!index.has_value()) continue;
        FlagState const& flag = before.flags[*index];

        std::vector<Contender> tied;
        std::optional<NanosecondI64> smallest;
        for (PlayerState const& agent : after.agents) {
            if (!isCandidate(agent, event.agent, flag, match)) continue;
            for (NanosecondI64 t = 0 * ns; t < k_flag_denial_window; t += k_flag_denial_step) {
                if (smallest.has_value() && t > *smallest) break;
                if (!touchesAt(map, agent, flag, dt, t)) continue;
                if (!smallest.has_value() || t < *smallest) {
                    smallest = t;
                    tied.clear();
                }
                tied.push_back({&agent, t});
                break;
            }
        }
        if (tied.empty()) continue;

        NanosecondI64 const m = *smallest;
        if (tied.size() > 1 && m > 0 * ns) {
            for (Contender& contender : tied) {
                for (NanosecondI64 t = m - k_flag_denial_step + tie_step; t < m; t += tie_step) {
                    if (touchesAt(map, *contender.agent, flag, dt, t)) {
                        contender.margin = t;
                        break;
                    }
                }
            }
        }
        Contender const* best = nullptr;
        for (Contender const& contender : tied) {
            if (best == nullptr || contender.margin < best->margin ||
                (contender.margin == best->margin &&
                 contender.agent->spawn.agent_id < best->agent->spawn.agent_id)) {
                best = &contender;
            }
        }
        denials.push_back({kind, event.agent, best->agent->spawn.agent_id, *index,
                           flag.spawn.team_id, best->margin});
    }
    return denials;
}

}  // namespace unbound
