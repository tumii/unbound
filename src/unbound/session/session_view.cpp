/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/session_view.hpp"

#include <algorithm>
#include <map>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/world/player_name.hpp"
#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound {

namespace {

/// \brief Adds a whole-mm render offset to `point`, per axis with exactLengthFromMm.
void displaceMm(Vec3Point<ExactLength>& point, Vec3i const& offset_mm) {
    point = Vec3Point<ExactLength>{point.x + exactLengthFromMm(offset_mm.x),
                                   point.y + exactLengthFromMm(offset_mm.y),
                                   point.z + exactLengthFromMm(offset_mm.z)};
}

/// \brief Replaces the `name` of every entry of `entries` by its cleaned form
///   (cleanPlayerName with k_max_player_name_bytes); an empty name stays empty.
template <class Entry>
void cleanNames(std::vector<Entry>& entries) {
    for (Entry& entry : entries) {
        entry.name = cleanPlayerName(entry.name, k_max_player_name_bytes);
    }
}

}  // namespace

void SessionViewBuilder::setForcedTeamMoves(std::uint32_t count) {
    m_forced_team_moves = count;
    m_view.local.forced_team_moves = count;
}

void SessionViewBuilder::setModeChanges(std::uint32_t count) {
    m_mode_changes = count;
    m_view.local.mode_changes = count;
}

void SessionViewBuilder::setRespawnRefusals(std::uint32_t count) {
    m_respawn_refusals = count;
    m_view.local.respawn_refusals = count;
}

void SessionViewBuilder::setLocalPlayer(LocalPlayerView const& local) {
    TickPoint const world_tick = m_view.local.world_tick;
    m_view.local = local;
    m_view.local.world_tick = world_tick;
    m_forced_team_moves = local.forced_team_moves;
    m_mode_changes = local.mode_changes;
    m_respawn_refusals = local.respawn_refusals;
}

void SessionViewBuilder::setKillCam(KillCamView killcam) { m_view.killcam = killcam; }

void SessionViewBuilder::setHighlight(HighlightView highlight) { m_view.highlight = highlight; }

void SessionViewBuilder::setRewindFirstTick(std::optional<TickPoint> tick) {
    m_view.rewind_first_tick = tick;
}

void SessionViewBuilder::setLocalDeath(LocalDeathView local_death) {
    m_view.local_death = local_death;
}

