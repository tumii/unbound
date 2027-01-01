/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// GameHost and a spawn spot in a flag zone the player's team does not own: the request for it, what
// tick() drops when the zone changes hands or turns neutral at the go, and the match state that
// tells the new owner; over the loopback link. Last the smoke on the baked maps/ubdev_side_base.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Refusals = std::vector<RespawnRefusalReason>;

// Longer than any test runs after a spawn.
constexpr std::int64_t k_long_hold_ns = 60'000'000'000;
// Ticks after which the next spawn request of either kind is admitted at once.
constexpr int k_request_gap_ticks =
    static_cast<int>(k_spawn_request_min_interval_ns / k_test_tick_ns) + 1;

// --- the map --------------------------------------------------------------------------------

struct Point {
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
};

constexpr Point k_home1{-20'000, 0};
constexpr Point k_home2{20'000, 0};
// In the flag zone's spawn area.
constexpr Point k_spot{0, 20'000};
// In no zone, and nearer to the flag zone's spawn area than to any other.
constexpr Point k_beside_spot{0, 24'000};
constexpr double k_area_radius_mm = 3000.0;

constexpr std::size_t k_home1_area = 0;
constexpr std::size_t k_home2_area = 1;
constexpr std::size_t k_flag_area = 2;

// A flat ctf map: a spawn area and a flag stand per team, and one flag zone, whose stand is clear
// of its spawn area.
GameMap zoneMap() {
    auto const area = [](Point at, std::uint8_t team, std::int32_t zone_index) {
        SpawnZone z;
        z.footprint.shape = RegionShape::k_circle;
        z.footprint.center_x_mm = static_cast<double>(at.x_mm);
        z.footprint.center_y_mm = static_cast<double>(at.y_mm);
        z.footprint.radius_mm = k_area_radius_mm;
        z.team_id = team;
        z.zone_index = zone_index;
        return z;
    };
    auto const stand = [](std::uint8_t team, double x_mm, double y_mm, std::int32_t zone_index) {
        return MapObjective{.kind = ObjectiveKind::k_flag_stand,
                            .team_id = team,
                            .x_mm = x_mm,
                            .y_mm = y_mm,
                            .z_mm = 0.0,
                            .zone_index = zone_index};
    };
    GameMap map = makeFlatMap();
    MapZone zone;
    zone.kind = MapZoneKind::k_flag;
    zone.name = "side";
    zone.footprint = area(k_spot, 0, 0).footprint;
    map.zones = {zone};
    map.spawn_zones = {area(k_home1, 1, k_spawn_zone_unlinked),
                       area(k_home2, 2, k_spawn_zone_unlinked), area(k_spot, 0, 0)};
    map.objectives = {stand(1, -60'000.0, 0.0, k_objective_unlinked),
                      stand(2, 60'000.0, 0.0, k_objective_unlinked), stand(0, 0.0, 60'000.0, 0)};
    return map;
}

bool inArea(GameMap const& map, std::size_t area, PlayerState const& body) {
    PlanShape const& s = map.spawn_zones.at(area).footprint;
    RegionPoint const at = planShapeAnchorMm(s, map.region_points);
    return std::hypot(static_cast<double>(toMillimeters(body.live.body.position.x)) - at.x_mm,
                      static_cast<double>(toMillimeters(body.live.body.position.y)) - at.y_mm) <=
           k_area_radius_mm;
}

// A body with its feet on `team`'s flag stand.
PlayerState capturerOf(GameMap const& map, std::uint8_t team, suit::SuitType suit) {
    PlayerState p = makeAgent(0.0, 0.0, 0, suit);
    p.spawn.team_id = team;
    for (MapObjective const& o : flagStandObjectives(map)) {
        if (o.team_id != team) continue;
        p.live.body.position = Vec3Point<ExactLength>{
            std::llround(o.x_mm) * mm, std::llround(o.y_mm) * mm, std::llround(o.z_mm) * mm};
        p.live.body.prev_position = p.live.body.position;
    }
    return p;
}

ModeRules ctfRules() {
    ModeRules rules = rulesFor(ModeKind::k_ctf);
    rules.warmup_s = 600;  // Rig::goLive ends it
    rules.time_limit_s = 0;
    rules.suit_cap_thirds = {3, 3, 3};
    return rules;
}

// --- the rig --------------------------------------------------------------------------------

// One joiner's endpoint and what it was sent.
struct Peer {
    PeerId peer = PeerId::k_none;
    Channel* link = nullptr;
    ReliableStream stream;
    std::int64_t now = 0;
    std::uint64_t id = k_unspawned_agent_id;
    int welcomes = 0;
    int lost_lines = 0;
    int pick_team_lines = 0;
    Refusals refusals;
    // lost_lines when each refusal arrived.
    std::vector<int> lines_before_refusal;
    std::vector<MatchStateData> match_states;
};

// A listen host in ctf with a bot of each team on its own flag stand, who can bring the zone's
// flag home.
struct Rig {
    LoopbackLink link;
    GameMap const map;
    // The spawn hold the host gives every body built from now on.
    std::int64_t hold_ns = k_long_hold_ns;
    GameHost host;
    std::vector<std::unique_ptr<Peer>> peers;
    std::uint64_t capturer[3] = {0, 0, 0};  // index = team
    std::uint64_t ticks = 0;
    int ego_lost_lines = 0;

    explicit Rig(GameMap given = zoneMap(), suit::SuitType capturer_suit = suit::SuitType::k_light)
        : map(std::move(given)),
          host(
              map, WorldState{}, &link.server(),
              [this](Loadout const& loadout, double x, double y) { return bodyAt(loadout, x, y); },
              256, 5) {
        host.setConstraint(freeHeading());  // the zones do not share one 2D slice
        host.setSpawnReservationDistance(0.0);
        host.setModeRules(ctfRules());
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            capturer[team] = host.addBot(capturerOf(map, team, capturer_suit));
        }
    }

    PlayerState bodyAt(Loadout const& loadout, double x, double y) const {
        return makeSpawnState(map, x, y, loadout, hold_ns * ns);
    }

    // One host tick. What a test sent or queued before it is taken before its server step. Every
    // joiner pings, so none is released as silent.
    void step() {
        for (std::unique_ptr<Peer>& p : peers) {
            for (Bytes& out : p->stream.drainOutgoing(++p->now)) p->link->send(std::move(out));
            p->link->send(encodePing(p->now));
        }
        link.advance();
        host.poll();
        host.tick();
        ++ticks;
        link.advance();
        for (std::unique_ptr<Peer>& p : peers) receive(*p);
        for (ChatLine const& line : host.takeLocalChat()) {
            if (line.text == k_spawn_spot_lost_line) ++ego_lost_lines;
        }
    }
    void run(int count) {
        for (int t = 0; t < count; ++t) step();
    }
    static void receive(Peer& p) {
        std::vector<Bytes> messages;
        for (auto& [from, dg] : p.link->receive()) p.stream.unwrap(std::move(dg), &messages);
        for (Bytes const& m : messages) {
            switch (messageType(m)) {
                case MessageType::k_welcome:
                    p.id = decodeWelcomeAgentId(m);
                    ++p.welcomes;
                    break;
                case MessageType::k_chat_line: {
                    ChatLine const line = decodeChatLine(m);
                    if (line.text == k_spawn_spot_lost_line) ++p.lost_lines;
                    if (line.text == k_pick_team_first_line) ++p.pick_team_lines;
                    break;
                }
                case MessageType::k_respawn_refused:
                    p.refusals.push_back(decodeRespawnRefused(m));
                    p.lines_before_refusal.push_back(p.lost_lines);
                    break;
                case MessageType::k_match_state:
                    p.match_states.push_back(decodeMatchState(m));
                    break;
                default:
                    break;
            }
        }
    }

    // A joiner that said Hello and picked `team`, without a spawn request.
    Peer& join(std::optional<std::uint8_t> team) {
        std::size_t const index = peers.size();
        Peer& p = *peers.emplace_back(std::make_unique<Peer>());
        p.link = index == 0 ? &link.client() : &link.addClient();
        p.peer = link.peerOf(index);
        p.link->send(encodeHello());
        run(3);
        if (team) pickTeam(p, *team);
        run(3);
        return p;
    }
    static void pickTeam(Peer& p, std::uint8_t team) {
        p.stream.send(encodeTeamRequest(TeamRequestData{TeamRequestKind::k_join_team, team}));
    }
    static void ask(Peer& p, Point at, bool reserve_only = false,
                    suit::SuitType suit = suit::SuitType::k_light) {
        SpawnRequestData request{defaultLoadout(suit), at.x_mm, at.y_mm};
        request.reserve_only = reserve_only;
        p.link->send(encodeSpawnRequest(request));
    }
    // ask, and enough ticks that the next request is admitted at once too.
    void askAndWait(Peer& p, Point at, bool reserve_only = false,
                    suit::SuitType suit = suit::SuitType::k_light) {
        ask(p, at, reserve_only, suit);
        run(k_request_gap_ticks);
    }
    // A joiner on `team` with a body at `at`: in its hold, or past it.
    Peer& player(std::uint8_t team, Point at, bool held = true,
                 suit::SuitType suit = suit::SuitType::k_light) {
        Peer& p = join(team);
        hold_ns = held ? k_long_hold_ns : 0;
        askAndWait(p, at, /*reserve_only=*/false, suit);
        hold_ns = k_long_hold_ns;
        EXPECT_NE(body(p.id), nullptr) << "test setup: it never spawned";
        EXPECT_EQ(p.lost_lines, 0) << "test setup";
        EXPECT_TRUE(p.refusals.empty()) << "test setup";
        return p;
    }
    void egoAsks(Point at, bool reserve_only = false) {
        PlayerState spawn = bodyAt(defaultLoadout(suit::SuitType::k_light),
                                   static_cast<double>(at.x_mm), static_cast<double>(at.y_mm));
        host.respawnLocal(spawn, Vec3d{1.0, 0.0, 0.0}, reserve_only);
    }
    // The ego on team 1 with a body at `at`.
    void egoPlays(Point at, bool held = true) {
        ASSERT_TRUE(host.requestLocalTeam(1));
        hold_ns = held ? k_long_hold_ns : 0;
        egoAsks(at);
        hold_ns = k_long_hold_ns;
        step();
        ASSERT_NE(body(k_ego_agent_id), nullptr) << "test setup: the ego never spawned";
        ASSERT_EQ(ego_lost_lines, 0) << "test setup";
    }

    // The next step() gives the zone to `team`.
    void stageCapture(std::uint8_t team) {
        ASSERT_TRUE(host.stageFlagCarry(0, capturer[team])) << "test setup";
    }
    // One tick, in which `team` takes the zone.
    void capture(std::uint8_t team) {
        ASSERT_NO_FATAL_FAILURE(stageCapture(team));
        step();
        ASSERT_EQ(owner(), team) << "test setup: the zone was not captured";
    }
    std::uint8_t owner() const { return host.matchState().zone_owners.at(0); }

    // Ends the endless warmup: the match goes live by itself from now on.
    void readyUp() {
        ModeRules rules = host.match().rules;
        rules.warmup_s = 0;
        host.setModeRules(rules);
        host.forceReady(k_ego_agent_id);
    }
    // Steps to the tick the match goes live and returns how many ticks that took.
    int goLive() {
        EXPECT_EQ(host.match().phase, MatchPhase::k_warmup) << "test setup";
        readyUp();
        int count = 0;
        for (; count < 2000 && host.match().phase != MatchPhase::k_live; ++count) step();
        EXPECT_EQ(host.match().phase, MatchPhase::k_live) << "test setup: it never went live";
        // The go gave them fresh bodies in their teams' spawn areas.
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            EXPECT_TRUE(
                host.placeAgent(capturer[team], capturerOf(map, team, suit::SuitType::k_light)));
        }
        return count;
    }

    // One tick, in which `p` dies.
    void kill(Peer& p) {
        p.stream.send(encodeSuicideRequest());
        step();
        ASSERT_TRUE(diedThisTick(p.id)) << "test setup: it did not die";
    }
    void killEgo() {
        ASSERT_TRUE(host.killLocal());
        step();
        ASSERT_TRUE(diedThisTick(k_ego_agent_id)) << "test setup: the ego did not die";
    }

    PlayerState const* body(std::uint64_t id) const {
        for (PlayerState const& a : host.state().agents) {
            if (a.spawn.agent_id == id) return &a;
        }
        return nullptr;
    }
    bool bodyIn(std::uint64_t id, std::size_t area) const {
        PlayerState const* b = body(id);
        return b != nullptr && inArea(map, area, *b);
    }
    bool isHeld(std::uint64_t id) const {
        PlayerState const* b = body(id);
        return b != nullptr && b->live.vitals.spawn_hold_remaining_ns > 0 * ns;
    }
    bool diedThisTick(std::uint64_t id) const {
        return std::ranges::any_of(host.events().deaths,
                                   [&](DeathEvent const& d) { return d.victim == id; });
    }
    std::int64_t deathsOf(std::uint64_t id) const {
        for (ScoreEntryData const& row : host.scores()) {
            if (row.agent_id == id) return row.deaths;
        }
        ADD_FAILURE() << "no scoreboard row for " << id;
        return -1;
    }
    // Where `id`'s spawn marker stands.
    std::optional<std::pair<std::int64_t, std::int64_t>> markerOf(std::uint64_t id) const {
        for (SpawnMarkerEntryData const& row : host.spawnMarkers()) {
            if (row.agent_id == id) return std::pair{row.marker.x_mm, row.marker.y_mm};
        }
        return std::nullopt;
    }
};

std::pair<std::int64_t, std::int64_t> at(Point p) { return {p.x_mm, p.y_mm}; }

Refusals const k_one_no_spot{RespawnRefusalReason::k_no_spot};

// `p` was told once that its spot is lost, and refused `refusals` times with k_no_spot, each time
// after the line.
void expectToldOnce(Peer const& p, std::size_t refusals) {
    EXPECT_EQ(p.lost_lines, 1);
    EXPECT_EQ(p.refusals, Refusals(refusals, RespawnRefusalReason::k_no_spot));
    for (int const lines : p.lines_before_refusal) EXPECT_EQ(lines, 1) << "the line comes first";
}

void expectUndisturbed(Peer const& p) {
    EXPECT_EQ(p.lost_lines, 0);
    EXPECT_TRUE(p.refusals.empty());
}

// --- a request for a lost spot --------------------------------------------------------------

TEST(GameHostLostSpotRequestTest, AFirstSpawnInALostZoneGetsNoIdAndNoBody) {
    for (bool const reserve_only : {false, true}) {
        SCOPED_TRACE(reserve_only ? "reserve only" : "spawn");
        Rig rig;
        Peer& p = rig.join(1);
        ASSERT_EQ(rig.owner(), 0);
        int const welcomes = p.welcomes;

        rig.askAndWait(p, k_spot, reserve_only);

        EXPECT_TRUE(rig.host.clientIds().empty());
        EXPECT_EQ(p.id, k_unspawned_agent_id);
        EXPECT_TRUE(rig.host.spawnMarkers().empty());
        EXPECT_EQ(p.welcomes, welcomes + (reserve_only ? 0 : 1));
        expectToldOnce(p, reserve_only ? 0 : 1);

        rig.askAndWait(p, k_home1);
        ASSERT_NE(p.id, k_unspawned_agent_id) << "a new spot in its own zone is fine";
        EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area));
        expectToldOnce(p, reserve_only ? 0 : 1);
    }
}

TEST(GameHostLostSpotRequestTest, AJoinerKeepsBodyAndMarkerButLosesItsEarlierRequest) {
    for (bool const held : {false, true}) {
        for (bool const reserve_only : {false, true}) {
            SCOPED_TRACE(std::string(held ? "held" : "past its hold") +
                         (reserve_only ? ", reserve only" : ", spawn"));
            Rig rig;
            Peer& p = rig.player(1, k_home1, held);
            std::uint64_t const id = p.id;
            int const welcomes = p.welcomes;
            auto const marker = rig.markerOf(id);
            ASSERT_TRUE(marker);

            rig.askAndWait(p, k_spot, reserve_only);

            EXPECT_TRUE(rig.bodyIn(id, k_home1_area));
            EXPECT_EQ(rig.markerOf(id), marker);
            EXPECT_EQ(p.id, id);
            EXPECT_EQ(p.welcomes, welcomes + (reserve_only ? 0 : 1));
            expectToldOnce(p, reserve_only ? 0 : 1);

            ASSERT_NO_FATAL_FAILURE(rig.kill(p));
            EXPECT_EQ(rig.body(id), nullptr) << "the request for home is forgotten too";
            rig.run(3);
            expectToldOnce(p, reserve_only ? 1 : 2);
        }
    }
}

TEST(GameHostLostSpotRequestTest, AJoinerWithoutABodyGetsOneOnlyAtANewSpot) {
    Rig rig;
    Peer& p = rig.player(1, k_home1, /*held=*/false);
    rig.askAndWait(p, k_spot, /*reserve_only=*/true);
    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    rig.run(3);
    ASSERT_EQ(rig.body(p.id), nullptr);
    ASSERT_EQ(p.refusals, k_one_no_spot);

    rig.askAndWait(p, k_spot);
    EXPECT_EQ(rig.body(p.id), nullptr);
    EXPECT_EQ(p.lost_lines, 2);
    EXPECT_EQ(p.refusals.size(), 2u);

    rig.askAndWait(p, k_home1);
    EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area));
    EXPECT_EQ(p.lost_lines, 2);
    EXPECT_EQ(p.refusals.size(), 2u);
}

