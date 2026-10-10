#pragma once

#include <cstdint>

#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/world/spawn_zone.hpp"

// The join funnel's PROMPT: what the map/spawn screen says it is waiting for.
// A pure view of join_flow.hpp's JoinStage -- no ImGui, no window -- so the
// wording is unit-testable and the funnel's state stays the one source of
// truth. Drawn by render/hud_common.cpp (both render backends).
namespace unbound::ui {

// The keys the funnel answers to (KEYS.md's "map/spawn screen" block), named
// once: the picker panel's own labels and this prompt both read them, so the
// two can never advertise different keys.
/// The team-pick keys, named on the team step's prompt.
inline constexpr char const* k_team_keys_hint = "F1-F4";
/// The team-pick key in a teamless mode's prompt (only F1 is meaningful there).
inline constexpr char const* k_play_key_hint = "F1";
/// The spectate key, named on the team step's prompt.
inline constexpr char const* k_spectate_key_hint = "F8";
/// \brief The loadout step's own keys: pick one of the nine named loadouts.
inline constexpr char const* k_loadout_keys_hint = "1-9";
/// \brief Opens the full loadout editor (app/loadout_screen.hpp), named on the loadout step's
///   prompt as the second (aside) offer.
inline constexpr char const* k_loadout_screen_key_hint = "N";
/// The spawn-confirm key, named on the spawn step's prompt.
inline constexpr char const* k_spawn_confirm_key_hint = "Enter";
/// \brief The auto-join key (F5 / the Auto button), named on the team step's prompt.
inline constexpr char const* k_auto_team_key_hint = "F5";

/// \brief How loud the prompt reads: an unfinished step demands action,
///   spectating is a legitimate resting state.
/// \detail The colour per tone lives with the other shared visuals
///   (render/visuals.hpp) and is resolved at the draw site.
enum class JoinPromptTone : std::uint8_t {
    k_step,     ///< the funnel is waiting on the player
    k_resting,  ///< parked by choice -- nothing is owed
};

/// How many ordered steps the funnel has, for the "step N of M" line.
inline constexpr std::uint8_t k_join_prompt_step_count = 3;

/// \brief One resolved prompt.
/// \detail `keys` is the key list that satisfies the step and `action` the
///   plain-language alternative; `aside_keys`/`aside_action` are the optional
///   second offer (empty `aside_keys` = none).
struct JoinPrompt {
    bool show = false;
    std::uint8_t step = 0;  // 1-based place in the funnel, 0 = not a step
    char const* title = "";
    char const* keys = "";
    char const* action = "";
    char const* aside_keys = "";
    char const* aside_action = "";
    JoinPromptTone tone = JoinPromptTone::k_step;
};

/// \brief What the picker says when it REFUSES a spawn pick: the map declares
///   zones for this player's team and the point clicked is not in one, so no pick
///   is placed at all (server/spawn_select.hpp's spawnPickAllowed is the rule).
/// \detail Worded once, here, because it is the prompt surface the funnel already
///   owns.
inline constexpr char const* k_spawn_zone_refusal_text =
    "you must select a spawn within your team's spawnzone";

/// \brief What the picker says when it refuses a spawn pick for lying within
///   `spawn_reservation_distance_m` of a same-team reservation
///   (server/spawn_select.hpp's reservationBlocks).
inline constexpr char const* k_spawn_reserved_refusal_text =
    "too close to a teammate's chosen spawn point";

/// \brief What the picker says when it refuses a spawn pick for lying outside
///   `effectivePlayBounds` (server/spawn_select.hpp's spawnPickRefusal, checked first).
inline constexpr char const* k_spawn_bounds_refusal_text =
    "Pick a point inside the yellow boundary.";

/// \brief The prompt `stage` shows.
/// \detail `has_teams` is the SERVER's announced team count being non-zero -- the
///   same shape rule the picker follows, so a teamless mode is never told to pick
///   among teams it has not got.
[[nodiscard]] constexpr JoinPrompt joinPromptFor(JoinStage stage, bool has_teams) {
    switch (stage) {
        case JoinStage::k_pick_team:
            return JoinPrompt{true,
                              1,
                              "CHOOSE YOUR TEAM",
                              has_teams ? k_team_keys_hint : k_play_key_hint,
                              has_teams ? "or click a team in the Loadout panel, F5 auto-joins"
                                        : "or click Play in the Loadout panel",
                              k_spectate_key_hint,
                              "watch instead",
                              JoinPromptTone::k_step};
        case JoinStage::k_pick_loadout:
            return JoinPrompt{true,
                              2,
                              "CHOOSE YOUR LOADOUT",
                              k_loadout_keys_hint,
                              "or click one in the Loadout panel",
                              k_loadout_screen_key_hint,
                              "opens the editor",
                              JoinPromptTone::k_step};
        case JoinStage::k_pick_spawn:
            return JoinPrompt{true,
                              3,
                              "CHOOSE YOUR SPAWN POINT",
                              k_spawn_confirm_key_hint,
                              "click the map, aim, then confirm with Spawn Here",
                              "",
                              "",
                              JoinPromptTone::k_step};
        // ISSUE 26-09-02-00 Watching prompt promises only F1-F4 although F5 auto-joins
        case JoinStage::k_watching:
            return JoinPrompt{true,
                              0,
                              "SPECTATING",
                              has_teams ? k_team_keys_hint : k_play_key_hint,
                              "to join in whenever you want",
                              "",
                              "",
                              JoinPromptTone::k_resting};
        case JoinStage::k_playing:
            break;  // the funnel is done: nothing to say
    }
    return JoinPrompt{};
}

/// \brief The prompt the map/spawn screen actually shows: the refusal (outranks the step, and
///   stands even for a complete funnel re-picking its next spawn) or the funnel's own step
///   prompt.
/// \detail `k_none` -> `joinPromptFor(stage, has_teams)`; `k_outside_zone` -> "OUTSIDE YOUR TEAM'S
///   ZONE" with `k_spawn_zone_refusal_text`; `k_reserved_nearby` -> "TOO CLOSE TO A TEAMMATE'S
///   SPAWN" with `k_spawn_reserved_refusal_text`; `k_outside_bounds` -> "OUTSIDE THE PLAY AREA"
///   with `k_spawn_bounds_refusal_text`. Every refusal titles step 3 and is a prompt.
[[nodiscard]] constexpr JoinPrompt spawnPickPromptFor(JoinStage stage, bool has_teams,
                                                      SpawnPickRefusal refusal) {
    switch (refusal) {
        case SpawnPickRefusal::k_none:
            return joinPromptFor(stage, has_teams);
        case SpawnPickRefusal::k_outside_zone:
            return JoinPrompt{true, 3,  "OUTSIDE YOUR TEAM'S ZONE", "", k_spawn_zone_refusal_text,
                              "",   "", JoinPromptTone::k_step};
        case SpawnPickRefusal::k_reserved_nearby:
            return JoinPrompt{true,
                              3,
                              "TOO CLOSE TO A TEAMMATE'S SPAWN",
                              "",
                              k_spawn_reserved_refusal_text,
                              "",
                              "",
                              JoinPromptTone::k_step};
        case SpawnPickRefusal::k_outside_bounds:
            return JoinPrompt{true, 3,  "OUTSIDE THE PLAY AREA", "", k_spawn_bounds_refusal_text,
                              "",   "", JoinPromptTone::k_step};
    }
    return JoinPrompt{};
}

/// \brief Where the map/spawn screen draws a prompt.
enum class JoinPromptPlacement : std::uint8_t { k_centre, k_column };

/// \brief `k_centre` for the team and loadout steps (`prompt.show && (step == 1 || step == 2)`),
///   `k_column` for everything else (the spawn step, every refusal, SPECTATING, a hidden prompt).
[[nodiscard]] constexpr JoinPromptPlacement joinPromptPlacement(JoinPrompt const& prompt) {
    if (prompt.show && (prompt.step == 1 || prompt.step == 2)) return JoinPromptPlacement::k_centre;
    return JoinPromptPlacement::k_column;
}

}  // namespace unbound::ui
