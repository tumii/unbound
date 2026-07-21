#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/physics/suit.hpp"
#include "src/fpsz/server/game_server.hpp"
#include "src/fpsz/world/map_data.hpp"

// A headless authoritative-server smoke run: it drives the exact same stepWorld
// kernel the client uses, with no SDL/render/window dependency at all -- the
// proof that the simulation is engine-agnostic and can run server-side. Run
// from the repo root (same map path as the app).
namespace {

constexpr char k_map_path[] = "maps/rolling_hills_1600x1600.fpsmap";
constexpr int k_ticks = 1000;

}  // namespace

int main() {
    fpsz::GameMap map;
    try {
        map = fpsz::loadMap(k_map_path);
    } catch (std::exception const& e) {
        std::printf("Failed to load map '%s': %s\n", k_map_path, e.what());
        std::printf("Run ./bazel-bin/src/fpsz/world/gen_rolling_hills from the repo root first.\n");
        return 1;
    }

    fpsz::GameServer server(map, fpsz::Slice{}, /*history_capacity=*/256);
    // A few agents at server-assigned ids 1..3, dropped in above the terrain to
    // settle under gravity onto the shared slice.
    for (int i = 0; i < 3; ++i) {
        fpsz::PlayerState agent;
        agent.position = fpsz::Vec3Point<fpsz::ExactLength>{
            fpsz::exactLengthFromMm(static_cast<std::int64_t>(i) * 3000),
            fpsz::exactLengthFromMm(0), fpsz::exactLengthFromMm(100'000)};
        agent.prev_position = agent.position;
        agent.suit_type = fpsz::SuitType::k_light;
        std::uint64_t const id = server.addAgent(agent);
        std::printf("[server] agent joined, id=%llu\n", static_cast<unsigned long long>(id));
    }

    auto const begin = std::chrono::steady_clock::now();
    for (int t = 0; t < k_ticks; ++t) server.tick();
    double const elapsed_ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();

    std::printf(
        "[server] ran %d ticks in %.2f ms (%.1f us/tick), %zu agents alive, snapshot %zu bytes\n",
        k_ticks, elapsed_ms, elapsed_ms * 1000.0 / k_ticks, server.state().agents.size(),
        server.snapshot().size());
    return 0;
}
