/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/host_tag.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/input_timing.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tests/stress/stress_client.hpp"
#include "tests/stress/traffic_tally.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/state/agent.hpp"

#ifdef __linux__
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#include <ctime>
#endif

namespace {

struct Args {
    std::string map_path = unbound::mapFilePath("ubdev_cave_stress");
    int num_clients = 64;
    int duration_s = 60;
    std::uint16_t port = 7777;
    int ping_ms = 0;
    int jitter_ms = 0;
    double loss_pct = 0.0;
    std::string report_path;
    bool spectate = false;
    bool tally = false;
    bool light = false;
    int stall_uplink_ms = 0;
};

Args parseArgs(int argc, char** argv) {
    Args args;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--map") == 0 && i + 1 < argc) {
            args.map_path = argv[++i];
        } else if (std::strcmp(argv[i], "--clients") == 0 && i + 1 < argc) {
            args.num_clients = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--duration") == 0 && i + 1 < argc) {
            args.duration_s = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            args.port = static_cast<std::uint16_t>(std::atoi(argv[++i]));
        } else if (std::strcmp(argv[i], "--ping") == 0 && i + 1 < argc) {
            args.ping_ms = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--jitter") == 0 && i + 1 < argc) {
            args.jitter_ms = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--loss") == 0 && i + 1 < argc) {
            args.loss_pct = std::atof(argv[++i]);
        } else if (std::strcmp(argv[i], "--report") == 0 && i + 1 < argc) {
            args.report_path = argv[++i];
        } else if (std::strcmp(argv[i], "--spectate") == 0) {
            args.spectate = true;
        } else if (std::strcmp(argv[i], "--tally") == 0) {
            args.tally = true;
        } else if (std::strcmp(argv[i], "--light") == 0) {
            args.light = true;
        } else if (std::strcmp(argv[i], "--stall-uplink") == 0 && i + 1 < argc) {
            args.stall_uplink_ms = std::atoi(argv[++i]);
        }
    }
    return args;
}

char const* messageTypeName(std::size_t type) {
    using unbound::MessageType;
    switch (static_cast<MessageType>(type)) {
        case MessageType::k_snapshot:
            return "snapshot";
        case MessageType::k_snapshot_part:
            return "snapshot_part";
        case MessageType::k_reliable:
            return "reliable";
        case MessageType::k_pong:
            return "pong";
        case MessageType::k_welcome:
            return "welcome";
        case MessageType::k_roster:
            return "roster";
        case MessageType::k_stats:
            return "stats";
        case MessageType::k_stats_batch:
            return "stats_batch";
        case MessageType::k_roster_batch:
            return "roster_batch";
        case MessageType::k_spawn_markers_batch:
            return "spawn_markers_batch";
        case MessageType::k_session_info:
            return "session_info";
        case MessageType::k_hit_confirm:
            return "hit_confirm";
        case MessageType::k_spawn_markers:
            return "spawn_markers";
        case MessageType::k_match_state:
            return "match_state";
        case MessageType::k_sim_rules:
            return "sim_rules";
        case MessageType::k_spectators:
            return "spectators";
        case MessageType::k_chat_line:
            return "chat_line";
        case MessageType::k_match_event:
            return "match_event";
        case MessageType::k_join_refused:
            return "join_refused";
        case MessageType::k_team_assigned:
            return "team_assigned";
        case MessageType::k_agent_loadouts:
            return "agent_loadouts";
        case MessageType::k_action_verdicts:
            return "action_verdicts";
        case MessageType::k_game_events:
            return "game_events";
        case MessageType::k_round_listing:
            return "round_listing";
        case MessageType::k_damage_taken:
            return "damage_taken";
        case MessageType::k_voice_line:
            return "voice_line";
        case MessageType::k_poll_state:
            return "poll_state";
        case MessageType::k_server_info:
            return "server_info";
        case MessageType::k_inputs:
            return "inputs";
        case MessageType::k_ping:
            return "ping";
        case MessageType::k_hello:
            return "hello";
        case MessageType::k_player_info:
            return "player_info";
        case MessageType::k_spawn_request:
            return "spawn_request";
        default:
            return "?";
    }
}

char const* snapshotKindName(std::size_t kind) {
    switch (static_cast<unbound::SnapshotKind>(kind)) {
        case unbound::SnapshotKind::k_undecoded:
            return "undecoded";
        case unbound::SnapshotKind::k_part_delta:
            return "part_delta";
        case unbound::SnapshotKind::k_part_empty_base:
            return "part_empty_base";
    }
    return "?";
}

