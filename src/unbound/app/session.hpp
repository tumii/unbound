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
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/session_types.hpp"  // PlayerScore/ChatLineTag/... (SDL-free)
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/rules/spawn_select.hpp"  // SpawnPoint (spawnBots' initial_occupied)
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

// The session layer: the three per-net-role simulation thread mains, plus the
// tiny types they exchange with the render thread. main.cpp keeps only the
// app shell (SDL/ImGui window, input sampling, the render loop); everything
// here is SDL-free, so a session can eventually be driven headlessly. Session
// tuning constants (k_simulated_ping_ms, k_snapshot_hz, client lead, ...) live
// at the top of session.cpp; folding them into GameConfig is tracked in
// ISSUE 26-07-03-00.

/// \brief The k_spawn_request a joining client sends for `respawn`: `loadout = respawn.loadout`,
///   `x_mm` = the initial state's body x (rounded to mm, as toMillimeters), `y_mm` = 0 when
///   `clamped` else the initial state's body y (likewise), `dir_x_milli`/`dir_y_milli` =
///   `lround(direction * 1000)`, `reserve_only` and `hold_until_release` copied.
/// \detail The arm slot of the result is the picked arm weapon for every arm item (grenade,
///   grapple, protector, weapon), so the server's `armWeapon(loadout)` is the player's choice;
///   `initial_state`'s own (possibly cleared) arm slot is never read. Pure.
[[nodiscard]] SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped);

// toRenderVec3i (the render/trail boundary crossing helper) lives in
// common/vec3.hpp, alongside common/units.hpp's other typed->untyped crossings --
// render/suit_render.cpp needs it too, and render must never depend on app.

/// \brief What a serving session advertises to server browsers (the Play tab's query;
///   answered out-of-band at the transport, see UdpChannel::setQueryResponder).
struct ServeSettings {
    std::string server_name;
    std::string map_name;
    int max_players = 8;
    /// Whether joiners may use the 2D slice view (false for `server_clamp = "no_slice"`);
    /// handed to GameHost::setSliceViewAllowed and the listen host's own SessionInfo.
    bool slice_view_allowed = true;
    /// The served session's replay recording: auto-record, fidelity, ring
    /// (ignored by runDedicatedServer, which has no ring) and the replays directory.
    replay::Settings replay;
};

/// \brief Whether `event` confirms the LOCAL player's own shot landed on someone else --
///   source is `local_agent_id`, it isn't self-damage (source_owner == target_agent, e.g. a disc
///   jump catching its own blast), and it actually removed hitpoints (`amount > 0`) -- a
///   zero-amount event (a shock hit forcing a flag drop on an empty-energy target)
///   confirms no hit.
/// \detail Pure; the session loops call it once per tick's damage events to decide whether
///   to publish a HitConfirmation.
bool isLocalConfirmedHit(DamageEvent const& event, std::uint64_t local_agent_id);

