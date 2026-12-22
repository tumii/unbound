/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/session/render_smoothing.hpp"
#include "src/unbound/session/round_ledger.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

// The SessionViewBuilder the three thread mains fill and publish as one SessionView
// (shell/session_datums.hpp) per tick.
namespace unbound {

/// \brief Accumulates the pieces a thread main knows and publishes one consistent SessionView.
/// \detail `setWorld` splits the world by `local_agent_id` exactly as `publishWorld` did (id
///   match, never vector front; render-only displacements from a RenderSmoothing applied to the
///   published copies);
///   the rarely-changing vectors keep their previous shared_ptr until set again. `publish` copies
///   the current view into a fresh shared_ptr. Not thread-safe; one builder per producing thread.
class SessionViewBuilder {
   public:
    /// \brief Splits `world` into the locally-controlled agent (`local_agent_id`, matched by id,
    ///   never the vector's front) and everyone else, republishes the world-derived vectors
    ///   (`others`/`projectiles`/`explosions`/`deployables`/`flags`) as fresh shared_ptrs with
    ///   `smoothing` applied to the published copies, and sets `SessionView::constraint` to
    ///   `effectiveConstraint(world)`.
    /// \detail `smoothing` displaces published copies only; `world` is never changed. Positions
    ///   are whole mm, added with exactLengthFromMm per axis.
    ///   - Local agent, when `world` holds it (`local.has_body`): `smoothing.ego.position_mm` is
    ///     added to `live.body.position` and `smoothing.ego.prev_position_mm` to
    ///     `live.body.prev_position`. Its `look.aim_target` is not moved.
    ///   - What the local agent carries, with the same ego offset and only while it has a body:
    ///     every projectile with `live.motion == k_attached` and `live.attached_agent ==
    ///     local_agent_id` (`live.position` by `position_mm`, `live.prev_position` by
    ///     `prev_position_mm`); every flag with `live.phase == k_carried` and `live.holder ==
    ///     local_agent_id` (`live.position` by `position_mm`); and the `live.grapple.anchor` of
    ///     every other published agent whose grapple phase is `k_attached` with `target ==
    ///     k_agent` and `target_id == local_agent_id` (by `position_mm`). The local agent's own
    ///     grapple anchor is never moved, in any phase.
    ///   - Every other published projectile whose `spawn.id` has an entry in `smoothing.rounds`
    ///     and whose `live.motion == k_free`: `live.position` by the entry's `position_mm`,
    ///     `live.prev_position` by its `prev_position_mm`. A round in any other motion
    ///     (`k_stuck`, `k_attached`, `k_hover`) ignores its `rounds` entry; one attached to the
    ///     local agent takes the ego offset as above. `spawn.origin` is never moved. Entries
    ///     naming no published projectile are ignored.
    ///   - Every other published agent whose agent_id has an entry in `smoothing.agents`: its
    ///     `live.body.position` by the entry's `position_mm`, `live.body.prev_position` by its
    ///     `prev_position_mm`, and what it carries by the same rule and fields as the local agent
    ///     (rounds `k_attached` to it, the flag it carries, `k_attached`/`k_agent` rope anchors of
    ///     any published agent, the local one included, hooked onto it). Its own grapple anchor
    ///     is never moved, in any phase. A round attached to such an agent takes that agent's
    ///     offset and ignores its `rounds` entry. An entry for `local_agent_id` is ignored (the
    ///     local agent takes `smoothing.ego`).
    ///   - Every other published agent whose agent_id has an entry in `smoothing.looks`:
    ///     `live.look.view_yaw`/`view_pitch` become the entry's `yaw`/`pitch` and
    ///     `live.look.aim_target` is cleared, so weaponAimOf poses its gun and laser along the
    ///     drawn angles. An entry for `local_agent_id` is ignored. Nothing else of the look
    ///     changes (`laser_on`, `laser_mark`, `held`, `guided`).
    ///   - Entries of `smoothing.agents` and `smoothing.looks` naming no published agent are
    ///     ignored.
    ///   - Without a local body, `smoothing.ego` is ignored. `smoothing = {}` publishes every
    ///     position and look exactly as in `world`.
    ///   `bodiless_kind` and `server_team` land on `SessionView::local` unchanged, exactly like
    ///   `publishWorld`'s own same-named parameters. `local.agent_id` is nullopt when
    ///   `local_agent_id == k_unspawned_agent_id`, else `local_agent_id` (0 included), whether or
    ///   not `world` holds that agent. A bodiless result zeros `local.state.vitals.armor` for
    ///   display parity. `local.spawn_hold_left` is the local body's `spawn_hold_remaining_ns` (0
    ///   without a body) and `local.spawn_release_ready` is true exactly when the body exists, its
    ///   `hold_until_release` is set and 0 < its hold <= `k_physics_tick_ns`.
    void setWorld(WorldState const& world, std::uint64_t local_agent_id,
                  RenderSmoothing const& smoothing, ui::BodilessKind bodiless_kind,
                  std::uint8_t server_team);
    /// \brief Replaces `SessionView::presentation` with a fresh shared_ptr over `presentation`.
    ///   `setWorld` leaves it alone, so a thread main publishes both for every world it shows.
    void setPresentation(WorldPresentation presentation);
    /// \brief Replaces `SessionView::roster` with a fresh shared_ptr over `roster`.
    /// \detail Every name is published as cleanPlayerName(name, k_max_player_name_bytes); an empty
    ///   name stays empty. Number and order of the entries are unchanged.
    void setRoster(std::vector<AgentIdentity> roster);
    /// \brief Replaces `SessionView::spectators` with a fresh shared_ptr over `list`.
    /// \detail Every name is published as cleanPlayerName(name, k_max_player_name_bytes), an empty
    ///   one as k_invalid_player_name. `total` and the number and order of the names are unchanged.
    void setSpectators(SpectatorList list);
    /// \brief Replaces `SessionView::stats` with a fresh shared_ptr over `stats`.
    /// \detail Every name is published as cleanPlayerName(name, k_max_player_name_bytes); an empty
    ///   name stays empty. Number and order of the rows are unchanged.
    void setStats(std::vector<PlayerScore> stats);
    /// \brief Replaces `SessionView::spawn_markers` with a fresh shared_ptr over `markers`.
    void setSpawnMarkers(std::vector<SpawnMarkerTag> markers);
    /// \brief Replaces `SessionView::match` (a plain value, not shared).
    void setMatch(MatchViewState match);
    /// \brief Replaces `SessionView::chat` with a fresh shared_ptr over `lines`.
    void setChat(std::vector<ChatLineTag> lines);
    /// \brief Replaces `SessionView::session` and `SessionView::team_count`.
    void setSession(SessionInfo info, std::uint8_t team_count);
    /// \brief Replaces `SessionView::delay`.
    void setDelay(DelayView delay);
    /// \brief Replaces `SessionView::map_loading`.
    void setMapLoading(std::optional<shell::SessionMapLoad> loading);
    /// \brief Replaces `SessionView::ping`.
    void setPing(NetworkPing ping);
    /// \brief Replaces `SessionView::session_profile`.
    void setSessionProfile(std::shared_ptr<profile::LiveProfile const> session_profile);
    /// \brief Replaces `SessionView::hit` whole, both stages.
    void setHit(HitConfirmation hit);
    /// \brief Sets the confirmed stage of `SessionView::hit`: `available` true, `hit_at_ns` =
    ///   `at_ns`, `blocked` = `blocked`. The predicted stage keeps its values.
    /// \detail A later call replaces the stage's time and colour, whatever `at_ns` (no ordering
    ///   check).
    void setConfirmedHit(std::int64_t at_ns, bool blocked);
    /// \brief Sets the predicted stage of `SessionView::hit`: `predicted_available` true,
    ///   `predicted_at_ns` = `at_ns`. The confirmed stage keeps its values.
    /// \detail A later call replaces the stage's time, whatever `at_ns` (no ordering check).
    void setPredictedHit(std::int64_t at_ns);
    /// \brief Replaces `SessionView::agent_debug` with a fresh shared_ptr over `samples`.
    void setAgentDebug(std::vector<AgentDebugSample> samples);
    /// \brief Replaces `SessionView::replay_inputs` with a fresh shared_ptr over `inputs`.
    void setReplayInputs(std::vector<ReplayAgentInput> inputs);
    /// \brief Replaces `SessionView::tutorial`.
    void setTutorial(std::optional<ui::TutorialView> view);
    /// \brief Replaces `SessionView::connect`.
    void setConnectProgress(ConnectProgress progress);
    /// \brief Replaces `SessionView::replay_status`.
    void setReplayStatus(replay::Status status);
    /// \brief Replaces `SessionView::replay_playback` by `playback` with its `speed_fraction`
    ///   set to `playbackFractionOfPercent(playback.percent)` (unbound/common/playback_speed.hpp).
    void setReplayPlayback(PlaybackView playback);
    /// \brief Sets `SessionView::local.forced_team_moves` now and on every later `setWorld`
    ///   (which otherwise rebuilds `local` from the world alone).
    void setForcedTeamMoves(std::uint32_t count);
    /// \brief Sets `SessionView::local.mode_changes` now and on every later `setWorld`.
    void setModeChanges(std::uint32_t count);
    /// \brief Sets `SessionView::local.respawn_refusals` now and on every later `setWorld`
    ///   (a body or none).
    void setRespawnRefusals(std::uint32_t count);
    /// \brief Replaces every field of `SessionView::local` with `local`'s except `world_tick`,
    ///   which stays the published world's (a kill-cam's spooled view carries the
    ///   live local player -- agent id, body, hold, bodiless kind, team -- over the replayed
    ///   world).
    /// \detail Also what the next `setWorld` uses for forced team moves and mode changes.
    void setLocalPlayer(LocalPlayerView const& local);
    /// \brief Replaces `SessionView::killcam`.
    void setKillCam(KillCamView killcam);
    /// \brief Replaces `SessionView::highlight`.
    void setHighlight(HighlightView highlight);
    /// \brief Replaces `SessionView::rewind_first_tick`.
    void setRewindFirstTick(std::optional<TickPoint> tick);
    /// \brief Replaces `SessionView::local_death`.
    void setLocalDeath(LocalDeathView local_death);
    /// \brief Feeds `world` to the builder's `RoundLedger` (`RoundLedger::observe`); call after
    ///   every stepped world, not only the published one. `setWorld` does not observe.
    /// \detail The source each thread main feeds, so the ledger sees what the renderer draws:
    ///   the local session, the authoritative world it steps (`GameServer::state()` after each
    ///   tick) or, on its simulated-ping path, the predicted client world after each
    ///   `GameClient::predict`; the host, `GameHost::state()` after each tick; a joining client,
    ///   after each `GameClient::predict` and again after each loop's final reconstructor step, a
    ///   world holding the predicted world's own rounds (owner == the local agent) plus
    ///   `RemoteProjectileReconstructor::projectiles()` stepped to that predicted tick. A remote
    ///   round the reconstructor removes before ever publishing it (its whole flight shorter than
    ///   the fire event's delay) is never observed; the joiner adds it with `addEndedRounds` from
    ///   `RemoteProjectileReconstructor::unseenEnded()`. A remote round's end point is its last
    ///   position before the hit, never a predicted overshoot.
    /// \pre As `RoundLedger::observe`: `world.tick` is not earlier than the previous call's since
    ///   the last `resetRounds`.
    void observeRounds(WorldState const& world);
    /// \brief RoundLedger::addEnded for each of `rounds`, in order.
    void addEndedRounds(std::span<EndedRound const> rounds);
    /// \brief `RoundLedger::reset` on the builder's ledger (a joining client's respawn, a
    ///   playback's jump, and within `resetWorld`) and increments `SessionView::round_epoch`. The
    ///   next `publish` then carries an empty `ended_rounds` and the new epoch.
    ///   `SessionView::world_epoch` stays.
    void resetRounds();
    /// \brief `resetRounds`, and increments `SessionView::world_epoch`: the world was replaced.
    void resetWorld();
    /// \brief Replaces `SessionView::match_summary` (kind k_match) or `map_summary` (kind k_map)
    ///   with a fresh shared_ptr over {summary, received_at_ns}.
    /// \detail Every `summary.rows` name is published as
    ///   cleanPlayerName(name, k_max_player_name_bytes); an empty name stays empty. Number and
    ///   order of the rows are unchanged.
    void setMatchSummary(MatchSummary summary, std::int64_t received_at_ns);
    /// \brief Sets both summary fields to null.
    void clearMatchSummaries();
    /// \brief Sets `SessionView::poll` to {`state`, `received_at_ns`}; every later publish
    ///   carries it until set again (`setPoll({}, now)` empties it).
    void setPoll(PollState const& state, std::int64_t received_at_ns);
    /// \brief As `resetRounds`, but `SessionView::round_epoch` becomes max(its value, `epoch`) + 1
    ///   in one step, so it is strictly greater than both (returning to live
    ///   must publish an epoch above the one the spooled view published).
    ///   `SessionView::world_epoch` stays.
    void resetRoundsAbove(std::uint64_t epoch);
    /// \brief As `resetWorld`, but `SessionView::round_epoch` and `SessionView::world_epoch` each
    ///   become max(its value, `shown`'s) + 1, so both are strictly greater than this builder's and
    ///   `shown`'s (this builder's world takes the place of the one `shown` published).
    void resetWorldAbove(SessionView const& shown);
    /// \brief The view as filled so far.
    [[nodiscard]] SessionView const& current() const { return m_view; }
    /// \brief Copies the ledger's `ended()` into a fresh `SessionView::ended_rounds` when it
    ///   changed since the last publish (otherwise the previous shared vector is kept), then
    ///   publishes a fresh shared_ptr copy of `current()` to `out`.
    /// \pre `out != nullptr`.
    void publish(SnapshotBuffer<SessionView>* out);

