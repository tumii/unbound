#pragma once

#include <array>
#include <cstdint>
#include <random>
#include <span>
#include <stop_token>
#include <string>
#include <unordered_set>
#include <vector>

#include "src/unbound/app/tutorial_channels.hpp"
#include "src/unbound/audio/sound.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/match_phase.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/view_state.hpp"    // PhysicsTickTiming (SDL-free view contract)
#include "src/unbound/server/spawn_select.hpp"  // SpawnPoint (spawnBots' initial_occupied)
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/match_event.hpp"

namespace unbound {

// The session layer: the three per-net-role simulation thread mains, plus the
// tiny types they exchange with the render thread. main.cpp keeps only the
// app shell (SDL/ImGui window, input sampling, the render loop); everything
// here is SDL-free, so a session can eventually be driven headlessly. Session
// tuning constants (k_simulated_ping_ms, k_snapshot_hz, client lead, ...) live
// at the top of session.cpp; folding them into GameConfig is tracked in
// ISSUES.md.

/// \brief Sent from the main thread to the physics thread to reset its state and reorient
///   the playable slice, or (reserve_only) to update the spawn reservation alone.
/// \detail request_id is bumped on every new request so the physics thread can tell "a new
///   respawn happened" apart from "the buffer still holds the last one" (SnapshotBuffer::
///   read() always returns *something*). `initial_state` already carries its spawn hold
///   (PlayerState::spawn_hold_remaining_ns, stamped by makeSpawnState) -- confirming a pick
///   publishes this immediately, with no separate timer. `direction` is the confirmed facing;
///   `reserve_only` is the M-while-alive re-pick (map_edit_mode in main.cpp): the
///   reservation/marker updates, the body is left exactly as it is.
/// \pre `direction` is a horizontal unit vector (z == 0, x/y normalized) -- ui/spawn_marker.hpp's
///   `directionTowardMapCentre`/`spawnDirectionFromDrag` already produce one.
struct RespawnRequest {
    std::uint64_t request_id = 0;
    PlayerState initial_state;
    Slice slice;
    Vec3d direction{1.0, 0.0, 0.0};
    bool reserve_only = false;
};

/// \brief One other player's reserved spawn, published to the render thread (the spawn-
///   markers buffer) so the map-select overlay can draw everyone's markers and, for a
///   same-side one, its exclusion ring.
/// \detail Unlike the old marker channel, the LOCAL player's own row is INCLUDED (main.cpp no
///   longer filters it out) -- the map screen draws its own exclusion ring too. `team_id` is
///   what a receiving screen compares against its own picking team (server/spawn_select.hpp's
///   sameSide) to decide whether to draw that ring at all.
struct SpawnMarkerTag {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
    Vec3d origin;
    Vec3d direction{1.0, 0.0, 0.0};
    SuitType suit = SuitType::k_light;
};

/// \brief Sent from the main thread to the physics thread to switch the session's movement
///   mode -- clamped (fixed slice) <-> free heading -- live, mid-life: the view toggle's
///   sim-side half.
/// \detail Same request_id pattern as RespawnRequest (SnapshotBuffer::read() always returns
///   *something*; the id tells "a new switch" apart from "the buffer still holds the last
///   one"; 0 = never requested). Applied at the physics loop's top, so the constraint only
///   ever changes at a tick boundary. When the constraint carries a plane, that plane
///   becomes the world's slice (the app's re-clamp through the ego's current position).
///   LOCAL play and the listen-HOST both own their clamp through this channel (the host
///   announces the change to its joiner via SessionInfo); a pure CLIENT does not -- its
///   clamp is fixed by the server's announcement.
struct ConstraintRequest {
    std::uint64_t request_id = 0;
    MovementConstraint constraint;
};

/// \brief Sent from the main thread to the session thread when the player asks to die and
///   re-pick (bind_respawn).
/// \detail Same request_id dedup pattern as RespawnRequest (0 = never requested). Intent
///   only: every path routes it to the authoritative server (GameServer::killAgent), which
///   kills the body through the ordinary death path -- a client never removes its own body
///   locally.
struct SuicideRequest {
    std::uint64_t request_id = 0;
};

/// \brief Sent from the main thread to the session thread when the player picks a team (or
///   spectate) on the map/spawn screen.
/// \detail Same request_id dedup pattern as RespawnRequest (0 = never requested). Intent
///   only: the authoritative paths (local play, listen host) hand it straight to the
///   GameServer, which validates it against the mode's team_count; a pure client sends it
///   reliably and learns the accepted assignment from the next snapshot.
struct TeamRequest {
    std::uint64_t request_id = 0;
    std::uint8_t team_id = 0;  // 0 = no team (FFA); ignored when spectate or auto_pick is set
    bool spectate = false;     // a distinct request, never a team number
    /// \brief Let the server choose the team; exclusive with spectate.
    bool auto_pick = false;
};

/// \brief Sent from the main thread to the session thread when the player sends a chat
///   line.
/// \detail Same request_id dedup pattern as RespawnRequest (0 = never requested). Intent
///   only: the server sanitizes the text, validates the scope and decides the recipients --
///   what comes back on the chat-lines buffer is authoritative.
struct ChatRequest {
    std::uint64_t request_id = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
};

/// \brief One chat line delivered to this client, published to the render thread's overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session.cpp) and is
///   what the overlay fades the line out by. The session publishes the whole recent ring on
///   every change, so a latest-wins buffer carries it without a queue.
struct ChatLineTag {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
    std::int64_t received_at_ns = 0;
};

/// \brief One match announcement delivered to this client, published to the render thread's
///   banner overlay.
/// \detail `received_at_ns` follows nowNs()'s steady_clock convention (session.cpp) and is
///   what the banner fades out by, exactly like a ChatLineTag.
struct MatchEventTag {
    MatchEventData event;
    std::int64_t received_at_ns = 0;
};

/// \brief The authoritative match state as the render thread sees it: the server's
///   k_match_state broadcast (scores, phase clock, ladder) plus the recent announcements.
/// \detail Nothing here is recomputed client-side -- the session thread only re-expresses
///   the phase deadline as a remaining duration against its own world clock, and names who
///   the local player is so the render can read the ladder and the banners from its point
///   of view.
struct MatchViewState {
    ModeKind mode = ModeKind::k_roam;
    MatchPhase phase = MatchPhase::k_live;
    bool round_based = false;
    // Remaining time in the current phase; 0 when no clock is running (roam,
    // or a phase with neither a score nor a time limit).
    std::int64_t phase_remaining_ns = 0;
    std::array<std::int64_t, k_max_teams + 1> team_scores{};  // see MatchStateData::team_scores
    std::uint32_t round_index = 0;
    std::uint8_t team_count = 0;
    // The ladder, front first (GameServer::queue): the first `team_count`
    // entries are the current duelists, the rest are waiting spectators.
    std::vector<std::uint64_t> queue;
    // GameServer::zoneOwners() (see MatchStateData::zone_owners): empty before the first
    // announcement (read as "authored owners", correct for every non-slice-wars mode).
    std::vector<std::uint8_t> zone_owners;
    std::vector<MatchEventTag> events;  // recent announcements, oldest first
    std::uint64_t local_agent_id = 0;
    std::uint8_t local_team = 0;
};

/// \brief What a networked client learns about session-fixed rules it does not own,
///   published from the session thread to the app.
/// \detail `unclamped` gates the view toggles (an unclamped session lets the client's view
///   drive a free heading, third/first; clamped locks the heading regardless of view) and
///   `respawn_delay_s` is the shared countdown every client's respawn scheduling must use,
///   replacing GameConfig::respawn_delay_s for a joined client. `spawn_reservation_distance_m`
///   is the shared minimum a same-team spawn pick must clear (server/spawn_select.hpp) -- a
///   joiner's picker refuses with THIS value, never its own local config. The server announces
///   all three together (k_session_info, net/messages.hpp SessionInfoData); local play and a
///   listen-host never read this (the app owns its own config values there).
struct SessionInfo {
    bool unclamped = false;
    double respawn_delay_s = 1.0;
    double spawn_reservation_distance_m = 5.0;
    std::string map_name;
};

/// \brief What the render thread sees of the locally-controlled agent.
/// \detail `has_body` makes "no local agent in the world" (unspawned client, dead-and-
///   pruned agent) explicit -- death/respawn UI keys on it, never on a faked armor value
///   (armor is still zeroed without a body, but purely for HUD display). `bodiless_kind`
///   separates the two bodiless cases (ui/bodiless_kind.hpp): a watcher is bodiless BY
///   CHOICE and must not be pushed into the respawn picker as a death would; the funnel-
///   owed case is the opposite -- it belongs on the map screen, never the spectator
///   cameras. Meaningless while has_body is true; every producer publishes k_owed then.
struct LocalPlayerView {
    PlayerState state;
    bool has_body = false;
    unbound::ui::BodilessKind bodiless_kind = unbound::ui::BodilessKind::k_owed;
    // The published world's own tick -- the frame's clock. A bodiless view
    // has no `state.timestamp` (default-constructed), so anything timed off
    // that field instead would freeze at 0.
    TickPoint world_tick = tickFromNanos(0);
    /// \brief The team the server has this player on right now
    ///   (k_spectator_team while watching or unspawned in a ladder mode) --
    ///   valid without a body, unlike `state.team_id`.
    /// \detail Published by all three thread mains every frame from their own
    ///   session_team.
    std::uint8_t server_team = 0;
};

/// \brief The locally-controlled player's display identity, from GameConfig -- join
///   metadata, never sim state.
/// \detail In networked play the client announces it to the host (k_player_info) and the
///   host broadcasts the known set (k_roster), so every screen shows the same names/colors.
struct PlayerIdentity {
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
    // GameConfig::player_uid, parsed to its 64-bit value (0 = absent/
    // unparseable -- see toPlayerInfoData in session.cpp). Lets the server's
    // stats accumulator re-attach a reconnect to its existing row.
    std::uint64_t uid = 0;
};

/// \brief Sent from the main thread to the session thread when the player edits their
///   name/color/effect_color in the config menu -- lets identity apply live instead of
///   waiting for a restart.
/// \detail Same request_id pattern as RespawnRequest/ConstraintRequest above (0 = never
///   requested).
struct IdentityRequest {
    std::uint64_t request_id = 0;
    PlayerIdentity identity;
};

/// \brief One known player's display identity, published to the render thread (the roster
///   buffer).
/// \detail Agents WITHOUT an entry are bots; the render derives "bot_<suit>" for them
///   locally on every machine.
struct PlayerTag {
    std::uint64_t agent_id = 0;
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
};

/// \brief One agent's scoreboard row, published to the render thread.
/// \detail Server-authoritative (from GameServer stats); the render joins it with the
///   roster by agent_id for names/colors. Bots have rows too (named bot_<suit>).
struct PlayerScore {
    std::uint64_t agent_id = 0;
    std::int64_t kills = 0;
    std::int64_t deaths = 0;
    std::int64_t damage_dealt = 0;
    std::int64_t damage_taken = 0;
    std::int32_t top_speed_mm_s = 0;
    std::int64_t captures = 0;
    std::int64_t returns = 0;
    // The mode's own SCORE column (world/score_rules.hpp's scoreFor) -- computed
    // authoritatively (the local session, or the host/wire for a networked client), never
    // recomputed by a renderer.
    std::int64_t score = 0;
    std::uint8_t team_id = 0;  // 0 = no team; survives death, unlike the body's own
};

// toRenderVec3i (the render/trail boundary crossing helper) now lives in
// core/vec3.hpp, alongside core/units.hpp's other typed->untyped crossings --
// render/suit_render.cpp needs it too, and render must never depend on app.

/// \brief What a serving session advertises to server browsers (the Play tab's query;
///   answered out-of-band at the transport, see UdpChannel::setQueryResponder).
struct ServeSettings {
    std::string server_name;
    std::string map_name;
    int max_players = 8;
};

/// \brief The local player's last CONFIRMED hit -- their own shot damaged another agent,
///   per a tick's WorldStepEvents.damage -- published by the authoritative session paths
///   (local play, listen host) for the render thread's hit-marker overlay.
/// \detail `hit_at_ns` follows nowNs()'s steady_clock convention (session.cpp); `available`
///   distinguishes "never yet" from an honest 0ns sample, same as NetworkPing. A networked
///   CLIENT has no per-hit damage events (not sent over the wire) so this buffer never
///   publishes there.
struct HitConfirmation {
    bool available = false;
    std::int64_t hit_at_ns = 0;
};

/// \brief Whether `event` confirms the LOCAL player's own shot landed on someone else --
///   source is `local_agent_id` and it isn't self-damage (source_owner == target_agent,
///   e.g. a disc jump catching its own blast).
/// \detail Pure; the session loops call it once per tick's damage events to decide whether
///   to publish a HitConfirmation.
bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id);

