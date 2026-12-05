/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"

// The join funnel: a session joins bodiless, in the map overview, and walks one
// ordered path -- team, then loadout, then spawn point -- before anything may
// ask for a body. Pure and renderer-free, so the ordering rule is unit-testable
// without a session or a window. App/server state only: the sim sees nothing of
// it beyond the team_id it already carried.
namespace unbound::ui {

/// The join funnel's stage, in walk order.
enum class JoinStage : std::uint8_t {
    k_pick_team,     ///< joined, nothing chosen yet -- the funnel's entry state
    k_pick_role,     ///< team accepted in a mode with roles, no role picked for it yet
    k_pick_loadout,  ///< team accepted, no suit confirmed for it yet
    k_pick_spawn,    ///< loadout confirmed, waiting on a spawn point
    k_playing,       ///< has a body: the funnel is complete
    k_watching,      ///< chose to watch instead -- parked, not in the funnel
};

/// \brief Everything the ordering rule is measured against.
/// \detail `team_count` is the SERVER's announced count (k_match_state), never
///   local config; `has_body` is the authoritative snapshot's answer, never a
///   local assumption.
struct JoinFunnel {
    std::uint8_t team_count = 0;
    std::optional<std::uint8_t> team;  // the team picked, unset until one is
    bool loadout_confirmed = false;
    bool has_body = false;
    bool watching = false;  // deliberate spectate, distinct from the entry state
    /// \brief An auto-join was requested and the server's team has not arrived yet.
    bool auto_pending = false;
    /// \brief The announced mode has roles and the session is no tutorial (syncModeRoles).
    bool roles = false;
    /// \brief The role picked for the current team; unset until one is (and after every reset
    ///   listed at pickRole). A map change alone, also the shell's window before the new map's
    ///   mode is announced, keeps it.
    std::optional<PlayerRole> role;
};

/// \brief Whether `team_id` is a team a player may actually be PLAYED on under this
///   team count -- the client-side mirror of GameServer::assignTeam's rule.
/// \detail A mode with teams has no "no team" slot (team 0 is unreachable there), a
///   mode without them has team 0 as its only option, and the spectator sentinel is
///   never a team at all.
[[nodiscard]] constexpr bool teamPlayable(std::uint8_t team_id, std::uint8_t team_count) {
    if (team_id == k_spectator_team) return false;
    if (team_count == 0) return team_id == 0;
    return team_id >= 1 && team_id <= team_count;
}

/// \brief The funnel's current stage, derived from `funnel`'s fields alone.
/// \detail k_watching when watching; else k_playing when has_body; else k_pick_team without a
///   team; else k_pick_role when roles and no role; else k_pick_loadout without
///   loadout_confirmed; else k_pick_spawn. Pure.
[[nodiscard]] constexpr JoinStage joinStage(JoinFunnel const& funnel) {
    if (funnel.watching) return JoinStage::k_watching;
    if (funnel.has_body) return JoinStage::k_playing;
    if (!funnel.team) return JoinStage::k_pick_team;
    if (funnel.roles && !funnel.role) return JoinStage::k_pick_role;
    if (!funnel.loadout_confirmed) return JoinStage::k_pick_loadout;
    return JoinStage::k_pick_spawn;
}

/// \brief Whether a spawn may be asked for at all: only once the funnel has been
///   walked (or is already complete, which is what a mid-life re-pick does).
/// \detail The single gate every spawn-confirm path consults.
[[nodiscard]] constexpr bool canRequestSpawn(JoinFunnel const& funnel) {
    JoinStage const stage = joinStage(funnel);
    return stage == JoinStage::k_pick_spawn || stage == JoinStage::k_playing;
}

/// \brief Applies a team pick, rejecting (and changing nothing for) a team this
///   mode has not got.
/// \detail Switching AWAY from the team already picked destroys the body -- the
///   server does the same, so a client cannot keep one by not cooperating -- and
///   rewinds the funnel to the loadout step. Every accepted pick (the current team included)
///   unsets the role, so a mode with roles asks for it again.
[[nodiscard]] inline bool pickTeam(JoinFunnel* funnel, std::uint8_t team_id) {
    if (!teamPlayable(team_id, funnel->team_count)) return false;
    bool const switching = funnel->team.has_value() && *funnel->team != team_id;
    funnel->team = team_id;
    funnel->watching = false;
    funnel->role.reset();
    if (switching) {
        funnel->has_body = false;
        funnel->loadout_confirmed = false;
    }
    return true;
}

/// \brief Asks for an auto-join: no team is picked locally, the funnel waits
///   at the team step for the server's answer.
/// \detail Sets auto_pending, clears watching. Leaves an already-picked team
///   in place until the answer arrives (adoptServerTeam then switches,
///   destroying the body like any switch). No-op on the stage.
inline void requestAutoTeam(JoinFunnel* funnel) {
    funnel->auto_pending = true;
    funnel->watching = false;
}

/// \brief Adopts the server's team for a pending auto-join.
/// \detail Only when auto_pending and teamPlayable(server_team,
///   funnel->team_count): calls pickTeam(funnel, server_team), clears
///   auto_pending, returns true. Otherwise changes nothing and returns false
///   -- a stale spectator sentinel, team 0 in a team mode, or an answer that
///   has not arrived yet never advances the funnel.
[[nodiscard]] inline bool adoptServerTeam(JoinFunnel* funnel, std::uint8_t server_team) {
    if (!funnel->auto_pending || !teamPlayable(server_team, funnel->team_count)) return false;
    bool const picked = pickTeam(funnel, server_team);
    funnel->auto_pending = false;
    return picked;
}

/// \brief The server moved this player (a /team or /spec command).
/// \detail To a playable team (teamPlayable under funnel->team_count): the funnel takes that team
///   and watching is cleared; whenever the team differs from the funnel's current one (including
///   an unset one) it lands on the loadout step (has_body false, loadout_confirmed false), and
///   the same team leaves has_body and loadout_confirmed as they were. To k_spectator_team:
///   watching true, has_body false, team kept. The role is unset when the team differs and on
///   k_spectator_team; the same team keeps it. Any other value (a team the funnel's count does
///   not have) changes nothing and returns false. Clears auto_pending in both accepted cases.
///   Returns whether any field of the funnel changed.
[[nodiscard]] inline bool adoptForcedTeam(JoinFunnel* funnel, std::uint8_t team) {
    JoinFunnel const before = *funnel;
    if (team == k_spectator_team) {
        funnel->watching = true;
        funnel->has_body = false;
        funnel->role.reset();
    } else if (teamPlayable(team, funnel->team_count)) {
        if (funnel->team != team) {
            funnel->has_body = false;
            funnel->loadout_confirmed = false;
            funnel->role.reset();
        }
        funnel->team = team;
        funnel->watching = false;
    } else {
        return false;
    }
    funnel->auto_pending = false;
    return before.team != funnel->team || before.watching != funnel->watching ||
           before.has_body != funnel->has_body ||
           before.loadout_confirmed != funnel->loadout_confirmed ||
           before.auto_pending != funnel->auto_pending || before.role != funnel->role;
}

/// \brief A map change: the funnel starts over at its first step. Unsets team and role, clears
///   loadout_confirmed, has_body and auto_pending; keeps team_count, roles and watching. So
///   joinStage is k_pick_team, or k_watching for a deliberate spectator. Pure state update.
inline void restartFunnelForMap(JoinFunnel* funnel) {
    funnel->team.reset();
    funnel->role.reset();
    funnel->loadout_confirmed = false;
    funnel->has_body = false;
    funnel->auto_pending = false;
}

/// \brief A mode change: sets team_count. The team is kept when `keep_team` (the caller's
///   `teamKeptAcrossModeChange` over the new mode and the funnel's team), else unset. Unsets the
///   role, clears loadout_confirmed, has_body, watching and auto_pending; `roles` is left to
///   syncModeRoles. So joinStage is k_pick_loadout (or k_pick_role in a mode with roles) with a
///   kept team, else k_pick_team. Pure state update.
/// \pre `keep_team` implies `funnel->team` is set and `teamPlayable(*funnel->team, team_count)`.
inline void resetFunnelForMode(JoinFunnel* funnel, std::uint8_t team_count, bool keep_team) {
    funnel->team_count = team_count;
    if (!keep_team) funnel->team.reset();
    funnel->role.reset();
    funnel->loadout_confirmed = false;
    funnel->has_body = false;
    funnel->watching = false;
    funnel->auto_pending = false;
}

/// \brief Chooses to watch: bodiless by choice, funnel parked.
/// \detail The team already picked is kept, so coming back needs only the
///   loadout/spawn steps (and, in a mode with roles, the role step: the role is unset).
inline void pickWatch(JoinFunnel* funnel) {
    funnel->watching = true;
    funnel->has_body = false;
    funnel->role.reset();
}

/// \brief Applies a role pick for the funnel's current team.
/// \detail Accepted (true) when funnel->roles, a team is picked, not watching and not
///   auto_pending: sets funnel->role. Otherwise returns false and changes nothing. The role is
///   unset again by: an accepted pickTeam (any team, the current one included), adoptForcedTeam
///   onto another team or to k_spectator_team, pickWatch, resetFunnelForMode, syncTeamCount when
///   it drops the team, and syncModeRoles(funnel, false).
/// \pre role < k_player_role_count.
[[nodiscard]] inline bool pickRole(JoinFunnel* funnel, PlayerRole role) {
    if (!funnel->roles || !funnel->team || funnel->watching || funnel->auto_pending) return false;
    funnel->role = role;
    return true;
}

/// \brief Sets funnel->roles = `roles`; when `roles` is false the role is unset too. Pure state
///   update; returns nothing.
inline void syncModeRoles(JoinFunnel* funnel, bool roles) {
    funnel->roles = roles;
    if (!roles) funnel->role.reset();
}

/// The loadout step's confirmation. A no-op before a team is picked, so the
/// order can never be walked backwards.
inline void confirmLoadout(JoinFunnel* funnel) {
    if (funnel->watching || !funnel->team) return;
    funnel->loadout_confirmed = true;
}

/// \brief Re-points the funnel at the server's announced team count.
/// \detail A pick the mode turns out not to have (a stale count from local
///   config, or a server that changed modes) drops the player back to the team
///   step rather than leaving a team the server would refuse; dropping the team unsets the role
///   too, a kept team keeps it.
inline void syncTeamCount(JoinFunnel* funnel, std::uint8_t team_count) {
    funnel->team_count = team_count;
    if (funnel->team && !teamPlayable(*funnel->team, team_count)) {
        funnel->team.reset();
        funnel->role.reset();
        funnel->loadout_confirmed = false;
    }
}

/// \brief Bodies in `bodies` on `team` (spawn.team_id) whose suit (spawn.suit_type) is `suit`.
[[nodiscard]] inline std::size_t bodiesInSuit(std::span<PlayerState const> bodies,
                                              std::uint8_t team, suit::SuitType suit) {
    return static_cast<std::size_t>(std::ranges::count_if(bodies, [&](PlayerState const& body) {
        return body.spawn.team_id == team && body.spawn.suit_type == suit;
    }));
}

/// \brief Whether the local player may pick `suit` for a spawn on `team`, by the announced caps:
///   suitCapAllows(match.suit_cap_thirds[suit], n, others_in_suit) with n =
///   match.team_population[team] + (counted ? 0 : 1).
/// \pre `suit` is a valid SuitType; team <= k_max_teams; `others_in_suit` counts other agents'
///   bodies only (bodiesInSuit over SessionView::others); `local_body_team` is the local player's
///   body's team (LocalPlayerView: state.spawn.team_id while has_body), nullopt without a body.
/// \detail Mirrors the server's spawnRefusal (k_suit_full). A team the mode does not play
///   (!teamPlayable(team, match.team_count): team 0 while team_count > 0, k_spectator_team)
///   always allows. `counted` is whether the local player is already in the announced
///   team_population of `team`: its body is on `team` (local_body_team == team), or it has no
///   body, match.local_agent_id is in match.queue (a ladder entrant) and match.local_team ==
///   team. A local_agent_id not in match.queue (e.g. a joiner the server has not minted an id
///   for) is never counted without a body, whatever team it picked. A cap of k_suit_cap_unlimited
///   (3) always allows, whatever n, so a default MatchViewState (no announcement yet) allows every
///   suit. Pure.
[[nodiscard]] inline bool suitAllowedForTeam(MatchViewState const& match,
                                             std::optional<std::uint8_t> local_body_team,
                                             std::uint8_t team, suit::SuitType suit,
                                             std::size_t others_in_suit) {
    std::uint8_t const thirds = match.suit_cap_thirds[static_cast<std::size_t>(suit)];
    if (thirds >= k_suit_cap_unlimited) return true;
    if (!teamPlayable(team, match.team_count)) return true;
    bool const counted =
        local_body_team.has_value()
            ? *local_body_team == team
            : match.local_team == team &&
                  std::ranges::find(match.queue, match.local_agent_id) != match.queue.end();
    std::size_t const n = match.team_population[team] + (counted ? 0 : 1);
    return suitCapAllows(thirds, n, others_in_suit);
}

/// \brief The local player's body's team for suitAllowedForTeam: `local.state.spawn.team_id`
///   while `local.has_body`, else nullopt.
[[nodiscard]] inline std::optional<std::uint8_t> localBodyTeam(bool has_body,
                                                               PlayerState const& state) {
    if (!has_body) return std::nullopt;
    return state.spawn.team_id;
}

/// \brief Whether the funnel's own input (the funnel digits) should answer right
///   now.
/// \detail `on_map_screen` is the ordinary case (whatever screen shows the
///   picker). A watcher's OWN screen also answers to it -- the team panel offers
///   the team keys to a watcher -- even while the app's own render
///   mode still reads "playing" for the spectator cameras' unrelated sake; that
///   collision (one render mode, two meanings) is exactly what leaves a watcher
///   with no working way back if this is missed. `on_map_screen` is supplied by
///   the caller (an app_mode compare) rather than read here, keeping this
///   header renderer-free.
[[nodiscard]] constexpr bool funnelInputLive(JoinFunnel const& funnel, bool on_map_screen) {
    return on_map_screen || funnel.watching;
}

/// \brief What reopening the map/spawn screen from a live state entails: whether a
///   body must be discarded first, and whether the reopen may instead PRESERVE
///   one (a non-destructive re-pick).
/// \detail bind_map (M) is the only key that reopens it
///   (bind_respawn (K) is suicide or respawn, never a reopen): it never discards and preserves
///   exactly when there is a live body to preserve -- bodiless or held (watching, a funnel step
///   still owed, a re-spawn waiting) leaves nothing an edit could protect, so it is a plain reopen.
struct FunnelReopen {
    bool discard_body = false;
    bool preserve_body = false;
};

/// \brief The reopen effect for bind_map (M): never discards, preserves iff `has_body` (the
///   caller passes whether a live, not held, body exists).
[[nodiscard]] constexpr FunnelReopen mapKeyReopen(bool has_body) {
    return FunnelReopen{/*discard_body=*/false, /*preserve_body=*/has_body};
}

/// \brief Which camera set a bodiless session gets: the spectator follow/fly cameras (F6/F7) for a
///   deliberate watch (k_watching) and for a shootout player waiting for its turn
///   (k_waiting_turn); never for a funnel step still owed (k_owed), which belongs on the map
///   screen. False with a body. Pure.
[[nodiscard]] constexpr bool usesSpectatorCameras(bool has_body, BodilessKind kind) {
    return !has_body && (kind == BodilessKind::k_watching || kind == BodilessKind::k_waiting_turn);
}

/// \brief Whether the local player is a current duelist of a ladder mode (usesLadder; never in
///   shootout): `match.mode` uses the ladder and `match.local_agent_id` is among the first
///   `match.team_count` entries of `match.queue`. Pure.
[[nodiscard]] inline bool isLocalDuelist(MatchViewState const& match) {
    if (!usesLadder(match.mode, rulesFor(match.mode).life)) return false;
    std::size_t const slots = std::min<std::size_t>(match.team_count, match.queue.size());
    for (std::size_t i = 0; i < slots; ++i) {
        if (match.queue[i] == match.local_agent_id) return true;
    }
    return false;
}

/// \brief The spectate button's action word: "forfeit" when isLocalDuelist(match), else
///   "spectate". Pure.
[[nodiscard]] inline std::string_view spectateActionWord(MatchViewState const& match) {
    return isLocalDuelist(match) ? "forfeit" : "spectate";
}

/// \brief Whether `team` has no lives left: rulesFor(match.mode).scoring == k_lives,
///   match.phase == k_live, team in [1, match.team_count] and match.team_scores[team] == 0. Pure.
[[nodiscard]] inline bool teamOutOfLives(MatchViewState const& match, std::uint8_t team) {
    if (rulesFor(match.mode).scoring != ScoringKind::k_lives) return false;
    if (match.phase != MatchPhase::k_live) return false;
    if (team == 0 || team > match.team_count || team >= match.team_scores.size()) return false;
    return match.team_scores[team] == 0;
}

}  // namespace unbound::ui
