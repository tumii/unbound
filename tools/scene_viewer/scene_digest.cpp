/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_digest.hpp"

#include <cmath>
#include <cstdio>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"

namespace unbound::tools {

namespace {

/// \brief The digest token of a death cause.
char const* causeToken(DamageSource cause) {
    switch (cause) {
        case DamageSource::k_projectile:
            return "projectile";
        case DamageSource::k_explosion:
            return "explosion";
        case DamageSource::k_melee:
            return "melee";
        case DamageSource::k_environment:
            return "environment";
        case DamageSource::k_collision:
            return "collision";
    }
    return "environment";
}

/// \brief The digest token of a flag event kind.
char const* flagKindToken(FlagEventKind kind) {
    switch (kind) {
        case FlagEventKind::k_grabbed:
            return "grabbed";
        case FlagEventKind::k_dropped:
            return "dropped";
        case FlagEventKind::k_thrown:
            return "thrown";
        case FlagEventKind::k_returned:
            return "returned";
        case FlagEventKind::k_captured:
            return "captured";
    }
    return "grabbed";
}

/// \brief The agent of `world` with `agent_id`, or nullptr when it is absent.
PlayerState const* findAgent(WorldState const& world, std::uint64_t agent_id) {
    for (PlayerState const& agent : world.agents) {
        if (agent.spawn.agent_id == agent_id) return &agent;
    }
    return nullptr;
}

/// \brief `name` between double quotes.
std::string quoted(std::string const& name) { return "\"" + name + "\""; }

}  // namespace

std::string sceneAgentName(SceneScript const& script, std::uint64_t agent_id) {
    if (agent_id >= script.agents.size()) return "agent" + std::to_string(agent_id);
    SceneAgentSpec const& spec = script.agents[agent_id];
    if (spec.name.has_value()) return *spec.name;
    return std::string(botDisplayName(spec.suit));
}

void accumulateDigest(SceneDigest* digest, SceneScript const& script, std::int64_t tick,
                      WorldState const& before, WorldState const& /*after*/,
                      WorldStepEvents const& events) {
    std::string const t_ms = std::to_string(tick * 10);
    for (DeathEvent const& death : events.deaths) {
        double distance_m = 0.0;
        PlayerState const* killer = findAgent(before, death.killer);
        PlayerState const* victim = findAgent(before, death.victim);
        if (death.killer != death.victim && killer != nullptr && victim != nullptr) {
            double const dx = static_cast<double>(toMillimeters(killer->live.body.position.x) -
                                                  toMillimeters(victim->live.body.position.x));
            double const dy = static_cast<double>(toMillimeters(killer->live.body.position.y) -
                                                  toMillimeters(victim->live.body.position.y));
            double const dz = static_cast<double>(toMillimeters(killer->live.body.position.z) -
                                                  toMillimeters(victim->live.body.position.z));
            distance_m = std::sqrt(dx * dx + dy * dy + dz * dz) / 1000.0;
        }
        char distance[32];
        std::snprintf(distance, sizeof distance, "%.1f", distance_m);
        digest->lines.push_back("kill t_ms=" + t_ms +
                                " killer=" + quoted(sceneAgentName(script, death.killer)) +
                                " victim=" + quoted(sceneAgentName(script, death.victim)) +
                                " weapon=" + std::string(weapon::name(death.weapon)) +
                                " cause=" + causeToken(death.cause) + " distance_m=" + distance +
                                " midair=" + (death.midair ? "1" : "0"));
    }
    for (FlagEvent const& flag : events.flags) {
        std::string line = "flag t_ms=" + t_ms + " kind=" + flagKindToken(flag.kind) +
                           " agent=" + quoted(sceneAgentName(script, flag.agent)) +
                           " flag_team=" + std::to_string(flag.flag_team) +
                           " agent_team=" + std::to_string(flag.agent_team);
        if (flag.zone_index != k_flag_no_zone) line += " zone=" + std::to_string(flag.zone_index);
        digest->lines.push_back(line);
    }
    for (DamageEvent const& damage : events.damage) {
        if (damage.amount <= 0) continue;
        SceneHitTotals& totals = digest->hits[{damage.source_owner, damage.target_agent}];
        totals.count += 1;
        totals.damage += damage.amount;
    }
}

std::string formatDigest(SceneDigest const& digest, SceneScript const& script,
                         WorldState const& final_world) {
    std::string out;
    for (std::string const& line : digest.lines) out += line + "\n";
    for (auto const& [pair, totals] : digest.hits) {
        out += "hits source=" + quoted(sceneAgentName(script, pair.first)) +
               " target=" + quoted(sceneAgentName(script, pair.second)) +
               " count=" + std::to_string(totals.count) +
               " damage=" + std::to_string(totals.damage) + "\n";
    }
    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        PlayerState const* agent = findAgent(final_world, i);
        out += "final agent=" + quoted(sceneAgentName(script, i)) +
               " alive=" + (agent != nullptr ? "1" : "0") +
               " armor=" + std::to_string(agent != nullptr ? agent->live.vitals.armor : 0) + "\n";
    }
    return out;
}

}  // namespace unbound::tools
