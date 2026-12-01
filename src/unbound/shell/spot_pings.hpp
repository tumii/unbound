/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/world/color_palette.hpp"

namespace unbound::shell {

/// \brief The spot pings of one frame from the published chat ring.
/// \detail One HudSpotPing per `chat` line with `spotted_agent` set and `received_at_ns <=
///   now_ns`, in `chat` order: `spotter = from_agent`, `target = *spotted_agent`, `age_ns =
///   now_ns - received_at_ns`, `color` = `sceneAgentColors(scene, palette, from_agent, team)
///   .player` converted channel by channel as `lround(clamp(c, 0, 1) * 255)` with alpha 255, where
///   `team` is the `team_id` of the first `stats` row whose `agent_id` is `from_agent`, else
///   `local_team`. Lines without `spotted_agent`, and lines stamped after `now_ns`, give nothing.
///   No age cap (the minimap applies render::spotPingActive). Pure.
/// \pre `now_ns` and every `received_at_ns` are on the same clock (the session's nowNs epoch).
[[nodiscard]] std::vector<HudSpotPing> spotPingsFrom(std::vector<ChatLineTag> const& chat,
                                                     std::vector<PlayerScore> const& stats,
                                                     std::uint8_t local_team,
                                                     FrameScene const& scene,
                                                     ColorPalette const& palette,
                                                     std::int64_t now_ns);

}  // namespace unbound::shell
