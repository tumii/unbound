/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/follow_layout.hpp"

#include <cstdint>
#include <optional>

#include "src/unbound/render/hud_layout.hpp"

namespace unbound::shell {

render::HudLayout resolveFollowLayout(render::HudLayout const& layout,
                                      std::optional<std::uint8_t> followed_team) {
    render::HudLayout resolved = layout;
    for (render::HudElement& element : resolved.elements) {
        std::optional<render::HudElement> const drawn =
            render::resolveFollowElement(element, followed_team);
        if (drawn.has_value()) {
            element = *drawn;
        } else {
            element.enabled = false;
        }
    }
    return resolved;
}

}  // namespace unbound::shell
