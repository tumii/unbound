/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tests/loopback/loopback_harness.hpp"

#include <cassert>
#include <utility>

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
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::loopback {
namespace {

using namespace mp_units::si::unit_symbols;

/// \brief How often waitFor polls a view.
constexpr std::chrono::milliseconds k_wait_poll{2};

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
        identity, serve, port, MovementConstraint{}, rulesFor(m_spec.mode),
        /*ctf_overtime_min=*/0, m_spec.respawn_delay_s, /*spawn_reservation_distance_m=*/5.0,
        m_spec.bots, m_spec.bot_team, /*upnp_enabled=*/false, /*replay_buffer=*/nullptr,
        /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
        /*killcam_requests=*/nullptr, /*kill_cam=*/false, /*profile=*/nullptr,
        /*voice_buffer=*/nullptr, &host.poll);
    m_relay = std::make_unique<ImpairRelay>(port, m_spec.seed);
}

LoopbackHarness::~LoopbackHarness() {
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
    p.respawn.publish(RespawnRequest{
        .request_id = ++p.respawn_ids,
        .initial_state = makeSpawnState(m_map, x_m, y_m, loadout, 0 * ns),
        .loadout = loadout,
        .slice = Slice{},
        .direction = Vec3d{1.0, 0.0, 0.0},
        .reserve_only = false,
    });
    return waitFor(who, [](SessionView const& v) { return v.local.has_body; }, budget);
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

LoopbackHarness::Player& LoopbackHarness::player(std::size_t who) const {
    assert(who < m_players.size());
    return *m_players[who];
}

}  // namespace unbound::loopback