void printTypeTable(char const* title, std::array<unbound::MessageTally, 256> const& table) {
    std::int64_t total_bytes = 0;
    std::vector<std::size_t> types;
    for (std::size_t i = 0; i < table.size(); ++i) {
        total_bytes += table[i].bytes;
        if (table[i].messages > 0) types.push_back(i);
    }
    std::sort(types.begin(), types.end(),
              [&table](std::size_t a, std::size_t b) { return table[a].bytes > table[b].bytes; });
    std::printf("%s\n", title);
    for (std::size_t type : types) {
        std::printf("  %zu %s messages=%lld KB=%.1f share=%.1f%%\n", type, messageTypeName(type),
                    static_cast<long long>(table[type].messages), table[type].bytes / 1024.0,
                    total_bytes > 0 ? 100.0 * static_cast<double>(table[type].bytes) /
                                          static_cast<double>(total_bytes)
                                    : 0.0);
    }
}

void printTrafficSummary(unbound::TrafficTally const& all, double client_seconds,
                         double mean_max_gap_ms, bool tally, std::string const& host_reliable_line,
                         std::uint64_t host_tag_drops) {
    printTypeTable("Received payload by type (all clients):", all.by_type);
    printTypeTable("Inside reliable bundles:", all.inner_by_type);
    printTypeTable("Sent payload by type (all clients):", all.sent_by_type);
    std::int64_t sent = 0;
    for (unbound::MessageTally const& tally_of_type : all.sent_by_type) {
        sent += tally_of_type.messages;
    }
    std::printf("Uplink datagrams per client and second: %.1f\n",
                client_seconds > 0.0 ? static_cast<double>(sent) / client_seconds : 0.0);
    for (std::size_t k = 0; k < unbound::k_snapshot_kind_count; ++k) {
        std::vector<std::size_t> const& sizes = all.snapshot_sizes[k];
        if (sizes.empty()) continue;
        double sum = 0.0;
        std::size_t multi = 0;
        std::size_t max = 0;
        for (std::size_t size : sizes) {
            sum += static_cast<double>(size);
            if (size > unbound::k_max_whole_payload_bytes) ++multi;
            max = std::max(max, size);
        }
        double const count = static_cast<double>(sizes.size());
        std::printf(
            "Snapshots %s: count=%zu mean=%.0f p50=%zu p95=%zu max=%zu datagrams/snapshot=%.2f "
            "multi-datagram=%.1f%%\n",
            snapshotKindName(k), sizes.size(), sum / count,
            unbound::nearestRankPercentile(sizes, 0.5), unbound::nearestRankPercentile(sizes, 0.95),
            max, static_cast<double>(all.snapshot_datagrams[k]) / count,
            100.0 * static_cast<double>(multi) / count);
    }
    if (!all.parts_per_tick.empty()) {
        double sum = 0.0;
        std::size_t max = 0;
        for (std::size_t const count : all.parts_per_tick) {
            sum += static_cast<double>(count);
            max = std::max(max, count);
        }
        std::printf("Snapshot parts: ticks=%zu mean=%.2f max=%zu partial_applied=%lld\n",
                    all.parts_per_tick.size(), sum / static_cast<double>(all.parts_per_tick.size()),
                    max, static_cast<long long>(all.partial_applied));
    }
    std::printf("Snapshot gaps: applied=%lld worst max gap=%.1f ms mean max gap=%.1f ms\n",
                static_cast<long long>(all.snapshots_applied), all.max_snapshot_gap_ms,
                mean_max_gap_ms);
    std::int64_t const bundles =
        all.by_type[static_cast<std::size_t>(unbound::MessageType::k_reliable)].messages;
    double const seqs = static_cast<double>(all.reliable_seqs);
    std::printf(
        "Reliable host to clients: bundles=%lld entries=%lld seqs=%lld entries/seq=%.2f "
        "bundles/seq=%.2f\n",
        static_cast<long long>(bundles), static_cast<long long>(all.reliable_entries),
        static_cast<long long>(all.reliable_seqs),
        seqs > 0 ? static_cast<double>(all.reliable_entries) / seqs : 0.0,
        seqs > 0 ? static_cast<double>(bundles) / seqs : 0.0);
    std::int64_t delivered = 0;
    for (unbound::MessageTally const& inner : all.inner_by_type) delivered += inner.messages;
    std::printf("Reliable early deliveries: early=%lld share=%.3f\n",
                static_cast<long long>(all.reliable_early),
                delivered > 0
                    ? static_cast<double>(all.reliable_early) / static_cast<double>(delivered)
                    : 0.0);
    std::printf("%s\n", host_reliable_line.c_str());
    std::printf("Host tag drops: %llu\n", static_cast<unsigned long long>(host_tag_drops));
    if (!tally) return;
    auto const& d = all.delta_part_bytes;
    std::printf(
        "Delta parts (with --tally): head=%.1f agents=%.1f projectiles=%.1f explosions=%.1f "
        "deployables=%.1f "
        "flags=%.1f rubber=%.1f tail=%.1f\n",
        d[0] / 1024.0, d[1] / 1024.0, d[2] / 1024.0, d[3] / 1024.0, d[4] / 1024.0, d[5] / 1024.0,
        d[6] / 1024.0, d[7] / 1024.0);
    std::printf("Agent entries (with --tally): owner mean=%.1f n=%lld  public mean=%.1f n=%lld\n",
                all.owner_entry_count > 0 ? static_cast<double>(all.owner_entry_bytes) /
                                                static_cast<double>(all.owner_entry_count)
                                          : 0.0,
                static_cast<long long>(all.owner_entry_count),
                all.public_entry_count > 0 ? static_cast<double>(all.public_entry_bytes) /
                                                 static_cast<double>(all.public_entry_count)
                                           : 0.0,
                static_cast<long long>(all.public_entry_count));
}

