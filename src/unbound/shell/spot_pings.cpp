/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/spot_pings.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::shell {

namespace {

/// \brief One colour channel as a byte: `lround(clamp(c, 0, 1) * 255)`.
std::uint8_t channelByte(float c) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(c, 0.0f, 1.0f) * 255.0f));
}

}  // namespace

std::vector<HudSpotPing> spotPingsFrom(std::vector<ChatLineTag> const& chat,
                                       std::vector<PlayerScore> const& stats,
                                       std::uint8_t local_team, FrameScene const& scene,
                                       ColorPalette const& palette, std::int64_t now_ns) {
    std::vector<HudSpotPing> pings;
    for (ChatLineTag const& line : chat) {
        if (!line.spotted_agent.has_value() || line.received_at_ns > now_ns) continue;
        std::uint8_t team = local_team;
        for (PlayerScore const& row : stats) {
            if (row.agent_id == line.from_agent) {
                team = row.team_id;
                break;
            }
        }
        RenderColor const c = sceneAgentColors(scene, palette, line.from_agent, team).player;
        pings.push_back(HudSpotPing{
            .spotter = line.from_agent,
            .target = *line.spotted_agent,
            .age_ns = now_ns - line.received_at_ns,
            .color = Color{channelByte(c.r), channelByte(c.g), channelByte(c.b), 255},
        });
    }
    return pings;
}

}  // namespace unbound::shell
