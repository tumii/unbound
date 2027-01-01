/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/map_load_notice.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/debug.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"

// The datums the session threads and the render thread exchange: the requests the shell sends to a
// session thread, and the SessionView every session thread publishes. Pure data; the session
// threads that fill them and the render thread that reads them are not needed to name them.
namespace unbound {

/// \brief Sent from the main thread to the physics thread to reset its state and reorient
///   the playable slice, or (reserve_only) to update the spawn reservation alone.
/// \detail request_id is bumped on every new request so the physics thread can tell "a new
///   respawn happened" apart from "the buffer still holds the last one" (SnapshotBuffer::
///   read() always returns *something*). `initial_state` already carries its spawn hold
///   (AgentLive::vitals.spawn_hold_remaining_ns, stamped by makeSpawnState) -- confirming a pick
///   publishes this immediately, with no separate timer. `direction` is the confirmed facing;
///   `reserve_only` is the M-while-alive re-pick (map_edit_mode in main.cpp): the
///   reservation/marker updates, the body is left exactly as it is. `hold_until_release`
///   asks for a body whose spawn hold waits for SPAWN NOW
///   (`AgentSpawn::hold_until_release`): local play and the listen host stamp it on the
///   spawned body, a joined client sends it in its k_spawn_request; the spawn each thread
///   remembers for a promotion replay never carries it. main.cpp asks for it only for a re-spawn
///   after a real spawn whose `initial_state` hold is > 0.
/// \pre `direction` is a horizontal unit vector (z == 0, x/y normalized) -- ui/spawn_marker.hpp's
///   `directionTowardMapCentre`/`spawnDirectionFromDrag` already produce one.
struct RespawnRequest {
    std::uint64_t request_id = 0;
    PlayerState initial_state;
    /// The loadout the player picked for this spawn, unmodified: the arm slot holds the arm's
    /// weapon whatever the arm item (unlike `initial_state`, whose arm slot is cleared unless the
    /// arm fires a weapon). What a joiner sends the server.
    Loadout loadout;
    Slice slice;
    Vec3d direction{1.0, 0.0, 0.0};
    bool reserve_only = false;
    bool hold_until_release = false;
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
    std::uint8_t team_id = 0;  // 0 = MERC (FFA); ignored when spectate or auto_pick is set
    bool spectate = false;     // a distinct request, never a team number
    /// \brief Let the server choose the team; exclusive with spectate.
    bool auto_pick = false;
    /// \brief The role picked with the team (k_flex when none yet); ignored with spectate.
    PlayerRole role = PlayerRole::k_flex;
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

/// \brief Sent from the main thread to the session thread when the player says a voice line:
///   from the voice menu or from any program in the shell (issue it into ShellRequests::voice).
/// \detail Same request_id dedup pattern as ChatRequest (0 = never requested). Intent only: the
///   server accepts the call and decides the recipients; the line is heard and shown only when
///   it comes back (local play: at once, if accepted).
struct VoiceRequest {
    std::uint64_t request_id = 0;
    VoiceCall call;
};

/// \brief The session's poll state and when the session got it.
/// \detail `received_at_ns` is on the clock `MatchEventTag::received_at_ns` uses; a reader
///   ages `state.vote->idle_remaining_ms` by the time since then. Default: nothing to show.
struct PollView {
    PollState state;
    std::int64_t received_at_ns = 0;
};

/// \brief Sent from the main thread to the session thread when the player acts on the poll
///   (a ballot, or toggling ready).
/// \detail Same request_id dedup pattern as ChatRequest (0 = never requested). Intent only: the
///   server decides.
struct PollActionRequest {
    std::uint64_t request_id = 0;
    PollAction action = PollAction::k_vote_yes;
};

/// \brief Which replay key was pressed.
enum class ReplayRequestKind : std::uint8_t { k_toggle_recording, k_save_ring };

/// \brief One press of a replay key; a session thread acts once per new request_id (0 = none).
/// \detail Same request_id dedup pattern as ChatRequest. `k_toggle_recording` stops the running
///   recording, or starts one at the configured fidelity when idle; `k_save_ring` saves the
///   last-minute ring (replay::RecordingSession::saveRing).
struct ReplayRequest {
    std::uint64_t request_id = 0;
    ReplayRequestKind kind = ReplayRequestKind::k_toggle_recording;
};

/// \brief One SPAWN NOW press; a session thread acts once per new request_id
///   (0 = none).
/// \detail Same request_id dedup pattern as SuicideRequest. Intent only: local play and the
///   listen host call `GameServer::releaseSpawnHold(k_ego_agent_id)` (through
///   `GameHost::releaseLocalSpawnHold` on the host), a joined client sends k_spawn_release
///   through its reliable stream. A running kill-cam of the host or client thread ends (live) on
///   the same iteration.
struct SpawnReleaseRequest {
    std::uint64_t request_id = 0;
};

/// \brief What a kill-cam input the thread cannot see as a playback command asks for.
enum class KillCamRequestKind : std::uint8_t {
    k_interact,   ///< a camera key, the look button or a HUD click: keep the kill-cam up
    k_skip,       ///< any other key or button: leave the kill-cam (or highlight) for live
    k_highlight,  ///< replay `highlight_tick` from `highlight_agent`'s first person
};

/// \brief One kill-cam or highlight input from the render thread; a host or client thread acts
///   once per new request_id (0 = none).
/// \detail Same request_id dedup pattern as SuicideRequest (latest wins within one thread
///   iteration). k_interact and k_skip act on a running kill-cam or highlight and are ignored when
///   none runs. k_highlight starts a highlight (app::startHighlight) unless a death kill-cam runs,
///   the live match phase is k_live, the thread has no live buffer, or startHighlight gives
///   nullopt; then it is dropped. `highlight_agent` and `highlight_tick` are read only for
///   k_highlight.
struct KillCamRequest {
    std::uint64_t request_id = 0;
    KillCamRequestKind kind = KillCamRequestKind::k_interact;
    std::uint64_t highlight_agent = 0;
    TickPoint highlight_tick = tickFromNanos(0);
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
    /// \brief The local player's own agent id, with or without a body; nullopt when it has none
    ///   (a joining client before its first spawn or while waiting out a map change, a replay).
    ///   Also nullopt, although the player has an id, while it watches a playback: a rewind of the
    ///   live match or the delayed match's picture. A kill-cam keeps the live player and its id.
    /// \detail 0 is a real id (the local-play and listen-host ego).
    std::optional<std::uint64_t> agent_id;
    unbound::ui::BodilessKind bodiless_kind = unbound::ui::BodilessKind::k_owed;
    // The published world's own tick -- the frame's clock (the one sim clock; a bodiless view
    // has no agent state to time anything off).
    TickPoint world_tick = tickFromNanos(0);
    /// \brief The team the server has this player on right now
    ///   (k_spectator_team while watching or unspawned in a ladder mode) --
    ///   valid without a body, unlike `state.spawn.team_id`.
    /// \detail Published by all three thread mains every frame from their own
    ///   session_team. On a client without an agent id a team pick reads 0 (k_spectator_team for a
    ///   spectate request) until a k_team_assigned or a stats row names the team.
    std::uint8_t server_team = 0;
    /// \brief How many times the server has moved this player by command (/team, /spec) this
    ///   session; the render thread reacts when the value changes.
    /// \detail Published by all three thread mains (SessionViewBuilder::setForcedTeamMoves).
    std::uint32_t forced_team_moves = 0;
    /// \brief How many `/mode` commands have taken effect for this player this session; the render
    ///   thread resets the join funnel whenever the value changes, even when the new mode equals
    ///   the old one (the server keeps each player's team where teamKeptAcrossModeChange holds and
    ///   moves the rest to spectators).
    /// \detail Published by all three thread mains (SessionViewBuilder::setModeChanges): local and
    ///   host count the SetModeCommands they execute; a client counts how far
    ///   MatchStateData::mode_changes has advanced since the first k_match_state it received, in
    ///   the match it shows (the delayed one while it watches delayed); a host that restarts its
    ///   count does not lower it (runClientThread, "Mode changes"). It never falls.
    std::uint32_t mode_changes = 0;
    /// \brief How many times the server gave the local player no body this session: a refused
    ///   non-reserve spawn request or a refused death respawn (no spawn on record, a lost spawn
    ///   spot, out of lives, suit full, out of the round). The shell reacts when the value rises.
    /// \detail Published by the local, host and client thread mains
    ///   (SessionViewBuilder::setRespawnRefusals): local play and the host count their own
    ///   refusals of the ego (GameHost::localRespawnRefusals), a client counts the
    ///   k_respawn_refused messages it received. Never decreases within a session thread; 0 in
    ///   replays.
    std::uint32_t respawn_refusals = 0;
    /// \brief Whether SPAWN NOW would release the local body now: the body
    ///   exists, `state.spawn.hold_until_release` is set and `0 < spawn_hold_remaining_ns <=
    ///   k_physics_tick_ns` (its hold has run out and only the release is missing).
    /// \detail Set by `SessionViewBuilder::setWorld` from the published world, so the host and
    ///   client threads compute it from the live world even while a kill-cam is shown.
    bool spawn_release_ready = false;
    /// \brief The local body's remaining spawn hold (`state.live.vitals.spawn_hold_remaining_ns`),
    ///   0 without a body; the SPAWN NOW countdown reads it.
    NanosecondI64 spawn_hold_left{};
};

/// \brief The locally-controlled player's display identity, from GameConfig -- join
///   metadata, never sim state.
/// \detail In networked play the client announces it to the host (k_player_info) and the
///   host broadcasts the known set (as k_roster_batch row batches; the whole k_roster only in
///   recordings and the record feed), so every screen shows the same names/colors. `gender` is
///   `genderFromName(player_gender)`, `k_male` when the config holds no valid token. Two
///   identities are equal when every member is.
struct PlayerIdentity {
    std::string name;
    int color_r = 0;
    int color_g = 0;
    int color_b = 0;
    int effect_r = 0;
    int effect_g = 0;
    int effect_b = 0;
    // GameConfig::player_uid, parsed to its 64-bit value (0 = absent/
    // unparseable -- see toAgentIdentity in session/session_agent.hpp). Lets the server's
    // stats accumulator re-attach a reconnect to its existing row.
    std::uint64_t uid = 0;
    Gender gender = Gender::k_male;
    friend bool operator==(PlayerIdentity const&, PlayerIdentity const&) = default;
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

/// \brief The local player's deaths as the session saw them: `count` rises by one per `k_kill`
///   of the local agent; `cause` is the last one's (`app::localDeathCause`). Published by every
///   session thread (local play included) as `SessionView::local_death`; the shell keys the death
///   edge on a rise of `count`.
struct LocalDeathView {
    std::uint32_t count = 0;
    app::DeathCause cause = app::DeathCause::k_killed;
};

/// \brief The kill-cam a host or client thread is showing; inactive otherwise.
/// \detail `viewer_id` is whose first person the shell follows (`app::killCamViewer`: the killer
///   for a kill by another, the local player's own past body for a crater, as the recording has
///   them) and `cause` the death's `app::DeathCause`; the times are recording times of the live
///   buffer (`PlaybackView`'s clock): `death_time_ns` is when the kill event entered the buffer
///   and `end_ns` = death_time_ns + k_killcam_tail_ns, where the kill-cam ends on its own unless
///   `interacted`. `ends` counts, for the whole session, the kill-cams that ended on their own
///   (when it rises, the shell lands the death); it is published
///   whether or not a kill-cam is active. While `active`, the same view's
///   `SessionView::replay_playback` has `active` and `live` set.
struct KillCamView {
    bool active = false;
    std::uint64_t viewer_id = 0;
    app::DeathCause cause = app::DeathCause::k_killed;
    std::int64_t death_time_ns = 0;
    std::int64_t end_ns = 0;
    bool interacted = false;
    std::uint32_t ends = 0;
};

/// \brief The highlight a host or client thread is showing from its live buffer; inactive
///   otherwise. A highlight never shows as a KillCamView.
/// \detail `viewer_id` is whose first person the shell follows. `ends` counts, for the whole
///   session, the highlights that ended on their own; it is published whether or not one is active.
///   While `active`, the same view's `SessionView::replay_playback` has `active` and `live` set.
struct HighlightView {
    bool active = false;
    std::uint64_t viewer_id = 0;
    std::uint32_t ends = 0;
};

/// \brief Whether this client watches the match delayed, for the label (app::delayLabel).
struct DelayView {
    bool delayed = false;
    int delay_s = 0;  ///< the server's spectator delay
    /// While delayed without a picture: the steady_clock time (nowNs()) the first one is due.
    std::optional<std::int64_t> starts_at_ns;
    friend bool operator==(DelayView const&, DelayView const&) = default;
};

/// \brief One agent's recorded input in a replay (`SessionView::replay_inputs`).
struct ReplayAgentInput {
    std::uint64_t agent_id = 0;
    PlayerInputState input;
};

/// \brief Everything the render thread may know about the game this tick (see Design). Every
///   pointer member is non-null after the first publish (empty vectors, not null) -- and, thanks
///   to SessionView's own default member initializers, even before the first `setWorld`/
///   `setRoster`/etc. call.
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
    /// The published world's rubber patches, copied straight through like `deployables`;
    /// assembleFrame copies them into `FrameScene::rubber_patches`.
    std::shared_ptr<std::vector<RubberPatch> const> rubber_patches =
        std::make_shared<std::vector<RubberPatch> const>();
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
    /// Bumped by every `SessionViewBuilder::resetRounds` (map change, reconnect) and on every
    /// respawn of a joining client, every return from a playback to live, and whenever a joined
    /// client starts or stops watching delayed or its delayed picture jumps: the world clock and
    /// round ids may restart, so a renderer seeing a new value drops every projectile trail it
    /// holds (`FrameScene::round_epoch`). Published together with the emptied `ended_rounds`, so no
    /// stale ended round ever carries the new epoch.
    std::uint64_t round_epoch = 0;
    /// Changes when the world itself was replaced (map change, reconnect, a rebuilt world, a joined
    /// client's switch between the live and the delayed match, a new map in the delayed match):
    /// object ids and the world clock may restart. Unlike `round_epoch` it stays the same across a
    /// respawn, across a kill-cam or any other playback, and across a rewind of the delayed match.
    std::uint64_t world_epoch = 0;
    /// The force breakdown of every agent the publishing thread stepped this tick (the local
    /// server's, the host's or the predicting client's own world), by agent id.
    std::shared_ptr<std::vector<AgentDebugSample> const> agent_debug =
        std::make_shared<std::vector<AgentDebugSample> const>();
    /// The inputs the server applied in the replay tick shown, one per agent (agent order of the
    /// recording), short edges held for `k_replay_input_edge_hold_ns` (`SpoolPublisher::publish`,
    /// `ReplayReader::inputsAt`). Empty on every live thread, in a replay without input records
    /// (k_low, client files), on the first recorded tick, on a tick whose stepped world's agent
    /// count differs from its input's entry count (a roster change), when the world fails to
    /// decode and when only the inputs fail to decode (the world is then published as usual).
    std::shared_ptr<std::vector<ReplayAgentInput> const> replay_inputs =
        std::make_shared<std::vector<ReplayAgentInput> const>();
    std::shared_ptr<std::vector<AgentIdentity> const> roster =
        std::make_shared<std::vector<AgentIdentity> const>();
    /// Who watches the match, as the server says (GameHost::spectators). Empty in local play and
    /// the tutorial. In a replay, a rewind and a delayed picture it is the list of the shown
    /// moment.
    std::shared_ptr<SpectatorList const> spectators = std::make_shared<SpectatorList const>();
    std::shared_ptr<std::vector<PlayerScore> const> stats =
        std::make_shared<std::vector<PlayerScore> const>();
    std::shared_ptr<std::vector<SpawnMarkerTag> const> spawn_markers =
        std::make_shared<std::vector<SpawnMarkerTag> const>();
    MatchViewState match;
    /// The latest k_match summary and the latest k_map summary this session received or produced;
    /// null until the first of that kind. Live sessions keep them across rounds and matches and
    /// clear them on a map change or reconnect (the same moments `resetRounds` runs). On the replay
    /// path (`SpoolPublisher::publish`) the view is rebuilt every publish, so a summary is present
    /// only while it lies within `k_one_shot_window_ns` before the playback position.
    std::shared_ptr<MatchSummaryTag const> match_summary;
    std::shared_ptr<MatchSummaryTag const> map_summary;
    std::shared_ptr<std::vector<ChatLineTag> const> chat =
        std::make_shared<std::vector<ChatLineTag> const>();
    SessionInfo session;
    /// The map the publishing session thread is loading at this publish (host and local play,
    /// set right before their blocking load of a map change and cleared after it); empty
    /// otherwise and always on a joiner and in a replay.
    std::optional<shell::SessionMapLoad> map_loading;
    std::uint8_t team_count = 0;
    NetworkPing ping;
    /// \brief The session thread's live profile, republished every k_live_publish_period_ns; null
    ///   until the first publish or when the session runs unprofiled.
    std::shared_ptr<profile::LiveProfile const> session_profile;
    HitConfirmation hit;
    std::optional<ui::TutorialView> tutorial;
    ConnectProgress connect;  ///< the joining client's handshake progress (k_connecting box)
    /// The publishing thread's replay recording: idle, no saves, on a
    /// thread that does not record (local play without replay settings, the tutorial).
    replay::Status replay_status;
    /// The replay being played back; inactive on every other thread main. A viewer who watches
    /// delayed has it active and `live`, with the delayed "now" in place of the live one:
    /// `end_ns` is that "now" and `at_live` says the picture is at it.
    PlaybackView replay_playback;
    /// Whether this client watches the match delayed; the default on every thread but a joined
    /// client's.
    DelayView delay;
    /// The kill-cam being shown; inactive outside one.
    KillCamView killcam;
    /// The running highlight (KillCamRequestKind::k_highlight); inactive otherwise.
    HighlightView highlight;
    /// The world tick of the live buffer's first recorded world; nullopt when the session keeps no
    /// live buffer (local play, `spectator_rewind_buffer` off, `--replay`, before the first world).
    std::optional<TickPoint> rewind_first_tick;
    /// The local player's deaths so far and the last one's cause.
    LocalDeathView local_death;
    /// The running vote and the warmup's ready standing as this player sees them; empty in
    /// local play, in a replay, and before the first one arrives.
    PollView poll;
};

}  // namespace unbound