#ifdef __linux__
pid_t launchSpectator(std::uint16_t port) {
    pid_t pid = fork();
    if (pid == 0) {
        std::string port_str = std::to_string(port);
        execlp("./play", "./play", "--connect", "127.0.0.1", "--port", port_str.c_str(), nullptr);
        _exit(1);
    }
    return pid;
}
#endif

/// \brief What one pass of the host cost its thread. Times in ms.
struct TickCost {
    /// The host's count of ticks after this one: the loop index plus one.
    int count = 0;
    double wall = 0.0;
    /// Shares of `wall`: GameHost::poll, the simulation step, the rest of GameHost::tick.
    double poll = 0.0;
    double step = 0.0;
    double rest = 0.0;
    /// Time the thread ran on a CPU, and how often it was taken off one.
    double cpu = 0.0;
    long switched_out = 0;
    long page_faults = 0;
    std::size_t agents = 0;
    std::size_t joiners = 0;
    std::uint64_t bytes_sent = 0;
};

/// \brief What the calling thread has used since it started.
struct ThreadUsage {
    double cpu_ms = 0.0;
    long switched_out = 0;
    long page_faults = 0;
};

/// \brief The calling thread's usage so far.
ThreadUsage threadUsage() {
    timespec cpu{};
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu);
    rusage usage{};
    getrusage(RUSAGE_THREAD, &usage);
    return {.cpu_ms =
                (static_cast<double>(cpu.tv_sec) * 1e3) + (static_cast<double>(cpu.tv_nsec) / 1e6),
            .switched_out = usage.ru_nivcsw,
            .page_faults = usage.ru_minflt + usage.ru_majflt};
}

constexpr double k_long_tick_ms = 2.0;
constexpr std::size_t k_longest_kept = 5;

/// \brief The longest passes of a run, and how many were long.
struct LongTicks {
    /// At most k_longest_kept, the greatest `wall` first.
    std::vector<TickCost> longest;
    /// Passes over k_long_tick_ms, and those of them with `cpu` under half of `wall`.
    int over = 0;
    int off_cpu = 0;
};

/// \brief Counts `cost` in `ticks` and keeps it when it is among the longest.
void noteTick(LongTicks& ticks, TickCost const& cost) {
    if (cost.wall > k_long_tick_ms) {
        ++ticks.over;
        if (cost.cpu < cost.wall / 2.0) ++ticks.off_cpu;
    }
    ticks.longest.insert(
        std::ranges::upper_bound(ticks.longest, cost.wall, std::ranges::greater{}, &TickCost::wall),
        cost);
    if (ticks.longest.size() > k_longest_kept) ticks.longest.pop_back();
}