TEST(GameHostLostSpotRequestTest, TheEgoKeepsBodyAndMarkerButLosesItsEarlierRequest) {
    for (bool const reserve_only : {false, true}) {
        SCOPED_TRACE(reserve_only ? "reserve only" : "spawn");
        Rig rig;
        ASSERT_NO_FATAL_FAILURE(rig.egoPlays(k_home1));
        std::uint32_t const refusals = rig.host.localRespawnRefusals();
        auto const marker = rig.markerOf(k_ego_agent_id);
        ASSERT_TRUE(marker);

        rig.egoAsks(k_spot, reserve_only);
        rig.run(3);

        std::uint32_t const after = refusals + (reserve_only ? 0 : 1);
        EXPECT_TRUE(rig.bodyIn(k_ego_agent_id, k_home1_area));
        EXPECT_EQ(rig.markerOf(k_ego_agent_id), marker);
        EXPECT_EQ(rig.ego_lost_lines, 1);
        EXPECT_EQ(rig.host.localRespawnRefusals(), after);

        ASSERT_NO_FATAL_FAILURE(rig.killEgo());
        EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
        EXPECT_EQ(rig.host.localRespawnRefusals(), after + 1);
        EXPECT_EQ(rig.ego_lost_lines, 1);
    }
}

TEST(GameHostLostSpotRequestTest, InAnOwnZoneTheRequestAndTheNextDeathAreAnsweredAsAnywhere) {
    for (bool const reserve_only : {false, true}) {
        SCOPED_TRACE(reserve_only ? "reserve only" : "spawn");
        Rig rig;
        Peer& first = rig.join(1);
        Peer& again = rig.player(1, k_home1);
        ASSERT_NO_FATAL_FAILURE(rig.egoPlays(k_home1));
        ASSERT_NO_FATAL_FAILURE(rig.capture(1));

        rig.ask(first, k_spot, reserve_only);
        rig.ask(again, k_spot, reserve_only);
        rig.egoAsks(k_spot, reserve_only);
        rig.run(k_request_gap_ticks);

        std::size_t const stands_in = reserve_only ? k_home1_area : k_flag_area;
        EXPECT_EQ(first.id == k_unspawned_agent_id, reserve_only);
        EXPECT_EQ(rig.markerOf(first.id), at(k_spot));
        if (!reserve_only) EXPECT_TRUE(rig.bodyIn(first.id, k_flag_area));
        EXPECT_TRUE(rig.bodyIn(again.id, stands_in));
        EXPECT_TRUE(rig.bodyIn(k_ego_agent_id, stands_in));

        ASSERT_NO_FATAL_FAILURE(rig.kill(again));
        EXPECT_TRUE(rig.bodyIn(again.id, k_flag_area));
        ASSERT_NO_FATAL_FAILURE(rig.killEgo());
        EXPECT_TRUE(rig.bodyIn(k_ego_agent_id, k_flag_area));
        rig.run(3);
        expectUndisturbed(first);
        expectUndisturbed(again);
        EXPECT_EQ(rig.ego_lost_lines, 0);
        EXPECT_EQ(rig.host.localRespawnRefusals(), 0u);
    }
}

