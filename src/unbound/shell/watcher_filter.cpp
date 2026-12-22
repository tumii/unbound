/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/watcher_filter.hpp"

#include <optional>
#include <span>
#include <vector>

#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"

namespace unbound::shell {

bool agentShownToWatcher(TeamKnowledge const& agents, PlayerState const& agent) {
    std::optional<AgentInfo> const info = infoFor(agents, agent);
    return !info.has_value() || info->quarters >= 1;
}

WatcherWithheld withheldFromWatcher(TeamKnowledge const& agents, RoundKnowledge const& rounds,
                                    std::span<PlayerState const> bots,
                                    std::span<DeployableState const> deployables) {
    WatcherWithheld withheld;
    for (PlayerState const& agent : bots) {
        if (!agentShownToWatcher(agents, agent)) withheld.agents.push_back(agent);
    }
    for (DeployableState const& deployable : deployables) {
        if (!deployableShown(rounds, deployable)) {
            withheld.deployables.push_back(deployable.spawn.id);
        }
    }
    return withheld;
}

void filterSceneForWatcher(TeamKnowledge const& agents, RoundKnowledge const& rounds,
                           std::vector<PlayerState>* bots,
                           std::vector<ProjectileState>* projectiles,
                           std::vector<EndedRound>* ended_rounds,
                           std::vector<DeployableState>* deployables,
                           std::vector<Explosion>* explosions) {
    std::erase_if(*bots,
                  [&](PlayerState const& agent) { return !agentShownToWatcher(agents, agent); });
    std::erase_if(*projectiles,
                  [&](ProjectileState const& round) { return !roundShown(rounds, round); });
    std::erase_if(*ended_rounds,
                  [&](EndedRound const& round) { return !endedRoundShown(rounds, round); });
    std::erase_if(*deployables, [&](DeployableState const& deployable) {
        return !deployableShown(rounds, deployable);
    });
    std::erase_if(*explosions, [&](Explosion const& explosion) {
        return !explosionShown(rounds, explosion.projectile_id);
    });
}

}  // namespace unbound::shell
