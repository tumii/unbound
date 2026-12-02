/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Whether players may pick `kind` in an editor or a chat command: false for k_control,
///   k_roughball and k_slice_wars (declared, but without finished server logic), true for every
///   other ModeKind. A hidden mode still runs when a server config names it.
/// \todo ISSUE 26-08-04-10 Unimplemented game modes and open CTF/flag features
[[nodiscard]] constexpr bool isOfferedMode(ModeKind kind) {
    switch (kind) {
        case ModeKind::k_roam:
        case ModeKind::k_duel:
        case ModeKind::k_shootout:
        case ModeKind::k_ffa:
        case ModeKind::k_tdm:
        case ModeKind::k_ctf:
            return true;
        case ModeKind::k_control:
        case ModeKind::k_roughball:
        case ModeKind::k_slice_wars:
            return false;
    }
    return false;
}

}  // namespace unbound
