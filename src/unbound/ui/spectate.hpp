/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "unbound/state/agent.hpp"

// The spectator camera's pure state + target selection: which agent a bodiless
// spectator watches, and which state the per-player HUD panels must read. A
// render/app concern only -- the sim never sees any of it.
namespace unbound::ui {

/// \brief Free-fly (no target) unless `following`; a follower watches `target_id`. Which view
///   the follow uses is ui/spectator_camera.hpp's SpectatorCamera, not part of this struct; the
///   shell mirrors that camera's follow target here each frame.
struct SpectateState {
    bool following = false;
    std::optional<std::uint64_t> target_id;
};

/// \brief Whether `agent` can be followed: it has to be alive and not itself a
///   spectator (a spectator has no body, so it never reaches a snapshot list at
///   all -- the team check is belt and braces).
[[nodiscard]] bool spectatable(unbound::PlayerState const& agent);

/// \brief The next followable agent after `current` in agent-id order, wrapping
///   back to the lowest id past the end.
/// \detail nullopt when nobody qualifies. An unset or vanished `current` starts
///   at the lowest id, so this doubles as "pick a target". Independent of
///   `agents`' order.
[[nodiscard]] std::optional<std::uint64_t> nextSpectateTarget(
    std::vector<unbound::PlayerState> const& agents, std::optional<std::uint64_t> current);

/// \brief The agent the follow camera and the HUD panels source, or nullptr
///   while free-flying (and when the target died or left). Points into `agents`.
[[nodiscard]] unbound::PlayerState const* followedAgent(
    std::vector<unbound::PlayerState> const& agents, SpectateState const& spectate);

/// \brief The sound listener's pose this frame: following a player publishes
///   that agent's own position and body velocity (mm/s) (via `followedAgent`, never a copy) with
///   `view_yaw` (the follow camera's yaw -- audio matches what's on screen) and its agent_id;
///   free-flying publishes `fly_pose` unchanged; not
///   spectating at all publishes `ego_pose` unchanged.
/// \detail Pure selection only -- the app builds each candidate pose and this
///   just picks the live one.
[[nodiscard]] unbound::ListenerPose listenerPose(std::vector<unbound::PlayerState> const& agents,
                                                 SpectateState const& spectate, bool spectating,
                                                 double view_yaw,
                                                 unbound::ListenerPose const& fly_pose,
                                                 unbound::ListenerPose const& ego_pose);

}  // namespace unbound::ui