/// \brief One explosion the look-ahead sound lead predicts within its window: the
///   detonating projectile's stable id and how many ticks past "now" it lands, so the
///   caller can stamp the sound at the true future wall-clock time.
/// \detail Carries the weapon + blast position too, so the pre-scheduled sound has the same
///   timbre and placement the authoritative detonation would.
struct PredictedExplosion {
    std::uint64_t projectile_id = 0;
    int ticks_ahead = 0;
    weapon::WeaponType weapon =
        weapon::WeaponType::k_none;  ///< the blast's (`ExplosionEvent::weapon`)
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

/// \brief One `WorldInput` for `agents` where the entry whose `AgentSpawn::agent_id` equals
///   `ego_agent_id` carries `ego_input` and every other agent gets a default (no-op) input (its
///   `select_slot` is empty, so it never switches).
/// \detail Matches by id, never by position (see `SessionViewBuilder::setWorld`'s own doc,
///   app/session_view.hpp, for the same rule over the published view) --
///   `produceAuthoritativeSounds`'s look-ahead copy needs the ego's real fire/aim/slot applied to
///   the EGO's own body even when a bot or a joiner sits ahead of it in `agents` (a bot death
///   pruning an earlier index, a joiner appended after construction), not to whichever agent
///   happens to be first. Pure.
[[nodiscard]] WorldInput heldInputForEgo(std::span<PlayerState const> agents,
                                         std::uint64_t ego_agent_id,
                                         PlayerInputState const& ego_input);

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
///   suit/weapons are copied in verbatim. `current_slot` is set by unbound/game/loadout.hpp's
///   `defaultSpawnSlot(loadout.weapons)` -- the occupied non-melee slot holding the
///   LARGEST-category weapon (sidearm < small < medium < large; ties go to the higher slot index),
///   so a fresh spawn always draws its biggest gun regardless of which slot it sits in -- and every
///   slot's cooldown starts at zero. `magazine_rounds[i]` is stamped to
///   `magazineRounds(loadout.weapons[i])` (0 for a non-magazine weapon) and
///   `magazine_reload_remaining` starts all-zero. Also sets `arm_weapon = armWeapon(loadout)` (the
///   arm slot, or `weapon::k_default_arm_throw` for an empty one) and `arm_item =
///   armItemForWeapon(arm_weapon)`; `weapons[k_arm]` stays occupied only while that item is
///   `k_weapon` (emptied otherwise). Sets `arm.items_ready` to `armCapacity(loadout.suit,
///   arm_item)` (a full pouch), and zeros
///   `arm.refill_remaining_ns`. Every respawn into a world that can still hold the agent's placed
///   items goes through GameServer::resetAgent, which trims the pouch by the owner's live placed
///   mines or marker turrets; the other paths (the offline local respawn, `makeWorld`, bots)
///   start in worlds where the agent owns nothing, so the full pouch stands. Used by the local
///   respawn flow (main thread), the session threads' world composition, and the host's server-side
///   spawn factory. Delegates to `makeSpawnStateOnSurface` below, so it carries the same guarantee:
///   `last_damage` and `last_shield_block` (state/agent.hpp) start unset on every fresh spawn,
///   never inherited from a previous life.
/// \pre `spawn_hold >= 0 ns`; a negative value is a programming error (assert). `loadout.suit` is
///   a valid suit (`< suit::SuitType::k_count`, see suit::describe).
/// \todo ISSUE 26-08-04-12 Local-play respawn path: spawn rules, bot pouches, rebuild timing
PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y,
                           Loadout const& loadout, NanosecondI64 spawn_hold);

/// \brief A fresh spawn body standing on an explicit surface: position (spawn_x, spawn_y,
///   surface_z + k_spawn_height_above_ground_mm), full energy/armor, `loadout`'s weapons with
///   defaultSpawnSlot, cooldowns 0, magazines stamped full per weapon, grenades per suit,
///   `spawn_hold`. No map lookup.
/// \detail `makeSpawnState(map, x, y, loadout, hold)` delegates to this with `surface_z =
///   spawnSurfaceHeight(map, x, y)` -- callers that already know the exact walkable surface pass
///   it directly instead. Builds the returned `PlayerState` by default-
///   constructing then filling only the fields this doc names -- so every field it does NOT name,
///   including `last_damage` and `last_shield_block` (state/agent.hpp), starts at its
///   default-constructed `nullopt`: a respawned body never carries a shield-regen gate or a
///   shield-flash timestamp over from whatever its previous life last held.
/// \pre `spawn_hold >= 0 ns` (assert); `loadout.suit` is a valid suit (`<
/// suit::SuitType::k_count`).
/// \todo ISSUE 26-09-02-06 App tidy-up: fold the spawn helper
[[nodiscard]] PlayerState makeSpawnStateOnSurface(double spawn_x, double spawn_y, double surface_z,
                                                  Loadout const& loadout, NanosecondI64 spawn_hold);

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
inline constexpr double k_bot_spawn_separation_mm = 2000.0;

/// \brief One body per `roster` entry, with the entry's agent_id, team and suit
///   (defaultLoadout(suit)), each carrying `spawn_hold`, in roster order.
/// \pre Every entry's team is already resolved against the running mode (resolveBotTeam) --
///   this function is dumb about modes, and hands each team straight to `selectSpawn` as-is
///   (including 0, "teamless").
/// \detail Each bot's placement is chosen the same way a human's is: a random offset along `slice`
///   (kept near the action for a map with no zone this team may use) fed to
///   rules/spawn_select.hpp's `selectSpawn`, which pulls it inside the team's spawn zone
///   (world/map_data.hpp's `SpawnZone`) when the map declares one. `constraint` is forwarded to
///   `selectSpawn` as its clamp plane (`constraint.slice()` when `constraint.clamped()`, else
///   free heading) -- it need not equal `slice` (a caller mid-rebuild may pass the OLD constraint
///   against a NEW slice), but every real call site keeps them in step. `initial_occupied` seeds
///   `selectSpawn`'s own reservation list (e.g. the ego's current position/team, when it has a
///   body -- see `makeWorld`) before any bot in this call is placed; every bot placed after it,
///   whether against `initial_occupied` or an earlier entry in this same call, is kept at least
///   `k_bot_spawn_separation_mm` from a body sharing its own team -- including every occupied
///   point at all when its team is 0 (teamless), since `sameSide` then treats every occupied
///   point as on the same side. An empty roster yields no bots.
[[nodiscard]] std::vector<PlayerState> spawnBots(GameMap const& map, Slice const& slice,
                                                 MovementConstraint const& constraint,
                                                 std::mt19937& rng,
                                                 std::span<BotEntry const> roster,
                                                 NanosecondI64 spawn_hold,
                                                 std::span<SpawnPoint const> initial_occupied = {});