TEST(GameHostLostSpotRequestTest, AJoinerWithoutATeamIsToldToPickOneAsForAnySpot) {
    Rig rig;
    Peer& p = rig.join(std::nullopt);
    rig.askAndWait(p, k_spot);
    EXPECT_EQ(p.pick_team_lines, 1);
    EXPECT_EQ(p.id, k_unspawned_agent_id);
    expectUndisturbed(p);
}

TEST(GameHostLostSpotRequestTest, AHeldBackRequestIsJudgedWhenItIsApplied) {
    Rig rig;
    Peer& p = rig.join(1);
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    rig.ask(p, k_home1);
    rig.run(3);
    ASSERT_TRUE(rig.bodyIn(p.id, k_home1_area)) << "test setup";
    rig.ask(p, k_spot);
    rig.run(3);
    ASSERT_TRUE(rig.bodyIn(p.id, k_home1_area)) << "test setup: the request is held back";

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    rig.run(k_request_gap_ticks);

    EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area));
    expectToldOnce(p, 1);
}

// It learns the live owner from the answer, whatever its delayed view shows.
TEST(GameHostLostSpotRequestTest, ADelayedJoinersRequestIsAnsweredFromTheLiveMatch) {
    Rig rig;
    rig.host.setSpectatorDelay(1);
    Peer& p = rig.join(1);
    rig.run(static_cast<int>(k_team_bodiless_live_ticks) + 2);
    ASSERT_TRUE(rig.host.joinerDelayed(p.peer)) << "test setup";
    ASSERT_NO_FATAL_FAILURE(rig.capture(2));

    rig.askAndWait(p, k_spot);

    EXPECT_EQ(p.id, k_unspawned_agent_id);
    expectToldOnce(p, 1);

    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    rig.askAndWait(p, k_spot);
    EXPECT_TRUE(rig.bodyIn(p.id, k_flag_area));
    expectToldOnce(p, 1);
}