void SessionViewBuilder::setWorld(WorldState const& world, std::uint64_t local_agent_id,
                                  RenderSmoothing const& smoothing, ui::BodilessKind bodiless_kind,
                                  std::uint8_t server_team) {
    LocalPlayerView local;
    local.bodiless_kind = bodiless_kind;
    local.world_tick = world.tick;
    local.server_team = server_team;
    if (local_agent_id != k_unspawned_agent_id) local.agent_id = local_agent_id;
    local.forced_team_moves = m_forced_team_moves;
    local.mode_changes = m_mode_changes;
    local.respawn_refusals = m_respawn_refusals;
    std::vector<PlayerState> others;
    others.reserve(world.agents.size());
    for (PlayerState const& agent : world.agents) {
        if (!local.has_body && agent.spawn.agent_id == local_agent_id) {
            local.state = agent;
            local.has_body = true;
        } else {
            others.push_back(agent);
        }
    }
    std::vector<ProjectileState> projectiles = world.projectiles;
    std::vector<FlagState> flags = world.flags;
    std::map<std::uint64_t, RenderOffset const*> carriers;
    if (local.has_body) {
        carriers[local_agent_id] = &smoothing.ego;
        displaceMm(local.state.live.body.position, smoothing.ego.position_mm);
        displaceMm(local.state.live.body.prev_position, smoothing.ego.prev_position_mm);
    }
    for (PlayerState& other : others) {
        std::uint64_t const id = other.spawn.agent_id;
        if (id == local_agent_id) continue;
        if (auto const entry = smoothing.agents.find(id); entry != smoothing.agents.end()) {
            carriers.try_emplace(id, &entry->second);
            displaceMm(other.live.body.position, entry->second.position_mm);
            displaceMm(other.live.body.prev_position, entry->second.prev_position_mm);
        }
        if (auto const entry = smoothing.looks.find(id); entry != smoothing.looks.end()) {
            other.live.look.view_yaw = entry->second.yaw;
            other.live.look.view_pitch = entry->second.pitch;
            other.live.look.aim_target.reset();
        }
    }
    auto const carrier_offset = [&carriers](std::uint64_t id) -> RenderOffset const* {
        auto const found = carriers.find(id);
        return found == carriers.end() ? nullptr : found->second;
    };
    auto const move_hooked_rope = [&carrier_offset](PlayerState& agent) {
        AgentGrapple& rope = agent.live.grapple;
        if (rope.phase != GrapplePhase::k_attached || rope.target != GrappleTargetKind::k_agent ||
            rope.target_id == agent.spawn.agent_id) {
            return;
        }
        if (RenderOffset const* offset = carrier_offset(rope.target_id); offset != nullptr) {
            displaceMm(rope.anchor, offset->position_mm);
        }
    };
    for (PlayerState& other : others) move_hooked_rope(other);
    if (local.has_body) move_hooked_rope(local.state);
    for (FlagState& flag : flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        if (RenderOffset const* offset = carrier_offset(flag.live.holder); offset != nullptr) {
            displaceMm(flag.live.position, offset->position_mm);
        }
    }
    for (ProjectileState& round : projectiles) {
        RenderOffset const* offset = nullptr;
        if (round.live.motion == ProjectileMotion::k_attached) {
            offset = carrier_offset(round.live.attached_agent);
        } else if (round.live.motion == ProjectileMotion::k_free) {
            auto const entry = smoothing.rounds.find(round.spawn.id);
            if (entry != smoothing.rounds.end()) offset = &entry->second;
        }
        if (offset == nullptr) continue;
        displaceMm(round.live.position, offset->position_mm);
        displaceMm(round.live.prev_position, offset->prev_position_mm);
    }
    // No local body (unspawned/dead client, or a spectator): has_body=false drives the app's
    // bird's-eye respawn picker explicitly. The armor zeroing stays purely for DISPLAY parity --
    // the HUD bars should read empty, not default-full, on the picker screen; no logic keys off
    // it.
    if (!local.has_body) local.state.live.vitals.armor = 0;
    if (local.has_body) {
        NanosecondI64 const hold = local.state.live.vitals.spawn_hold_remaining_ns;
        local.spawn_hold_left = hold;
        local.spawn_release_ready =
            local.state.spawn.hold_until_release && hold > 0 * ns && hold <= k_physics_tick_ns * ns;
    }

    m_view.world_tick = world.tick;
    m_view.constraint = effectiveConstraint(world);
    m_view.local = local;
    m_view.others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
    m_view.projectiles =
        std::make_shared<std::vector<ProjectileState> const>(std::move(projectiles));
    m_view.explosions = std::make_shared<std::vector<Explosion> const>(world.explosions);
    m_view.deployables = std::make_shared<std::vector<DeployableState> const>(world.deployables);
    m_view.flags = std::make_shared<std::vector<FlagState> const>(std::move(flags));
    m_view.rubber_patches = std::make_shared<std::vector<RubberPatch> const>(world.rubber_patches);
}

void SessionViewBuilder::setPresentation(WorldPresentation presentation) {
    m_view.presentation = std::make_shared<WorldPresentation const>(std::move(presentation));
}

void SessionViewBuilder::setRoster(std::vector<AgentIdentity> roster) {
    cleanNames(roster);
    m_view.roster = std::make_shared<std::vector<AgentIdentity> const>(std::move(roster));
}

void SessionViewBuilder::setSpectators(SpectatorList list) {
    for (std::string& name : list.names) {
        name = name.empty() ? std::string{k_invalid_player_name}
                            : cleanPlayerName(name, k_max_player_name_bytes);
    }
    m_view.spectators = std::make_shared<SpectatorList const>(std::move(list));
}

void SessionViewBuilder::setStats(std::vector<PlayerScore> stats) {
    cleanNames(stats);
    m_view.stats = std::make_shared<std::vector<PlayerScore> const>(std::move(stats));
}

void SessionViewBuilder::setSpawnMarkers(std::vector<SpawnMarkerTag> markers) {
    m_view.spawn_markers = std::make_shared<std::vector<SpawnMarkerTag> const>(std::move(markers));
}

void SessionViewBuilder::setMatch(MatchViewState match) { m_view.match = std::move(match); }

void SessionViewBuilder::setChat(std::vector<ChatLineTag> lines) {
    m_view.chat = std::make_shared<std::vector<ChatLineTag> const>(std::move(lines));
}