/// \brief Builds a fresh world: the ego first, then spawnBots' bots for `roster` (each stamped
///   with `spawn_hold` too), all on one shared slice.
/// \detail `roster` is the session's bot roster, its teams already resolved against the mode's
///   team_count. The ego's position and team seed spawnBots' occupied set. `constraint` is passed
///   straight through to spawnBots (see its own doc) -- this function does not itself set
///   `SessionRules::constraint`; every call site does that on the returned world separately.
[[nodiscard]] WorldState makeWorld(PlayerState const& ego, Slice const& slice,
                                   MovementConstraint const& constraint, GameMap const& map,
                                   std::mt19937& bot_rng, std::span<BotEntry const> roster,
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
///   modes) -- NOT a ModeRules option; they seed the session's bot roster
///   (seedBotRoster(bots, bot_team clamped to [0, k_max_teams], k_ego_agent_id + 1)); every
///   rebuild places each entry on resolveBotTeam(its requested team, the running team_count),
///   and the roster keeps the requested team. Drains
///   `GameHost::takePendingCommands()` every loop and executes each command (run by
///   any joiner): `/map` loads the resolved map, composes a fresh bots-only world from the
///   roster and calls `GameHost::changeMap`, which re-Welcomes every joiner bodiless on it (a
///   load failure is logged, answered privately to the sender and changes nothing); `/restart`
///   and `/mode` rebuild on the active map the same way (`/mode` first applies rulesFor(kind)
///   keeping the configured friendly_fire and flag_return_s, with `ctf_overtime_min`
///   (GameConfig::ctf_overtime_min) as overtime_min when the new mode is ctf, and finishes with
///   `GameHost::resetTeamsForNewMode`); `/bot spawn` places and adds bots (GameHost::addBot) and
///   appends them to the roster, but never past k_max_bots: when the roster fills up first, only
///   the bots that fit are added and the sender privately gets "bot limit is 32 (<n> present)"
///   with n the roster size before the command; `/kick`, `/spec` and `/team` go through
///   `GameHost::kickAgent`/`forceSpectate`/`forceTeam` (a bot's `/team` is a kick plus one
///   same-suit bot on the new team). `GameHost::setCommandSessionFacts` is refreshed after every
///   roster or map change. `map`'s own copy is used only to build the FIRST world -- from then on
///   this thread reads its own freshly loaded copy for spawn placement. Blocks forever; terminate
///   the process to stop. `upnp_enabled` (GameConfig::upnp) starts a HostPortMapping right
///   after `port` is bound; since this function only returns by
///   process termination, that mapping is released on a clean stop but not on a kill/Ctrl-C
///   (there is no signal handler on this path today) -- it then simply expires with its lease.
///   Replay recording: a server-role replay::RecordingSession over
///   `serve_settings.replay` with `ring` forced off. GameHost::setRecordFeed(true) runs before the
///   first tick; `beginMap(<stem of serve_settings.map_name>)` runs before the loop (so
///   `record_on_start` opens the first file, and "[serve] recording replays to <dir> (<fidelity>)"
///   is logged at start-up) and again after every `/map` that loaded; after every tick,
///   `serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed())`. `/restart` and
///   `/mode` keep the file. A RecordCommand starts recording ("recording to <name>", or
///   "recording failed: <what>") or stops it ("saved <name>"; nothing when idle), answered
///   privately to its sender and logged as "[serve] <line>". GameHost::setRecordingStatus is set
///   at start and after every executed command. A file that cannot be created is logged as
///   "[serve] recording failed: <what>" and leaves recording off.
void runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                        MovementConstraint session_constraint, ModeRules mode_rules,
                        std::int32_t ctf_overtime_min, double respawn_delay_s,
                        double spawn_reservation_distance_m, int bots, int bot_team,
                        bool upnp_enabled);