// --- a zone lost in a tick ------------------------------------------------------------------

TEST(GameHostLostSpotTickTest, HeldBodiesAreGoneInTheTickOfTheCaptureWithoutADeath) {
    Rig rig;
    rig.goLive();
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot);
    ASSERT_NO_FATAL_FAILURE(rig.egoPlays(k_spot));
    ASSERT_TRUE(rig.isHeld(p.id));
    ASSERT_TRUE(rig.isHeld(k_ego_agent_id));
    std::uint32_t const ego_refusals = rig.host.localRespawnRefusals();

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));

    for (std::uint64_t const id : {p.id, k_ego_agent_id}) {
        SCOPED_TRACE(id);
        EXPECT_EQ(rig.body(id), nullptr);
        EXPECT_FALSE(rig.diedThisTick(id));
        EXPECT_EQ(rig.markerOf(id), std::nullopt);
    }
    for (int t = 0; t < 30; ++t) {
        rig.step();
        EXPECT_TRUE(rig.host.events().deaths.empty());
    }
    EXPECT_EQ(rig.body(p.id), nullptr);
    EXPECT_EQ(rig.deathsOf(p.id), 0);
    EXPECT_EQ(rig.deathsOf(k_ego_agent_id), 0);
    expectToldOnce(p, 1);
    EXPECT_EQ(rig.ego_lost_lines, 1);
    EXPECT_EQ(rig.host.localRespawnRefusals(), ego_refusals + 1);

    rig.askAndWait(p, k_home1);
    EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area)) << "a new pick works at once";
    expectToldOnce(p, 1);
}

