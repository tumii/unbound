/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/loopback/loopback_harness.hpp"

#include <algorithm>
#include <cassert>
#include <utility>
#include <variant>

#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/host_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "tests/loopback/presented_view.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::loopback {
namespace {

using namespace mp_units::si::unit_symbols;

/// \brief How often waitFor polls a view.
constexpr std::chrono::milliseconds k_wait_poll{2};

// ISSUE 26-12-11-90 the retry can reset the host's own body twice when its view lags 200 ms
/// \brief How long spawn waits for a body before it re-publishes its request.
constexpr std::chrono::milliseconds k_respawn_retry{200};

/// \brief Millimetres per metre: makeSpawnState takes its position in mm.
constexpr double k_mm_per_m = 1000.0;

/// \brief The input driver's period: one sim tick.
constexpr std::chrono::milliseconds k_drive_period{10};

/// \brief Flat ground at z = 0 over 2 km, up-normal everywhere; needs no asset on disk.
GameMap makeFlatMap() {
    GameMap map;
    map.width_m = 2000.0;
    map.depth_m = 2000.0;
    map.cell_size_m = 2000.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0F, 0.0F, 0.0F, 0.0F};
    layer.normals_xyz_m = {0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F, 0.0F, 0.0F, 1.0F};
    map.layers.push_back(layer);
    return map;
}

/// \brief A free loopback UDP port: binds an ephemeral one, reads it and releases it.
/// \throws std::runtime_error when no socket can be opened.
std::uint16_t freePort() {
    UdpChannel const probe(0);
    return probe.localPort();
}

/// \brief Requests stop on `thread` and joins it, when it runs.
void stopAndJoin(std::jthread& thread) {
    thread.request_stop();
    if (thread.joinable()) thread.join();
}

}  // namespace

LoopbackHarness::LoopbackHarness(HostSpec spec)
    : m_spec(std::move(spec)),
      m_map(m_spec.map_path.empty() ? makeFlatMap() : loadMap(m_spec.map_path)) {
    std::uint16_t const port = freePort();
    m_players.push_back(std::make_unique<Player>());
    Player& host = *m_players.front();
    PlayerIdentity identity;
    identity.name = m_spec.host_name;
    ServeSettings serve;
    serve.server_name = "loopback";
    serve.map_name = m_spec.map_name;
    serve.max_players = 32;
    serve.admin_password = m_spec.admin_password;
    PlayerState const initial =
        makeSpawnState(m_map, 0.0, 0.0, defaultLoadout(suit::SuitType::k_medium), 0 * ns);
    host.thread = std::jthread(
        runHostThread, &host.input, &host.view, &host.respawn, &host.identity, &host.constraint,
        &host.team, &host.suicide, &host.chat, &host.sounds, &host.scenes, &m_map, initial, Slice{},
        identity, serve, port, freeHeading(),
        withRuleOverlay(rulesFor(m_spec.mode), m_spec.rule_overlay),
        /*ctf_overtime_min=*/0, m_spec.respawn_delay_s, /*spawn_reservation_distance_m=*/5.0,
        m_spec.bots, m_spec.bot_team, /*upnp_enabled=*/false, /*replay_buffer=*/nullptr,
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, /*profile=*/nullptr,
        /*voice_buffer=*/nullptr, &host.poll);
    m_relay = std::make_unique<ImpairRelay>(port, m_spec.seed);
    m_driver = std::jthread([this](std::stop_token const& stop) { driveLoop(stop); });
}

LoopbackHarness::~LoopbackHarness() {
    stopAndJoin(m_driver);
    for (std::size_t who = m_players.size() - 1; who >= 1; --who) {
        stopAndJoin(m_players[who]->thread);
    }
    m_relay.reset();
    stopAndJoin(m_players.front()->thread);
}

std::optional<std::size_t> LoopbackHarness::addClient(std::string name, Impairment up,
                                                      Impairment down,
                                                      std::chrono::milliseconds budget) {
    std::size_t const route = m_relay->addRoute(up, down);
    std::uint16_t const port = m_relay->frontPort(route);
    std::size_t const who = m_players.size();
    m_players.push_back(std::make_unique<Player>());
    Player& client = *m_players.back();
    client.route = route;
    PlayerIdentity identity;
    identity.name = std::move(name);
    client.thread = std::jthread(
        runClientThread, &client.input, &client.view, &client.respawn, &client.identity,
        &client.team, &client.suicide, &client.chat, &client.sounds, &client.scenes, &m_map,
        m_spec.map_name, std::string("127.0.0.1"), port, identity, /*replay_buffer=*/nullptr,
        replay::Settings{}, /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, /*profile=*/nullptr,
        /*voice_buffer=*/nullptr, &client.poll);
    if (!waitFor(who, [](SessionView const& v) { return v.connect.connected; }, budget)) {
        return std::nullopt;
    }
    return who;
}

void LoopbackHarness::setImpairment(std::size_t who, Impairment up, Impairment down) {
    assert(who >= 1);
    m_relay->setImpairment(player(who).route, up, down);
}

