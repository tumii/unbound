#include "src/fpsz/app/spectate.hpp"

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/world/game_mode.hpp"

namespace fpsz::app {

bool spectatable(fpsz::PlayerState const& agent) {
    return agent.armor > 0 && agent.team_id != fpsz::k_spectator_team;
}

std::optional<std::uint64_t> nextSpectateTarget(std::vector<fpsz::PlayerState> const& agents,
                                                std::optional<std::uint64_t> current) {
    std::optional<std::uint64_t> lowest;
    std::optional<std::uint64_t> next_above;
    for (fpsz::PlayerState const& agent : agents) {
        if (!spectatable(agent)) continue;
        std::uint64_t const id = agent.agent_id;
        if (!lowest || id < *lowest) lowest = id;
        if (current && id > *current && (!next_above || id < *next_above)) next_above = id;
    }
    return next_above ? next_above : lowest;
}

fpsz::PlayerState const* followedAgent(std::vector<fpsz::PlayerState> const& agents,
                                       SpectateState const& spectate) {
    if (!spectate.following || !spectate.target_id) return nullptr;
    for (fpsz::PlayerState const& agent : agents) {
        if (agent.agent_id == *spectate.target_id && spectatable(agent)) return &agent;
    }
    return nullptr;
}

fpsz::ListenerPose listenerPose(std::vector<fpsz::PlayerState> const& agents,
                                SpectateState const& spectate, bool spectating, double view_yaw,
                                fpsz::ListenerPose const& fly_pose,
                                fpsz::ListenerPose const& ego_pose) {
    if (!spectating) return ego_pose;
    if (fpsz::PlayerState const* const followed = followedAgent(agents, spectate);
        followed != nullptr) {
        return fpsz::ListenerPose{
            fpsz::SoundVec3{static_cast<double>(fpsz::toMillimeters(followed->position.x)),
                            static_cast<double>(fpsz::toMillimeters(followed->position.y)),
                            static_cast<double>(fpsz::toMillimeters(followed->position.z))},
            view_yaw};
    }
    return fly_pose;
}

}  // namespace fpsz::app
