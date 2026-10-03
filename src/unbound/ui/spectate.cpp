#include "src/unbound/ui/spectate.hpp"

#include "src/unbound/core/units.hpp"
#include "src/unbound/world/game_mode.hpp"

namespace unbound::ui {

bool spectatable(unbound::PlayerState const& agent) {
    return agent.vitals.armor > 0 && agent.team_id != unbound::k_spectator_team;
}

std::optional<std::uint64_t> nextSpectateTarget(std::vector<unbound::PlayerState> const& agents,
                                                std::optional<std::uint64_t> current) {
    std::optional<std::uint64_t> lowest;
    std::optional<std::uint64_t> next_above;
    for (unbound::PlayerState const& agent : agents) {
        if (!spectatable(agent)) continue;
        std::uint64_t const id = agent.agent_id;
        if (!lowest || id < *lowest) lowest = id;
        if (current && id > *current && (!next_above || id < *next_above)) next_above = id;
    }
    return next_above ? next_above : lowest;
}

unbound::PlayerState const* followedAgent(std::vector<unbound::PlayerState> const& agents,
                                          SpectateState const& spectate) {
    if (!spectate.following || !spectate.target_id) return nullptr;
    for (unbound::PlayerState const& agent : agents) {
        if (agent.agent_id == *spectate.target_id && spectatable(agent)) return &agent;
    }
    return nullptr;
}

unbound::ListenerPose listenerPose(std::vector<unbound::PlayerState> const& agents,
                                   SpectateState const& spectate, bool spectating, double view_yaw,
                                   unbound::ListenerPose const& fly_pose,
                                   unbound::ListenerPose const& ego_pose) {
    if (!spectating) return ego_pose;
    if (unbound::PlayerState const* const followed = followedAgent(agents, spectate);
        followed != nullptr) {
        return unbound::ListenerPose{
            .position =
                unbound::SoundVec3{
                    static_cast<double>(unbound::toMillimeters(followed->body.position.x)),
                    static_cast<double>(unbound::toMillimeters(followed->body.position.y)),
                    static_cast<double>(unbound::toMillimeters(followed->body.position.z))},
            .velocity =
                unbound::SoundVec3{static_cast<double>(followed->body.velocity.x.numerical_value_in(
                                       unbound::mm / unbound::s)),
                                   static_cast<double>(followed->body.velocity.y.numerical_value_in(
                                       unbound::mm / unbound::s)),
                                   static_cast<double>(followed->body.velocity.z.numerical_value_in(
                                       unbound::mm / unbound::s))},
            .facing_yaw = view_yaw,
            .agent_id = followed->agent_id};
    }
    return fly_pose;
}

}  // namespace unbound::ui