std::size_t LoopbackHarness::clientCount() const { return m_players.size() - 1; }

bool LoopbackHarness::pickTeam(std::size_t who, std::uint8_t team,
                               std::chrono::milliseconds budget) {
    Player& p = player(who);
    p.team.publish(TeamRequest{.request_id = ++p.team_ids, .team_id = team, .spectate = false});
    if (who != 0) return true;
    return waitFor(
        who, [team](SessionView const& v) { return v.local.server_team == team; }, budget);
}

void LoopbackHarness::spectate(std::size_t who) {
    Player& p = player(who);
    p.team.publish(TeamRequest{.request_id = ++p.team_ids, .team_id = 0, .spectate = true});
}

bool LoopbackHarness::spawn(std::size_t who, double x_m, double y_m, Loadout const& loadout,
                            std::chrono::milliseconds budget) {
    Player& p = player(who);
    PlayerState const initial =
        makeSpawnState(m_map, x_m * k_mm_per_m, y_m * k_mm_per_m, loadout, 0 * ns);
    auto const has_body = [](SessionView const& v) { return v.local.has_body; };
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (true) {
        p.respawn.publish(RespawnRequest{
            .request_id = ++p.respawn_ids,
            .initial_state = initial,
            .loadout = loadout,
            .slice = Slice{},
            .direction = Vec3d{1.0, 0.0, 0.0},
            .reserve_only = false,
        });
        auto const left = std::chrono::duration_cast<std::chrono::milliseconds>(
            deadline - std::chrono::steady_clock::now());
        if (left <= k_respawn_retry)
            return waitFor(who, has_body, std::max(left, std::chrono::milliseconds{0}));
        if (waitFor(who, has_body, k_respawn_retry)) return true;
    }
}

void LoopbackHarness::say(std::size_t who, std::string text, ChatScope scope) {
    Player& p = player(who);
    p.chat.publish(
        ChatRequest{.request_id = ++p.chat_ids, .scope = scope, .text = std::move(text)});
}

void LoopbackHarness::suicide(std::size_t who) {
    Player& p = player(who);
    p.suicide.publish(SuicideRequest{.request_id = ++p.suicide_ids});
}

void LoopbackHarness::pollAction(std::size_t who, PollAction action) {
    Player& p = player(who);
    p.poll.publish(PollActionRequest{.request_id = ++p.poll_ids, .action = action});
}

std::optional<std::string> LoopbackHarness::play(std::size_t who, std::string_view actions) {
    Player& p = player(who);
    auto parsed = tools::parseSceneArgs({"--out", "/dev/null", "--do", actions});
    if (auto const* error = std::get_if<std::string>(&parsed)) return *error;
    tools::SceneScript& script = std::get<tools::SceneScript>(parsed);
    bool const aims = std::ranges::any_of(script.actions, [](tools::SceneAction const& a) {
        return a.kind == tools::SceneAction::Kind::k_aim_at ||
               a.kind == tools::SceneAction::Kind::k_aim_lead ||
               a.kind == tools::SceneAction::Kind::k_aim_point;
    });
    if (aims) return std::string("aim_at, aim_lead and aim_point need the scene runner");
    std::lock_guard const lock(m_plays_mutex);
    m_plays.insert_or_assign(who, Play{.script = std::move(script),
                                       .input = &p.input,
                                       .start = std::chrono::steady_clock::now(),
                                       .last_tick = -1});
    return std::nullopt;
}

void LoopbackHarness::stop(std::size_t who) {
    assert(who < m_players.size());
    std::lock_guard const lock(m_plays_mutex);
    m_plays.erase(who);
}

SessionView LoopbackHarness::view(std::size_t who) const { return player(who).view.read(); }

std::string LoopbackHarness::dump(std::size_t who) const { return formatPresentedView(view(who)); }

bool LoopbackHarness::waitFor(std::size_t who, std::function<bool(SessionView const&)> const& done,
                              std::chrono::milliseconds budget) const {
    Player const& p = player(who);
    auto const deadline = std::chrono::steady_clock::now() + budget;
    while (std::chrono::steady_clock::now() < deadline) {
        if (done(*p.view.readShared())) return true;
        std::this_thread::sleep_for(k_wait_poll);
    }
    return done(*p.view.readShared());
}

void LoopbackHarness::driveLoop(std::stop_token const& stop) {
    while (!stop.stop_requested()) {
        {
            std::lock_guard const lock(m_plays_mutex);
            auto const now = std::chrono::steady_clock::now();
            for (auto& [who, play] : m_plays) {
                auto const elapsed =
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - play.start);
                std::int64_t const due = elapsed.count() / k_drive_period.count();
                for (std::int64_t tick = play.last_tick + 1; tick <= due; ++tick) {
                    play.input->publish(tools::inputForTick(play.script, 0, tick));
                }
                play.last_tick = std::max(play.last_tick, due);
            }
        }
        std::this_thread::sleep_for(k_drive_period);
    }
}

LoopbackHarness::Player& LoopbackHarness::player(std::size_t who) const {
    assert(who < m_players.size());
    return *m_players[who];
}

}  // namespace unbound::loopback