   private:
    SessionView m_view;
    RoundLedger m_round_ledger;
    /// The ledger's endedVersion() at the last publish; 0 before the first.
    std::uint64_t m_published_ended_version = 0;
    std::uint32_t m_forced_team_moves = 0;
    std::uint32_t m_mode_changes = 0;
    std::uint32_t m_respawn_refusals = 0;
};

/// \brief Holds `SessionView::map_loading` set for its lifetime: the constructor sets it to
///   `loading` on `builder`, the destructor sets it back to nullopt, also when the scope is left
///   by an exception.
/// \detail Publishing stays with the caller: the guard only edits the builder's view. Neither
///   copyable nor movable; wrap it in `std::optional` for a conditional scope.
/// \pre `builder` outlives the guard.
class MapLoadingScope {
   public:
    /// \brief Sets `builder`'s `SessionView::map_loading` to `loading`.
    MapLoadingScope(SessionViewBuilder& builder, shell::SessionMapLoad loading)
        : m_builder(builder) {
        m_builder.setMapLoading(std::move(loading));
    }
    /// \brief Sets the builder's `SessionView::map_loading` to nullopt.
    ~MapLoadingScope() { m_builder.setMapLoading(std::nullopt); }
    MapLoadingScope(MapLoadingScope const&) = delete;
    MapLoadingScope& operator=(MapLoadingScope const&) = delete;
    MapLoadingScope(MapLoadingScope&&) = delete;
    MapLoadingScope& operator=(MapLoadingScope&&) = delete;

   private:
    SessionViewBuilder& m_builder;
};

}  // namespace unbound