/// \brief Prints the count of long passes and one line per kept one, marked `snapshot`
///   when the host sends those at its count, and `broadcast`, `stats` or `roster` when it repeats
///   the common group, the stats or the roster there.
void printLongTicks(LongTicks const& ticks, int snapshot_period) {
    std::printf("Ticks over %.0f ms: %d, of them %d less than half on the CPU\n", k_long_tick_ms,
                ticks.over, ticks.off_cpu);
    for (TickCost const& cost : ticks.longest) {
        std::uint64_t const phase =
            static_cast<std::uint64_t>(cost.count) % unbound::k_roster_rebroadcast_ticks;
        char const* broadcast = "";
        if (phase == 0) broadcast = " broadcast";
        if (phase == unbound::k_stats_broadcast_offset_ticks) broadcast = " stats";
        if (phase == unbound::k_roster_broadcast_offset_ticks) broadcast = " roster";
        std::printf(
            "Longest: count=%d wall=%.2f poll=%.2f step=%.2f rest=%.2f cpu=%.2f ms "
            "switched_out=%ld faults=%ld agents=%zu joiners=%zu sent=%.1f KB%s%s\n",
            cost.count, cost.wall, cost.poll, cost.step, cost.rest, cost.cpu, cost.switched_out,
            cost.page_faults, cost.agents, cost.joiners,
            static_cast<double>(cost.bytes_sent) / 1024.0,
            cost.count % snapshot_period == 0 ? " snapshot" : "", broadcast);
    }
}

}  // namespace

int main(int argc, char** argv) {
    Args const args = parseArgs(argc, argv);
    // The announced name stays the short run-tree-relative one (the wire caps it at 64 bytes and
    // clients resolve it themselves); only the harness's own load uses the resolved path.
    std::string const map_file =
        unbound::platform::resolveRuntimePath(unbound::mapFilePath(args.map_path));

    std::printf("[harness] loading map: %s\n", map_file.c_str());
    unbound::GameMap map;
    try {
        map = unbound::loadMap(map_file);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "failed to load map '%s': %s\n", map_file.c_str(), e.what());
        return 1;
    }

    std::printf("[harness] starting server on port %u, %d%s clients, %d seconds\n", args.port,
                args.num_clients, args.light ? " light" : "", args.duration_s);

    unbound::UdpChannel server_link(args.port);
    server_link.setLatchFilter(static_cast<std::uint8_t>(unbound::MessageType::k_hello));
    server_link.setHostTags(unbound::k_untagged_host_messages);
    server_link.setFullReply(unbound::encodeJoinRefused(unbound::JoinRefusalReason::k_server_full));

    unbound::WorldState world;
    world.rules.slice = unbound::Slice{};
    world.rules.constraint = unbound::freeHeading();

    constexpr std::size_t k_history = 256;
    constexpr int k_snapshot_period = 5;
    auto spawn_factory = [&map](unbound::Loadout const& loadout, double x, double y) {
        return unbound::makeSpawnState(map, x, y, loadout, unbound::spawnHoldFromDelay(0.0));
    };
    unbound::GameHost host(map, std::move(world), &server_link, spawn_factory, k_history,
                           k_snapshot_period);

    unbound::ModeRules rules;
    rules.team_count = 2;
    rules.friendly_fire = true;
    host.setModeRules(rules);
    host.setRespawnDelay(0.0);
    host.configureServerInfo("stress_test", unbound::mapFilePath(args.map_path),
                             args.num_clients + 8, false);
    server_link.setQueryResponder(
        static_cast<std::uint8_t>(unbound::MessageType::k_server_info_request),
        [&host] { return unbound::encodeServerInfo(host.serverInfo()); });

#ifdef __linux__
    pid_t spectator_pid = 0;
    if (args.spectate) {
        spectator_pid = launchSpectator(args.port);
        std::printf("[harness] launched spectator (pid %d)\n", spectator_pid);
    }
