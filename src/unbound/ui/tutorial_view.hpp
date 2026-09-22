#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Pure, renderer-free presentation data for the 2D tutorial course
// (PLAN-tutorial-map, PLAN-improve-first-half-of-tutorial): what the shell
// shows (the checklist/prompt/hint), which actions the course currently
// allows, and the placeholder substitution that turns a template string into
// the player's own bound-key names. Depends on nothing so both
// app/tutorial_director and render/hud_common can name it without a cycle.
namespace unbound::ui {

/// \brief Which actions the tutorial lets through right now (app/tutorial_input.hpp applies it).
struct TutorialGates {
    bool move = false;
    bool jump = false;
    bool ski = false;
    bool jet = false;
    bool fire = false;
    /// \brief Lets k_weapon_slot_1 through on its own (from k_fire), before weapon_select opens
    ///   every selection action (from k_disc, PLAN-tutorial-playtest-findings finding 4).
    bool weapon_slot_1 = false;
    bool weapon_select = false;
    bool view_toggle = false;
    /// \brief Lets k_throw through: true from k_grenades on (PLAN-tutorial-playtest-findings
    ///   finding 4 -- "give him the grenades" means the player can actually throw them once
    ///   taught, not just see the arm row). False everywhere else.
    bool throw_grenade = false;
    /// \brief Lets the side-view key (bind_toggle_slice_view) through (PLAN-tutorial-3d-parcours):
    ///   true for the three view phases and k_keys, and once `completed`; FALSE for every parcours
    ///   station -- dropping to the slice view re-clamps the session's movement heading (main.cpp's
    ///   leave_mouselook publishes clampedTo(slice)), which would strand the player on a curved
    ///   track. `view_toggle` (third <-> first person) stays open throughout.
    bool side_view = false;
    /// \brief Lets k_attach through (PLAN-tutorial-3d-parcours): true from k_p_grind on. The grind
    ///   station is where the course teaches the structure-face ride (`csvs/unbound -
    ///   movement.csv`: "on wall: forward + ski (wallrun/-slide)"). False everywhere else.
    bool attach = false;
};

/// \brief One checklist row.
struct TutorialTask {
    std::string text;
    bool done = false;
    bool active = false;
};

/// \brief The bound key names the placeholders resolve to (filled by the app from GameConfig:
///   primary, else secondary, else the empty string). `chat` = bind_chat, `slot1` =
///   bind_weapon_slot_1, `throw_grenade` = bind_throw (placeholder `{throw}`); the rest as their
///   names say.
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot1, slot2, respawn, side_view, toggle_view,
        chat, throw_grenade;
};

/// \brief Which teaching popup the tutorial shows.
enum class TutorialPopupKind : std::uint8_t { k_shield, k_grenades };

/// \brief A teaching popup: shown by the shell until dismissed, once per kind per run.
struct TutorialPopup {
    TutorialPopupKind kind = TutorialPopupKind::k_shield;
    std::string title;
    std::string body;
};

/// \brief How long a popup must have been shown before it can be dismissed, ns (engineering
///   choice: a player holding fire when the popup appears cannot click it away unread).
inline constexpr std::int64_t k_tutorial_popup_min_open_ns = 1'000'000'000;

/// \brief A target box the shell draws (render/renderer_api.hpp's FrameScene::course_markers).
/// \detail Plain doubles rather than a render or physics type, so this header stays
///   dependency-free. Millimetres, world frame, axis-aligned.
struct TutorialMarker {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    double half_x_mm = 0.0, half_y_mm = 0.0, half_z_mm = 0.0;
};

/// \brief Everything the shell shows for the tutorial this frame. Published by the director,
///   read by main.cpp.
/// \detail `message`/`hint`/`tasks[].text` may contain `{left}` `{right}` `{up}` `{down}` `{jet}`
///   `{fire}` `{slot1}` `{slot2}` `{respawn}` `{side_view}` `{toggle_view}` `{chat}` `{throw}`
///   placeholders for substituteKeyNames.
///
///   `tasks` is scoped to the active phase's checklist group (physics/tutorial_course.hpp's
///   `taskGroup`/`taskGroupStart`): one row per phase from taskGroupStart(active) up to and
///   including the ACTIVE phase, the active one `active`, earlier ones `done` -- upcoming phases
///   are absent, not just unmarked -- so `tasks.size() == index(active) -
///   index(taskGroupStart(active)) + 1`. Once `completed`, every phase except k_done is listed
///   and done, and `gates` are all true.
///
///   `awaiting_name` is true exactly while the active phase is k_name. `show_energy_bar`/
///   `show_health_bars` mirror physics/tutorial_course.hpp's
///   energyBarVisibleForPhase/healthBarsVisibleForPhase (both true once `completed`). `hide_melee`
///   is true while the course has not yet reached its 3D view phases
///   (physics/tutorial_course.hpp's `meleeVisibleForPhase`) -- melee is not taught as a 2D course
///   mechanic, so the shell's weapons widget should skip its row until this clears. `hide_arm` is
///   true before physics/tutorial_course.hpp's `armVisibleForPhase` (false until k_grenades,
///   finding 4's phase that teaches the arm's bouncy explosive grenades and their regen rule) --
///   the arm/grenade row should stay hidden before that even though `PlayerState::arm_item`
///   defaults to a live grenade regardless of phase.
///
///   `marker` is set exactly while the active phase has a target zone
///   (physics/tutorial_course.hpp's `targetZoneName`): x/y = that zone's footprint AABB, z = its
///   z_span (centre and half extents of that box); empty otherwise, and once `completed` -- one
///   target on screen at a time, on purpose.
///
///   `popup` is set exactly while the active phase is k_disc (kind k_shield) or k_grenades (kind
///   k_grenades), its body already key-substituted and free of `{`.
struct TutorialView {
    bool active = false;
    std::vector<TutorialTask> tasks;
    std::string message;
    std::string hint;
    TutorialGates gates;
    bool completed = false;
    bool hide_melee = true;
    bool hide_arm = true;
    bool awaiting_name = false;
    bool show_energy_bar = false;
    bool show_health_bars = false;
    std::optional<TutorialMarker> marker;
    std::optional<TutorialPopup> popup;
    /// \brief True exactly while the active phase is k_keys: the shell opens the key
    ///   walkthrough (app/key_picker.hpp) on the rising edge and keeps it open until it
    ///   finishes. Mirrors `awaiting_name`'s contract for the chat name prompt.
    bool awaiting_keys = false;
};

/// \brief `text` with every `{placeholder}` replaced by its name from `names`; an unbound name
///   substitutes "(unbound)"; an unknown placeholder is left verbatim. Pure.
[[nodiscard]] std::string substituteKeyNames(std::string_view text, TutorialKeyNames const& names);

/// \brief Upper bound on a player name taken from the name dialog, bytes (engineering choice:
///   fits a scoreboard column and the chat speaker field at the default font).
inline constexpr std::size_t k_tutorial_name_max_bytes = 32;

/// \brief The player name a typed line yields, or nullopt when nothing usable was typed.
/// \detail Drops every byte < 0x20 and 0x7F, trims leading/trailing ASCII whitespace (space,
///   tab), truncates the remainder to k_tutorial_name_max_bytes bytes (then trims trailing
///   whitespace again), and returns nullopt when the result is empty. Pure. Bytes >= 0x80 pass
///   through untouched (a UTF-8 name may be cut mid-sequence at the cap; the config layer
///   stores bytes, so that is accepted).
[[nodiscard]] std::optional<std::string> tutorialNameFromInput(std::string_view typed);

}  // namespace unbound::ui
