/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/render/hud_layout.hpp"

namespace unbound::shell {

/// \brief `layout` as this frame draws it for `followed_team`.
/// \detail One element per element of `layout`, in the same order:
///   `*render::resolveFollowElement(e, followed_team)` when that is set, else `e` with
///   `enabled = false`. `errors` are copied unchanged. So element i of the result is element i of
///   `layout`, resolved or disabled, and an element already disabled in `layout` stays disabled.
///   `followed_team` has resolveFollowElement's meaning (nullopt: the HUD shows the local player or
///   no agent; a value above k_hud_max_team is read as nullopt). Pure.
[[nodiscard]] render::HudLayout resolveFollowLayout(render::HudLayout const& layout,
                                                    std::optional<std::uint8_t> followed_team);

}  // namespace unbound::shell
