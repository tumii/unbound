/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string>

#include "unbound/game/loadout.hpp"

// LoadoutScreenRow's own tiny leaf: split out of app/loadout_screen.hpp so app/loadout_panel_model
// (a pure, ImGui-free reader of one row) can depend on the type without depending on the whole
// ImGui-linked loadout_screen library, which itself depends on loadout_panel_model -- avoiding a
// build-graph cycle between the two.
namespace unbound::app {

/// \brief One row of the loadout screen's working copy: a name plus the sim's own `Loadout`.
struct LoadoutScreenRow {
    std::string name;
    Loadout loadout;
};

}  // namespace unbound::app
