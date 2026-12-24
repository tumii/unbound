/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/dedicated_server.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/process.hpp"
#include "src/unbound/platform/stop_signal.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/host_commands.hpp"
#include "src/unbound/session/host_port_mapping.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/net_stats.hpp"
#include "src/unbound/session/overview_log.hpp"
#include "src/unbound/session/session_replay.hpp"
#include "src/unbound/session/session_tuning.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/session/tick_load.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "unbound/game/player_limit.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/profile/capture_json.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

int runDedicatedServer(GameMap const* map, ServeSettings serve_settings, std::uint16_t port,
                       MovementConstraint session_constraint, ModeRules mode_rules,
                       std::int32_t ctf_overtime_min, double respawn_delay_s,
                       double spawn_reservation_distance_m, int bots, int bot_team,
                       bool upnp_enabled, ServeProfile const& capture) {
    NanosecondI64 const spawn_hold = spawnHoldFromDelay(respawn_delay_s);
    UdpChannel link(port);
    link.setLatchFilter(static_cast<std::uint8_t>(MessageType::k_hello));
    link.setHostTags(k_untagged_host_messages);
    link.setFullReply(encodeJoinRefused(JoinRefusalReason::k_server_full));
    link.setLogNewPeers(true);
    printHostingBanner(
        port, link.socketBuffers(),
        platform::SocketBufferSizes{.send_bytes = UdpChannel::k_requested_send_buffer_bytes,
                                    .receive_bytes = UdpChannel::k_requested_receive_buffer_bytes});
    app::HostPortMapping const port_mapping(upnp_enabled, port);
    std::printf(
        "[serve] '%s' on udp/%u -- map %s, max %d players, %d spectators, %s (Ctrl-C stops)\n",
        serve_settings.server_name.c_str(), port, serve_settings.map_name.c_str(),
        serve_settings.max_players,
        spectatorPlaces(serve_settings.max_players, serve_settings.max_spectators),
        session_constraint.clamped() ? "clamped (y0)" : "unclamped");
    ResolvedAdminPassword const admin = resolveAdminPassword(
        serve_settings.admin_password,
        (std::uint64_t{std::random_device{}()} << 32) ^ std::random_device{}());
    std::printf("[serve] %s\n", adminPasswordLine(admin).c_str());

    // The PURE server world: no ego -- just the bots, so a joiner has
    // something on the field. The session constraint (announced to joiners)
    // decides whether that world clamps to the shared slice or runs free.
    std::mt19937 bot_rng(0xB0715EEDu);
    WorldState world;
    world.rules.slice = Slice{};
    world.rules.constraint = session_constraint;
    std::vector<BotEntry> bot_roster =
        seedBotRoster(bots, requestedBotTeam(bot_team), k_ego_agent_id + 1);
    for (PlayerState const& bot :
         spawnBots(*map, world.rules.slice, session_constraint, bot_rng,
                   resolvedRoster(bot_roster, mode_rules.team_count), spawn_hold)) {
        world.agents.push_back(bot);
    }

    // A /map command's new copy: GameHost::changeMap replaces its OWN GameServer's map, but
    // spawn_factory (below) and every future spawnBots call on this thread must place bodies
    // against the CURRENT map too -- see runHostThread's identical active_map/owned_map pair.
    std::optional<GameMap> owned_map;
    GameMap const* active_map = map;
    auto spawn_factory = [&active_map, respawn_delay_s](Loadout const& loadout, double x,
                                                        double y) {
        return makeSpawnState(*active_map, x, y, loadout, spawnHoldFromDelay(respawn_delay_s));
    };
    GameHost host(*map, std::move(world), &link, spawn_factory, k_server_history_capacity,
                  k_snapshot_period_ticks);
    host.setModeRules(mode_rules);  // the served match's rules, before the first tick
    host.setRespawnDelay(respawn_delay_s);
    host.setSpawnReservationDistance(spawn_reservation_distance_m);
    host.setSliceViewAllowed(serve_settings.slice_view_allowed);
    host.setSpectatorDelay(serve_settings.spectator_delay_s);
    host.setAdminPassword(admin.password);
    host.configureServerInfo(serve_settings.server_name, serve_settings.map_name,
                             serve_settings.max_players, /*local_player_is_playing=*/false,
                             serve_settings.max_spectators);
    host.setMapCatalog(discoverMapCatalog(platform::resolveRuntimePath("maps")));
    host.setCommandSessionFacts(bot_roster.size(), mapHostsSliceWars(*map));
    std::string map_stem = stemOfMapPath(serve_settings.map_name);
    ModeRules const configured_rules = mode_rules;
    host.setCommandConfiguredRules(configured_rules, ctf_overtime_min);
    RuleOverlay rule_overlay;
    std::string running_preset;
    replay::Settings replay_settings = serve_settings.replay;
    replay_settings.ring = false;
    replay::RecordingSession replay(replay::Role::k_server, replay_settings);
    host.setRecordFeed(true);
    if (replay_settings.record_on_start) {
        std::printf("[serve] recording replays to %s (%s)\n",
                    replay_settings.directory.string().c_str(),
                    std::string(replay::fidelityName(replay_settings.fidelity)).c_str());
    }
    beginReplayMap(replay, map_stem, "serve");
    host.setRecordingStatus(replay.status().recording, replay_settings.fidelity);
    HostCommandTarget command_target{host,
                                     bot_roster,
                                     owned_map,
                                     active_map,
                                     map_stem,
                                     mode_rules,
                                     configured_rules,
                                     ctf_overtime_min,
                                     rule_overlay,
                                     running_preset,
                                     session_constraint,
                                     bot_rng,
                                     spawn_hold,
                                     "serve",
                                     replay,
                                     replay_settings.fidelity};
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_server_info_request),
                           [&host] { return encodeServerInfo(host.serverInfo()); });
    // The minimap watch queries (browser panel, out-of-band like server info above), answered on
    // this thread inside host.poll(). overview_log answers both from the current map (active_map,
    // which a /map replaces), and as the match was the spectator delay ago while the match is
    // shown late: anyone can ask without joining.
    OverviewLog overview_log(serve_settings.spectator_delay_s);
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_request),
                           [&host, &active_map, &overview_log] {
                               return overview_log.overview(host.matchDelayed(), host.state(),
                                                            *active_map);
                           });
    link.setQueryResponder(static_cast<std::uint8_t>(MessageType::k_overview_terrain_request),
                           [&host, &active_map, &overview_log] {
                               return overview_log.terrain(host.matchDelayed(), *active_map,
                                                           host.mapGeneration());
                           });

    std::optional<profile::ThreadProfile> serve_profile;
    if (!capture.out.empty()) {
        serve_profile.emplace(profile::ThreadProfileSettings{"serve", profile::k_capture_retain_ns,
                                                             profile::k_capture_warmup_ns,
                                                             k_physics_tick_ns});
    }
    app::ProfileInstall const profile_install(serve_profile ? &*serve_profile : nullptr);
    platform::TimerResolutionRequest const timer_resolution;
    TickLoadMeter tick_load;
    NetWindowStats net_previous;

    std::vector<std::uint64_t> served_ids;
    auto const loop_start = std::chrono::steady_clock::now();
    auto next_tick = loop_start;
    std::optional<std::string> fatal;
    while (!platform::stopRequested()) {
        auto const work_start = std::chrono::steady_clock::now();
        try {
            if (capture.seconds &&
                work_start - loop_start >= std::chrono::seconds(*capture.seconds)) {
                std::printf("[serve] --profile-seconds reached\n");
                break;
            }
            {
                profile::FrameScope const frame;
                {
                    profile::Scope const poll_scope("serve.poll");
                    host.poll();
                }
                {
                    profile::Scope const tick_scope("serve.tick");
                    host.tick();
                }
                overview_log.tick(host.state(), *active_map, host.mapGeneration());
                {
                    profile::Scope const record_scope("serve.record");
                    replay.serverTick(host.state(), host.lastAppliedInput(), host.takeRecordFeed(),
                                      host.presentation());
                }
                profile::Scope const commands_scope("serve.commands");
                for (PendingCommand const& pending : host.takePendingCommands()) {
                    (void)executeHostCommand(command_target, pending);
                }
                std::vector<std::uint64_t> const ids = host.clientIds();
                if (ids != served_ids) {
                    for (std::uint64_t const id : ids) {
                        if (std::find(served_ids.begin(), served_ids.end(), id) ==
                            served_ids.end()) {
                            std::printf("[serve] player joined (agent %llu) -- %zu playing\n",
                                        static_cast<unsigned long long>(id), ids.size());
                        }
                    }
                    for (std::uint64_t const id : served_ids) {
                        if (std::find(ids.begin(), ids.end(), id) == ids.end()) {
                            std::printf("[serve] player left (agent %llu) -- %zu playing\n",
                                        static_cast<unsigned long long>(id), ids.size());
                        }
                    }
                    served_ids = ids;
                }
            }
        } catch (std::exception const& e) {
            fatal = e.what();
            break;
        }
        auto const work_end = std::chrono::steady_clock::now();
        next_tick += std::chrono::nanoseconds(k_physics_tick_ns);
        if (std::optional<TickLoadReport> const report = tick_load.record(
                std::chrono::duration_cast<std::chrono::nanoseconds>(work_end - work_start).count(),
                std::chrono::duration_cast<std::chrono::nanoseconds>(work_end - next_tick)
                    .count())) {
            bool const behind = sustainedOverrun(*report);
            std::vector<JoinerInputTiming> const timings = host.takeJoinerInputTimings();
            InputSlackStats pooled_slack;
            for (JoinerInputTiming const& timing : timings) {
                mergeSlack(&pooled_slack, timing.window.slack);
            }
            if (!served_ids.empty() || behind) {
                std::vector<JoinerRtt> const rtts = host.joinerRtts();
                std::vector<double> joiner_rtt_ms;
                for (JoinerRtt const& rtt : rtts) {
                    joiner_rtt_ms.push_back(rtt.estimate.srtt_ticks *
                                            static_cast<double>(k_physics_tick_ns) / 1e6);
                }
                std::printf(
                    "[serve] %s\n",
                    tickLoadLine(*report, served_ids.size(), joiner_rtt_ms, pooled_slack).c_str());
                for (JoinerInputTiming const& timing : timings) {
                    if (!inputTimingLate(timing.window)) continue;
                    std::optional<double> rtt_ms;
                    for (std::size_t i = 0; i < rtts.size(); ++i) {
                        if (rtts[i].peer == timing.peer) rtt_ms = joiner_rtt_ms[i];
                    }
                    std::printf("[serve] %s\n",
                                inputTimingLine(timing.agent_id, timing.window, rtt_ms).c_str());
                }
            }
            VersionRefusals const refusals = host.takeVersionRefusals();
            NetWindowStats const net_window{
                .seconds = report->ticks * static_cast<double>(k_physics_tick_ns) / 1e9,
                .bytes_in = link.bytesReceived() - net_previous.bytes_in,
                .bytes_out = link.bytesSent() - net_previous.bytes_out,
                .peers = link.peerCount(),
                .admitted = link.admissions() - net_previous.admitted,
                .admit_drops = link.admissionDrops() - net_previous.admit_drops,
                .send_failures = link.sendFailures() - net_previous.send_failures,
                .refusals = refusals,
            };
            net_previous = NetWindowStats{.bytes_in = link.bytesReceived(),
                                          .bytes_out = link.bytesSent(),
                                          .admitted = link.admissions(),
                                          .admit_drops = link.admissionDrops(),
                                          .send_failures = link.sendFailures()};
            if (!served_ids.empty() || net_window.admitted > 0 || net_window.admit_drops > 0 ||
                refusals.count > 0) {
                std::printf("[serve] %s\n", netStatsLine(net_window).c_str());
            }
            if (behind) {
                std::printf("[serve] warning: falling behind the tick rate (%d of %d ticks late)\n",
                            report->late, report->ticks);
            }
        }
        std::this_thread::sleep_until(next_tick);
    }
    if (fatal) {
        std::printf("[serve] fatal: %s\n", fatal->c_str());
        if (replay.status().recording) {
            if (auto const saved = replay.stop()) std::printf("[serve] saved %s\n", saved->c_str());
        }
    } else {
        std::printf("[serve] stopping\n");
    }
    if (serve_profile) {
        std::vector<profile::ThreadCapture> const captures{serve_profile->capture()};
        if (profile::writeCapture(capture.out, capture.source, captures)) {
            std::printf("[profile] wrote %s/trace.json and %s/summary.json\n",
                        capture.out.string().c_str(), capture.out.string().c_str());
        }
    }
    return fatal ? 1 : 0;
}

}  // namespace unbound