/// \brief One explosion the look-ahead sound lead predicts within its window: the
///   detonating projectile's stable id and how many ticks past "now" it lands, so the
///   caller can stamp the sound at the true future wall-clock time.
/// \detail Carries the kind + blast position too, so the pre-scheduled sound has the same
///   timbre and placement the authoritative detonation would.
struct PredictedExplosion {
    std::uint64_t projectile_id = 0;
    int ticks_ahead = 0;
    ProjectileKind kind = ProjectileKind::k_test_ball;
    Vec3Point<ExactLength> position;
};

/// \brief Steps a COPY of an authoritative world forward `lookahead_ticks` with held input
///   and returns the explosions it predicts, each tagged with the detonating projectile and
///   how far ahead it lands.
/// \detail `already_scheduled` dedups across ticks and against the authoritative play: an
///   id already present is skipped, a newly predicted one is inserted. The copy is
///   discarded -- authoritative state is never mutated. Empty when no projectiles are
///   aloft. Pure (no clock/IO); the session wiring turns each ticks_ahead into a play_at_ns
///   and queues the sound.
std::vector<PredictedExplosion> lookAheadExplosions(
    WorldState world, WorldInput const& held_input, GameMap const& map, int lookahead_ticks,
    std::unordered_set<std::uint64_t>* already_scheduled);