/// \brief Local single-player (with the simulated-ping client path, see session.cpp):
///   hosts the authoritative GameServer in-process and renders either it (ping 0) or a
///   predicting GameClient reconciling over a LoopbackLink.
/// \detail `constraint_buffer` is the movement-mode switch channel (ConstraintRequest
///   above) -- local play only; the host/client threads don't have one. The hit-marker seam
///   (HitConfirmation) and the ping/timing/roster/stats/chat/match/session-info values are
///   `SessionViewBuilder` fields, published together on
///   `session_view_buffer`. `identity_buffer` is the live name/color
///   update channel (IdentityRequest above). `bots`/`bot_team` (GameConfig::bots/bot_team,
///   NOT a ModeRules option) are resolved against mode_rules.team_count here and plumbed to
///   makeWorld/spawnBots, each stamped with `spawnHoldFromDelay(respawn_delay_s)` --
///   `initial_state`/a respawn's own `RespawnRequest::initial_state` already carry the ego's own
///   hold (main.cpp stamped it), so `respawn_delay_s` here is only what bots need. A
///   `RespawnRequest::reserve_only` request is swallowed exactly like a spectator's (local play
///   has nobody else to reserve against, and no separate reservation state to update).
///   A respawn rebuilds the world and the GameServer; the ego's arm pouch is carried across it:
///   the rebuilt ego's `arm.items_ready`/`arm.refill_remaining_ns` are the old server's
///   `carriedPouchFor(k_ego_agent_id, initial_state.suit_type, initial_state.arm.item)` when that
///   is engaged (full otherwise), so dying does not refill the pouch. The rebuilt ego carries
///   `RespawnRequest::hold_until_release` as its `spawn.hold_until_release`; the
///   state a duel promotion replays does not.
///   `tutorial` (default `{}`, i.e. no tutorial): when `tutorial.director` is non-null, every
///   loop iteration calls its `beforeTick` (after the constraint/team/suicide requests, before
///   the ego input is applied) and, once `server.tick()` has run, its `afterTick` followed by
///   `SessionViewBuilder::setTutorial(tutorial.director->view())` -- so the published
///   `SessionView::tutorial` is how the render thread learns the director's view; there is no
///   separate buffer for it. `RespawnRequest` is otherwise unchanged (main.cpp never
///   publishes one while a tutorial runs). `map_name` (the catalogue-relative path, e.g.
///   "maps/cave.fpsmap") is published via `SessionViewBuilder::setSession` at start and again on
///   every
///   `/map` command this session's chat accepts: the map/world are
///   reloaded/rebuilt in place (GameServer::resetWorld) and every OTHER `map` argument above is
///   used only to build the FIRST world -- from then on this thread reads its own freshly
///   loaded copy. Server commands run here too, against the in-process
///   GameServer: the bot roster (seeded from `bots`/`bot_team`) is what every makeWorld/spawnBots
///   call places, `/restart` and `/mode` rebuild the bots-only world on the active map through
///   GameServer::resetWorld (`/mode` also applies rulesFor(kind) with the configured
///   friendly_fire/flag_return_s, overtime_min = `ctf_overtime_min` for ctf, and moves the ego to
///   spectators), `/bot spawn` adds bots (capped at k_max_bots as runDedicatedServer describes),
///   `/kick` removes a bot, `/spec` and `/team` move the ego (a forced move: a private "you were
///   moved ..." line and `forced_team_moves` incremented) or replace a bot with a same-suit bot on
///   the new team. Local play does not record replays: a `/record` line that runChatCommand
///   accepts (`start` or `stop`, yielding a RecordCommand) is answered with the single line "local
///   play does not record" instead of its reply, and nothing is executed; `/record`'s other
///   replies (status, usage, "not recording", "already recording") are shown unchanged.
///   `time_scale_buffer` (nullable: `nullptr` runs at the
///   default scale, exactly the pacing without a time scale): read once per loop iteration, at
///   the top. While `paused`, no tick runs, nothing is consumed and only a new live profile is
///   published (no respawn, command, chat or tutorial handling, no input consume, and the
///   `SessionView` is republished only to carry a newly taken live profile -- see `profile` below;
///   on entering the pause one SoundScene {tape {0, the thread's sound epoch}, now, no loops} is
///   published: every loop releases at once and playing one-shots hold silent until the next tick's
///   scene resumes them) and the loop polls every 10 ms of wall time; otherwise one tick runs per
///   `tickWallPeriodNs(scale, 10 ms)` of wall time. A change of scale (`percent` or `paused`)
///   restarts the pacing from now (no catch-up burst). The simulation itself (`stepWorld`, tick
///   length) is unaffected. The thread's sound epoch is the steady_clock ns taken once at thread
///   start; every live scene and the pause scene carry it as their tape epoch, and every live
///   scene's tape rate is 1 at any time-scale percent. `spawn_release_buffer`
///   (nullable: `nullptr` means no SPAWN NOW): each new request (request_id 0 and repeats ignored)
///   calls `GameServer::releaseSpawnHold(k_ego_agent_id)` between ticks. Local play shows no
///   kill-cam (`SessionView::killcam` stays inactive). Every server
///   match event that `app::localDeathCause(event, k_ego_agent_id, <suicide pending>)` classifies
///   counts one more `SessionView::local_death` with that cause; a suicide request whose
///   `GameServer::killAgent` returned true is pending until the next such kill or the ego's next
///   fresh body.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.requests`
///   (iteration start to the input consume), with a simulated ping `session.client_reconcile` (the
///   snapshot receive loop) and `session.client_predict` (the predict loop), `session.server_tick`
///   (`GameServer::tick`, with the nine `sim.*` children from recordStepTiming), `session.publish`
///   (the tick-budget warning through the view publish); a paused iteration holds only
///   `session.requests` and republishes the view only when it takes a new live profile. Its
///   live(k_live_window_ns, k_live_history_frames) goes to SessionView::session_profile after the
///   first frame and then whenever k_live_publish_period_ns of wall time have passed since the last
///   publish. Null: no profiling, session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. GameServer::admitVoiceCall(k_ego_agent_id, call) decides: k_said
///   publishes voiceChatLine of VoiceDelivery{k_ego_agent_id, call} through publishChatLine and
///   pushes its voiceLineSound over the server's agents to `sound_queue`; k_rate_limited publishes
///   GameServer::voiceBlockedLine(wait_ns) as a k_server_chat_agent_id chat line; k_refused does
///   nothing.
void runPhysicsThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                      SnapshotBuffer<SessionView>* session_view_buffer,
                      SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      SnapshotBuffer<IdentityRequest>* identity_buffer,
                      SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                      SnapshotBuffer<TeamRequest>* team_buffer,
                      SnapshotBuffer<SuicideRequest>* suicide_buffer,
                      SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                      SoundSceneQueue* scene_queue, GameMap const* map, std::string map_name,
                      PlayerState initial_state, Slice initial_slice, PlayerIdentity local_identity,
                      ModeRules mode_rules, std::int32_t ctf_overtime_min, double respawn_delay_s,
                      int bots, int bot_team, app::TutorialChannels tutorial = {},
                      SnapshotBuffer<app::TimeScale> const* time_scale_buffer = nullptr,
                      SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer = nullptr,
                      profile::ThreadProfile* profile = nullptr,
                      SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr);

