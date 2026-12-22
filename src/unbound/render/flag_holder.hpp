/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/render/renderer_api.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::render {

/// \brief The body carrying a flag held by `agent_id`: the ego when `scene.ego_has_body` and it has
///   that id, else the entry of `scene.agents`, else the entry of `scene.withheld_agents`, else
///   nullptr. Points into `scene`.
/// \detail A withheld body is returned because a carried flag is drawn even when its carrier is
/// not.
[[nodiscard]] PlayerState const* flagHolderOf(FrameScene const& scene, std::uint64_t agent_id);
[[nodiscard]] PlayerState const* flagHolderOf(FrameScene const&& scene,
                                              std::uint64_t agent_id) = delete;

}  // namespace unbound::render
