#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// What the shell tells the tutorial director every frame: the view kind on screen, the player's
// name once given, the current key names, whether the key walkthrough is done, and the loadout
// screen's visit and picks.
namespace unbound::tutorial {

/// \brief The view kind the shell is showing, published to the director every frame.
enum class TutorialViewKind : std::uint8_t { k_side_2d, k_side_3d, k_third, k_first };

/// \brief What the shell tells the director every frame.
/// \detail `name_answered` flips true the frame the player's name was taken from chat and stays
///   true; `player_name` is that name (empty until then). `key_names` is the shell's current
///   binding table so the director can substitute placeholders in the lines it posts to chat.
struct TutorialAppState {
    TutorialViewKind view = TutorialViewKind::k_side_2d;
    bool name_answered = false;
    std::string player_name;
    ui::TutorialKeyNames key_names;
    /// \brief Set by the shell the frame the key walkthrough finished AND the player's own
    ///   config was written to disk; stays true. The k_keys phase's completion rule.
    bool keys_configured = false;
    /// \brief Set by the shell the first frame the loadout screen closes after having been open;
    ///   stays true. The k_loadout phase's completion rule.
    bool loadout_screen_visited = false;
    /// \brief How many loadout picks the shell accepted (shell::FunnelState::loadout_picks); the
    ///   director applies `pending_loadout` when this changes while the loadout gate is open.
    std::uint32_t loadout_picks = 0;
    /// \brief The funnel's pending loadout (what the last pick chose).
    Loadout pending_loadout = defaultLoadout(suit::SuitType::k_light);
    /// \brief The third-person port on screen (1..3) while `view == k_third`, else 0.
    std::uint8_t third_port = 0;
    /// \brief Which third-person ports the player's config has switched on (third_1..3_enabled).
    std::array<bool, 3> third_ports_enabled{true, true, true};
    /// \brief Per TutorialPopupKind (index = its value): the shell dismissed that kind's popup
    ///   this run; stays true. The director drops a dismissed kind from its popup queue.
    std::array<bool, ui::k_tutorial_popup_kind_count> popups_dismissed{};
};

}  // namespace unbound::tutorial