#endif

    constexpr std::int64_t k_tick_ns = 10'000'000;
    int const duration_ticks = args.duration_s * 100;

    std::atomic<bool> stop{false};
    auto const shared_map = std::make_shared<unbound::GameMap const>(map);
    std::vector<unbound::StressClient> clients;
    clients.reserve(args.num_clients);

    for (int i = 0; i < args.num_clients; ++i) {
        unbound::StressClientConfig cfg;
        cfg.map = shared_map;
        cfg.host_address = "127.0.0.1";
        cfg.port = args.port;
        cfg.team_id = static_cast<std::uint8_t>((i % 2) + 1);
        cfg.suit =
            unbound::suit::k_suits[static_cast<std::size_t>(i) % unbound::suit::k_suits.size()]
                .type;
        cfg.link = unbound::LinkConditions{args.ping_ms, args.jitter_ms, args.loss_pct};
        cfg.tally = args.tally;
        cfg.light = args.light;
        cfg.input_seed = static_cast<std::uint32_t>(i * 1000);
        cfg.player_name = "bot_" + std::to_string(i);
        cfg.client_index = i;
        cfg.duration_ticks = duration_ticks;
        if (i == 0) cfg.stall_uplink_ms = args.stall_uplink_ms;
        clients.emplace_back(std::move(cfg));
    }

    std::vector<std::thread> threads;
    threads.reserve(args.num_clients);
    for (int i = 0; i < args.num_clients; ++i) {
        threads.emplace_back([&clients, i, &stop] { clients[i].run(stop); });
    }

    std::ofstream csv;
    if (!args.report_path.empty()) {
        csv.open(args.report_path);
        csv << "tick,wall_us,agents,projectiles,bytes_in,bytes_out,clients,send_failures\n";
    }

    auto next_tick = std::chrono::steady_clock::now();
    constexpr auto k_tick_period = std::chrono::nanoseconds(k_tick_ns);
    double total_tick_ms = 0.0;
    double max_tick_ms = 0.0;
    int tick_count = 0;
    LongTicks long_ticks;
    auto const start = std::chrono::steady_clock::now();
    auto last_report = start;
    std::uint64_t last_bytes_in = 0;
    std::uint64_t last_bytes_out = 0;
    std::uint64_t last_send_failures = 0;
    unbound::InputTimingWindow input_timing_total;
    auto const take_input_timings = [&] {
        for (unbound::JoinerInputTiming const& timing : host.takeJoinerInputTimings()) {
            unbound::mergeInputTiming(&input_timing_total, timing.window);
        }
    };

    for (int t = 0; t < duration_ticks; ++t) {
        unbound::WorldStepTiming step_timing;
        std::uint64_t const sent_before = server_link.bytesSent();
        ThreadUsage const usage_before = threadUsage();
        auto const t0 = std::chrono::steady_clock::now();
        host.poll();
        auto const polled = std::chrono::steady_clock::now();
        host.tick(&step_timing);
        auto const t1 = std::chrono::steady_clock::now();
        ThreadUsage const usage_after = threadUsage();
        double const ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        double const poll_ms = std::chrono::duration<double, std::milli>(polled - t0).count();
        double const step_ms = static_cast<double>(step_timing.total_ns) / 1e6;
        noteTick(long_ticks,
                 TickCost{.count = t + 1,
                          .wall = ms,
                          .poll = poll_ms,
                          .step = step_ms,
                          .rest = ms - poll_ms - step_ms,
                          .cpu = usage_after.cpu_ms - usage_before.cpu_ms,
                          .switched_out = usage_after.switched_out - usage_before.switched_out,
                          .page_faults = usage_after.page_faults - usage_before.page_faults,
                          .agents = host.state().agents.size(),
                          .joiners = host.joinerCount(),
                          .bytes_sent = server_link.bytesSent() - sent_before});
        total_tick_ms += ms;
        if (ms > max_tick_ms) max_tick_ms = ms;
        ++tick_count;

        if (t1 - last_report >= std::chrono::seconds(1)) {
            std::uint64_t const bytes_in = server_link.bytesReceived();
            std::uint64_t const bytes_out = server_link.bytesSent();
            std::uint64_t const send_failures = server_link.sendFailures();
            auto const& state = host.state();
            std::printf(
                "[harness] t=%d  agents=%zu  projs=%zu  in=%.1f KB/s  out=%.1f KB/s  "
                "send_failures=%llu/s  clients=%zu  tick=%.2f ms\n",
                t, state.agents.size(), state.projectiles.size(),
                static_cast<double>(bytes_in - last_bytes_in) / 1024.0,
                static_cast<double>(bytes_out - last_bytes_out) / 1024.0,
                static_cast<unsigned long long>(send_failures - last_send_failures),
                host.joinerCount(), ms);

            if (csv.is_open()) {
                auto const wall_us =
                    std::chrono::duration_cast<std::chrono::microseconds>(t1 - start).count();
                csv << t << "," << wall_us << "," << state.agents.size() << ","
                    << state.projectiles.size() << "," << bytes_in << "," << bytes_out << ","
                    << host.joinerCount() << "," << send_failures << "\n";
            }

            take_input_timings();
            last_bytes_in = bytes_in;
            last_bytes_out = bytes_out;
            last_send_failures = send_failures;
            last_report = t1;
        }

        next_tick += k_tick_period;
        std::this_thread::sleep_until(next_tick);
    }

    take_input_timings();
    stop.store(true);
    std::printf("[harness] stopping clients...\n");
    for (auto& t : threads) t.join();

    // ISSUE 26-12-31-00 The server's cost on a Raspberry Pi 5 is not measured
    double const avg_tick_ms = total_tick_ms / tick_count;
    std::printf("\n=== SUMMARY ===\n");
    std::printf("Duration: %d s (%d ticks)\n", args.duration_s, tick_count);
    std::printf("Avg tick: %.3f ms  Max tick: %.3f ms  Budget: %.1f%%\n", avg_tick_ms, max_tick_ms,
                avg_tick_ms / 10.0 * 100.0);
    printLongTicks(long_ticks, k_snapshot_period);
    std::printf("Server bandwidth: in=%.1f KB total  out=%.1f KB total  send failures=%llu\n",
                server_link.bytesReceived() / 1024.0, server_link.bytesSent() / 1024.0,
                static_cast<unsigned long long>(server_link.sendFailures()));

    int total_deaths = 0;
    int total_snaps = 0;
    double worst_rtt = 0.0;
    unbound::TrafficTally all_traffic;
    double sum_max_gap_ms = 0.0;
    int gap_clients = 0;
    std::uint64_t host_tag_drops = 0;
    for (int i = 0; i < args.num_clients; ++i) {
        auto const& m = clients[i].metrics();
        all_traffic.merge(m.traffic);
        if (m.traffic.snapshots_applied > 1) {
            sum_max_gap_ms += m.traffic.max_snapshot_gap_ms;
            ++gap_clients;
        }
        total_deaths += m.deaths;
        host_tag_drops += m.host_tag_drops;
        total_snaps += m.snapshots_received;
        if (m.max_rtt_ms > worst_rtt) worst_rtt = m.max_rtt_ms;
    }
    std::printf("Clients: %d  Total deaths: %d  Total snapshots: %d  Worst RTT: %.1f ms\n",
                args.num_clients, total_deaths, total_snaps, worst_rtt);
    std::printf("Link: ping=%d ms jitter=%d ms loss=%.1f %%\n", args.ping_ms, args.jitter_ms,
                args.loss_pct);
    auto const slack_ms = [&](double q) {
        std::optional<std::int64_t> const ticks =
            unbound::slackPercentileTicks(input_timing_total.slack, q);
        return ticks ? std::to_string(*ticks * (k_tick_ns / 1'000'000)) + "ms" : std::string("n/a");
    };
    std::printf(
        "Input timing: coasted=%lld late_inputs=%lld/%lld late_actions=%lld refused_late=%lld "
        "slack p5=%s p50=%s\n",
        static_cast<long long>(input_timing_total.coasted_ticks),
        static_cast<long long>(input_timing_total.slack.late),
        static_cast<long long>(input_timing_total.slack.count),
        static_cast<long long>(input_timing_total.late_actions),
        static_cast<long long>(input_timing_total.refused_late), slack_ms(0.05).c_str(),
        slack_ms(0.5).c_str());
    printTrafficSummary(
        all_traffic, static_cast<double>(args.num_clients) * args.duration_s,
        gap_clients > 0 ? sum_max_gap_ms / gap_clients : 0.0, args.tally,
        "Reliable host refusals: refused=" + std::to_string(host.reliableSendsRefused()) +
            " events_shed=" + std::to_string(host.gameEventBatchesShed()),
        host_tag_drops);

    if (!args.report_path.empty()) {
        std::printf("CSV report: %s\n", args.report_path.c_str());
    }

#ifdef __linux__
    if (spectator_pid > 0) {
        kill(spectator_pid, SIGTERM);
        waitpid(spectator_pid, nullptr, 0);
    }
#endif

    return 0;
}