/// \brief One `WorldInput` for `agents` where the entry whose `PlayerState::agent_id` equals
///   `ego_agent_id` carries `ego_input` and every other agent gets an otherwise no-op input whose
///   `desired_slot` is seeded from that agent's own `PlayerState::current_slot`.
/// \detail Matches by id, never by position (see publishWorld's own doc for the same rule
///   elsewhere in this header) -- `produceAuthoritativeSounds`'s look-ahead copy needs the ego's
///   real fire/aim/slot applied to the EGO's own body even when a bot or a joiner sits ahead of it
///   in `agents` (a bot death pruning an earlier index, a joiner appended after construction),
///   not to whichever agent happens to be first. The `desired_slot` seed mirrors
///   `GameServer::tick()`'s no-input fallback: leaving it at `PlayerInputState`'s own default 0
///   would read as "switch to slot 0" for every non-ego agent whose current slot isn't already 0,
///   so the look-ahead would predict them switching to melee each tick even though the
///   authoritative sim never does. Pure.
[[nodiscard]] WorldInput heldInputForEgo(std::span<PlayerState const> agents,
                                         std::uint64_t ego_agent_id,
                                         PlayerInputState const& ego_input);

/// \brief Splits `world` into the locally-controlled agent (published as the "ego" the
///   camera follows) and everyone else.
/// \detail The local agent is found by id, never assumed to be the vector's front.
///   `local_render_offset_mm` is the correction smoother's residual, added to the
///   PUBLISHED local position only, so the render eases into a reconcile while the sim
///   stays exact. `bodiless_kind` names WHICH bodiless case this is (ui/bodiless_kind.hpp)
///   when there is no body; ignored (and irrelevant) when there is one. The single seam
///   that turns "no body in the world" into what the render loop sees -- every absent-ego
///   path in the app keys on the LocalPlayerView it publishes. `server_team` is this
///   thread's own session_team, republished onto LocalPlayerView::server_team every call --
///   the id-less-joiner path that has no body to read a team_id from either.
void publishWorld(WorldState const& world, std::uint64_t local_agent_id,
                  SnapshotBuffer<LocalPlayerView>* state_buffer,
                  SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                  SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                  SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                  SnapshotBuffer<std::vector<DeployableState>>* deployable_buffer,
                  SnapshotBuffer<std::vector<FlagState>>* flag_buffer,
                  Vec3i const& local_render_offset_mm = Vec3i{},
                  unbound::ui::BodilessKind bodiless_kind = unbound::ui::BodilessKind::k_owed,
                  std::uint8_t server_team = k_spectator_team);