/// \brief Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners over
///   UDP; renders the authoritative world directly (zero self-latency).
/// \detail `constraint_buffer` is the live movement-mode switch (the host owns its clamp,
///   exactly like local play); the change is announced to the joiner. `respawn_delay_s` and
///   `spawn_reservation_distance_m` are captured once (like `mode_rules`) and announced to the
///   joiner alongside the constraint (k_session_info) -- the host's OWN respawn scheduling
///   reads GameConfig::respawn_delay_s directly (app/main.cpp), same as local play.
///   The hit-marker seam (HitConfirmation) is a `SessionViewBuilder` field, published on
///   `session_view_buffer` like everything else this thread publishes. `identity_buffer` is the
///   live name/color update channel (IdentityRequest above): re-applied via
///   GameHost::setLocalIdentity, which re-broadcasts the roster to the joiner. Every
///   `RespawnRequest` updates the host's own promotion-replay memory (what a later duel
///   promotion respawns the ego at), `reserve_only` included -- matching
///   `GameHost::respawnLocal`'s own `m_local_last_spawn_request` (also unconditional) and a
///   joiner's `Joiner::last_spawn_request` (`game_host.cpp`'s `k_spawn_request` handler,
///   likewise unconditional), so a promotion landing right after an M-while-alive re-pick
///   spawns the ego at the LATEST pick, never a stale pre-re-pick one. The body handed to
///   `GameHost::respawnLocal` carries `RespawnRequest::hold_until_release`; the
///   remembered promotion state does not. The session info
///   (`serve_settings.map_name`) is published via `SessionViewBuilder::setSession` at start and
///   again on every `/map` command this session's chat accepts, alongside
///   `GameHost::changeMap` -- the same view a joining client learns the served map from.
///   Every server command executes here exactly as runDedicatedServer
///   describes, over the same roster; a forced `/spec` or `/team` of the host's own ego
///   increments `LocalPlayerView::forced_team_moves`, and `/mode` republishes the new team_count.
///   `upnp_enabled` (GameConfig::upnp) starts a HostPortMapping right after `port` is bound:
///   window close (`stop_token` requested) releases the mapping
///   before this function returns.
///   Replay recording as runDedicatedServer describes (log tag "net"), over
///   `serve_settings.replay` including its ring, with k_ego_agent_id as the recorded viewer. Each
///   new `replay_buffer` request (nullable: `nullptr` means no replay keys; request_id 0 and
///   repeats are ignored) toggles recording (stop when recording, else start at the configured
///   fidelity) or saves the ring, the result line ("recording to <name>", "saved <name>",
///   "recording failed: <what>", or the ring's own refusal such as "replay ring is off") going to
///   the host's own chat and the console. `SessionView::replay_status` is published every tick.
///   Live spooling: with `live_buffer` in the replay settings the recording
///   session keeps the whole map as a k_low live buffer. Every iteration that publishes ends by
///   stepping a live/spooled state (`nextSpoolState` over the live reader's start, the buffer's
///   head `liveHead()` and the wall time since the previous step) with the newest
///   `playback_commands` entry (nullable: `nullptr` means no playback keys; request_id 0 and
///   repeats are no command), "watching" being the published local view's own bodiless
///   k_watching. Live: the live view is published as before, with an active PlaybackView
///   `{live, at_live, start = reader start, end = position = head, 100 %, not paused}` while
///   watching with a buffer, inactive otherwise. Spooled: the live reception, simulation and
///   recording keep running, but the live view is not published and its loops and the sounds of
///   every iteration that ends spooled (the one entering it included) are dropped; instead a copy
///   of the live view taken on entering is filled by a SpoolPublisher from the live reader at the
///   clock's position (live, not at live), keeps the live forced team moves, mode changes, replay
///   status, ping, connect progress, session profile, session info and team count, and is
///   published. Returning to live republishes the live view the same iteration, plays that
///   iteration's sounds under the new live epoch and resets its rounds (to a round_epoch above the
///   spooled view's). Kill-cam: each new `spawn_release_buffer` request (nullable; request_id 0 and
///   repeats ignored) calls `GameHost::releaseLocalSpawnHold` and leaves a running kill-cam.
///   Every server match event that `app::localDeathCause(event,
///   k_ego_agent_id, <suicide pending>)` classifies counts one more `SessionView::local_death`
///   with that cause (published live and spooled); a suicide request this thread applied
///   (`GameHost::killLocal` returned true) is pending until the next such kill or the ego's next
///   fresh body. With `kill_cam`, such a kill whose `app::killCamViewer` exists and whose lead
///   `app::killCamLead(spawnHoldFromDelay(respawn_delay_s))` is positive starts a kill-cam at the
///   live buffer's head (`liveHead()` after the tick that recorded the kill) on the same
///   iteration's publish, when the buffer exists and has the viewer's body at the kill-cam's start
///   (max(buffer start, death - lead)) or at the death (no kill-cam otherwise). A kill-cam is a
///   spooled state (`startKillCam` with that lead, see nextSpoolState) that ignores "watching";
///   the newest new `killcam_requests` entry (nullable) interacts with it (k_interact) or leaves
///   it for live (k_skip); while it is spooled the published view carries the live local player
///   (`SessionViewBuilder::setLocalPlayer`: body, hold, SPAWN NOW readiness, bodiless kind, team)
///   over the replayed world. `SessionView::killcam` is active exactly while a kill-cam is
///   spooled (with the viewer and the cause), and its `ends` counts the kill-cams that ended on
///   their own.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.requests`
///   (iteration start to the input consume), `session.poll` (`GameHost::poll` and the pending
///   commands), `session.server_tick` (`GameHost::tick`, with the nine `sim.*` children from
///   recordStepTiming), `session.record` (the recording session's server tick), `session.publish`
///   (from there through the view publish). Its live(k_live_window_ns, k_live_history_frames) goes
///   to SessionView::session_profile after the first frame and then whenever
///   k_live_publish_period_ns of wall time have passed since the last publish. Null: no profiling,
///   session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. It goes to GameHost::postLocalVoiceCall; every iteration, each
///   VoiceDelivery of GameHost::takeLocalVoiceLines publishes voiceChatLine through publishChatLine
///   and pushes its voiceLineSound over the host's agents to the live spool's sounds.
void runHostThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                   SnapshotBuffer<SessionView>* session_view_buffer,
                   SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   SnapshotBuffer<IdentityRequest>* identity_buffer,
                   SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                   SnapshotBuffer<TeamRequest>* team_buffer,
                   SnapshotBuffer<SuicideRequest>* suicide_buffer,
                   SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                   SoundSceneQueue* scene_queue, GameMap const* map, PlayerState initial_state,
                   Slice initial_slice, PlayerIdentity local_identity, ServeSettings serve_settings,
                   std::uint16_t port, MovementConstraint session_constraint, ModeRules mode_rules,
                   std::int32_t ctf_overtime_min, double respawn_delay_s,
                   double spawn_reservation_distance_m, int bots, int bot_team, bool upnp_enabled,
                   SnapshotBuffer<ReplayRequest>* replay_buffer,
                   SnapshotBuffer<PlaybackCommand> const* playback_commands,
                   SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                   SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                   profile::ThreadProfile* profile = nullptr,
                   SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr);

