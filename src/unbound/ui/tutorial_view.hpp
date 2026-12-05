/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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
/// \detail Each gate opens at a phase (tutorial/steps.hpp's Phase order) and never closes
///   again:
///   - move >= k_move_left; jump >= k_jump; ski >= k_ski; jet >= k_building;
///   - melee >= k_melee; fire and weapon_slot_1 >= k_fire; weapon_select >= k_disc;
///     throw_grenade >= k_grenades;
///   - view_toggle >= k_view_3d; attach >= k_leg_a; map_screen >= k_map;
///     loadout_screen >= k_loadout;
///   - side_view: never before completion;
///   - everything once completed.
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
    /// \brief Lets the side-view key (bind_toggle_slice_view) through: only once `completed`.
    ///   Once the player has left the side view for 3D it never comes back during the course.
    bool side_view = false;
    /// \brief Lets k_attach through: from k_leg_a on.
    bool attach = false;
    /// \brief Lets the map key (bind_map) and the spawn screen's loadout digits 1-9 through: from
    ///   k_map on. The team, auto-team, role and spectate digits and the
    ///   funnel panel's team, Auto and spectate buttons never act in the tutorial.
    bool map_screen = false;
    /// \brief Lets the loadout screen key (bind_loadout_screen) and the keypad loadout keys
    ///   (bind_loadout_1..9) through: from k_loadout on.
    bool loadout_screen = false;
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
///   (placeholder `{melee}`), `map` = bind_map (placeholder `{map}`), `loadout` =
///   bind_loadout_screen (placeholder `{loadout}`), `forward` = bind_move_forward (placeholder
///   `{forward}`), `marker_laser` = bind_marker_laser (placeholder `{laser}`); the rest as their
///   names say.
struct TutorialKeyNames {
    std::string left, right, up, down, jet, fire, slot1, slot2, respawn, side_view, toggle_view,
        chat, throw_grenade, melee, map, loadout, forward, marker_laser;
};

/// \brief Which teaching popup the tutorial shows.
enum class TutorialPopupKind : std::uint8_t {
    k_shield,
    k_grenades,
    k_shock_payload,
    k_impulse_payload,
    k_protector,
    k_marker,
    k_arm_weapons,
    /// The boom blaster booth's popup, titled "BOOM BLASTER"; its body names the boom blaster's
    /// range, extension<weapon::Shockwave>(weapon::WeaponType::k_boom_blaster)->range, in whole
    /// metres rounded down.
    k_boom_blaster,
    /// The first applied large-weapon booth's popup, titled "TARGETING LASER"; its body names the
    /// laser key through `{laser}` (TutorialKeyNames::marker_laser).
    k_laser_aim,
    /// The map lesson's popup, raised on entering tutorial::Phase::k_map; titled "MAP SCREEN";
    /// its body is that row's message with key names substituted.
    k_map_screen,
    /// The loadout lesson's popup, raised on entering tutorial::Phase::k_loadout; titled
    /// "LOADOUT SCREEN"; its body is that row's message with key names substituted.
    k_loadout_screen,
    /// The course's end, raised on entering tutorial::Phase::k_done; titled "TUTORIAL COMPLETE";
    /// offers "Roam on" and "Quit" (tutorialPopupOffersQuit).
    k_complete
};

/// \brief Number of TutorialPopupKind values.
inline constexpr std::size_t k_tutorial_popup_kind_count = 12;

/// \brief Whether the popup of `kind` offers a Quit answer beside its dismiss: true for
///   k_complete only. Pure.
[[nodiscard]] constexpr bool tutorialPopupOffersQuit(TutorialPopupKind kind) {
    return kind == TutorialPopupKind::k_complete;
}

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

/// \brief A rotating booth item the 3D view draws (render/renderer_api.hpp's
///   FrameScene::course_props): a weapon (`weapon` = the underlying value of weapon::WeaponType)
///   or, when `is_suit`, an armour (`suit` = the underlying value of suit::SuitType).
/// \detail Plain integers and doubles, so this header stays dependency-free. Millimetres, world
///   frame: the item's centre.
struct TutorialProp {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    std::uint8_t weapon = 0;
    std::uint8_t suit = 0;
    bool is_suit = false;
    /// \brief Half the booth zone's footprint AABB in x and y, mm: the floor outline's extent; 0 =
    ///   no outline.
    double half_x_mm = 0.0, half_y_mm = 0.0;
    /// \brief The booth zone's z_span min, mm: the floor the outline lies on.
    double floor_z_mm = 0.0;
};

/// \brief A glowing disc the 3D view draws for the course (render/renderer_api.hpp's
///   FrameScene::course_glows): the crater floor.
/// \detail Plain doubles and floats, so this header stays dependency-free. Millimetres, world
///   frame: the disc's centre and radius; colour channels in [0, 1].
struct TutorialGlow {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    double radius_mm = 0.0;
    float red = 0.0F, green = 0.0F, blue = 0.0F;
};