TEST(GameHostLostSpotTickTest, ABodyPastItsHoldStaysAndItsNextDeathIsRefused) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot, /*held=*/false);
    ASSERT_NO_FATAL_FAILURE(rig.egoPlays(k_spot, /*held=*/false));
    ASSERT_FALSE(rig.isHeld(p.id));
    ASSERT_FALSE(rig.isHeld(k_ego_agent_id));

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    rig.run(3);

    EXPECT_TRUE(rig.bodyIn(p.id, k_flag_area));
    EXPECT_TRUE(rig.bodyIn(k_ego_agent_id, k_flag_area));
    expectToldOnce(p, 0);
    EXPECT_EQ(rig.ego_lost_lines, 1);
    EXPECT_EQ(rig.host.localRespawnRefusals(), 0u);

    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    EXPECT_EQ(rig.body(p.id), nullptr);
    ASSERT_NO_FATAL_FAILURE(rig.killEgo());
    EXPECT_EQ(rig.body(k_ego_agent_id), nullptr);
    rig.run(3);
    expectToldOnce(p, 1);
    EXPECT_EQ(rig.ego_lost_lines, 1);
    EXPECT_EQ(rig.host.localRespawnRefusals(), 1u);
}

TEST(GameHostLostSpotTickTest, APickInTheZoneIsForgottenWhileTheBodyElsewhereStays) {
    for (bool const held : {false, true}) {
        SCOPED_TRACE(held ? "held" : "past its hold");
        Rig rig;
        ASSERT_NO_FATAL_FAILURE(rig.capture(1));
        Peer& p = rig.player(1, k_home1, held);
        rig.askAndWait(p, k_spot, /*reserve_only=*/true);
        ASSERT_EQ(rig.markerOf(p.id), at(k_spot));

        ASSERT_NO_FATAL_FAILURE(rig.capture(2));
        EXPECT_EQ(rig.markerOf(p.id), std::nullopt);
        EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area));
        rig.run(3);
        expectToldOnce(p, 0);

        ASSERT_NO_FATAL_FAILURE(rig.kill(p));
        EXPECT_EQ(rig.body(p.id), nullptr);
        rig.run(3);
        expectToldOnce(p, 1);
    }
}