/// \brief Flying-start spawn height (mm) above whatever the ground is at the chosen point,
///   both at startup and on every respawn -- makeSpawnState/makeSpawnStateOnSurface's own
///   fixed offset.
/// \detail Exported so a caller that must reproduce a spawn's z outside this header (e.g. a
///   test) reads the one authoritative number instead of a second copy of it.
inline constexpr double k_spawn_height_above_ground_mm = 10000.0;

/// \brief Builds a fresh spawn `PlayerState` for `loadout` at (`spawn_x`, `spawn_y`) mm: feet
///   `k_spawn_height_above_ground_mm` above the highest surface, full energy/armor,
///   `spawn_hold_remaining_ns = spawn_hold`.
/// \detail Ground height is resolved from `map`, the body starts `k_spawn_height_above_ground_mm`
///   above it (a flying start), energy/armor start full for `loadout.suit`, and `loadout`'s own
///   suit/weapons are copied in verbatim. `current_slot` is set by physics/loadout.hpp's
///   `defaultSpawnSlot(loadout.weapons)` -- the occupied non-melee slot holding the
///   LARGEST-category weapon (sidearm < small < medium < large; ties go to the higher slot index),
///   so a fresh spawn always draws its biggest gun regardless of which slot it sits in -- and every
///   slot's cooldown starts at zero. Also copies `loadout.grenade` (the arm's modular grenade),
///   sets `grenades_ready` to `grenadeCountForSuit(loadout.suit)` (a full pouch), and zeros
///   `grenade_reload_remaining_ns`. Used by the local respawn flow (main thread), the session
///   threads' world composition, and the host's server-side spawn factory.
/// \pre `spawn_hold >= 0 ns`; a negative value is a programming error (assert).
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y,
                           Loadout const& loadout, NanosecondI64 spawn_hold);

