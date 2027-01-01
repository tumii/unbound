/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/ui/spectator_rows.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <string_view>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/flag.hpp"
#include "unbound/state/agent_identity.hpp"

namespace unbound::ui {

namespace {

/// \brief `value / max_value` clamped to [0, 1]; 0 when `max_value <= 0`.
float clampedFraction(std::int32_t value, std::int32_t max_value) {
    if (max_value <= 0) return 0.0f;
    return std::clamp(static_cast<float>(value) / static_cast<float>(max_value), 0.0f, 1.0f);
}

/// \brief The magnitude of the agent's 3D body velocity in mm/s.
double speedMagnitudeMmS(PlayerState const& agent) {
    double const vx = static_cast<double>(agent.live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(agent.live.body.velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(agent.live.body.velocity.z.numerical_value_in(mm / s));
    return std::sqrt(vx * vx + vy * vy + vz * vz);
}

/// \brief The agent with `id` in `agents`, or null.
PlayerState const* findAgent(std::vector<PlayerState> const& agents, std::uint64_t id) {
    auto const it = std::ranges::find(
        agents, id, [](PlayerState const& agent) { return agent.spawn.agent_id; });
    return it == agents.end() ? nullptr : &*it;
}

/// \brief The stats row with `id` in `stats`, or null.
PlayerScore const* findStats(std::vector<PlayerScore> const& stats, std::uint64_t id) {
    auto const it = std::ranges::find(stats, id, &PlayerScore::agent_id);
    return it == stats.end() ? nullptr : &*it;
}

/// \brief The resolved row for `id` (see buildSpectatorRows); `agent`/`score` may each be null
///   but not both.
SpectatorRow makeRow(std::uint64_t id, PlayerState const* agent, PlayerScore const* score,
                     std::vector<AgentIdentity> const& roster, std::vector<FlagState> const& flags,
                     std::optional<std::uint64_t> followed,
                     std::vector<SpectatorRow> const& previous) {
    SpectatorRow row;
    row.agent_id = id;
    row.team = score != nullptr ? score->team_id : agent->spawn.team_id;
    if (agent != nullptr) {
        row.suit = agent->spawn.suit_type;
        suit::SuitDescription const& suit_desc = suit::describe(row.suit);
        row.health = clampedFraction(agent->live.vitals.armor, suit_desc.armor);
        row.shield = clampedFraction(agent->live.vitals.shield, k_shield_max_hitpoints);
        row.energy = clampedFraction(agent->live.vitals.energy, suit_desc.energy);
        row.weapon = currentWeapon(*agent);
        row.speed_mm_s = speedMagnitudeMmS(*agent);
        auto const carried = std::ranges::find_if(flags, [id](FlagState const& flag) {
            return flag.live.phase == FlagPhase::k_carried && flag.live.holder == id;
        });
        if (carried != flags.end()) {
            row.status = SpectatorStatus::k_flag;
            row.flag_team = flagTeam(*carried);
        }
    } else {
        auto const known = std::ranges::find(previous, id, &SpectatorRow::agent_id);
        if (known != previous.end()) row.suit = known->suit;
        row.status = SpectatorStatus::k_dead;
    }
    auto const tag = std::ranges::find(roster, id, &AgentIdentity::agent_id);
    if (tag != roster.end()) {
        row.name = tag->name;
    } else if (score != nullptr && !score->name.empty()) {
        row.name = score->name;
    } else {
        row.name = std::string(botDisplayName(row.suit));
    }
    row.weapon_badge = weaponBadge(row.weapon);
    row.followed = followed.has_value() && *followed == id;
    return row;
}

}  // namespace

std::vector<SpectatorRow> buildSpectatorRows(std::vector<PlayerState> const& agents,
                                             std::vector<AgentIdentity> const& roster,
                                             std::vector<PlayerScore> const& stats,
                                             std::vector<FlagState> const& flags,
                                             std::optional<std::uint64_t> followed,
                                             std::vector<SpectatorRow> const& previous) {
    std::vector<SpectatorRow> rows;
    for (PlayerScore const& score : stats) {
        if (!score.present) continue;
        if (std::ranges::any_of(
                rows, [&](SpectatorRow const& r) { return r.agent_id == score.agent_id; })) {
            continue;
        }
        rows.push_back(makeRow(score.agent_id, findAgent(agents, score.agent_id), &score, roster,
                               flags, followed, previous));
    }
    for (PlayerState const& agent : agents) {
        if (findStats(stats, agent.spawn.agent_id) != nullptr) continue;
        if (std::ranges::any_of(
                rows, [&](SpectatorRow const& r) { return r.agent_id == agent.spawn.agent_id; })) {
            continue;
        }
        rows.push_back(
            makeRow(agent.spawn.agent_id, &agent, nullptr, roster, flags, followed, previous));
    }
    std::erase_if(rows, [](SpectatorRow const& r) { return r.team == k_spectator_team; });
    std::ranges::sort(rows, [](SpectatorRow const& a, SpectatorRow const& b) {
        if (a.team != b.team) return a.team < b.team;
        return a.agent_id < b.agent_id;
    });
    return rows;
}

std::string weaponBadge(weapon::WeaponType w) {
    if (w == weapon::WeaponType::k_none) return "";
    weapon::WeaponDescription const& desc = weapon::describe(w);
    std::string_view const family = desc.family;
    std::string badge(family.substr(0, std::min<std::size_t>(3, family.size())));
    std::ranges::transform(badge, badge.begin(), [](char c) {
        return static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    });
    std::string_view const name = desc.name;
    bool const has_size_suffix = name.size() == family.size() + 2 && name.starts_with(family) &&
                                 name[family.size()] == '_' &&
                                 (name.back() == 's' || name.back() == 'm' || name.back() == 'l');
    if (has_size_suffix) {
        badge += ' ';
        badge += static_cast<char>(std::toupper(static_cast<unsigned char>(name.back())));
    }
    return badge;
}

}  // namespace unbound::ui
