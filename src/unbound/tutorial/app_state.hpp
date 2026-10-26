#pragma once

#include <cstdint>
#include <string>

#include "src/unbound/ui/tutorial_view.hpp"

// What the shell tells the tutorial director every frame: the view kind on screen, the player's
// name once given, the current key names and whether the key walkthrough is done.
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
};

}  // namespace unbound::tutorial
