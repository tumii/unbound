#ifndef FPSZ_APP_SPECTATE_HPP
#define FPSZ_APP_SPECTATE_HPP

#include <cstdint>
#include <optional>
#include <vector>

#include "src/fpsz/audio/sound.hpp"  // ListenerPose -- the pose shape the sound thread reads
#include "src/fpsz/physics/state.hpp"

// The spectator camera's pure state + target selection: which agent a bodiless
// spectator watches, and which state the per-player HUD panels must read. A
// render/app concern only -- the sim never sees any of it.
namespace fpsz::app {

// Free-fly (no target) unless `following`; a follower watches `target_id` in
// third person, or first person when `first_person` is set.
struct SpectateState {
    bool following = false;
    bool first_person = false;
    std::optional<std::uint64_t> target_id;
};

// Whether `agent` can be followed: it has to be alive and not itself a
// spectator (a spectator has no body, so it never reaches a snapshot list at
// all -- the team check is belt and braces).
[[nodiscard]] bool spectatable(fpsz::PlayerState const& agent);

// The next followable agent after `current` in agent-id order, wrapping back to
// the lowest id past the end. nullopt when nobody qualifies. An unset or
// vanished `current` starts at the lowest id, so this doubles as "pick a
// target". Independent of `agents`' order.
[[nodiscard]] std::optional<std::uint64_t> nextSpectateTarget(
    std::vector<fpsz::PlayerState> const& agents, std::optional<std::uint64_t> current);

// The agent the follow camera and the HUD panels source, or nullptr while
// free-flying (and when the target died or left). Points into `agents`.
[[nodiscard]] fpsz::PlayerState const* followedAgent(std::vector<fpsz::PlayerState> const& agents,
                                                     SpectateState const& spectate);

// The sound listener's pose this frame: following a player publishes that
// agent's own position (via `followedAgent`, never a copy) with `view_yaw`
// (the spectator's own look direction around them -- audio matches what's on
// screen); free-flying publishes `fly_pose` unchanged; not spectating at all
// publishes `ego_pose` unchanged. Pure selection only -- the app builds each
// candidate pose and this just picks the live one.
[[nodiscard]] fpsz::ListenerPose listenerPose(std::vector<fpsz::PlayerState> const& agents,
                                              SpectateState const& spectate, bool spectating,
                                              double view_yaw, fpsz::ListenerPose const& fly_pose,
                                              fpsz::ListenerPose const& ego_pose);

}  // namespace fpsz::app

#endif  // FPSZ_APP_SPECTATE_HPP