TEST(GameHostLostSpotTickTest, AReservationBeforeTheFirstSpawnIsJudgedWithThePendingTeam) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.join(1);
    rig.askAndWait(p, k_spot, /*reserve_only=*/true);
    ASSERT_EQ(rig.markerOf(k_unspawned_agent_id), at(k_spot));
    expectUndisturbed(p);

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    EXPECT_EQ(rig.markerOf(k_unspawned_agent_id), std::nullopt);
    rig.run(3);
    expectToldOnce(p, 0);
}

TEST(GameHostLostSpotTickTest, OnlyThePlayersWithASpotInTheZoneAreConcerned) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& in_zone = rig.player(1, k_spot);
    Peer& at_home = rig.player(1, k_home1);
    Peer& enemy = rig.player(2, k_home2);
    auto const home_marker = rig.markerOf(at_home.id);
    auto const enemy_marker = rig.markerOf(enemy.id);
    ASSERT_TRUE(home_marker && enemy_marker);

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    rig.run(3);

    EXPECT_EQ(rig.body(in_zone.id), nullptr);
    EXPECT_EQ(rig.markerOf(in_zone.id), std::nullopt);
    expectToldOnce(in_zone, 1);
    EXPECT_TRUE(rig.bodyIn(at_home.id, k_home1_area));
    EXPECT_TRUE(rig.bodyIn(enemy.id, k_home2_area));
    EXPECT_EQ(rig.markerOf(at_home.id), home_marker);
    EXPECT_EQ(rig.markerOf(enemy.id), enemy_marker);
    expectUndisturbed(at_home);
    expectUndisturbed(enemy);

    ASSERT_NO_FATAL_FAILURE(rig.kill(at_home));
    EXPECT_TRUE(rig.bodyIn(at_home.id, k_home1_area)) << "its request is still on record";
}

TEST(GameHostLostSpotTickTest, AHeldBotInTheZoneIsNotTouched) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    PlayerState bot =
        rig.bodyAt(defaultLoadout(suit::SuitType::k_light), static_cast<double>(k_spot.x_mm),
                   static_cast<double>(k_spot.y_mm));
    bot.spawn.team_id = 1;
    std::uint64_t const id = rig.host.addBot(bot);
    rig.step();
    ASSERT_TRUE(rig.isHeld(id));

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    rig.run(3);
    EXPECT_TRUE(rig.isHeld(id));
    EXPECT_TRUE(rig.bodyIn(id, k_flag_area));
}

TEST(GameHostLostSpotTickTest, AVictimOfTheCapturesTickIsToldAndRefusedOnce) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot, /*held=*/false);

    ASSERT_NO_FATAL_FAILURE(rig.stageCapture(2));
    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    ASSERT_EQ(rig.owner(), 2) << "test setup: death and capture share the tick";

    EXPECT_EQ(rig.body(p.id), nullptr);
    rig.run(5);
    EXPECT_EQ(rig.body(p.id), nullptr);
    expectToldOnce(p, 1);
}

TEST(GameHostLostSpotTickTest, TakingTheZoneBackDoesNotBringThePickBack) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot, /*held=*/false);
    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    rig.run(3);

    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    EXPECT_EQ(rig.body(p.id), nullptr);
    rig.run(3);
    expectToldOnce(p, 1);
}

// Its request lies in no zone: selectSpawn moved body and marker into the flag zone.
TEST(GameHostLostSpotTickTest, AMarkerLostAloneGoesWithoutALineAndTheRequestStays) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_beside_spot, /*held=*/false);
    ASSERT_TRUE(rig.bodyIn(p.id, k_flag_area)) << "test setup: moved into the zone";
    ASSERT_TRUE(rig.markerOf(p.id));

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    EXPECT_EQ(rig.markerOf(p.id), std::nullopt);
    EXPECT_TRUE(rig.bodyIn(p.id, k_flag_area));
    rig.run(3);
    expectUndisturbed(p);

    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    EXPECT_TRUE(rig.bodyIn(p.id, k_home1_area)) << "the request is placed in a zone it still has";
    rig.run(3);
    expectUndisturbed(p);
}

TEST(GameHostLostSpotTickTest, AHeldBodyThatWasMovedIntoTheZoneIsWithdrawnToo) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_beside_spot);
    ASSERT_TRUE(rig.bodyIn(p.id, k_flag_area)) << "test setup: moved into the zone";

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    EXPECT_EQ(rig.body(p.id), nullptr);
    rig.run(5);
    EXPECT_EQ(rig.body(p.id), nullptr);
    expectToldOnce(p, 1);
}

TEST(GameHostLostSpotTickTest, ATeamChangeLosesThePickInTheOldTeamsZone) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot);

    Rig::pickTeam(p, 2);
    rig.run(3);

    EXPECT_EQ(rig.body(p.id), nullptr) << "no body survives a team switch";
    EXPECT_EQ(rig.markerOf(p.id), std::nullopt);
    expectToldOnce(p, 0);
}

