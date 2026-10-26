#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Pure, renderer-free presentation data for the 2D tutorial course:
// what the shell
// shows (the checklist/prompt/hint), which actions the course currently
// allows, and the placeholder substitution that turns a template string into
// the player's own bound-key names. Depends on nothing so both
// tutorial/director and render/hud_common can name it without a cycle.
namespace unbound::ui {

/// \brief Which actions the tutorial lets through right now (shell/tutorial_input.hpp applies it).
/// \detail Each gate opens at a phase (tutorial/steps.hpp's Phase order) and, except
///   `side_view`, never closes again: move >= k_move_left, jump >= k_jump, ski >= k_ski, jet >=
///   k_building, fire and weapon_slot_1 >= k_fire, weapon_select >= k_disc, throw_grenade >=
///   k_grenades, view_toggle >= k_view_3d, attach >= k_p_grind; side_view is open for
///   [k_view_3d, k_p_leave). Once the course is completed every gate is open.
struct TutorialGates {
    /// \brief Lets k_melee_attack through: from k_melee on.
    bool melee = false;
    /// \brief Movement left/right: open from k_move_left on.
    bool move = false;
    /// \brief Jump: open from k_jump on.
    bool jump = false;
    /// \brief Ski: open from k_ski on.
    bool ski = false;
    /// \brief Jet: open from k_building on.
    bool jet = false;
    /// \brief Fire: open from k_fire on.
    bool fire = false;
    /// \brief Lets k_weapon_slot_1 through on its own (from k_fire), before weapon_select opens
    ///   every selection action (from k_disc).
    bool weapon_slot_1 = false;
    /// \brief Every weapon-selection action: open from k_disc on.
    bool weapon_select = false;
    /// \brief Third <-> first person toggle: open from k_view_3d on.
    bool view_toggle = false;
    /// \brief Lets k_throw through: true from k_grenades on (the player can actually throw them
    /// once
    ///   taught, not just see the arm row). False everywhere else.
    bool throw_grenade = false;
    /// \brief Lets the side-view key (bind_toggle_slice_view) through:
    ///   true for the three view phases and k_keys, and once `completed`; FALSE for every parcours
    ///   station -- dropping to the slice view re-clamps the session's movement heading (main.cpp's
    ///   leave_mouselook publishes clampedTo(slice)), which would strand the player on a curved
    ///   track. `view_toggle` (third <-> first person) stays open throughout.
    bool side_view = false;
    /// \brief Lets k_attach through: true from k_p_grind on. The grind
    ///   station is where the course teaches the structure-face ride (on a wall: forward + ski,
    ///   wallrun/-slide). False everywhere else.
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
///   bind_weapon_slot_1, `throw_grenade` = bind_throw (placeholder `{throw}`), `melee` = bind_melee
///   (placeholder `{melee}`); the rest as their names say.
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot1, slot2, respawn, side_view, toggle_view,
        chat, throw_grenade, melee;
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
///   `{melee}` placeholders for substituteKeyNames.
///
///   `tasks` is scoped to the active phase's checklist group (tutorial/steps.hpp's
///   `taskGroup`/`taskGroupStart`): one row per phase from taskGroupStart(active) up to and
///   including the ACTIVE phase, the active one `active`, earlier ones `done` -- upcoming phases
///   are absent, not just unmarked -- so `tasks.size() == index(active) -
///   index(taskGroupStart(active)) + 1`. Once `completed`, every phase except k_done is listed
///   and done, and `gates` are all true.
///
///   `awaiting_name` is true exactly while the active phase is k_name. `show_energy_bar`/
///   `show_health_bars` mirror tutorial/steps.hpp's
///   energyBarVisibleForPhase/healthBarsVisibleForPhase (both true once `completed`). `hide_melee`
///   is true while the course has not yet reached its 3D view phases
///   (tutorial/steps.hpp's `meleeVisibleForPhase`) -- melee is not taught as a 2D course
///   mechanic, so the shell's weapons widget should skip its row until this clears. `hide_arm` is
///   true before tutorial/steps.hpp's `armVisibleForPhase` (false until k_grenades,
///   finding 4's phase that teaches the arm's bouncy explosive grenades and their regen rule) --
///   the arm/grenade row should stay hidden before that even though `AgentLive::arm.item`
///   defaults to a live grenade regardless of phase.
///
///   `marker` is set exactly while the active phase has a target zone
///   (tutorial/steps.hpp's `targetZoneName`): x/y = that zone's footprint AABB, z = its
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
    ///   finishes. Mirrors `awaiting_name`'s contract for the name dialog.
    bool awaiting_keys = false;
    /// \brief Whether team scores and team tables show: the k_teams unlock (true once
    ///   completed). While false in a tutorial session the shell hides the score element and
    ///   draws the scoreboard as one table.
    bool show_teams = false;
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