void SessionViewBuilder::setSession(SessionInfo info, std::uint8_t team_count) {
    m_view.session = std::move(info);
    m_view.team_count = team_count;
}

void SessionViewBuilder::setDelay(DelayView delay) { m_view.delay = delay; }

void SessionViewBuilder::setMapLoading(std::optional<shell::SessionMapLoad> loading) {
    m_view.map_loading = std::move(loading);
}

void SessionViewBuilder::setPing(NetworkPing ping) { m_view.ping = ping; }

void SessionViewBuilder::setSessionProfile(
    std::shared_ptr<profile::LiveProfile const> session_profile) {
    m_view.session_profile = std::move(session_profile);
}

void SessionViewBuilder::setHit(HitConfirmation hit) { m_view.hit = hit; }

void SessionViewBuilder::setConfirmedHit(std::int64_t at_ns, bool blocked) {
    m_view.hit.available = true;
    m_view.hit.hit_at_ns = at_ns;
    m_view.hit.blocked = blocked;
}

void SessionViewBuilder::setPredictedHit(std::int64_t at_ns) {
    m_view.hit.predicted_available = true;
    m_view.hit.predicted_at_ns = at_ns;
}

void SessionViewBuilder::setAgentDebug(std::vector<AgentDebugSample> samples) {
    m_view.agent_debug = std::make_shared<std::vector<AgentDebugSample> const>(std::move(samples));
}

void SessionViewBuilder::setReplayInputs(std::vector<ReplayAgentInput> inputs) {
    m_view.replay_inputs = std::make_shared<std::vector<ReplayAgentInput> const>(std::move(inputs));
}

void SessionViewBuilder::setTutorial(std::optional<ui::TutorialView> view) {
    m_view.tutorial = std::move(view);
}

void SessionViewBuilder::setConnectProgress(ConnectProgress progress) {
    m_view.connect = std::move(progress);
}

void SessionViewBuilder::setReplayStatus(replay::Status status) {
    m_view.replay_status = std::move(status);
}

void SessionViewBuilder::setReplayPlayback(PlaybackView playback) {
    playback.speed_fraction = playbackFractionOfPercent(playback.percent);
    m_view.replay_playback = std::move(playback);
}

void SessionViewBuilder::observeRounds(WorldState const& world) { m_round_ledger.observe(world); }

void SessionViewBuilder::addEndedRounds(std::span<EndedRound const> rounds) {
    for (EndedRound const& round : rounds) m_round_ledger.addEnded(round);
}

void SessionViewBuilder::resetRounds() {
    m_round_ledger.reset();
    ++m_view.round_epoch;
}

void SessionViewBuilder::resetWorld() {
    resetRounds();
    ++m_view.world_epoch;
}

void SessionViewBuilder::setMatchSummary(MatchSummary summary, std::int64_t received_at_ns) {
    cleanNames(summary.rows);
    bool const is_map = summary.kind == MatchSummaryKind::k_map;
    auto tag = std::make_shared<MatchSummaryTag const>(
        MatchSummaryTag{std::move(summary), received_at_ns});
    if (is_map) {
        m_view.map_summary = std::move(tag);
    } else {
        m_view.match_summary = std::move(tag);
    }
}

void SessionViewBuilder::clearMatchSummaries() {
    m_view.match_summary.reset();
    m_view.map_summary.reset();
}

void SessionViewBuilder::setPoll(PollState const& state, std::int64_t received_at_ns) {
    m_view.poll = PollView{state, received_at_ns};
}

void SessionViewBuilder::resetRoundsAbove(std::uint64_t epoch) {
    m_round_ledger.reset();
    m_view.round_epoch = std::max(m_view.round_epoch, epoch) + 1;
}

void SessionViewBuilder::resetWorldAbove(SessionView const& shown) {
    resetRoundsAbove(shown.round_epoch);
    m_view.world_epoch = std::max(m_view.world_epoch, shown.world_epoch) + 1;
}

void SessionViewBuilder::publish(SnapshotBuffer<SessionView>* out) {
    if (m_round_ledger.endedVersion() != m_published_ended_version) {
        m_view.ended_rounds =
            std::make_shared<std::vector<EndedRound> const>(m_round_ledger.ended());
        m_published_ended_version = m_round_ledger.endedVersion();
    }
    out->publish(m_view);
}

}  // namespace unbound
