#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Pure, renderer-free presentation data for the 2D tutorial course
// (PLAN-tutorial-map): what the shell shows (the checklist/prompt/hint and
// the key caps it draws), which actions the course currently allows, and the
// placeholder substitution that turns a template string into the player's
// own bound-key names. Depends on nothing so both app/tutorial_director and
// render/hud_common can name it without a cycle.
namespace unbound::ui {

/// \brief Which actions the tutorial lets through right now (app/tutorial_input.hpp applies it).
struct TutorialGates {
    bool move = false;
    bool jump = false;
    bool ski = false;
    bool jet = false;
    bool fire = false;
    bool weapon_select = false;
    bool view_toggle = false;
};

/// \brief A key cap the panel draws under the prompt; the app resolves each to a bound name.
enum class TutorialCap : std::uint8_t {
    k_left,
    k_right,
    k_up,
    k_down,
    k_jet,
    k_fire,
    k_slot_2,
    k_slot_3,
    k_respawn,
    k_side_view,
    k_toggle_view,
};

/// \brief One checklist row.
struct TutorialTask {
    std::string text;
    bool done = false;
    bool active = false;
};

/// \brief The bound key names the placeholders resolve to (filled by the app from GameConfig:
///   primary, else secondary, else the empty string).
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot2, slot3, respawn, side_view, toggle_view;
};

/// \brief Everything the shell shows for the tutorial this frame. Published by the director,
///   read by main.cpp.
/// \detail `message`/`hint`/`tasks[].text` may contain `{left}` `{right}` `{up}` `{down}` `{jet}`
///   `{fire}` `{slot2}` `{slot3}` `{respawn}` `{side_view}` `{toggle_view}` placeholders for
///   substituteKeyNames. `completed` is true from the tick the last phase completed on; `gates`
///   are all true then. `hide_melee` is true while the course has not yet reached its 3D view
///   phases (physics/tutorial_course.hpp's `meleeVisibleForPhase`) -- melee is not taught as a
///   2D course mechanic, so the shell's weapons widget should skip its row until this clears.
///   `hide_arm` is true while no phase has granted a throwable (physics/tutorial_course.hpp's
///   `armVisibleForPhase`, false for every phase today) -- the arm/grenade row should stay hidden
///   even though `PlayerState::arm_item` defaults to a live grenade regardless of phase.
struct TutorialView {
    bool active = false;
    std::vector<TutorialTask> tasks;
    std::string message;
    std::string hint;
    std::vector<TutorialCap> caps;
    TutorialGates gates;
    bool completed = false;
    bool hide_melee = true;
    bool hide_arm = true;
};

/// \brief `text` with every `{placeholder}` replaced by its name from `names`; an unbound name
///   substitutes "(unbound)"; an unknown placeholder is left verbatim. Pure.
[[nodiscard]] std::string substituteKeyNames(std::string_view text, TutorialKeyNames const& names);

/// \brief The name `cap` resolves to in `names` (the same table substituteKeyNames uses). Pure.
/// \detail Unlike substituteKeyNames, this returns the raw `names` field verbatim: an unbound
///   cap (that field empty) comes back as an empty string_view, not "(unbound)" -- the caller
///   (render/keycaps.hpp's Keycap::key_name) already treats an empty name as "draw no key name
///   at all", so there is nothing here for a placeholder text to stand in for.
[[nodiscard]] std::string_view capKeyName(TutorialCap cap, TutorialKeyNames const& names);

}  // namespace unbound::ui
