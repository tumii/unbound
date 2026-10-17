#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/app/connect_progress.hpp"
#include "src/unbound/app/death_cause.hpp"
#include "src/unbound/app/local_death.hpp"
#include "src/unbound/app/round_ledger.hpp"
#include "src/unbound/app/session.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/render/ended_round.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// Everything the render thread may know about the game this tick, as one
// published value. The
// three thread mains fill a SessionViewBuilder and publish it; main.cpp reads the one buffer and
// derives HudState/EgoContext/scoreboard/chat/tutorial from it (see app/hud_state.hpp,
// app/ego_context.hpp, ui/session_derivations.hpp, app/tutorial_shell.hpp).
namespace unbound {

/// \brief The kill-cam a host or client thread is showing; inactive otherwise.
/// \detail `viewer_id` is whose first person the shell follows (`app::killCamViewer`: the killer
///   for a kill by another, the local player's own past body for a crater, as the recording has
///   them) and `cause` the death's `app::DeathCause`; the times are recording times of the live
///   buffer (`PlaybackView`'s clock): `death_time_ns` is when the kill event entered the buffer
///   and `end_ns` = death_time_ns + k_killcam_tail_ns, where the kill-cam ends on its own unless
///   `interacted`. `ends` counts, for the whole session, the kill-cams that ended on their own
///   (when it rises, the shell lands the death as `app::afterDeathView` says); it is published
///   whether or not a kill-cam is active.
struct KillCamView {
    bool active = false;
    std::uint64_t viewer_id = 0;
    app::DeathCause cause = app::DeathCause::k_killed;
    std::int64_t death_time_ns = 0;
    std::int64_t end_ns = 0;
    bool interacted = false;
    std::uint32_t ends = 0;
};

/// \brief Everything the render thread may know about the game this tick (see Design). Every
///   pointer member is non-null after the first publish (empty vectors, not null) -- and, thanks
///   to SessionView's own default member initializers, even before the first `setWorld`/
///   `setRoster`/etc. call.
/// \todo ISSUE 26-10-03-07 Spawn loop and kill-cam: refused respawn, zoom, grace
struct SessionView {
    TickPoint world_tick = tickFromNanos(0);
    /// The movement constraint the published world steps under (`effectiveConstraint` of the
    /// world last passed to `setWorld`); the trajectory preview predicts with it.
    MovementConstraint constraint;
    LocalPlayerView local;
    std::shared_ptr<std::vector<PlayerState> const> others =
        std::make_shared<std::vector<PlayerState> const>();
    std::shared_ptr<std::vector<ProjectileState> const> projectiles =
        std::make_shared<std::vector<ProjectileState> const>();
    std::shared_ptr<std::vector<Explosion> const> explosions =
        std::make_shared<std::vector<Explosion> const>();
    std::shared_ptr<std::vector<DeployableState> const> deployables =
        std::make_shared<std::vector<DeployableState> const>();
    std::shared_ptr<std::vector<FlagState> const> flags =
        std::make_shared<std::vector<FlagState> const>();
    /// The presentation of the published world (every agent's by agent id, every flag's in
    ///   `flags` order), as the publishing thread folded it from the steps it ran
    ///   (`GameServer::presentation`, `GameHost::presentation`, `GameClient::presentation`) or as a
    ///   replay recorded it; set by `SessionViewBuilder::setPresentation`.
    std::shared_ptr<WorldPresentation const> presentation =
        std::make_shared<WorldPresentation const>();
    /// Every round that ended within `k_trail_history_retention_ns` of the latest stepped world,
    /// oldest end first (the builder's `RoundLedger::ended()` at `publish` time).
    std::shared_ptr<std::vector<EndedRound> const> ended_rounds =
        std::make_shared<std::vector<EndedRound> const>();
    /// Bumped by every `SessionViewBuilder::resetRounds` (respawn rebuild, map change, reconnect):
    /// the world clock and round ids may restart, so a renderer seeing a new value drops every
    /// projectile trail it holds (`FrameScene::round_epoch`). Published together with the
    /// emptied `ended_rounds`, so no stale ended round ever carries the new epoch.
    std::uint64_t round_epoch = 0;
    /// The force breakdown of every agent the publishing thread stepped this tick (the local
    /// server's, the host's or the predicting client's own world), by agent id.
    std::shared_ptr<std::vector<AgentDebugSample> const> agent_debug =
        std::make_shared<std::vector<AgentDebugSample> const>();
    std::shared_ptr<std::vector<AgentIdentity> const> roster =
        std::make_shared<std::vector<AgentIdentity> const>();
    std::shared_ptr<std::vector<PlayerScore> const> stats =
        std::make_shared<std::vector<PlayerScore> const>();
    std::shared_ptr<std::vector<SpawnMarkerTag> const> spawn_markers =
        std::make_shared<std::vector<SpawnMarkerTag> const>();
    MatchViewState match;
    std::shared_ptr<std::vector<ChatLineTag> const> chat =
        std::make_shared<std::vector<ChatLineTag> const>();
    SessionInfo session;
    std::uint8_t team_count = 0;
    NetworkPing ping;
    PhysicsTickTiming timing;
    HitConfirmation hit;
    std::optional<ui::TutorialView> tutorial;
    ConnectProgress connect;  ///< the joining client's handshake progress (k_connecting box)
    /// The publishing thread's replay recording: idle, no saves, on a
    /// thread that does not record (local play).
    replay::Status replay_status;
    /// The replay being played back; inactive on every other thread main.
    PlaybackView replay_playback;
    /// The kill-cam being shown; inactive outside one.
    KillCamView killcam;
    /// The local player's deaths so far and the last one's cause.
    LocalDeathView local_death;
};

/// \brief Accumulates the pieces a thread main knows and publishes one consistent SessionView.
/// \detail `setWorld` splits the world by `local_agent_id` exactly as `publishWorld` did (id
///   match, never vector front; render offset added to the published local position only);
///   the rarely-changing vectors keep their previous shared_ptr until set again. `publish` copies
///   the current view into a fresh shared_ptr. Not thread-safe; one builder per producing thread.
class SessionViewBuilder {
   public:
    /// \brief Splits `world` into the locally-controlled agent (`local_agent_id`, matched by id,
    ///   never the vector's front) and everyone else, and republishes the world-derived vectors
    ///   (`others`/`projectiles`/`explosions`/`deployables`/`flags`) as fresh shared_ptrs, and
    ///   sets `SessionView::constraint` to `effectiveConstraint(world)`.
    /// \detail `offset_mm` is added to the published local position only (the correction
    ///   smoother's residual); `bodiless_kind` and `server_team` land on `SessionView::local`
    ///   unchanged, exactly like `publishWorld`'s own same-named parameters. A bodiless result
    ///   zeros `local.state.vitals.armor` for display parity.
    ///   `local.spawn_hold_left` is the local body's `spawn_hold_remaining_ns` (0 without a body)
    ///   and `local.spawn_release_ready` is true exactly when the body exists, its
    ///   `hold_until_release` is set and 0 < its hold <= `k_physics_tick_ns`.
    void setWorld(WorldState const& world, std::uint64_t local_agent_id, Vec3i const& offset_mm,
                  ui::BodilessKind bodiless_kind, std::uint8_t server_team);
    /// \brief Replaces `SessionView::presentation` with a fresh shared_ptr over `presentation`.
    ///   `setWorld` leaves it alone, so a thread main publishes both for every world it shows.
    void setPresentation(WorldPresentation presentation);
    /// \brief Replaces `SessionView::roster` with a fresh shared_ptr over `roster`.
    void setRoster(std::vector<AgentIdentity> roster);
    /// \brief Replaces `SessionView::stats` with a fresh shared_ptr over `stats`.
    void setStats(std::vector<PlayerScore> stats);
    /// \brief Replaces `SessionView::spawn_markers` with a fresh shared_ptr over `markers`.
    void setSpawnMarkers(std::vector<SpawnMarkerTag> markers);
    /// \brief Replaces `SessionView::match` (a plain value, not shared).
    void setMatch(MatchViewState match);
    /// \brief Replaces `SessionView::chat` with a fresh shared_ptr over `lines`.
    void setChat(std::vector<ChatLineTag> lines);
    /// \brief Replaces `SessionView::session` and `SessionView::team_count`.
    void setSession(SessionInfo info, std::uint8_t team_count);
    /// \brief Replaces `SessionView::ping`.
    void setPing(NetworkPing ping);
    /// \brief Replaces `SessionView::timing`.
    void setTiming(PhysicsTickTiming timing);
    /// \brief Replaces `SessionView::hit`.
    void setHit(HitConfirmation hit);
    /// \brief Replaces `SessionView::agent_debug` with a fresh shared_ptr over `samples`.
    void setAgentDebug(std::vector<AgentDebugSample> samples);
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
    /// \brief Replaces every field of `SessionView::local` with `local`'s except `world_tick`,
    ///   which stays the published world's (a kill-cam's spooled view carries the
    ///   live local player -- body, hold, bodiless kind, team -- over the replayed world).
    /// \detail Also what the next `setWorld` uses for forced team moves and mode changes.
    void setLocalPlayer(LocalPlayerView const& local);
    /// \brief Replaces `SessionView::killcam`.
    void setKillCam(KillCamView killcam);
    /// \brief Replaces `SessionView::local_death`.
    void setLocalDeath(LocalDeathView local_death);
    /// \brief Feeds `world` to the builder's `RoundLedger` (`RoundLedger::observe`); call after
    ///   every stepped world, not only the published one. `setWorld` does not observe.
    /// \detail The source each thread main feeds, so the ledger sees what the renderer draws:
    ///   the local session, the authoritative world it steps (`GameServer::state()` after each
    ///   tick) or, on its simulated-ping path, the predicted client world after each
    ///   `GameClient::predict`; the host, `GameHost::state()` after each tick; a joining client,
    ///   after each `GameClient::predict`, a world holding the predicted world's own rounds (owner
    ///   == the local agent) plus `RemoteProjectileReconstructor::projectiles()` stepped to that
    ///   predicted tick. The reconstructor drops a remote round in the `step` call where it hits,
    ///   so a remote round that spawns and hits within one `step` call, catch-up included, is never
    ///   observed and stays undrawn on a joiner: a remote fire event arrives about one round trip
    ///   late and a single `step` catches up over that whole gap, so this covers every remote round
    ///   whose flight is shorter than that delay, not only a one-tick point-blank pellet; a remote
    ///   round's end point is its last position before the hit, never a predicted overshoot.
    /// \pre As `RoundLedger::observe`: `world.tick` is not earlier than the previous call's since
    ///   the last `resetRounds`.
    void observeRounds(WorldState const& world);
    /// \brief `RoundLedger::reset` on the builder's ledger (map change, world reset, reconnect)
    ///   and increments `SessionView::round_epoch`. The next `publish` then carries an empty
    ///   `ended_rounds` and the new epoch.
    void resetRounds();
    /// \brief As `resetRounds`, but `SessionView::round_epoch` becomes max(its value, `epoch`) + 1
    ///   in one step, so it is strictly greater than both (returning to live
    ///   must publish an epoch above the one the spooled view published).
    void resetRoundsAbove(std::uint64_t epoch);
    /// \brief The view as filled so far.
    [[nodiscard]] SessionView const& current() const { return m_view; }
    /// \brief Copies the ledger's `ended()` into a fresh `SessionView::ended_rounds`, then
    ///   publishes a fresh shared_ptr copy of `current()` to `out`.
    /// \pre `out != nullptr`.
    void publish(SnapshotBuffer<SessionView>* out);

   private:
    SessionView m_view;
    RoundLedger m_round_ledger;
    std::uint32_t m_forced_team_moves = 0;
    std::uint32_t m_mode_changes = 0;
};

}  // namespace unbound