TEST(GameHostLostSpotTickTest, ADelayedJoinerGetsNoLineForAClearedRequest) {
    Rig rig;
    rig.host.setSpectatorDelay(1);
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.join(1);
    rig.askAndWait(p, k_spot, /*reserve_only=*/true);
    ASSERT_TRUE(rig.markerOf(k_unspawned_agent_id));
    rig.run(static_cast<int>(k_team_bodiless_live_ticks) + 2);
    ASSERT_TRUE(rig.host.joinerDelayed(p.peer)) << "test setup";

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    EXPECT_EQ(rig.markerOf(k_unspawned_agent_id), std::nullopt);
    rig.run(3);
    expectUndisturbed(p);
}

TEST(GameHostLostSpotTickTest, AShootoutDropsNothing) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot);
    ModeRules rules = rulesFor(ModeKind::k_shootout);
    rules.warmup_s = 600;
    rig.host.setModeRules(rules);

    rig.run(3);

    ASSERT_EQ(rig.owner(), 0) << "test setup: a zone without its flag has its authored owner";
    EXPECT_TRUE(rig.isHeld(p.id));
    EXPECT_TRUE(rig.bodyIn(p.id, k_flag_area));
    expectUndisturbed(p);
}

TEST(GameHostLostSpotTickTest, TheRecordFeedGetsTheMarkersAndNoLineOrRefusal) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot);
    rig.host.setRecordFeed(true);
    while (rig.ticks % k_roster_rebroadcast_ticks != 20) rig.step();
    (void)rig.host.takeRecordFeed();

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));
    std::vector<Bytes> const capture_tick = rig.host.takeRecordFeed();
    auto const markers = std::ranges::find_if(capture_tick, [](Bytes const& m) {
        return messageType(m) == MessageType::k_spawn_markers;
    });
    ASSERT_NE(markers, capture_tick.end()) << "the cleared marker is broadcast at once";
    for (SpawnMarkerEntryData const& row : decodeSpawnMarkers(*markers)) {
        EXPECT_NE(row.agent_id, p.id);
    }
    rig.run(3);
    expectToldOnce(p, 1);
    std::vector<Bytes> fed = rig.host.takeRecordFeed();
    fed.insert(fed.end(), capture_tick.begin(), capture_tick.end());
    for (Bytes const& m : fed) {
        EXPECT_NE(messageType(m), MessageType::k_respawn_refused);
        if (messageType(m) == MessageType::k_chat_line) {
            EXPECT_NE(decodeChatLine(m).text, k_spawn_spot_lost_line);
        }
    }
}

// --- the go ---------------------------------------------------------------------------------

// `id` has a body where its team may spawn.
void expectBodyInAServingZone(Rig const& rig, std::uint64_t id, std::uint8_t team) {
    PlayerState const* body = rig.body(id);
    ASSERT_NE(body, nullptr);
    EXPECT_EQ(
        spawnPickRefusal(rig.map, team, rig.host.matchState().zone_owners,
                         static_cast<double>(toMillimeters(body->live.body.position.x)),
                         static_cast<double>(toMillimeters(body->live.body.position.y)), {}, 0.0),
        SpawnPickRefusal::k_none);
}

TEST(GameHostLostSpotGoLiveTest, WhoeverHasABodyKeepsOneInAZoneOfItsTeam) {
    Rig rig;
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& held = rig.player(1, k_spot);
    Peer& past_hold = rig.player(1, k_spot, /*held=*/false);
    Peer& pick_only = rig.player(1, k_home1);
    rig.askAndWait(pick_only, k_spot, /*reserve_only=*/true);
    ASSERT_NO_FATAL_FAILURE(rig.egoPlays(k_spot));

    rig.goLive();

    ASSERT_EQ(rig.owner(), 0) << "test setup: the go makes the zone neutral";
    for (Peer const* p : {&held, &past_hold, &pick_only}) {
        SCOPED_TRACE(p->id);
        expectBodyInAServingZone(rig, p->id, 1);
    }
    expectBodyInAServingZone(rig, k_ego_agent_id, 1);
    rig.run(5);
    for (Peer const* p : {&held, &past_hold, &pick_only}) {
        SCOPED_TRACE(p->id);
        EXPECT_NE(rig.body(p->id), nullptr);
        expectToldOnce(*p, 0);
    }
    EXPECT_NE(rig.body(k_ego_agent_id), nullptr);
    EXPECT_EQ(rig.ego_lost_lines, 1);
    EXPECT_EQ(rig.host.localRespawnRefusals(), 0u);

    ASSERT_NO_FATAL_FAILURE(rig.kill(held));
    EXPECT_EQ(rig.body(held.id), nullptr) << "the pick in the neutral zone is forgotten";
}

TEST(GameHostLostSpotGoLiveTest, AHeldBodyOverTheSuitCapIsWithdrawnAndItsPlayerRefused) {
    // The capturers are heavies, so team 1 has two with the joiner.
    Rig rig(zoneMap(), suit::SuitType::k_heavy);
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.player(1, k_spot, /*held=*/true, suit::SuitType::k_heavy);
    ModeRules capped = ctfRules();
    capped.suit_cap_thirds = {3, 3, 1};
    rig.host.setModeRules(capped);
    rig.run(3);
    ASSERT_EQ(rig.owner(), 1) << "test setup: the zone is still owned";
    ASSERT_TRUE(rig.isHeld(p.id));
    std::optional<SpawnRefusal> const refusal =
        spawnRefusal(rig.host.match(), rig.host.state(), p.id, 1, suit::SuitType::k_heavy);
    ASSERT_TRUE(refusal) << "test setup: its own suit is over the cap";
    ASSERT_EQ(refusal->kind, SpawnRefusalKind::k_suit_full);
    expectUndisturbed(p);

    rig.goLive();

    ASSERT_EQ(rig.owner(), 0);
    EXPECT_EQ(rig.body(p.id), nullptr);
    EXPECT_FALSE(rig.diedThisTick(p.id));
    rig.run(5);
    EXPECT_EQ(rig.body(p.id), nullptr);
    expectToldOnce(p, 1);
}