/// \brief Remote client: join a host over UDP, spawn via the bird's-eye picker
///   (server-authoritative), then predict locally + reconcile against snapshots.
/// \detail The hit-marker seam: a client has no per-hit damage events of its own, so the host
///   sends a k_hit_confirm one-shot when the client's shot lands, published as a
///   `SessionViewBuilder::setHit` HitConfirmation on receipt, and played as
///   hitConfirmSoundEvent(decodeHitConfirm(...)): the ka-tching for a midair the host decided,
///   the pling otherwise. `identity_buffer` is the live
///   name/color update channel (IdentityRequest above): a change re-sends k_player_info to the
///   host, which re-broadcasts the roster. `SessionView::team_count` is the mode's team_count as
///   the server announces it (k_match_state) -- a pure client has no ModeRules of its own, so
///   this is what the team picker must offer from instead of guessing off local config.
///   Each new `RespawnRequest` (a request_id not seen before) is sent to the
///   host as the k_spawn_request `spawnRequestFor(respawn, clamped)` with `clamped` = no
///   session constraint announced yet, or the announced one is clamped: the loadout, arm slot
///   included, comes from `respawn.loadout`, never from `respawn.initial_state`, so the
///   joiner's agent on the host carries the picked arm weapon. Every `RespawnRequest` updates this
///   client's own promotion-replay memory unconditionally, `reserve_only` included -- matching
///   `GameHost::respawnLocal`'s `m_local_last_spawn_request` and a joiner's
///   `Joiner::last_spawn_request` (both themselves unconditional), so a promotion landing right
///   after an M-while-alive re-pick replays the LATEST pick, never a stale pre-re-pick one; the
///   replayed request never asks for `hold_until_release`. A
///   server-administered map change (`/map`) announces a new
///   SessionInfo::map_name: the predicting client is dropped (a bodiless LocalPlayerView
///   republished immediately) and rebuilt from the fresh k_welcome the host sends the same tick, on
///   the newly reloaded map -- k_welcome may thus arrive more than once per connection (see
///   net/messages.hpp). If that k_session_info/ k_welcome pair is lost outright, this thread
///   re-Hellos on the same 500ms cadence the initial handshake uses until one lands --
///   GameHost::onHello answers an already-admitted peer with a fresh Welcome for its KEPT agent id
///   (never a new one), so recovery never re-joins from scratch. A k_welcome whose map generation
///   differs from the one this client holds is adopted as a map change even when
///   SessionInfo::map_name did not change (`/restart`, `/mode`, `/map` of the current map): it
///   bypasses the staleness guard and rebuilds the reconstructor, explosion feed and mine edges
///   as a map change does. A `k_team_assigned` with `forced` set updates the published team and
///   increments `LocalPlayerView::forced_team_moves`; a `k_join_refused` prints "kicked by the
///   server" for k_kicked ("the server is full" otherwise) and ends the session.
///   Replay recording: a client-role replay::RecordingSession over
///   `replay_settings`. Every main-loop iteration starts with `clientTick()` (the handshake loop
///   does not tick, so everything received while connecting is recorded at recording time 0);
///   every datagram received (the main loop: every unwrapped one) goes to `clientMessage` before
///   it is dispatched; the handshake's Welcome and every adopted main-loop k_welcome set the
///   viewer to its agent id (`clientViewer`), or clear it (`clearClientViewer`) when the id is
///   k_unspawned_agent_id; after the predict
///   steps, `clientOwnTick(<their controls>, <their actions>)` (empty while the connection is
///   lost); the presented world (predicted agents, reconstructed remote projectiles, own predicted
///   shots, the explosion feed) goes to `clientWorld` just before it is published, so an
///   iteration without a client (awaiting a map Welcome) records no world. A k_session_info whose
///   map_name differs from the last one begins a map (`beginMap(stemOfMapPath(map_name))`; the
///   first announced map begins the first). Each new `replay_buffer` request (nullable, as for
///   runHostThread) acts as on the host, its line printed as "[replay] <line>" ("[replay] no map
///   announced yet" before any map). `SessionView::replay_status` is published every iteration
///   that publishes a world. After the remote reconstructor's last step of the iteration, the
///   iteration's own predicted bounces (`PredictedTick::bounces`, in predict order) then the
///   `RemoteProjectileReconstructor::bounces()` of every `step` call of the iteration (in step
///   order) go to `clientMessage` as record-only k_bounce k_game_events datagrams
///   (`bounceNetEvents`, at most k_max_game_events_per_message each, stamped with the adopted map
///   generation); none when both are empty; nothing is sent to the host; recorded while spooled
///   as well. The live buffer (below) is cleared (`clearLive`) by the k_welcome
///   that ends a declared connection loss (a reconnect), and by a new map stem (beginMap).
///   Live spooling: with `live_buffer` in the replay settings the recording
///   session keeps the whole map as a k_low live buffer. Every iteration that publishes ends by
///   stepping a live/spooled state (`nextSpoolState` over the live reader's start, the buffer's
///   head `liveHead()` and the wall time since the previous step) with the newest
///   `playback_commands` entry (nullable: `nullptr` means no playback keys; request_id 0 and
///   repeats are no command), "watching" being the published local view's own bodiless
///   k_watching. Live: the live view is published as before, with an active PlaybackView
///   `{live, at_live, start = reader start, end = position = head, 100 %, not paused}` while
///   watching with a buffer, inactive otherwise. Spooled: the live reception, simulation and
///   recording keep running, but the live view is not published and its loops and the sounds of
///   every iteration that ends spooled (the one entering it included) are dropped; instead a copy
///   of the live view taken on entering is filled by a SpoolPublisher from the live reader at the
///   clock's position (live, not at live), keeps the live forced team moves, mode changes, replay
///   status, ping, connect progress, session profile, session info and team count, and is
///   published. Returning to live republishes the live view the same iteration and resets its
///   rounds (to a round_epoch above the spooled view's). A k_session_info received while spooled
///   updates the live view without publishing it. Kill-cam as on the host, with these differences:
///   a new `spawn_release_buffer` request (while the connection is not lost) sends k_spawn_release
///   through the reliable stream; the deaths are counted and the kill-cam triggered by a received
///   k_match_event that `app::localDeathCause(event, <this client's agent id>, <suicide pending>)`
///   classifies (never while the id is k_unspawned_agent_id), the lead from the session's announced
///   `SessionInfo::respawn_delay_s`, starting at the buffer's head when it arrives; a suicide is
///   pending from the moment its k_suicide_request is sent; the viewer is shown as this client's
///   snapshots had it.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.receive`
///   (the receive loop with its snapshot applies), `session.client_predict` (the predict step),
///   `session.publish` (from there through the view publish). Its live(k_live_window_ns,
///   k_live_history_frames) goes to SessionView::session_profile after the first frame and then
///   whenever k_live_publish_period_ns of wall time have passed since the last publish. Null: no
///   profiling, session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. It is sent as a reliable k_voice_call; each received k_voice_line
///   publishes voiceChatLine through publishChatLine and pushes its voiceLineSound over the
///   client's current world agents to the live spool's sounds.
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<IdentityRequest>* identity_buffer,
                     SnapshotBuffer<TeamRequest>* team_buffer,
                     SnapshotBuffer<SuicideRequest>* suicide_buffer,
                     SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue, GameMap const* map, std::string initial_map_name,
                     std::string host_address, std::uint16_t port, PlayerIdentity local_identity,
                     SnapshotBuffer<ReplayRequest>* replay_buffer, replay::Settings replay_settings,
                     SnapshotBuffer<PlaybackCommand> const* playback_commands,
                     SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                     SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                     profile::ThreadProfile* profile = nullptr,
                     SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr);

}  // namespace unbound