/// \brief A fresh spawn body standing on an explicit surface: position (spawn_x, spawn_y,
///   surface_z + k_spawn_height_above_ground_mm), full energy/armor, `loadout`'s weapons with
///   defaultSpawnSlot, cooldowns 0, grenades per suit, `spawn_hold`. No map lookup.
/// \detail `makeSpawnState(map, x, y, loadout, hold)` delegates to this with `surface_z =
///   spawnSurfaceHeight(map, x, y)` -- callers that already know the exact walkable surface (the
///   tutorial director, whose sections sometimes sit under a roof `spawnSurfaceHeight` would
///   otherwise resolve to) pass it directly instead.
/// \pre `spawn_hold >= 0 ns` (assert).
[[nodiscard]] PlayerState makeSpawnStateOnSurface(double spawn_x, double spawn_y, double surface_z,
                                                  Loadout const& loadout, NanosecondI64 spawn_hold);

/// \brief GameConfig::respawn_delay_s as the hold every spawn factory stamps: llround(s * 1e9)
///   ns, 0 for a non-positive delay.
[[nodiscard]] NanosecondI64 spawnHoldFromDelay(double respawn_delay_s);

/// \brief Resolves `bot_team` (GameConfig::bot_team) against `team_count`: in range means
///   that real team, otherwise bots are teamless.
/// \detail spawnBots is dumb about modes, so every call site resolves before handing it a
///   team id.
[[nodiscard]] std::uint8_t resolveBotTeam(int bot_team, std::uint8_t team_count);

/// \brief How far apart (mm, plan-view) spawnBots keeps two bots sharing a side (sameSide) --
///   including every bot at all in a teamless mode, since sameSide then treats every placed point
///   as on the same side.
/// \detail Pure visual non-overlap, not GameConfig::spawn_reservation_distance_m's human
///   separation rule: bots never contend that reservation search, only this fixed local scatter.
///   Not in the plan's own Numbers table (an addition made while implementing spawnBots' doc,
///   which already named it before it was exported).
inline constexpr double k_bot_spawn_separation_mm = 2000.0;

/// \brief `count` bot capsules on team `team_id`, suits cycling light/medium/heavy past 3, each
///   carrying `spawn_hold`.
/// \pre `team_id` is already resolved against the running mode's `team_count` (`resolveBotTeam`) --
///   this function is dumb about modes, and hands `team_id` straight to `selectSpawn` as-is
///   (including 0, "teamless").
/// \detail Each bot's placement is chosen the same way a human's is: a random offset along `slice`
///   (kept near the action for a map with no zone this team may use) fed to
///   server/spawn_select.hpp's `selectSpawn`, which pulls it inside the team's spawn zone
///   (world/map_data.hpp's `SpawnZone`) when the map declares one. `constraint` is forwarded to
///   `selectSpawn` as its clamp plane (`constraint.slice()` when `constraint.clamped()`, else
///   free heading) -- it need not equal `slice` (a caller mid-rebuild may pass the OLD constraint
///   against a NEW slice), but every real call site keeps them in step. `initial_occupied` seeds
///   `selectSpawn`'s own reservation list (e.g. the ego's current position/team, when it has a
///   body -- see `makeWorld`) before any bot in this call is placed; every bot placed after it,
///   whether against `initial_occupied` or an earlier bot in this same call, is kept at least
///   `k_bot_spawn_separation_mm` from a body sharing its own `team_id` -- including every
///   occupied point at all when `team_id == 0` (teamless), since `sameSide` then treats every
///   occupied point as on the same side. Agent ids continue after the ego's (1..N).
[[nodiscard]] std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                                 MovementConstraint const& constraint,
                                                 std::mt19937& rng, int count, std::uint8_t team_id,
                                                 NanosecondI64 spawn_hold,
                                                 std::span<SpawnPoint const> initial_occupied = {});

