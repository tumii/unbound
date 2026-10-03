#pragma once

#include <cstdint>

#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/join_prompt.hpp"

// PLAN-spawn-loop-and-death-camera: what M and Escape do on the spawn screen. With a team, a
// loadout and a spot they close it; without them they refuse ("nag"): the prompt says what is
// owed and the player's own spawn zones blink for a moment. Pure, renderer-free.
namespace unbound::ui {

/// \brief How long a refused exit nags (prompt and blinking zones), developer S3.
inline constexpr std::int64_t k_spawn_exit_nag_ns = 2'000'000'000;
/// \brief Half the period of the own spawn zones' blink during the nag (engineering: the death
///   prompt's rate).
inline constexpr std::int64_t k_spawn_zone_blink_half_period_ns = 250'000'000;

/// \brief The key that tries to leave the spawn screen.
enum class SpawnScreenExitKey : std::uint8_t { k_map, k_escape };

/// \brief What leaving the spawn screen does.
enum class SpawnScreenExit : std::uint8_t {
    k_return,   ///< back to play (dead: wait in the capsule; alive: the body; watching: watch)
    k_confirm,  ///< confirm the remembered spot (confirm_respawn), then play
    k_refuse,   ///< stay; nag "select a spawn position" and blink the own zones
};

/// \brief The facts `spawnScreenExit` decides on.
struct SpawnScreenExitInputs {
    bool watching = false;         ///< a deliberate spectator (F8)
    bool funnel_complete = false;  ///< team and loadout picked (`canRequestSpawn`)
    bool has_spot = false;         ///< a remembered spawn spot exists
    bool alive = false;         ///< the player has a live, not held, body (map_edit_mode re-pick)
    bool body_waiting = false;  ///< a held or in-flight re-spawn exists for the spot
};

/// \brief What `key` does on the spawn screen (developer playtest 2026-10-01, S3).
/// \detail In order: `watching` -> `k_return`; not `funnel_complete` or not `has_spot` ->
///   `k_refuse`; `alive` -> `k_confirm` for `k_map` (M commits the re-pick, as today) and
///   `k_return` for `k_escape`; dead with `body_waiting` -> `k_return`; dead without ->
///   `k_confirm`. Pure.
[[nodiscard]] constexpr SpawnScreenExit spawnScreenExit(SpawnScreenExitInputs const& in,
                                                        SpawnScreenExitKey key) {
    if (in.watching) return SpawnScreenExit::k_return;
    if (!in.funnel_complete || !in.has_spot) return SpawnScreenExit::k_refuse;
    if (in.alive) {
        return key == SpawnScreenExitKey::k_map ? SpawnScreenExit::k_confirm
                                                : SpawnScreenExit::k_return;
    }
    return in.body_waiting ? SpawnScreenExit::k_return : SpawnScreenExit::k_confirm;
}

/// \brief The prompt a refused exit shows for `k_spawn_exit_nag_ns`: for `k_pick_spawn` title
///   "SELECT A SPAWN POSITION", step 3, action "click inside a blinking zone, aim, release", tone
///   `k_step` (no keys, no aside); for every other stage `joinPromptFor(stage, has_teams)`. Pure.
[[nodiscard]] constexpr JoinPrompt spawnExitRefusedPrompt(JoinStage stage, bool has_teams) {
    if (stage != JoinStage::k_pick_spawn) return joinPromptFor(stage, has_teams);
    return JoinPrompt{
        true, 3,  "SELECT A SPAWN POSITION", "", "click inside a blinking zone, aim, release",
        "",   "", JoinPromptTone::k_step};
}

/// \brief Whether the own spawn zones draw at full strength `since_refused_ns` after a refused
///   exit: false when `0 <= since_refused_ns < k_spawn_exit_nag_ns` and `since_refused_ns /
///   k_spawn_zone_blink_half_period_ns` is odd; true otherwise (also for a negative value and
///   from the nag's end on). Pure.
[[nodiscard]] constexpr bool spawnZoneBlinkOn(std::int64_t since_refused_ns) {
    if (since_refused_ns < 0 || since_refused_ns >= k_spawn_exit_nag_ns) return true;
    return (since_refused_ns / k_spawn_zone_blink_half_period_ns) % 2 == 0;
}

}  // namespace unbound::ui