TEST(GameHostLostSpotGoLiveTest, AVictimOfTheGosTickWithAPickInTheZoneIsRefused) {
    auto const setup = [](Rig& rig) -> Peer& {
        EXPECT_NO_FATAL_FAILURE(rig.capture(1));
        return rig.player(1, k_spot, /*held=*/false);
    };
    // The same deterministic setup tells how many ticks after readying the go is.
    Rig dry;
    setup(dry);
    int const go_after = dry.goLive();
    ASSERT_GT(go_after, 1);

    Rig rig;
    Peer& p = setup(rig);
    rig.readyUp();
    rig.run(go_after - 1);
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_warmup);
    ASSERT_NO_FATAL_FAILURE(rig.kill(p));
    ASSERT_EQ(rig.host.match().phase, MatchPhase::k_live) << "test setup: the death missed the go";

    EXPECT_EQ(rig.body(p.id), nullptr);
    rig.run(5);
    EXPECT_EQ(rig.body(p.id), nullptr);
    expectToldOnce(p, 1);
}

// --- the match state ------------------------------------------------------------------------

TEST(GameHostZoneOwnerStateTest, ACaptureSendsTheMatchStateInItsTickAndAnUnchangedOwnerNone) {
    Rig rig;
    Peer& p = rig.join(1);
    rig.host.setRecordFeed(true);
    while (rig.ticks % k_roster_rebroadcast_ticks != 20) rig.step();
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{team});
        p.match_states.clear();
        (void)rig.host.takeRecordFeed();

        ASSERT_NO_FATAL_FAILURE(rig.capture(team));

        ASSERT_EQ(p.match_states.size(), 1u);
        EXPECT_EQ(p.match_states[0].zone_owners, std::vector<std::uint8_t>{team});
        rig.run(40);
        EXPECT_EQ(p.match_states.size(), 1u) << "nothing changed since, and no cadence tick";
        EXPECT_EQ(std::ranges::count_if(
                      rig.host.takeRecordFeed(),
                      [](Bytes const& m) { return messageType(m) == MessageType::k_match_state; }),
                  1);
    }
}

TEST(GameHostZoneOwnerStateTest, TheFirstTickOnAMapWithZonesSendsOneAndTheNextNone) {
    Rig rig;
    rig.host.setRecordFeed(true);
    (void)rig.host.takeRecordFeed();
    auto const states_fed = [&rig] {
        return std::ranges::count_if(rig.host.takeRecordFeed(), [](Bytes const& m) {
            return messageType(m) == MessageType::k_match_state;
        });
    };
    rig.step();
    EXPECT_EQ(states_fed(), 1);
    rig.run(20);
    EXPECT_EQ(states_fed(), 0);
}

// --- smoke: ubdev_side_base -----------------------------------------------------------------

TEST(SideBaseLostSpotTest, SmokeAJoinerHeldInTheSideBaseLosesItsBodyToTheEnemysCapture) {
    Rig rig(loadMap("maps/ubdev_side_base.map.ubd"));
    rig.hold_ns = 20'000'000'000;
    auto const anchor_of = [&rig](auto const& wanted) {
        auto const zone = std::ranges::find_if(rig.map.spawn_zones, wanted);
        EXPECT_NE(zone, rig.map.spawn_zones.end()) << "test setup";
        RegionPoint const a = planShapeAnchorMm(zone->footprint, rig.map.region_points);
        return Point{std::llround(a.x_mm), std::llround(a.y_mm)};
    };
    Point const side = anchor_of([](SpawnZone const& z) { return z.zone_index == 0; });
    Point const home = anchor_of(
        [](SpawnZone const& z) { return z.zone_index == k_spawn_zone_unlinked && z.team_id == 1; });
    ASSERT_NO_FATAL_FAILURE(rig.capture(1));
    Peer& p = rig.join(1);
    rig.askAndWait(p, side);
    ASSERT_TRUE(rig.isHeld(p.id));
    EXPECT_EQ(rig.markerOf(p.id), at(side));
    expectUndisturbed(p);

    ASSERT_NO_FATAL_FAILURE(rig.capture(2));

    EXPECT_EQ(rig.body(p.id), nullptr);
    EXPECT_TRUE(rig.host.events().deaths.empty());
    ASSERT_FALSE(p.match_states.empty());
    EXPECT_EQ(p.match_states.back().zone_owners, std::vector<std::uint8_t>{2});
    rig.run(5);
    expectToldOnce(p, 1);

    rig.askAndWait(p, home);
    EXPECT_TRUE(rig.isHeld(p.id));
    EXPECT_EQ(rig.markerOf(p.id), at(home));
    expectToldOnce(p, 1);
}

}  // namespace
}  // namespace unbound