/// \brief Builds a fresh world: the ego first, then spawnBots' bots (each stamped with
///   `spawn_hold` too), all on one shared slice.
/// \detail `bot_count`/`bot_team` are GameConfig::bots/bot_team, with bot_team already
///   resolved against the mode's team_count. `constraint` is passed straight through to
///   spawnBots (see its own doc) -- this function does not itself set `WorldState::constraint`;
///   every call site does that on the returned world separately.
[[nodiscard]] WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                                   MovementConstraint const& constraint, GameMap const& map,
                                   std::mt19937& bot_rng, int bot_count, std::uint8_t bot_team,
                                   NanosecondI64 spawn_hold);

/// \brief The dedicated headless server -- the `--serve` runnable and the config panel's
///   Serve tab: the PURE authoritative side (no ego, no window; bots + joiners served over
///   UDP -- the first step toward full client/server separation).
/// \detail `session_constraint` is the served session's clamp (default free heading),
///   applied to the world and announced to joiners. `respawn_delay_s`
///   (GameConfig::respawn_delay_s) and `spawn_reservation_distance_m`
///   (GameConfig::spawn_reservation_distance_m) are captured once, like `mode_rules`, and
///   announced the same way (k_session_info) so every joiner's respawn countdown/picker
///   refusal matches. `bots`/`bot_team` (GameConfig::bots/bot_team) are plumbed to spawnBots,
///   with bot_team resolved against mode_rules.team_count here (spawnBots itself is dumb about
///   modes) -- NOT a ModeRules option. Polls `GameHost::takePendingMapChange()` every loop
///   (PLAN-chat-commands' `/map`, run by any joiner): loads the resolved map, composes a fresh
///   bots-only world (spawnBots again, same bots/bot_team/hold) and calls `GameHost::changeMap`,
///   which re-Welcomes every joiner bodiless on it; a load failure is logged and changes
///   nothing. `map`'s own copy is used only to build the FIRST world -- from then on this
///   thread reads its own freshly loaded copy for spawn placement. Blocks forever; terminate
///   the process to stop.
void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                        MovementConstraint session_constraint, ModeRules mode_rules,
                        double respawn_delay_s, double spawn_reservation_distance_m, int bots,
                        int bot_team);