/// \brief Everything the shell shows for the tutorial this frame. Published by the director,
///   read by main.cpp.
/// \detail `message`/`hint`/`tasks[].text` may contain `{left}` `{right}` `{up}` `{down}` `{jet}`
///   `{fire}` `{slot1}` `{slot2}` `{respawn}` `{side_view}` `{toggle_view}` `{chat}` `{throw}`
///   `{melee}` `{map}` `{loadout}` `{forward}` placeholders for substituteKeyNames.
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
///   is true before k_melee (tutorial/steps.hpp's `meleeVisibleForPhase`), the phase that
///   teaches melee, so the shell's weapons widget skips its row until this clears. `hide_arm` is
///   true before tutorial/steps.hpp's `armVisibleForPhase` (false until k_grenades,
///   the phase that teaches the arm's grenades and their regen rule) --
///   the arm/grenade row should stay hidden before that even though `AgentLive::arm.item`
///   defaults to a live grenade regardless of phase.
///
///   `marker` is set exactly while the active phase has a target zone
///   (tutorial/steps.hpp's `targetZoneName`): x/y = that zone's footprint AABB, z = its
///   z_span (centre and half extents of that box); empty otherwise, and once `completed` -- one
///   target on screen at a time, on purpose.
///
///   `popup` is described at the member.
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
    /// \brief The map sign that glows: index into the map's signs of the active row's letter
    ///   (CourseMap::lit_sign); nullopt for a row without one and once completed.
    std::optional<std::size_t> lit_sign;
    /// \brief The map signs drawn as done: indices into the map's signs of CourseMap::lit_sign of
    ///   every row whose phase precedes the active phase, except the active row's own lit_sign;
    ///   ascending, each index once. Once completed: every row's lit_sign. Empty before the first
    ///   lettered row is completed, and outside a tutorial. Never contains lit_sign.
    std::vector<std::size_t> done_signs;
    /// \brief One prop per live booth (tutorial/course.hpp's booths(), in that order; the light
    ///   armour only while the ego is not light), from the first view on once booths are live
    ///   (the active phase is k_booths or later, or `completed`); empty before that and outside a
    ///   tutorial. Centre: the booth zone's footprint AABB centre in x/y; z its z_span min + 1.2 m
    ///   for a weapon, + half the suit's height (suit::describe(suit).height) for an armour, so a
    ///   suit capsule stands on the floor; half_x_mm / half_y_mm: half that AABB's x / y extent;
    ///   floor_z_mm: the z_span min.
    std::vector<TutorialProp> props;
    /// \brief The front of the director's popup queue (TutorialDirector::afterTick): the oldest
    ///   raised kind the shell has not reported dismissed (TutorialAppState::popups_dismissed),
    ///   its title and body key-substituted and free of `{`; nullopt when none is pending. A kind
    ///   is raised at most once per run.
    std::optional<TutorialPopup> popup;
    /// \brief Whether team scores and team tables show: the k_teams unlock (true once
    ///   completed). While false in a tutorial session the shell hides the score element and
    ///   draws the scoreboard as one table.
    bool show_teams = false;
    /// \brief Whether HUD flag markers show: the k_flags unlock (from k_grab on; true once
    ///   completed). While false in a tutorial session the shell sets
    ///   FrameScene::show_flag_markers false, so the 3D view skips the flag highlights; the flags
    ///   still draw as world objects. While false it also empties the minimap and map-screen
    ///   flags (the assembled overview_frame.flags).
    bool show_flags = false;
    /// \brief The course's glowing discs, from the first view on at every phase and once
    ///   completed: one per glow zone (tutorial/course.hpp's crater_glow), centre = the zone
    ///   footprint's AABB centre in x/y and its z_span min + 50 mm, radius = half the footprint
    ///   AABB's larger extent, colour tutorial/course.hpp's k_crater_glow_rgb. Empty outside a
    ///   tutorial.
    std::vector<TutorialGlow> glows;
    /// \brief How many director (re)spawns of the ego happened, the first included; changes
    ///   exactly when the ego was (re)spawned by the director. 0 before the first.
    std::uint32_t respawn_generation = 0;
    /// \brief The heading (world yaw, radians, atan2 convention) the latest respawn faces: from
    ///   the footprint anchor of the director's current respawn spawn zone (the start
    ///   spawn zone, then the row's CourseMap::respawn_after zone on each phase advance that has
    ///   one, then the zone of an accepted map pick), the zone the body is placed at, toward the
    ///   footprint AABB centre of the active row's face zone (tutorial/steps.hpp's faceZoneName);
    ///   nullopt when the row has none, it is missing, the course is completed, or it lies within
    ///   tutorial/course.hpp's k_respawn_face_min_mm of the anchor.
    std::optional<double> respawn_yaw_rad;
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
