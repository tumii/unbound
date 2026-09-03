#pragma once

#include <array>
#include <functional>
#include <string>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/physics/loadout.hpp"

// The in-game loadout screen (bind_loadout_screen, default N): edit and select one of the nine
// named loadouts, an ImGui modal window like app/config_menu.hpp's settings menu.
namespace unbound::app {

/// \brief One row of the loadout screen's working copy: a name plus the sim's own `Loadout`.
struct LoadoutScreenRow {
    std::string name;
    Loadout loadout;
};

/// \brief Persistent state for the modal loadout screen across frames: open/closed and a working
///   copy of the nine loadouts, edited in place by `drawLoadoutScreen` -- Save commits it into a
///   `GameConfig` and its file, Revert discards it back to what `config` currently holds.
struct LoadoutScreen {
    bool open = false;
    std::array<LoadoutScreenRow, 9> rows;
    bool dirty = false;
};

/// \brief Called when a row is selected (the row's own Select button, or -- driven by main.cpp's
///   key handling, not this header -- a 1-9 press while the screen is open): the 1-based row index
///   and that row's current (possibly unsaved) `Loadout`. The caller applies it to the pending
///   spawn loadout and the join funnel's loadout step.
using LoadoutSelectCallback = std::function<void(int, Loadout const&)>;

/// \brief Opens the screen: seeds `screen`'s working copy from `config`'s nine loadouts
///   (loadoutFromConfig/loadoutName) and sets `open`/clears `dirty`. Call once on the toggle-open
///   edge, not every frame.
void openLoadoutScreen(LoadoutScreen* screen, GameConfig const& config);

/// \brief Renders the modal window: nine rows (key 1-9, editable name, suit combo, the four
///   weapon-slot combos filtered by `weaponFitsSlot` for the row's own suit -- a slot the suit
///   lacks shows "-" and is disabled -- and the row's `loadoutStats` line), a Select button per
///   row (calls `on_select`), and top-level Save/Revert buttons. Save writes every row into
///   `config` (`loadoutToConfig`) and the active loadouts config file under `config_dir` (the same
///   domain writer `app/config_menu.hpp`'s Save uses), clearing `dirty`. Revert reloads `screen`'s
///   rows from `config`, discarding unsaved edits. No-op while `screen->open` is false.
void drawLoadoutScreen(LoadoutScreen* screen, GameConfig* config, std::string const& config_dir,
                       LoadoutSelectCallback const& on_select);

}  // namespace unbound::app