/// \brief Local single-player (with the simulated-ping client path, see session.cpp):
///   hosts the authoritative GameServer in-process and renders either it (ping 0) or a
///   predicting GameClient reconciling over a LoopbackLink.
/// \detail `constraint_buffer` is the movement-mode switch channel (ConstraintRequest
///   above) -- local play only; the host/client threads don't have one. `hit_buffer` is the
///   hit-marker seam (HitConfirmation above). `identity_buffer` is the live name/color
///   update channel (IdentityRequest above). `bots`/`bot_team` (GameConfig::bots/bot_team,
///   NOT a ModeRules option) are resolved against mode_rules.team_count here and plumbed to
///   makeWorld/spawnBots, each stamped with `spawnHoldFromDelay(respawn_delay_s)` --
///   `initial_state`/a respawn's own `RespawnRequest::initial_state` already carry the ego's own
///   hold (main.cpp stamped it), so `respawn_delay_s` here is only what bots need. A
///   `RespawnRequest::reserve_only` request is swallowed exactly like a spectator's (local play
///   has nobody else to reserve against, and no separate reservation state to update).
///   `tutorial` (default `{}`, i.e. no tutorial): when `tutorial.director` is non-null, every
///   loop iteration calls its `beforeTick` (after the constraint/team/suicide requests, before
///   the ego input is applied) and, once `server.tick()` has run, its `afterTick` followed by
///   publishing `tutorial.view_out`. `RespawnRequest` is otherwise unchanged (main.cpp never
///   publishes one while a tutorial runs). `map_name` (the catalogue-relative path, e.g.
///   "maps/cave.fpsmap") is published on `session_info_buffer` at start and again on every
///   `/map` command this session's chat accepts (PLAN-chat-commands): the map/world are
///   reloaded/rebuilt in place (GameServer::resetWorld) and every OTHER `map` argument above is
///   used only to build the FIRST world -- from then on this thread reads its own freshly
///   loaded copy.
void runPhysicsThread(
    std::stop_token stop_token, LatchedInputBuffer* input_buffer,
    SnapshotBuffer<LocalPlayerView>* state_buffer,
    SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
    SnapshotBuffer<RespawnRequest>* respawn_buffer,
    SnapshotBuffer<IdentityRequest>* identity_buffer,
    SnapshotBuffer<ConstraintRequest>* constraint_buffer, SnapshotBuffer<TeamRequest>* team_buffer,
    SnapshotBuffer<SuicideRequest>* suicide_buffer, SnapshotBuffer<ChatRequest>* chat_buffer,
    SnapshotBuffer<std::vector<ChatLineTag>>* chat_lines_buffer,
    SnapshotBuffer<MatchViewState>* match_buffer,
    SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
    SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
    SnapshotBuffer<std::vector<DeployableState>>* deployable_buffer,
    SnapshotBuffer<std::vector<FlagState>>* flag_buffer,
    SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
    SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
    SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
    SnapshotBuffer<NetworkPing>* ping_buffer, SnapshotBuffer<HitConfirmation>* hit_buffer,
    SnapshotBuffer<SessionInfo>* session_info_buffer, SoundQueue* sound_queue,
    LoopQueue* loop_queue, GameMap const* map, std::string map_name, PlayerState initial_state,
    Slice initial_slice, PlayerIdentity local_identity, ModeRules mode_rules,
    double respawn_delay_s, int bots, int bot_team, app::TutorialChannels tutorial = {});

/// \brief Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners over
///   UDP; renders the authoritative world directly (zero self-latency).
/// \detail `constraint_buffer` is the live movement-mode switch (the host owns its clamp,
///   exactly like local play); the change is announced to the joiner. `respawn_delay_s` and
///   `spawn_reservation_distance_m` are captured once (like `mode_rules`) and announced to the
///   joiner alongside the constraint (k_session_info) -- the host's OWN respawn scheduling
///   reads GameConfig::respawn_delay_s directly (app/main.cpp), same as local play.
///   `hit_buffer` is the hit-marker seam (HitConfirmation above). `identity_buffer` is the live
///   name/color update channel (IdentityRequest above): re-applied via
///   GameHost::setLocalIdentity, which re-broadcasts the roster to the joiner. Every
///   `RespawnRequest` updates the host's own promotion-replay memory (what a later duel
///   promotion respawns the ego at), `reserve_only` included -- matching
///   `GameHost::respawnLocal`'s own `m_local_last_spawn_request` (also unconditional) and a
///   joiner's `Joiner::last_spawn_request` (`game_host.cpp`'s `k_spawn_request` handler,
///   likewise unconditional), so a promotion landing right after an M-while-alive re-pick
///   spawns the ego at the LATEST pick, never a stale pre-re-pick one. `session_info_buffer`
///   is published at start (`serve_settings.map_name`) and again on every `/map` command this
///   session's chat accepts (PLAN-chat-commands), alongside `GameHost::changeMap` -- the same
///   channel a joining client already used to learn the served map.
void runHostThread(
    std::stop_token stop_token, LatchedInputBuffer* input_buffer,
    SnapshotBuffer<LocalPlayerView>* state_buffer,
    SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
    SnapshotBuffer<RespawnRequest>* respawn_buffer,
    SnapshotBuffer<IdentityRequest>* identity_buffer,
    SnapshotBuffer<ConstraintRequest>* constraint_buffer, SnapshotBuffer<TeamRequest>* team_buffer,
    SnapshotBuffer<SuicideRequest>* suicide_buffer, SnapshotBuffer<ChatRequest>* chat_buffer,
    SnapshotBuffer<std::vector<ChatLineTag>>* chat_lines_buffer,
    SnapshotBuffer<MatchViewState>* match_buffer,
    SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
    SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
    SnapshotBuffer<std::vector<DeployableState>>* deployable_buffer,
    SnapshotBuffer<std::vector<FlagState>>* flag_buffer,
    SnapshotBuffer<PhysicsTickTiming>* timing_buffer,
    SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
    SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
    SnapshotBuffer<std::vector<SpawnMarkerTag>>* spawn_markers_buffer,
    SnapshotBuffer<HitConfirmation>* hit_buffer, SnapshotBuffer<SessionInfo>* session_info_buffer,
    SoundQueue* sound_queue, LoopQueue* loop_queue, GameMap const* map, PlayerState initial_state,
    Slice initial_slice, PlayerIdentity local_identity, ServeSettings serve_settings,
    std::uint16_t port, MovementConstraint session_constraint, ModeRules mode_rules,
    double respawn_delay_s, double spawn_reservation_distance_m, int bots, int bot_team);

