#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/app/session.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tests/stress/stress_client.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/state/agent.hpp"

#ifdef __linux__
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <csignal>
#endif

namespace {

struct Args {
    std::string map_path = "maps/cave_stress.fpsmap";
    int num_clients = 64;
    int duration_s = 60;
    std::uint16_t port = 7777;
    int ping_ms = 0;
    int jitter_ms = 0;
    double loss_pct = 0.0;
    std::string report_path;
    bool spectate = false;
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
        }
    }
    return args;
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

}  // namespace

int main(int argc, char** argv) {
    Args const args = parseArgs(argc, argv);
    // The announced name stays the short run-tree-relative one (the wire caps it at 64 bytes and
    // clients resolve it themselves); only the harness's own load uses the resolved path.
    std::string const map_file = unbound::platform::resolveRuntimePath(args.map_path);

    std::printf("[harness] loading map: %s\n", map_file.c_str());
    unbound::GameMap map;
    try {
        map = unbound::loadMap(map_file);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "failed to load map '%s': %s\n", map_file.c_str(), e.what());
        return 1;
    }

    std::printf("[harness] starting server on port %u, %d clients, %d seconds\n", args.port,
                args.num_clients, args.duration_s);

    unbound::UdpChannel server_link(args.port);
    server_link.setLatchFilter(static_cast<std::uint8_t>(unbound::MessageType::k_hello));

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
    host.configureServerInfo("stress_test", args.map_path, args.num_clients + 8, false);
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

    // ISSUE 26-09-26-05 Hand-written suit lists should read suit::k_suits
    unbound::suit::SuitType const suits[] = {unbound::suit::SuitType::k_light,
                                             unbound::suit::SuitType::k_medium,
                                             unbound::suit::SuitType::k_heavy};
    for (int i = 0; i < args.num_clients; ++i) {
        unbound::StressClientConfig cfg;
        cfg.map = shared_map;
        cfg.host_address = "127.0.0.1";
        cfg.port = args.port;
        cfg.team_id = static_cast<std::uint8_t>((i % 2) + 1);
        cfg.suit = suits[i % 3];
        cfg.artificial_ping_ms = args.ping_ms;
        cfg.artificial_jitter_ms = args.jitter_ms;
        cfg.artificial_loss_pct = args.loss_pct;
        cfg.input_seed = static_cast<std::uint32_t>(i * 1000);
        cfg.player_name = "bot_" + std::to_string(i);
        cfg.client_index = i;
        cfg.duration_ticks = duration_ticks;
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
        csv << "tick,wall_us,agents,projectiles,bytes_in,bytes_out,clients\n";
    }

    auto next_tick = std::chrono::steady_clock::now();
    constexpr auto k_tick_period = std::chrono::nanoseconds(k_tick_ns);
    double total_tick_ms = 0.0;
    double max_tick_ms = 0.0;
    int tick_count = 0;
    auto const start = std::chrono::steady_clock::now();
    auto last_report = start;
    std::uint64_t last_bytes_in = 0;
    std::uint64_t last_bytes_out = 0;

    for (int t = 0; t < duration_ticks; ++t) {
        auto const t0 = std::chrono::steady_clock::now();
        host.poll();
        host.tick();
        auto const t1 = std::chrono::steady_clock::now();
        double const ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        total_tick_ms += ms;
        if (ms > max_tick_ms) max_tick_ms = ms;
        ++tick_count;

        if (t1 - last_report >= std::chrono::seconds(1)) {
            std::uint64_t const bytes_in = server_link.bytesReceived();
            std::uint64_t const bytes_out = server_link.bytesSent();
            auto const& state = host.state();
            std::printf(
                "[harness] t=%d  agents=%zu  projs=%zu  in=%.1f KB/s  out=%.1f KB/s  "
                "clients=%zu  tick=%.2f ms\n",
                t, state.agents.size(), state.projectiles.size(),
                static_cast<double>(bytes_in - last_bytes_in) / 1024.0,
                static_cast<double>(bytes_out - last_bytes_out) / 1024.0, host.joinerCount(), ms);

            if (csv.is_open()) {
                auto const wall_us =
                    std::chrono::duration_cast<std::chrono::microseconds>(t1 - start).count();
                csv << t << "," << wall_us << "," << state.agents.size() << ","
                    << state.projectiles.size() << "," << bytes_in << "," << bytes_out << ","
                    << host.joinerCount() << "\n";
            }

            last_bytes_in = bytes_in;
            last_bytes_out = bytes_out;
            last_report = t1;
        }

        next_tick += k_tick_period;
        std::this_thread::sleep_until(next_tick);
    }

    stop.store(true);
    std::printf("[harness] stopping clients...\n");
    for (auto& t : threads) t.join();

    double const avg_tick_ms = total_tick_ms / tick_count;
    std::printf("\n=== SUMMARY ===\n");
    std::printf("Duration: %d s (%d ticks)\n", args.duration_s, tick_count);
    std::printf("Avg tick: %.3f ms  Max tick: %.3f ms  Budget: %.1f%%\n", avg_tick_ms, max_tick_ms,
                avg_tick_ms / 10.0 * 100.0);
    std::printf("Server bandwidth: in=%.1f KB total  out=%.1f KB total\n",
                server_link.bytesReceived() / 1024.0, server_link.bytesSent() / 1024.0);

    int total_deaths = 0;
    int total_snaps = 0;
    double worst_rtt = 0.0;
    for (int i = 0; i < args.num_clients; ++i) {
        auto const& m = clients[i].metrics();
        total_deaths += m.deaths;
        total_snaps += m.snapshots_received;
        if (m.max_rtt_ms > worst_rtt) worst_rtt = m.max_rtt_ms;
    }
    std::printf("Clients: %d  Total deaths: %d  Total snapshots: %d  Worst RTT: %.1f ms\n",
                args.num_clients, total_deaths, total_snaps, worst_rtt);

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