/// \brief Remote client: join a host over UDP, spawn via the bird's-eye picker
///   (server-authoritative), then predict locally + reconcile against snapshots.
/// \detail `hit_buffer` is the hit-marker seam: a client has no per-hit damage events of
///   its own, so the host sends a k_hit_confirm one-shot when the client's shot lands
///   (published as a HitConfirmation on receipt). `identity_buffer` is the live name/color
///   update channel (IdentityRequest above): a change re-sends k_player_info to the host,
///   which re-broadcasts the roster. `team_count_buffer` is the mode's team_count as the
///   server announces it (k_match_state) -- a pure client has no ModeRules of its own, so
///   this is what the team picker must offer from instead of guessing off local config
///   (see ISSUES.md). Every `RespawnRequest` updates this client's own promotion-replay memory
///   unconditionally, `reserve_only` included -- matching `GameHost::respawnLocal`'s
///   `m_local_last_spawn_request` and a joiner's `Joiner::last_spawn_request` (both themselves
///   unconditional), so a promotion landing right after an M-while-alive re-pick replays the
///   LATEST pick, never a stale pre-re-pick one. A server-administered map change
///   (PLAN-chat-commands' `/map`) announces a new SessionInfo::map_name: the predicting client
///   is dropped (a bodiless LocalPlayerView republished immediately) and rebuilt from the fresh
///   k_welcome the host sends the same tick, on the newly reloaded map -- k_welcome may thus
///   arrive more than once per connection (see net/messages.hpp). If that k_session_info/
///   k_welcome pair is lost outright, this thread re-Hellos on the same 500ms cadence the
///   initial handshake uses until one lands -- GameHost::onHello answers an already-admitted
///   peer with a fresh Welcome for its KEPT agent id (never a new one), so recovery never
///   re-joins from scratch.
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<LocalPlayerView>* state_buffer,
                     SnapshotBuffer<std::vector<PlayerState>>* bots_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<IdentityRequest>* identity_buffer,
                     SnapshotBuffer<TeamRequest>* team_buffer,
                     SnapshotBuffer<SuicideRequest>* suicide_buffer,
                     SnapshotBuffer<ChatRequest>* chat_buffer,
                     SnapshotBuffer<std::vector<ChatLineTag>>* chat_lines_buffer,
                     SnapshotBuffer<MatchViewState>* match_buffer,
                     SnapshotBuffer<std::vector<ProjectileState>>* projectile_buffer,
                     SnapshotBuffer<std::vector<Explosion>>* explosion_buffer,
                     SnapshotBuffer<std::vector<DeployableState>>* deployable_buffer,
                     SnapshotBuffer<std::vector<FlagState>>* flag_buffer,
                     SnapshotBuffer<std::vector<PlayerTag>>* roster_buffer,
                     SnapshotBuffer<std::vector<PlayerScore>>* stats_buffer,
                     SnapshotBuffer<std::vector<SpawnMarkerTag>>* spawn_markers_buffer,
                     SnapshotBuffer<SessionInfo>* session_info_buffer,
                     SnapshotBuffer<std::uint8_t>* team_count_buffer,
                     SnapshotBuffer<NetworkPing>* ping_buffer,
                     SnapshotBuffer<HitConfirmation>* hit_buffer, SoundQueue* sound_queue,
                     LoopQueue* loop_queue, GameMap const* map, std::string initial_map_name,
                     std::string host_address, std::uint16_t port, PlayerIdentity local_identity);

}  // namespace unbound
