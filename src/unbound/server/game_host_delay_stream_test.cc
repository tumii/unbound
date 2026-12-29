/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/rules/spawn_gate.hpp"
#include "src/unbound/server/delay_ring.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/testing/snapshot_receiver.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

// GameHost's delayed joiners over the loopback link: what they receive, when, and how a joiner
// changes between delayed and live (the class's "Delayed joiners" and "Delay switch").
namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;

constexpr int k_ticks_per_s = static_cast<int>(1'000'000'000 / k_test_tick_ns);
constexpr int k_snapshot_period = 5;
constexpr double k_stand_x_mm = 9000.0;
std::string const k_password = "pw";

// Everything a delayed joiner gets nothing of.
constexpr std::array k_withheld_types = {
    MessageType::k_snapshot_part, MessageType::k_game_events,    MessageType::k_match_event,
    MessageType::k_match_summary, MessageType::k_poll_state,     MessageType::k_hit_confirm,
    MessageType::k_damage_taken,  MessageType::k_agent_loadouts, MessageType::k_voice_line,
    MessageType::k_stats_batch,   MessageType::k_sim_rules,      MessageType::k_spawn_markers_batch,
    MessageType::k_spectators};

bool isWithheld(MessageType type) {
    return std::find(k_withheld_types.begin(), k_withheld_types.end(), type) !=
           k_withheld_types.end();
}

// --- the rig -----------------------------------------------------------------------------------

// One message as it reached a joiner, `tick` being the host's tick count since construction.
struct Arrival {
    std::uint64_t tick = 0;
    Bytes bytes;
    bool reliable = false;
    MessageType type() const { return messageType(bytes); }
};

struct Peer {
    explicit Peer(Channel& channel) : link(&channel) {}
    Channel* link;
    ReliableStream stream;
    std::int64_t now_ticks = 0;
    std::uint64_t agent_id = k_unspawned_agent_id;
    bool acking = true;         // false: it gets everything and acknowledges nothing by itself
    std::vector<Arrival> wire;  // whole datagrams
    std::vector<Arrival> got;   // the messages in them

    std::vector<Arrival> ofType(MessageType type, std::size_t from = 0) const {
        std::vector<Arrival> out;
        for (std::size_t i = from; i < got.size(); ++i) {
            if (got[i].type() == type) out.push_back(got[i]);
        }
        return out;
    }
    std::size_t count(MessageType type, std::size_t from = 0) const {
        return ofType(type, from).size();
    }
};

// A flat map with a flag stand per team.
GameMap standsMap() {
    GameMap map = makeFlatMap();
    for (std::uint8_t team = 1; team <= 2; ++team) {
        MapObjective stand;
        stand.kind = ObjectiveKind::k_flag_stand;
        stand.team_id = team;
        stand.x_mm = team == 1 ? -k_stand_x_mm : k_stand_x_mm;
        map.objectives.push_back(stand);
    }
    return map;
}

WorldState egoWorld() {
    WorldState w;
    w.agents = {makeAgent(0.0, 0.0, k_ego_agent_id)};
    return w;
}

ModeRules rulesWithWarmup(ModeKind kind, std::uint32_t warmup_s) {
    ModeRules rules = rulesFor(kind);
    rules.warmup_s = warmup_s;
    return rules;
}

struct Rig {
    LoopbackLink link;
    GameHost host;
    int delay_s;
    std::vector<Peer*> peers;
    std::uint64_t ticks = 0;
    // Per host tick, the world a batch starting there carries. Index n is the DelayRing's tick n.
    std::vector<Bytes> worlds;
    std::vector<std::uint32_t> generations;
    // A ring fed the same worlds: its batch numbers, keys and due times are the host's own ring's.
    std::optional<DelayRing> ring;
    // While set, nothing the host sends reaches any joiner.
    bool blackout = false;

    Rig(ModeRules const& rules, int delay, WorldState world = egoWorld(),
        LinkConditions const& conditions = {})
        : link(conditions),
          host(
              standsMap(), std::move(world), &link.server(),
              [](Loadout const& loadout, double x, double y) {
                  return makeAgent(x, y, 0, loadout.suit);
              },
              256, k_snapshot_period),
          delay_s(delay) {
        host.configureServerInfo("s", "flat", 16, /*local_player_is_playing=*/true);
        host.setLocalIdentity(AgentIdentity{.name = "hosty", .body_color = {9, 8, 7, 255}});
        host.setModeRules(rules);
        host.setAdminPassword(k_password);
        if (delay_s > 0) {
            host.setSpectatorDelay(delay_s);
            ring.emplace(delayTicks() + k_delay_ring_slack_ticks);
        }
        if (rules.team_count > 0) EXPECT_TRUE(host.requestLocalTeam(1));
        host.respawnLocal(makeAgent(0.0, 0.0, k_ego_agent_id), Vec3d{1.0, 0.0, 0.0}, false);
    }

    std::int64_t delayTicks() const { return static_cast<std::int64_t>(delay_s) * k_ticks_per_s; }

    void receive(Peer& peer) {
        for (auto& [from, dg] : peer.link->receive()) {
            if (blackout) continue;
            peer.wire.push_back({ticks, dg});
            bool const reliable = messageType(dg) == MessageType::k_reliable;
            std::vector<Bytes> inner;
            peer.stream.unwrap(std::move(dg), &inner);
            for (Bytes& m : inner) {
                if (messageType(m) == MessageType::k_welcome) {
                    peer.agent_id = decodeWelcomeAgentId(m);
                }
                peer.got.push_back({ticks, std::move(m), reliable});
            }
        }
    }

    // One host tick. Every joiner pings, so none is released as silent.
    void step() {
        for (Peer* peer : peers) {
            for (Bytes& out : peer->stream.drainOutgoing(++peer->now_ticks)) {
                if (!peer->acking) {
                    ReliableBundle bundle = decodeReliableBundle(out);
                    if (bundle.entries.empty()) continue;
                    bundle.ack = 0;
                    bundle.received_mask = 0;
                    out = encodeReliableBundle(bundle);
                }
                peer->link->send(std::move(out));
            }
            peer->link->send(encodePing(peer->now_ticks));
        }
        link.advance();
        host.poll();
        host.tick();
        ++ticks;
        if (ring) {
            worlds.push_back(
                serializeWorldState(host.state(), k_delay_world_sections, &host.presentation()));
            generations.push_back(host.mapGeneration());
            ring->tick(host.state(), host.presentation(), host.mapGeneration());
        }
        link.advance();
        for (Peer* peer : peers) receive(*peer);
    }
    void run(std::int64_t count) {
        for (std::int64_t t = 0; t < count; ++t) step();
    }
    // Runs to the tick after a common broadcast tick, so the next one is far away; the stats and
    // the roster repeat in between.
    void runPastCadence() {
        do {
            step();
        } while (ticks % k_roster_rebroadcast_ticks != 1);
    }

    void hello(Peer& peer) {
        peers.push_back(&peer);
        peer.link->send(encodeHello());
        run(3);
    }
    void helloAgain(Peer& peer, std::uint32_t nonce) {
        run(static_cast<int>(k_hello_repeat_min_ticks) + 1);
        if (nonce != peer.stream.epoch()) peer.stream.reset(nonce);
        peer.link->send(encodeHello(k_game_version, nonce));
    }
    static void sendTeam(Peer& peer, TeamRequestKind kind, std::uint8_t team = 0) {
        peer.stream.send(encodeTeamRequest(TeamRequestData{kind, team}));
    }
    static void sendSpawn(Peer& peer, std::int64_t x_mm, bool reserve_only = false,
                          suit::SuitType suit = suit::SuitType::k_light) {
        SpawnRequestData request{defaultLoadout(suit), x_mm, 0};
        request.reserve_only = reserve_only;
        peer.link->send(encodeSpawnRequest(request));
    }
    static void sendIdentity(Peer& peer, std::string const& name) {
        peer.link->send(
            encodePlayerInfo(AgentIdentity{.name = name, .body_color = {1, 2, 3, 255}}));
    }
    static void say(Peer& peer, ChatScope scope, std::string const& text) {
        peer.stream.send(encodeChat(ChatMessage{scope, text}));
    }
    // A joiner with a body on `team`.
    void join(Peer& peer, std::string const& name, std::uint8_t team, std::int64_t x_mm) {
        hello(peer);
        sendIdentity(peer, name);
        sendTeam(peer, TeamRequestKind::k_join_team, team);
        run(3);
        sendSpawn(peer, x_mm);
        run(3);
        EXPECT_NE(peer.agent_id, k_unspawned_agent_id) << "setup: " << name << " never spawned";
    }
    // A joiner that spawned once and was moved to the spectators.
    void joinSpectator(Peer& peer, std::string const& name, std::uint8_t team, std::int64_t x_mm) {
        join(peer, name, team, x_mm);
        EXPECT_TRUE(host.forceSpectate(peer.agent_id)) << "setup";
        run(3);
    }
    void goLive() {
        for (int t = 0; t < 1000 && host.match().phase != MatchPhase::k_live; ++t) {
            if (!host.match().ready_forced) host.forceReady(k_ego_agent_id);
            step();
        }
        EXPECT_EQ(host.match().phase, MatchPhase::k_live) << "setup: the match never went live";
    }
};

struct SentBatch {
    std::uint64_t tick = 0;  // when it reached the joiner
    DelayBatch batch;
};

std::vector<SentBatch> batchesOf(Peer const& peer, std::size_t from = 0) {
    std::vector<SentBatch> out;
    for (Arrival const& a : peer.ofType(MessageType::k_delay_batch, from)) {
        out.push_back({a.tick, decodeDelayBatch(a.bytes)});
    }
    return out;
}

std::vector<DelayStateData> delayStatesOf(Peer const& peer, std::size_t from = 0) {
    std::vector<DelayStateData> out;
    for (Arrival const& a : peer.ofType(MessageType::k_delay_state, from)) {
        out.push_back(decodeDelayState(a.bytes));
    }
    return out;
}

// Every message in `batches`, with the host tick it was recorded at (as Arrival::tick counts).
std::vector<Arrival> recordedIn(std::vector<SentBatch> const& batches) {
    std::vector<Arrival> out;
    for (SentBatch const& b : batches) {
        for (DelayMessage const& m : b.batch.messages) {
            out.push_back({b.batch.first_tick + m.tick_offset + 1, m.datagram, true});
        }
    }
    return out;
}

std::size_t countLine(std::vector<Arrival> const& messages, std::string_view text) {
    return static_cast<std::size_t>(
        std::count_if(messages.begin(), messages.end(), [&](Arrival const& a) {
            return a.type() == MessageType::k_chat_line && decodeChatLine(a.bytes).text == text;
        }));
}

// The batches are old enough, in order from a key on, and carry the host's worlds.
void expectBatchesFollowTheHost(Rig const& rig, std::vector<SentBatch> const& batches,
                                bool gaps_at_keys = false) {
    ASSERT_FALSE(batches.empty());
    EXPECT_TRUE(batches.front().batch.key);
    DelayWorldDecoder decoder;
    std::uint64_t next = batches.front().batch.first_tick;
    std::map<std::uint64_t, int> per_tick;
    for (SentBatch const& sent : batches) {
        DelayBatch const& b = sent.batch;
        if (!(gaps_at_keys && b.key)) ASSERT_EQ(b.first_tick, next);
        next = b.first_tick + b.tick_count;
        std::int64_t const newest = static_cast<std::int64_t>(sent.tick) - 1;
        ASSERT_GE(newest - static_cast<std::int64_t>(next - 1), rig.delayTicks())
            << "the batch of tick " << b.first_tick << " came at " << sent.tick;
        ASSERT_EQ(b.map_generation, rig.generations[b.first_tick]);
        ASSERT_TRUE(decoder.feed(b) == rig.worlds[b.first_tick]) << "world of " << b.first_tick;
        EXPECT_LE(++per_tick[sent.tick], k_delay_batches_per_tick);
    }
}

void expectNothingWithheld(Peer const& peer, std::size_t from = 0) {
    for (std::size_t i = from; i < peer.got.size(); ++i) {
        ASSERT_FALSE(isWithheld(peer.got[i].type()))
            << "type " << static_cast<int>(peer.got[i].type()) << " at tick " << peer.got[i].tick;
    }
}

// The Welcome is that of a world with the host's tick and rules and nothing else in it.
void expectBareWelcome(Rig const& rig, Peer const& peer, Bytes const& welcome,
                       std::uint64_t agent_id, TickPoint tick) {
    WorldState bare;
    bare.tick = tick;
    bare.rules = rig.host.state().rules;
    EXPECT_TRUE(welcome == encodeWelcome(agent_id, bare, rig.host.mapGeneration(),
                                         peer.stream.epoch(), decodeWelcomeActionSeqFloor(welcome),
                                         decodeWelcomeMapName(welcome)))
        << "agents " << decodeWelcomeWorld(welcome).agents.size() << ", flags "
        << decodeWelcomeWorld(welcome).flags.size() << ", next deployable "
        << decodeWelcomeWorld(welcome).next_deployable_id;
}

MatchStateData lastMatchState(Peer const& peer) {
    return decodeMatchState(peer.ofType(MessageType::k_match_state).back().bytes);
}

// --- redactedMatchState ------------------------------------------------------------------------

TEST(RedactedMatchStateTest, ClearsTheStandingAndKeepsWhatTheTeamScreenNeeds) {
    MatchStateData full;
    full.mode = ModeKind::k_ctf;
    full.phase = MatchPhase::k_intermission;
    full.phase_ends_ns = 123;
    full.team_scores.fill(4);
    full.queue = {3, 1, 2};
    full.round_index = 7;
    full.team_count = 2;
    full.zone_owners = {1, 2, k_zone_closed};
    full.mode_changes = 5;
    full.overtime = OvertimeKind::k_sudden_death;
    full.suit_cap_thirds = {1, 2, 0};
    full.team_population.fill(6);
    for (auto& line : full.shootout_lines) line = {8, 9};

    MatchStateData const r = redactedMatchState(full);
    EXPECT_EQ(r.phase, MatchPhase::k_live);
    EXPECT_EQ(r.phase_ends_ns, 0);
    for (std::int64_t const score : r.team_scores) EXPECT_EQ(score, 0);
    EXPECT_EQ(r.round_index, 0u);
    EXPECT_TRUE(r.zone_owners.empty());
    EXPECT_EQ(r.overtime, OvertimeKind::k_none);
    for (auto const& line : r.shootout_lines) EXPECT_TRUE(line.empty());

    EXPECT_EQ(r.mode, full.mode);
    EXPECT_EQ(r.queue, full.queue);
    EXPECT_EQ(r.team_count, full.team_count);
    EXPECT_EQ(r.mode_changes, full.mode_changes);
    EXPECT_EQ(r.suit_cap_thirds, full.suit_cap_thirds);
    EXPECT_EQ(r.team_population, full.team_population);
}

// --- a match with everything in it -------------------------------------------------------------

// What a run of the script below made happen, so no comparison is vacuous.
struct Happened {
    std::set<MatchEventKind> events;
    std::set<MatchPhase> phases;
    std::size_t deaths = 0;
    std::size_t fires = 0;
    bool vote = false;
    bool scores_changed = false;
};

// A listen host's match: the ego, player P, the bots red and blue; W without an agent id and S
// with one watch delayed; C has only said Hello.
struct Match {
    Rig rig;
    Peer p{rig.link.client()};
    Peer w{rig.link.addClient()};
    Peer s{rig.link.addClient()};
    Peer c{rig.link.addClient()};
    std::uint8_t team_a;
    std::uint8_t team_b;
    std::uint64_t red = 0;
    std::uint64_t blue = 0;
    Happened happened;

    // Without `live` the match stays in warmup until the humans are ready.
    Match(ModeKind kind, int delay_s, bool live = true)
        : rig(rulesWithWarmup(kind, 0), delay_s),
          team_a(rulesFor(kind).team_count > 0 ? 1 : 0),
          team_b(rulesFor(kind).team_count > 0 ? 2 : 0) {
        // Shootout sends out one fighter per team: P stands against the ego there.
        rig.join(p, "player", kind == ModeKind::k_shootout ? team_b : team_a, 3000);
        rig.joinSpectator(s, "watcher", team_b, 12000);
        rig.hello(w);
        rig.hello(c);
        red = rig.host.addBot(bot(team_a, -6000.0));
        blue = rig.host.addBot(bot(team_b, 6000.0));
        rig.run(2);
        if (live) rig.goLive();
        rig.run(20);
        EXPECT_EQ(rig.host.joinerDelayed(peerOfW()), delay_s > 0) << "setup: W";
        EXPECT_EQ(rig.host.spectatorDelayed(s.agent_id), delay_s > 0) << "setup: S";
    }

    PeerId peerOfW() const { return rig.link.peerOf(1); }

    static PlayerState bot(std::uint8_t team, double x_mm) {
        PlayerState b = makeAgent(x_mm, 0.0);
        b.spawn.team_id = team;
        return b;
    }
    // A body that the next step finds dead.
    static PlayerState dying(std::uint8_t team, double x_mm) {
        PlayerState b = bot(team, x_mm);
        b.live.vitals.armor = 0;
        b.live.vitals.shield = 0;
        return b;
    }

    void observe() {
        for (MatchEventData const& e : rig.host.matchEvents()) happened.events.insert(e.kind);
        happened.phases.insert(rig.host.match().phase);
        happened.deaths += rig.host.events().deaths.size();
        happened.fires += rig.host.events().fires.size();
        happened.vote |= rig.host.voteRunning();
    }

    void stageScores(std::int64_t a, std::int64_t b, std::int64_t clock_left_s) {
        std::array<std::int64_t, k_max_teams + 1> scores{};
        scores[1] = a;
        scores[2] = b;
        (void)rig.host.stageLiveMatch(scores, clock_left_s);
    }

    // The live events, `t` ticks after the first of them.
    void act(int t) {
        GameHost& host = rig.host;
        host.setLocalInput(egoInput(t));
        host.setBotInput(red, botInput(t));
        switch (t) {
            case 0:
                Rig::say(p, ChatScope::k_all, "secret all");
                p.stream.send(encodeVoiceCall(VoiceCall{VoiceLineId::k_have_flag}));
                host.postLocalChat(ChatScope::k_team, "secret of the host");
                host.postLocalVoiceCall(VoiceCall{VoiceLineId::k_help});
                break;
            case 10:
                Rig::say(p, ChatScope::k_all, "/vote restart");
                break;
            case 15:
                host.postLocalChat(ChatScope::k_all, "/n");
                break;
            case 20:  // team 1's bot captures: it carries team 2's flag on its own stand
                (void)host.placeAgent(red, bot(team_a, -k_stand_x_mm));
                (void)host.stageFlagCarry(2, red);
                break;
            case 60:  // and grabs the flag from its stand
                (void)host.placeAgent(red, bot(team_a, k_stand_x_mm));
                break;
            case 80:
                (void)host.placeAgent(blue, dying(team_b, 6000.0));
                break;
            case 100:
                (void)host.killLocal();
                break;
            case 110:
                Rig::say(p, ChatScope::k_team, "secret team");
                (void)host.releaseLocalSpawnHold();
                break;
            case 120:
                p.stream.send(encodeSuicideRequest());
                break;
            case 130:
                p.stream.send(encodeSpawnRelease());
                break;
            case 140:
                (void)host.placeAgent(blue, bot(team_b, 6000.0));
                break;
            case 150: {
                PlayerState ego = makeAgent(0.0, 0.0, k_ego_agent_id);
                ego.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
                    weapon::WeaponType::k_shotgun;
                host.respawnLocal(ego, Vec3d{0.0, 1.0, 0.0}, false);
                break;
            }
            case 160:
                Rig::sendSpawn(p, 4000, /*reserve_only=*/true, suit::SuitType::k_medium);
                break;
            case 170:
                Rig::sendTeam(c, TeamRequestKind::k_join_team, team_b);
                break;
            case 180:
                (void)host.setMuted(p.agent_id, true);
                break;
            case 190:
                host.broadcastServerLine("secret of the server");
                break;
            case 200:  // the clock runs out on a tie
                stageScores(3, 3, 1);
                break;
            case 350:
                stageScores(host.match().rules.score_limit, 0, 0);
                break;
            default:
                break;
        }
        // A shootout's rounds: whenever the ego fights, it falls.
        if (host.match().rules.kind == ModeKind::k_shootout && t % 90 == 45) (void)host.killLocal();
    }

    // The same prodding in every run: what a modified client may send to make the host answer.
    void prod(Peer& peer) {
        std::uint64_t const t = rig.ticks;
        if (t % 40 == 7) peer.link->send(encodeHello(k_game_version, peer.stream.epoch()));
        // In a teamless mode a spawn request gives W a body, and so the live match.
        if (&peer != &w || team_a != 0) {
            auto const suit = static_cast<suit::SuitType>(t / 60 % 3);
            if (t % 60 == 11) Rig::sendSpawn(peer, 12000, /*reserve_only=*/false, suit);
            if (t % 60 == 31) Rig::sendSpawn(peer, 13000, /*reserve_only=*/true, suit);
        }
        if (t % 90 == 13) Rig::say(peer, ChatScope::k_all, "/list players");
        if (t % 100 == 17) peer.stream.send(encodePollAction(PollAction::k_vote_yes));
        if (t % 100 == 27) peer.stream.send(encodePollAction(PollAction::k_toggle_ready));
        if (t % 100 == 37) peer.stream.send(encodeVoiceCall(VoiceCall{VoiceLineId::k_hi}));
        if (t % 100 == 47) peer.stream.send(encodeSuicideRequest());
        if (t % 100 == 57) Rig::sendTeam(peer, TeamRequestKind::k_spectate);
        if (t % 100 == 67)
            peer.link->send(encodeInputs({}, {}, rig.host.mapGeneration(),
                                         {.snapshot_tick_ns = toNanos(rig.host.state().tick)}));
        if (t % 100 == 77) peer.link->send(encodeInputs({PlayerControls{}}));
    }
};

// --- withheld and kept types -------------------------------------------------------------------

// A disc of `owner` about to burst on the ground between it and `other`.
WorldState duelOverADisc(std::uint64_t owner, std::uint64_t other) {
    WorldState w;
    PlayerState ego = makeAgent(-60'000.0, 0.0, k_ego_agent_id);
    ego.spawn.team_id = 1;
    PlayerState shooter = makeAgent(-1000.0, 0.0, owner);
    shooter.spawn.team_id = 1;
    PlayerState victim = makeAgent(1000.0, 0.0, other);
    victim.spawn.team_id = 2;
    w.agents = {ego, shooter, victim};
    ProjectileState disc;
    disc.spawn.id = 1;
    disc.spawn.owner = owner;
    disc.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    disc.live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 900 * mm};
    disc.live.prev_position = disc.live.position;
    disc.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -20'000 * mm / s};
    w.projectiles = {disc};
    return w;
}

TEST(GameHostDelayedJoinerTest, GetsNoneOfTheWithheldTypesWhileALivePlayerGetsThemAll) {
    Match m(ModeKind::k_ctf, 3);
    std::size_t const from_w = m.w.got.size();
    std::size_t const from_s = m.s.got.size();
    std::size_t const from_p = m.p.got.size();
    for (int t = 0; t < 450; ++t) {
        m.act(t);
        m.rig.step();
        m.observe();
    }
    m.rig.host.changeMap("flat2", standsMap(), duelOverADisc(m.p.agent_id, 900));
    m.rig.run(500);

    EXPECT_TRUE(m.happened.vote);
    EXPECT_GT(m.happened.deaths, 2u);
    for (MatchEventKind const kind :
         {MatchEventKind::k_flag_captured, MatchEventKind::k_flag_taken, MatchEventKind::k_kill}) {
        EXPECT_TRUE(m.happened.events.contains(kind)) << "setup: event " << static_cast<int>(kind);
    }
    for (MessageType const type : k_withheld_types) {
        EXPECT_GT(m.p.count(type, from_p), 0u)
            << "setup: the live player never got type " << static_cast<int>(type);
    }
    std::set<MessageType> const allowed = {MessageType::k_session_info, MessageType::k_match_state,
                                           MessageType::k_roster_batch, MessageType::k_delay_batch,
                                           MessageType::k_pong};
    for (auto const& [peer, from] : {std::pair{&m.w, from_w}, std::pair{&m.s, from_s}}) {
        SCOPED_TRACE(peer == &m.w ? "without an agent id" : "with an agent id");
        for (std::size_t i = from; i < peer->got.size(); ++i) {
            EXPECT_TRUE(allowed.contains(peer->got[i].type()))
                << "type " << static_cast<int>(peer->got[i].type()) << " at tick "
                << peer->got[i].tick;
        }
        for (MessageType const type : allowed) {
            EXPECT_GT(peer->count(type, from), 0u) << "never got type " << static_cast<int>(type);
        }
        expectBatchesFollowTheHost(m.rig, batchesOf(*peer));
    }
    EXPECT_EQ(m.rig.host.reliableSendsRefused(), 0u) << "withheld is not refused";
    EXPECT_EQ(m.rig.host.gameEventBatchesShed(), 0u) << "withheld is not shed";
    EXPECT_EQ(m.rig.host.sendPathExceptions(), 0u);
}

TEST(GameHostDelayedJoinerTest, GetsAVoiceCallAVoteAndAFlagGrabOnlyInItsBatches) {
    Match m(ModeKind::k_ctf, 2);
    std::uint64_t const before = m.rig.ticks;
    std::size_t const mark_w = m.w.got.size();
    std::size_t const mark_s = m.s.got.size();
    m.p.stream.send(encodeVoiceCall(VoiceCall{VoiceLineId::k_have_flag}));
    Rig::say(m.p, ChatScope::k_all, "/vote restart");
    ASSERT_TRUE(m.rig.host.placeAgent(m.red, Match::bot(1, k_stand_x_mm)));
    m.rig.run(3);
    ASSERT_TRUE(m.rig.host.voteRunning());
    std::uint64_t const after = m.rig.ticks;
    m.rig.run(m.rig.delayTicks() + 100);

    for (auto const& [peer, mark] : {std::pair{&m.w, mark_w}, std::pair{&m.s, mark_s}}) {
        expectNothingWithheld(*peer, mark);
        EXPECT_EQ(peer->count(MessageType::k_chat_line, mark), 0u);
        std::size_t voices = 0;
        std::size_t grabs = 0;
        std::size_t calls = 0;
        for (Arrival const& a : recordedIn(batchesOf(*peer))) {
            bool const voice = a.type() == MessageType::k_voice_line &&
                               decodeVoiceLine(a.bytes).speaker == m.p.agent_id;
            bool const grab = a.type() == MessageType::k_match_event &&
                              decodeMatchEvent(a.bytes).kind == MatchEventKind::k_flag_taken;
            bool const call =
                a.type() == MessageType::k_chat_line &&
                decodeChatLine(a.bytes).text.find("called a vote") != std::string::npos;
            voices += voice ? 1 : 0;
            grabs += grab ? 1 : 0;
            calls += call ? 1 : 0;
            if (voice || grab || call) {
                EXPECT_GT(a.tick, before);
                EXPECT_LE(a.tick, after);
            }
        }
        EXPECT_EQ(voices, 1u);
        EXPECT_EQ(grabs, 1u);
        EXPECT_EQ(calls, 1u);
    }
}

// --- the same match, quiet and eventful --------------------------------------------------------

std::string typesAt(Peer const& peer, std::uint64_t tick) {
    std::string out;
    for (Arrival const& a : peer.got) {
        if (a.tick == tick) out += std::to_string(static_cast<int>(a.type())) + " ";
    }
    return out;
}

// The first tick after `from` up to and including `to` at which the two streams' datagrams differ
// in number, order or bytes; nullopt when none does.
std::optional<std::uint64_t> firstDifference(std::vector<Arrival> const& quiet,
                                             std::vector<Arrival> const& loud, std::uint64_t from,
                                             std::uint64_t to) {
    auto const window = [&](std::vector<Arrival> const& wire) {
        std::vector<std::vector<Bytes>> out(to - from);
        for (Arrival const& a : wire) {
            if (a.tick > from && a.tick <= to) out[a.tick - from - 1].push_back(a.bytes);
        }
        return out;
    };
    std::vector<std::vector<Bytes>> const a = window(quiet);
    std::vector<std::vector<Bytes>> const b = window(loud);
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) return from + 1 + i;
    }
    return std::nullopt;
}

// How many datagrams `peer` got after tick `from` up to and including `to`, the answers to its own
// pings left out.
std::size_t unaskedIn(Peer const& peer, std::uint64_t from, std::uint64_t to) {
    return static_cast<std::size_t>(
        std::count_if(peer.wire.begin(), peer.wire.end(), [&](Arrival const& a) {
            return a.tick > from && a.tick <= to && a.type() != MessageType::k_pong;
        }));
}

// Every datagram `quiet` and `loud` got after tick `from` up to and including `to` is the same.
void expectSameWire(Peer const& quiet, Peer const& loud, std::uint64_t from, std::uint64_t to) {
    std::optional<std::uint64_t> const at = firstDifference(quiet.wire, loud.wire, from, to);
    ASSERT_FALSE(at.has_value()) << *at - from
                                 << " ticks after the first event the quiet run sent the types "
                                 << typesAt(quiet, *at) << "and the eventful one "
                                 << typesAt(loud, *at);
}

// The comparison itself, on a recorded stream and copies of it that a leak of each shape changed.
TEST(GameHostDelayLeakTest, TheComparisonReportsAnExtraALostAShiftedAndAChangedDatagram) {
    Match m(ModeKind::k_ctf, 2);
    std::uint64_t const from = m.rig.ticks;
    m.rig.run(250);
    std::uint64_t const to = m.rig.ticks;
    std::vector<Arrival> const& recorded = m.w.wire;
    EXPECT_EQ(firstDifference(recorded, recorded, from, to), std::nullopt);

    // Every datagram in the window gets its turn, the first and the last tick's included.
    std::size_t tried = 0;
    for (std::size_t i = 0; i < recorded.size(); ++i) {
        std::uint64_t const tick = recorded[i].tick;
        if (tick <= from) continue;
        ++tried;
        auto const at = static_cast<std::ptrdiff_t>(i);
        std::vector<Arrival> extra = recorded;
        extra.insert(extra.begin() + at, recorded[i]);
        ASSERT_EQ(firstDifference(recorded, extra, from, to), tick);
        std::vector<Arrival> lost = recorded;
        lost.erase(lost.begin() + at);
        ASSERT_EQ(firstDifference(recorded, lost, from, to), tick);
        std::vector<Arrival> later = recorded;
        ++later[i].tick;
        ASSERT_EQ(firstDifference(recorded, later, from, to), tick);
        std::vector<Arrival> changed = recorded;
        changed[i].bytes.back() ^= std::byte{1};
        ASSERT_EQ(firstDifference(recorded, changed, from, to), tick);
    }
    EXPECT_GT(tried, 0u) << "setup: nothing was tried";
    EXPECT_GT(unaskedIn(m.w, from, to), 0u) << "setup: nothing but pongs was tried";
}

// Runs the match twice, once with `act` called before every tick, and compares what both delayed
// joiners get until the first event is as old as the delay.
Happened expectEventsStayHidden(ModeKind kind, bool live,
                                std::function<void(Match&, int)> const& act) {
    constexpr int k_delay_s = 5;
    Match quiet(kind, k_delay_s, live);
    Match loud(kind, k_delay_s, live);
    std::uint64_t const first = quiet.rig.ticks;
    EXPECT_EQ(loud.rig.ticks, first);
    auto const scores = loud.rig.host.matchState().team_scores;
    std::uint64_t const last = first + static_cast<std::uint64_t>(quiet.rig.delayTicks());
    for (int t = 0; loud.rig.ticks < last + 100; ++t) {
        act(loud, t);
        for (Match* m : {&quiet, &loud}) {
            m->prod(m->w);
            m->prod(m->s);
            m->rig.step();
        }
        if (loud.rig.ticks <= last) {
            loud.observe();
            loud.happened.scores_changed |= loud.rig.host.matchState().team_scores != scores;
        }
    }
    for (auto const& [a, b, name] : {std::tuple{&quiet.w, &loud.w, "without an agent id"},
                                     std::tuple{&quiet.s, &loud.s, "with an agent id"}}) {
        SCOPED_TRACE(name);
        expectSameWire(*a, *b, first, last);
        EXPECT_GT(unaskedIn(*a, first, last), 0u) << "setup: nothing but pongs was compared";
        EXPECT_NE(recordedIn(batchesOf(*a)).size(), recordedIn(batchesOf(*b)).size())
            << "setup: the events never reached it at all";
    }
    return loud.happened;
}

void playTheScript(Match& m, int t) { m.act(t); }

TEST(GameHostDelayLeakTest, ACtfMatchsEventsMoveNoDatagramBeforeTheDelayHasPassed) {
    Happened const h = expectEventsStayHidden(ModeKind::k_ctf, true, playTheScript);
    for (MatchEventKind const kind : {MatchEventKind::k_flag_captured, MatchEventKind::k_flag_taken,
                                      MatchEventKind::k_kill, MatchEventKind::k_overtime}) {
        EXPECT_TRUE(h.events.contains(kind)) << "setup: event " << static_cast<int>(kind);
    }
    EXPECT_GE(h.deaths, 3u) << "setup: the ego, a bot and the player die";
    EXPECT_GT(h.fires, 0u);
    EXPECT_TRUE(h.vote);
    EXPECT_TRUE(h.scores_changed);
    EXPECT_TRUE(h.phases.contains(MatchPhase::k_intermission)) << "setup: the match ends";
}

TEST(GameHostDelayLeakTest, ATdmMatchsLostLivesMoveNoDatagramBeforeTheDelayHasPassed) {
    Happened const h = expectEventsStayHidden(ModeKind::k_tdm, true, playTheScript);
    EXPECT_GE(h.deaths, 3u);
    EXPECT_TRUE(h.vote);
    EXPECT_TRUE(h.scores_changed);
    EXPECT_TRUE(h.phases.contains(MatchPhase::k_intermission)) << "setup: the match ends";
}

TEST(GameHostDelayLeakTest, AnFfaMatchsEventsMoveNoDatagramBeforeTheDelayHasPassed) {
    Happened const h = expectEventsStayHidden(ModeKind::k_ffa, true, playTheScript);
    EXPECT_GE(h.deaths, 3u);
    EXPECT_TRUE(h.phases.contains(MatchPhase::k_intermission)) << "setup: the match ends";
}

TEST(GameHostDelayLeakTest, AShootoutsBoutsAndRoundsMoveNoDatagramBeforeTheDelayHasPassed) {
    Happened const h = expectEventsStayHidden(ModeKind::k_shootout, true, playTheScript);
    EXPECT_TRUE(h.events.contains(MatchEventKind::k_elimination));
    EXPECT_TRUE(h.phases.contains(MatchPhase::k_intermission)) << "setup: a round ends";
}

TEST(GameHostDelayLeakTest, AWarmupGoingLiveMovesNoDatagramBeforeTheDelayHasPassed) {
    for (ModeKind const kind : {ModeKind::k_ctf, ModeKind::k_tdm, ModeKind::k_shootout}) {
        SCOPED_TRACE(modeName(kind));
        Happened const h = expectEventsStayHidden(kind, false, [](Match& m, int t) {
            if (t == 0) m.rig.host.toggleReady(k_ego_agent_id);
            if (t == 5) m.p.stream.send(encodePollAction(PollAction::k_toggle_ready));
            if (t == 30) m.rig.host.forceReady(k_ego_agent_id);
        });
        EXPECT_TRUE(h.phases.contains(MatchPhase::k_warmup));
        EXPECT_TRUE(h.phases.contains(MatchPhase::k_live)) << "setup: it went live";
    }
}

// Another joiner's first spawn is public: the roster names it and the team counts hold it.
TEST(GameHostDelayLeakTest, AnotherJoinersSpawnShowsOnlyInTheRosterAndTheTeamCounts) {
    Match quiet(ModeKind::k_ctf, 5);
    Match loud(ModeKind::k_ctf, 5);
    std::uint64_t const first = quiet.rig.ticks;
    constexpr int k_spawn_at = 40;
    for (int t = 0; t < 450; ++t) {
        if (t == 0) Rig::sendTeam(loud.c, TeamRequestKind::k_join_team, 2);
        if (t == 20) Rig::sendIdentity(loud.c, "newcomer");
        if (t == k_spawn_at) Rig::sendSpawn(loud.c, 5000);
        quiet.rig.step();
        loud.rig.step();
    }
    ASSERT_NE(loud.c.agent_id, k_unspawned_agent_id) << "setup: C spawned";
    auto const others = [&](Peer const& peer) {
        std::vector<std::pair<std::uint64_t, Bytes>> out;
        for (Arrival const& a : peer.got) {
            if (a.tick <= first || a.type() == MessageType::k_roster_batch ||
                a.type() == MessageType::k_match_state) {
                continue;
            }
            out.emplace_back(a.tick, a.bytes);
        }
        return out;
    };
    for (auto const& [a, b] : {std::pair{&quiet.w, &loud.w}, std::pair{&quiet.s, &loud.s}}) {
        SCOPED_TRACE(b == &loud.w ? "without an agent id" : "with an agent id");
        EXPECT_TRUE(others(*a) == others(*b));
        EXPECT_GT(unaskedIn(*a, first, quiet.rig.ticks), 0u) << "setup: nothing but pongs came";
        // It is silent until the spawn, so one datagram too many is a leak.
        expectSameWire(*a, *b, first, first + k_spawn_at);

        MatchStateData const before = lastMatchState(*a);
        MatchStateData after = lastMatchState(*b);
        EXPECT_EQ(after.team_population[2], before.team_population[2] + 1);
        EXPECT_EQ(std::count(after.queue.begin(), after.queue.end(), loud.c.agent_id), 1);
        after.team_population = before.team_population;
        after.queue = before.queue;
        EXPECT_EQ(encodeMatchState(after), encodeMatchState(before)) << "something else changed";
        std::vector<AgentIdentity> const roster =
            decodeRosterBatch(b->ofType(MessageType::k_roster_batch).back().bytes).rows;
        EXPECT_TRUE(std::any_of(roster.begin(), roster.end(), [&](AgentIdentity const& row) {
            return row.agent_id == loud.c.agent_id && row.name == "newcomer";
        }));
    }
}

// --- the redacted match state ------------------------------------------------------------------

TEST(GameHostDelayedMatchStateTest, ComesOnTheCadenceAndWhenItsOwnContentChanges) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.w.got.size();
    m.rig.run(20);
    EXPECT_EQ(m.w.count(MessageType::k_match_state, mark), 0u);
    MatchStateData const before = lastMatchState(m.w);

    // Kicking a bot takes it out of the counts, on the next tick.
    ASSERT_TRUE(m.rig.host.kickAgent(m.blue));
    m.rig.step();
    std::vector<Arrival> const changed = m.w.ofType(MessageType::k_match_state, mark);
    ASSERT_EQ(changed.size(), 1u);
    EXPECT_EQ(decodeMatchState(changed[0].bytes).team_population[2] + 1, before.team_population[2]);

    while (m.rig.ticks % k_roster_rebroadcast_ticks != 0) m.rig.step();
    std::vector<Arrival> const all = m.w.ofType(MessageType::k_match_state, mark);
    ASSERT_EQ(all.size(), 2u) << "one for the change, one on the cadence";
    EXPECT_EQ(all[1].tick, m.rig.ticks);
    EXPECT_EQ(all[1].bytes, all[0].bytes);
}

TEST(GameHostDelayedJoinerTest, GetsTheRosterOnTheRosterTickAndNoStats) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::uint64_t const from = m.rig.ticks;
    std::size_t const mark_p = m.p.got.size();
    std::size_t const mark_w = m.w.got.size();
    std::size_t const mark_s = m.s.got.size();
    m.rig.run(2 * static_cast<std::int64_t>(k_roster_rebroadcast_ticks));
    std::vector<std::uint64_t> expected;
    for (std::uint64_t t = from + 1; t <= m.rig.ticks; ++t) {
        if (t % k_roster_rebroadcast_ticks == k_roster_broadcast_offset_ticks) {
            expected.push_back(t);
        }
    }
    ASSERT_GT(m.p.count(MessageType::k_stats_batch, mark_p), 0u) << "setup: a live joiner's stats";
    for (auto const& [peer, mark] : {std::pair{&m.w, mark_w}, std::pair{&m.s, mark_s}}) {
        SCOPED_TRACE(peer == &m.w ? "without an agent id" : "with an agent id");
        std::vector<std::uint64_t> at;
        for (Arrival const& a : peer->ofType(MessageType::k_roster_batch, mark)) {
            at.push_back(a.tick);
        }
        EXPECT_EQ(at, expected);
        EXPECT_EQ(peer->count(MessageType::k_stats_batch, mark), 0u);
    }
}

TEST(GameHostDelayedMatchStateTest, CountsPlayersDeadOrAlive) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    auto const alive = lastMatchState(m.w).team_population;
    EXPECT_EQ(alive[1], 3) << "the ego, the player and a bot";
    EXPECT_EQ(alive[2], 1) << "a bot";
    ASSERT_TRUE(m.rig.host.placeAgent(m.blue, Match::dying(2, 6000.0)));
    m.rig.run(3);
    ASSERT_FALSE(hasAgent(m.rig.host.state(), m.blue)) << "setup: the bot died";
    ASSERT_EQ(m.rig.host.matchState().team_population[2], 0) << "setup: the live count falls";
    m.rig.runPastCadence();
    EXPECT_EQ(lastMatchState(m.w).team_population, alive);
}

// The ego on team 1 and three bots, one on team 1 and two on team 2.
WorldState worldWithBots() {
    WorldState w = egoWorld();
    w.agents[0].spawn.team_id = 1;
    std::uint64_t id = 900;
    for (std::uint8_t const team : {1, 2, 2}) {
        PlayerState bot = makeAgent(20'000.0 + 3000.0 * static_cast<double>(id - 900), 0.0, id);
        bot.spawn.team_id = team;
        w.agents.push_back(bot);
        ++id;
    }
    return w;
}

TEST(GameHostDelayedMatchStateTest, OneComesAtAMapChangeAndItCountsTheNewMapsBots) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark_w = m.w.got.size();
    std::size_t const mark_s = m.s.got.size();
    m.rig.host.changeMap("flat2", standsMap(), worldWithBots());
    m.rig.run(20);
    for (auto const& [peer, mark] : {std::pair{&m.w, mark_w}, std::pair{&m.s, mark_s}}) {
        std::vector<Arrival> const states = peer->ofType(MessageType::k_match_state, mark);
        ASSERT_EQ(states.size(), 1u);
        auto const population = decodeMatchState(states[0].bytes).team_population;
        EXPECT_EQ(population[1], 3) << "the ego, the player and a bot";
        EXPECT_EQ(population[2], 2) << "two bots";
    }
}

TEST(GameHostDelayedMatchStateTest, OneAnswersAHelloBeforeTheFirstTickAndItCountsTheBots) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2, worldWithBots());
    Peer w{rig.link.client()};
    rig.hello(w);  // the host polls it before its first tick()
    rig.run(20);
    std::vector<Arrival> const states = w.ofType(MessageType::k_match_state);
    ASSERT_EQ(states.size(), 1u);
    auto const population = decodeMatchState(states[0].bytes).team_population;
    EXPECT_EQ(population[1], 2) << "the ego and a bot";
    EXPECT_EQ(population[2], 2) << "two bots";
}

TEST(GameHostDelayedMatchStateTest, AStagedLiveMatchReachesOnlyLiveJoiners) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark_w = m.w.got.size();
    std::size_t const mark_p = m.p.got.size();
    m.stageScores(2, 1, 0);
    m.rig.run(3);
    EXPECT_GT(m.p.count(MessageType::k_match_state, mark_p), 0u);
    EXPECT_EQ(m.w.count(MessageType::k_match_state, mark_w), 0u);
}

// --- Hello -------------------------------------------------------------------------------------

std::vector<MessageType> typesFrom(Peer const& peer, std::size_t from) {
    std::vector<MessageType> out;
    for (std::size_t i = from; i < peer.got.size(); ++i) {
        MessageType const type = peer.got[i].type();
        if (type != MessageType::k_pong && type != MessageType::k_delay_batch) out.push_back(type);
    }
    return out;
}

TEST(GameHostDelayedHelloTest, IsAnsweredWithoutTheMatchAndWithoutTheRecentChat) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.host.postLocalChat(ChatScope::k_all, "said before the Hello");
    m.rig.runPastCadence();
    ASSERT_FALSE(m.rig.host.state().flags.empty()) << "setup: there are flags to hide";
    Peer late{m.rig.link.addClient()};
    m.rig.peers.push_back(&late);
    TickPoint const tick = m.rig.host.state().tick;
    late.link->send(encodeHello());
    m.rig.step();
    EXPECT_EQ(typesFrom(late, 0),
              (std::vector<MessageType>{MessageType::k_session_info, MessageType::k_welcome,
                                        MessageType::k_match_state, MessageType::k_roster_batch,
                                        MessageType::k_delay_state}));
    ASSERT_EQ(late.count(MessageType::k_welcome), 1u);
    expectBareWelcome(m.rig, late, late.ofType(MessageType::k_welcome)[0].bytes,
                      k_unspawned_agent_id, tick);
    ASSERT_EQ(late.count(MessageType::k_delay_state), 1u);
    EXPECT_TRUE(late.ofType(MessageType::k_delay_state)[0].reliable);
    EXPECT_TRUE(delayStatesOf(late)[0].delayed);
    EXPECT_EQ(delayStatesOf(late)[0].delay_s, 2);

    m.rig.run(300);
    EXPECT_EQ(late.count(MessageType::k_chat_line), 0u);
}

TEST(GameHostDelayedHelloTest, ARestartedStreamOfASpectatorBringsNoMatchEither) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.host.postLocalChat(ChatScope::k_all, "said before the Hello");
    m.rig.helloAgain(m.s, 77);
    std::size_t const mark = m.s.got.size();
    TickPoint const tick = m.rig.host.state().tick;
    m.rig.step();
    std::vector<Arrival> const welcomes = m.s.ofType(MessageType::k_welcome, mark);
    ASSERT_EQ(welcomes.size(), 1u);
    expectBareWelcome(m.rig, m.s, welcomes[0].bytes, m.s.agent_id, tick);
    ASSERT_EQ(delayStatesOf(m.s, mark).size(), 1u);
    EXPECT_TRUE(delayStatesOf(m.s, mark)[0].delayed);
    m.rig.run(400);
    expectNothingWithheld(m.s, mark);
    EXPECT_EQ(m.s.count(MessageType::k_chat_line, mark), 0u);
    expectBatchesFollowTheHost(m.rig, batchesOf(m.s, mark));
}

TEST(GameHostDelayedHelloTest, ALiveJoinersHelloIsAnsweredAsLive) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.helloAgain(m.p, m.p.stream.epoch());
    std::size_t const mark = m.p.got.size();
    m.rig.step();
    std::vector<Arrival> const welcomes = m.p.ofType(MessageType::k_welcome, mark);
    ASSERT_EQ(welcomes.size(), 1u);
    WorldState const world = decodeWelcomeWorld(welcomes[0].bytes);
    EXPECT_TRUE(hasAgent(world, m.p.agent_id));
    EXPECT_EQ(world.flags.size(), m.rig.host.state().flags.size());
    EXPECT_EQ(delayStatesOf(m.p, mark),
              (std::vector<DelayStateData>{{.delayed = false, .delay_s = 2, .starts_in_s = 0}}));
}

// --- the spectator list ------------------------------------------------------------------------

std::optional<std::size_t> turnedLiveAt(Peer const& peer, std::size_t mark);

using TimedList = std::pair<std::uint64_t, SpectatorList>;

// Every list among `messages` recorded or received after host tick `from`, up to and with `to`.
std::vector<TimedList> listsIn(std::vector<Arrival> const& messages, std::uint64_t from,
                               std::uint64_t to) {
    std::vector<TimedList> out;
    for (Arrival const& a : messages) {
        if (a.type() != MessageType::k_spectators || a.tick <= from || a.tick > to) continue;
        out.emplace_back(a.tick, decodeSpectators(a.bytes));
    }
    return out;
}

TEST(GameHostDelayedSpectatorListTest, ComesOnlyInTheBatchesAsTheLiveJoinersGotIt) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::uint64_t const before = m.rig.ticks;
    std::size_t const mark_w = m.w.got.size();
    std::size_t const mark_s = m.s.got.size();
    Rig::sendIdentity(m.c, "newcomer");
    m.rig.run(20);
    std::vector<std::string> const names = m.rig.host.spectators().names;
    ASSERT_EQ(std::count(names.begin(), names.end(), "newcomer"), 1) << "setup";
    Rig::sendTeam(m.c, TeamRequestKind::k_join_team, 2);
    m.rig.run(3);
    Rig::sendSpawn(m.c, 9000);
    m.rig.run(3);
    ASSERT_NE(m.c.agent_id, k_unspawned_agent_id) << "setup: C plays";
    m.rig.run(m.rig.delayTicks() + 3 * static_cast<std::int64_t>(k_roster_rebroadcast_ticks));

    for (auto const& [peer, mark] : {std::pair{&m.w, mark_w}, std::pair{&m.s, mark_s}}) {
        SCOPED_TRACE(peer == &m.w ? "without an agent id" : "with an agent id");
        expectNothingWithheld(*peer, mark);
        DelayBatch const last = batchesOf(*peer).back().batch;
        std::uint64_t const until = last.first_tick + last.tick_count;
        std::vector<TimedList> const live = listsIn(m.p.got, before, until);
        ASSERT_GE(live.size(), 3u) << "setup: a name, a spawn and a cadence tick";
        std::vector<TimedList> const batched = listsIn(recordedIn(batchesOf(*peer)), before, until);
        // Every live one is there at its tick; one more (a key restates the list) says the same as
        // the live one before it.
        std::vector<TimedList> const at_live_ticks = [&] {
            std::vector<TimedList> out;
            for (TimedList const& b : batched) {
                if (std::find(live.begin(), live.end(), b) != live.end()) out.push_back(b);
            }
            return out;
        }();
        EXPECT_TRUE(at_live_ticks == live);
        for (auto const& [tick, list] : batched) {
            auto const next = std::find_if(live.begin(), live.end(),
                                           [at = tick](auto const& l) { return l.first > at; });
            ASSERT_NE(next, live.begin()) << "a list before the first change";
            EXPECT_TRUE(list == std::prev(next)->second) << tick - before << " ticks on";
        }
    }
}

TEST(GameHostDelayedSpectatorListTest, NoHelloIsAnsweredWithIt) {
    for (std::uint32_t const nonce : {0u, 77u}) {
        SCOPED_TRACE(nonce == 0 ? "the same stream" : "a restarted stream");
        Match m(ModeKind::k_ctf, 2);
        ASSERT_FALSE(m.rig.host.spectators().names.empty()) << "setup: there is a list to hide";
        for (Peer* peer : {&m.w, &m.s}) {
            m.rig.helloAgain(*peer, nonce);
            std::size_t const mark = peer->got.size();
            m.rig.step();
            ASSERT_EQ(peer->count(MessageType::k_welcome, mark), 1u) << "setup: not answered";
            m.rig.run(2 * static_cast<std::int64_t>(k_roster_rebroadcast_ticks));
            EXPECT_EQ(peer->count(MessageType::k_spectators, mark), 0u);
        }
    }
}

// The very change that turns the joiner delayed is a new list: it is on it.
TEST(GameHostDelayedSpectatorListTest, AJoinerThatTurnsDelayedDoesNotGetTheListItIsOn) {
    Match m(ModeKind::k_ctf, 2);
    Peer other{m.rig.link.addClient()};
    m.rig.join(other, "other", 2, 15000);
    m.rig.runPastCadence();
    std::size_t const mark = m.p.got.size();
    std::size_t const mark_other = other.got.size();
    ASSERT_TRUE(m.rig.host.forceSpectate(m.p.agent_id));
    m.rig.run(20);
    EXPECT_EQ(other.count(MessageType::k_spectators, mark_other), 1u) << "setup: a changed list";
    ASSERT_TRUE(delayStatesOf(m.p, mark).back().delayed) << "setup";
    EXPECT_EQ(m.p.count(MessageType::k_spectators, mark), 0u);
}

TEST(GameHostDelayedSpectatorListTest, AJoinerThatTurnsLiveHasItWithinOneRebroadcastWindow) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.s.got.size();
    ASSERT_TRUE(m.rig.host.forceTeam(m.s.agent_id, 1));
    m.rig.step();
    ASSERT_TRUE(turnedLiveAt(m.s, mark).has_value()) << "setup";
    m.rig.run(static_cast<std::int64_t>(k_roster_rebroadcast_ticks));
    std::vector<Arrival> const lists = m.s.ofType(MessageType::k_spectators, mark);
    ASSERT_FALSE(lists.empty());
    EXPECT_TRUE(decodeSpectators(lists.back().bytes) == m.rig.host.spectators());
}

// --- spawn requests ----------------------------------------------------------------------------

TEST(GameHostDelayedSpawnRequestTest, BringsAWelcomeOfTheTickAndTheRulesAlone) {
    Match m(ModeKind::k_ctf, 2);
    // Flags on the stands and deployables placed: a Welcome's head fields could tell of both.
    WorldState world = egoWorld();
    world.next_deployable_id = 50;
    m.rig.host.changeMap("flat2", standsMap(), world);
    m.rig.run(30);
    ASSERT_GE(m.rig.host.state().next_deployable_id, 50u);
    for (Peer* peer : {&m.w, &m.s}) {
        for (bool const reserve_only : {false, true}) {
            SCOPED_TRACE(std::string(peer == &m.w ? "without" : "with") + " an agent id, " +
                         (reserve_only ? "reserve only" : "for a body"));
            m.rig.run(60);
            std::size_t const mark = peer->got.size();
            TickPoint const tick = m.rig.host.state().tick;
            Rig::sendSpawn(*peer, 12000, reserve_only);
            m.rig.step();
            std::vector<Arrival> const welcomes = peer->ofType(MessageType::k_welcome, mark);
            if (!reserve_only) EXPECT_EQ(welcomes.size(), 1u);
            for (Arrival const& a : welcomes) {
                expectBareWelcome(m.rig, *peer, a.bytes, peer->agent_id, tick);
            }
            m.rig.run(3);
            expectNothingWithheld(*peer, mark);
            EXPECT_TRUE(delayStatesOf(*peer, mark).empty()) << "it is delayed as before";
        }
    }
    EXPECT_EQ(m.w.agent_id, k_unspawned_agent_id);
    EXPECT_NE(m.s.agent_id, k_unspawned_agent_id);
}

// --- chat --------------------------------------------------------------------------------------

TEST(GameHostDelayedChatTest, EveryLineComesAtOnceOrInABatchAndNeverBoth) {
    Match m(ModeKind::k_ctf, 2);
    // A second spectator, an admin, who watches live.
    Peer a{m.rig.link.addClient()};
    m.rig.joinSpectator(a, "caster", 2, 15000);
    Rig::say(a, ChatScope::k_all, "/admin " + k_password);
    m.rig.run(200);
    ASSERT_TRUE(m.rig.host.isAdmin(a.agent_id));
    ASSERT_FALSE(m.rig.host.spectatorDelayed(a.agent_id));

    Rig::say(m.p, ChatScope::k_all, "player to all");
    Rig::say(m.s, ChatScope::k_all, "from the delayed spectator");
    Rig::say(a, ChatScope::k_all, "from the admin caster");
    m.rig.run(3);
    m.rig.host.deliverPrivateChat(m.s.agent_id, std::vector<std::string>{"a private reply"});
    m.rig.run(200);
    Rig::say(m.p, ChatScope::k_team, "player to team");
    m.rig.run(3);
    std::uint64_t const said = m.rig.ticks;
    m.rig.run(m.rig.delayTicks() + 100);
    ASSERT_GT(batchesOf(m.s).back().batch.first_tick, said) << "setup: every line is due";

    std::vector<Arrival> const direct = m.s.ofType(MessageType::k_chat_line);
    std::vector<Arrival> const batched = recordedIn(batchesOf(m.s));
    for (char const* text : {"player to all", "player to team"}) {
        EXPECT_EQ(countLine(direct, text), 0u) << text;
        EXPECT_EQ(countLine(batched, text), 1u) << text;
    }
    for (char const* text :
         {"from the delayed spectator", "from the admin caster", "a private reply"}) {
        EXPECT_EQ(countLine(direct, text), 1u) << text;
        EXPECT_EQ(countLine(batched, text), 0u) << text;
    }
    // The player, who is live, hears the spectators and its own lines at once.
    std::vector<Arrival> const heard = m.p.ofType(MessageType::k_chat_line);
    for (char const* text : {"player to all", "player to team", "from the delayed spectator",
                             "from the admin caster"}) {
        EXPECT_EQ(countLine(heard, text), 1u) << text;
    }
}

TEST(GameHostDelayedChatTest, AnAdminLoginIsToldTheJoinerOncePrivately) {
    Match m(ModeKind::k_ctf, 2);
    Rig::say(m.s, ChatScope::k_all, "/admin " + k_password);
    m.rig.run(m.rig.delayTicks() + 200);
    ASSERT_TRUE(m.rig.host.isAdmin(m.s.agent_id));
    EXPECT_EQ(countLine(m.s.got, "watcher is admin"), 1u);
    EXPECT_EQ(countLine(m.p.got, "watcher is admin"), 1u);
    EXPECT_EQ(countLine(m.w.got, "watcher is admin"), 0u);
    EXPECT_EQ(countLine(recordedIn(batchesOf(m.w)), "watcher is admin"), 1u);
}

// --- the batches -------------------------------------------------------------------------------

TEST(GameHostDelayBatchTest, TheFirstComesWhenItIsDueAndTheDelayStateSaidSo) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 3);
    Peer w{rig.link.client()};
    rig.run(20);
    rig.hello(w);
    std::vector<Arrival> const states = w.ofType(MessageType::k_delay_state);
    ASSERT_EQ(states.size(), 1u);
    DelayStateData const state = decodeDelayState(states[0].bytes);
    EXPECT_TRUE(state.delayed);
    EXPECT_GT(state.starts_in_s, 0);

    std::uint64_t due = 0;  // the first host tick after which a batch is due
    for (int t = 0; t < 2000 && w.count(MessageType::k_delay_batch) == 0; ++t) {
        rig.step();
        if (due == 0 && rig.ring->startFor(rig.delayTicks())) due = rig.ticks;
        if (due == 0) ASSERT_EQ(w.count(MessageType::k_delay_batch), 0u) << "tick " << rig.ticks;
    }
    std::vector<SentBatch> const batches = batchesOf(w);
    ASSERT_FALSE(batches.empty());
    EXPECT_EQ(batches[0].tick, due);
    EXPECT_TRUE(batches[0].batch.key);
    double const waited_s = static_cast<double>(due - states[0].tick) / k_ticks_per_s;
    EXPECT_NEAR(waited_s, state.starts_in_s, 1.0);
    EXPECT_LE(waited_s, state.starts_in_s) << "rounded up";
}

TEST(GameHostDelayBatchTest, ALateJoinerStartsAtAKeyAndCatchesUpToTheDelay) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(900);
    Peer late{m.rig.link.addClient()};
    m.rig.hello(late);
    ASSERT_EQ(delayStatesOf(late).size(), 1u);
    EXPECT_EQ(delayStatesOf(late)[0].starts_in_s, 0) << "a batch is due already";
    m.rig.run(400);
    std::vector<SentBatch> const batches = batchesOf(late);
    expectBatchesFollowTheHost(m.rig, batches);
    ASSERT_FALSE(batches.empty());
    std::uint64_t const end = batches.back().batch.first_tick + batches.back().batch.tick_count;
    EXPECT_LT(static_cast<std::int64_t>(m.rig.ticks - end),
              m.rig.delayTicks() + k_delay_batch_max_ticks)
        << "it never caught up";
}

TEST(GameHostDelayBatchTest, AMapChangeComesOneDelayLaterAndOnlyTheSessionInfoAtOnce) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(403);  // batches flow, and the change cuts one short
    std::size_t const mark = m.w.got.size();
    m.rig.host.changeMap("flat2", standsMap(), egoWorld());
    std::uint64_t const changed = m.rig.ticks;
    m.rig.step();
    std::vector<MessageType> const now = typesFrom(m.w, mark);
    std::set<MessageType> const kinds(now.begin(), now.end());
    EXPECT_TRUE(kinds.contains(MessageType::k_match_state));
    ASSERT_TRUE(kinds.contains(MessageType::k_session_info));
    EXPECT_EQ(decodeSessionInfo(m.w.ofType(MessageType::k_session_info, mark)[0].bytes).map_name,
              "maps/flat2.map.ubd");
    m.rig.run(600);
    EXPECT_EQ(m.w.count(MessageType::k_welcome, mark), 0u);
    std::vector<SentBatch> const batches = batchesOf(m.w);
    expectBatchesFollowTheHost(m.rig, batches);
    auto const first = std::find_if(batches.begin(), batches.end(),
                                    [](SentBatch const& b) { return b.batch.map_generation == 1; });
    ASSERT_NE(first, batches.end());
    EXPECT_TRUE(first->batch.key);
    EXPECT_EQ(first->batch.first_tick, changed);
}

TEST(GameHostDelayBatchTest, ASlowJoinerLosesNoPrivateLineAndNoBatch) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(300);
    m.s.acking = false;
    std::vector<std::string> sent;
    for (int i = 0; i < 8; ++i) {
        sent.push_back("private " + std::to_string(i));
        m.rig.host.deliverPrivateChat(m.s.agent_id, std::vector<std::string>{sent.back()});
        m.rig.run(k_client_timeout_ticks / 10);
    }
    m.s.acking = true;
    m.rig.run(200);
    for (std::string const& text : sent) EXPECT_EQ(countLine(m.s.got, text), 1u) << text;
    std::vector<SentBatch> const batches = batchesOf(m.s);
    expectBatchesFollowTheHost(m.rig, batches);
    ASSERT_FALSE(batches.empty());
    std::uint64_t const end = batches.back().batch.first_tick + batches.back().batch.tick_count;
    EXPECT_LT(static_cast<std::int64_t>(m.rig.ticks - end),
              m.rig.delayTicks() + k_delay_batch_max_ticks)
        << "it never caught up";
    EXPECT_EQ(m.rig.host.reliableSendsRefused(), 0u);
}

TEST(GameHostDelayBatchTest, AJoinerBehindTheRingsOldestKeyContinuesThere) {
    Match m(ModeKind::k_ctf, 1);
    m.rig.run(300);
    // Its acks run `k_lag` ticks late under a steady rain of private lines, so its outbox stays
    // too full for batches although no line ever waits for the liveness timeout.
    constexpr std::size_t k_lag = 280;
    constexpr std::size_t k_lines = 3;
    ASSERT_GT(k_lag * k_lines, ReliableStreamConfig{}.max_outbox - k_delay_outbox_reserve);
    ASSERT_LT(k_lag * k_lines + k_reliable_restate_room, ReliableStreamConfig{}.max_outbox);
    m.s.acking = false;
    std::vector<std::string> const rain(k_lines, "rain");
    std::vector<std::uint64_t> delivered;
    std::size_t quiet_from = m.s.got.size();
    auto const oldest_tick = [&] {
        return decodeDelayBatch(*m.rig.ring->dueBatch(*m.rig.ring->oldest(), 0)).first_tick;
    };
    auto const received_up_to = [&] {
        DelayBatch const last = batchesOf(m.s).back().batch;
        return last.first_tick + last.tick_count;
    };
    for (int t = 0; t < 6000; ++t) {
        m.rig.host.deliverPrivateChat(m.s.agent_id, rain);
        if (delivered.size() > k_lag) {
            m.s.link->send(
                encodeReliableBundle(ReliableBundle{.epoch = m.s.stream.epoch(),
                                                    .ack = delivered[delivered.size() - 1 - k_lag],
                                                    .entries = {}}));
        }
        m.rig.step();
        delivered.push_back(m.s.stream.deliveredSeq());
        if (t == 1000) quiet_from = m.s.got.size();
        if (t % 100 == 0 && oldest_tick() > received_up_to()) break;
    }
    ASSERT_GT(oldest_tick(), received_up_to()) << "setup: the ring never moved past it";
    ASSERT_EQ(m.s.count(MessageType::k_delay_batch, quiet_from), 0u)
        << "a batch in the reserve of the outbox";
    ASSERT_EQ(m.rig.host.reliableSendsRefused(), 0u) << "setup";
    ASSERT_EQ(m.rig.host.joinerCount(), 4u) << "setup: it was released";

    std::size_t const mark = m.s.got.size();
    m.s.acking = true;
    std::uint64_t oldest_then = 0;
    for (int t = 0; t < 50 && m.s.count(MessageType::k_delay_batch, mark) == 0; ++t) {
        m.rig.step();
        oldest_then = oldest_tick();
    }
    std::vector<SentBatch> const resumed = batchesOf(m.s, mark);
    ASSERT_FALSE(resumed.empty());
    EXPECT_EQ(resumed[0].batch.first_tick, oldest_then);
    m.rig.run(100);
    expectBatchesFollowTheHost(m.rig, batchesOf(m.s, mark));
}

// A world whose key is too long for one message for a moment: a rain of bullets just above the
// ground.
WorldState bulletRain() {
    WorldState w = egoWorld();
    w.agents[0].spawn.team_id = 1;
    for (std::int64_t i = 0; i < 4000; ++i) {
        ProjectileState round;
        round.spawn.id = static_cast<std::uint64_t>(i) + 1;
        round.spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
        round.live.position =
            Vec3Point<ExactLength>{exactLengthFromMm(100'000 + i * 7919 % 700'001),
                                   exactLengthFromMm(100'000 + i * 104'729 % 699'967),
                                   exactLengthFromMm(1500 + i * 31 % 400)};
        round.live.prev_position = round.live.position;
        round.live.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -100'000 * mm / s};
        w.projectiles.push_back(round);
    }
    return w;
}

#if defined(_WIN32)
int dupFd(int fd) { return _dup(fd); }
int dup2Fd(int from, int to) { return _dup2(from, to); }
int closeFd(int fd) { return _close(fd); }
int filenoOf(std::FILE* f) { return _fileno(f); }
#else
int dupFd(int fd) { return dup(fd); }
int dup2Fd(int from, int to) { return dup2(from, to); }
int closeFd(int fd) { return close(fd); }
int filenoOf(std::FILE* f) { return fileno(f); }
#endif

// Everything printed to stdout from its construction to finish(). It writes to the test's own
// directory: testing::internal::CaptureStdout needs a writable /tmp.
class StdoutCapture {
   public:
    StdoutCapture() : m_path(testing::TempDir() + "/delay_stream_stdout.txt") {
        std::fflush(stdout);
        m_saved_fd = dupFd(filenoOf(stdout));
        std::FILE* const file = std::fopen(m_path.c_str(), "wb");
        if (file == nullptr) {
            ADD_FAILURE() << "setup: cannot write " << m_path;
            return;
        }
        dup2Fd(filenoOf(file), filenoOf(stdout));
        std::fclose(file);
    }
    StdoutCapture(StdoutCapture const&) = delete;
    StdoutCapture& operator=(StdoutCapture const&) = delete;
    ~StdoutCapture() { (void)finish(); }

    std::string finish() {
        if (m_saved_fd < 0) return {};
        std::fflush(stdout);
        dup2Fd(m_saved_fd, filenoOf(stdout));
        closeFd(m_saved_fd);
        m_saved_fd = -1;
        std::ifstream in(m_path, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }

   private:
    std::string m_path;
    int m_saved_fd = -1;
};

TEST(GameHostDelayBatchTest, AnOversizedBatchIsLeftOutWithAllUpToTheNextKeyAndPrintedOncePerMap) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 1);
    Peer a{rig.link.client()};
    Peer b{rig.link.addClient()};
    rig.hello(a);
    rig.hello(b);
    rig.run(300);
    for (int map = 1; map <= 2; ++map) {
        SCOPED_TRACE(map);
        std::size_t const mark = a.got.size();
        StdoutCapture capture;
        rig.host.changeMap("rain" + std::to_string(map), standsMap(), bulletRain());
        std::uint64_t const key_tick = rig.ticks;
        rig.run(k_delay_batch_max_ticks + 1);
        std::uint64_t number = *rig.ring->oldest();
        while (rig.ring->dueBatch(number, 0) != nullptr &&
               decodeDelayBatch(*rig.ring->dueBatch(number, 0)).first_tick < key_tick) {
            ++number;
        }
        std::size_t const key_bytes =
            rig.ring->dueBatch(number, 0) == nullptr ? 0 : rig.ring->dueBatch(number, 0)->size();
        rig.run(1000);
        std::string const printed = capture.finish();
        ASSERT_GT(key_bytes, k_max_message_bytes) << "setup: the key fits a message";
        EXPECT_EQ(std::count(printed.begin(), printed.end(), '\n'), 1) << printed;

        std::optional<std::uint64_t> const next_key = rig.ring->nextKeyAfter(number);
        ASSERT_TRUE(next_key.has_value());
        std::uint64_t const resume_tick =
            decodeDelayBatch(*rig.ring->dueBatch(*next_key, 0)).first_tick;
        ASSERT_GT(resume_tick, key_tick + k_delay_batch_max_ticks) << "setup: batches between";
        bool resumed = false;
        for (SentBatch const& sent : batchesOf(a, mark)) {
            std::uint64_t const tick = sent.batch.first_tick;
            EXPECT_TRUE(tick < key_tick || tick >= resume_tick) << tick << " was not left out";
            if (tick == resume_tick) resumed = sent.batch.key;
        }
        EXPECT_TRUE(resumed);
    }
    for (Peer const* peer : {&a, &b}) {
        expectBatchesFollowTheHost(rig, batchesOf(*peer), /*gaps_at_keys=*/true);
    }
    EXPECT_EQ(rig.host.joinerCount(), 2u);
    EXPECT_EQ(rig.host.reliableSendsRefused(), 0u);
}

// --- switching ---------------------------------------------------------------------------------

// The reliable messages from the first k_delay_state{delayed == false} after `mark` on.
std::vector<Arrival> liveSequence(Peer const& peer, std::size_t mark) {
    std::vector<Arrival> out;
    for (std::size_t i = mark; i < peer.got.size(); ++i) {
        Arrival const& a = peer.got[i];
        if (!a.reliable) continue;
        bool const start =
            a.type() == MessageType::k_delay_state && !decodeDelayState(a.bytes).delayed;
        if (!out.empty() || start) out.push_back(a);
    }
    return out;
}

// Where in `peer.got`, from `mark` on, its first k_delay_state{delayed == false} is.
std::optional<std::size_t> turnedLiveAt(Peer const& peer, std::size_t mark) {
    for (std::size_t i = mark; i < peer.got.size(); ++i) {
        if (peer.got[i].type() == MessageType::k_delay_state &&
            !decodeDelayState(peer.got[i].bytes).delayed) {
            return i;
        }
    }
    return std::nullopt;
}

// The live sequence's Welcome is of a later tick than every Welcome before it on its map.
void expectTheLiveWelcomeIsTheNewest(Peer const& peer, std::size_t mark) {
    std::vector<Arrival> const seq = liveSequence(peer, mark);
    ASSERT_GE(seq.size(), 3u);
    ASSERT_EQ(seq[2].type(), MessageType::k_welcome);
    TickPoint const live = decodeWelcomeWorld(seq[2].bytes).tick;
    std::size_t const live_at = turnedLiveAt(peer, mark).value();
    for (std::size_t i = 0; i < live_at; ++i) {
        Bytes const& bytes = peer.got[i].bytes;
        if (messageType(bytes) != MessageType::k_welcome ||
            decodeWelcomeMapGeneration(bytes) != decodeWelcomeMapGeneration(seq[2].bytes)) {
            continue;
        }
        EXPECT_LT(toNanos(decodeWelcomeWorld(bytes).tick), toNanos(live))
            << "the Welcome of host tick " << peer.got[i].tick;
    }
}

// `peer` got the live sequence in order, all of it at host tick `tick` and nothing live before it;
// then a snapshot without a base.
void expectTurnedLive(Rig& rig, Peer const& peer, std::size_t mark, std::uint64_t tick) {
    std::vector<Arrival> const seq = liveSequence(peer, mark);
    std::optional<std::size_t> const live_at = turnedLiveAt(peer, mark);
    ASSERT_TRUE(live_at.has_value()) << "it never turned live";
    for (std::size_t i = mark; i < *live_at; ++i) {
        ASSERT_FALSE(isWithheld(peer.got[i].type()))
            << "type " << static_cast<int>(peer.got[i].type()) << " before the live sequence";
    }
    ASSERT_NO_FATAL_FAILURE(expectTheLiveWelcomeIsTheNewest(peer, mark));
    constexpr std::array k_order = {MessageType::k_delay_state, MessageType::k_session_info,
                                    MessageType::k_welcome,     MessageType::k_match_state,
                                    MessageType::k_sim_rules,   MessageType::k_agent_loadouts};
    ASSERT_GE(seq.size(), k_order.size());
    for (std::size_t i = 0; i < k_order.size(); ++i) {
        ASSERT_EQ(seq[i].type(), k_order[i]) << "message " << i;
        EXPECT_EQ(seq[i].tick, tick) << "message " << i;
    }
    EXPECT_EQ(decodeDelayState(seq[0].bytes),
              (DelayStateData{.delayed = false,
                              .delay_s = static_cast<std::uint16_t>(rig.delay_s),
                              .starts_in_s = 0}));
    EXPECT_EQ(decodeWelcomeWorld(seq[2].bytes).flags.size(), rig.host.state().flags.size());
    EXPECT_EQ(decodeWelcomeAgentId(seq[2].bytes), peer.agent_id);
    std::set<std::uint64_t> loadouts;
    for (Arrival const& a : seq) {
        if (a.type() != MessageType::k_agent_loadouts || a.tick != tick) continue;
        for (AgentLoadoutEntryData const& row : decodeAgentLoadouts(a.bytes)) {
            loadouts.insert(row.agent_id);
        }
    }
    for (PlayerState const& agent : rig.host.state().agents) {
        EXPECT_TRUE(loadouts.contains(agent.spawn.agent_id))
            << "no loadout of agent " << agent.spawn.agent_id;
    }
    std::vector<Arrival> const markers = peer.ofType(MessageType::k_spawn_markers_batch, mark);
    ASSERT_FALSE(markers.empty());
    EXPECT_EQ(markers[0].tick, tick);
    EXPECT_FALSE(markers[0].reliable);

    rig.run(k_snapshot_period + 1);
    TestSnapshotReceiver receiver;
    std::optional<ReceivedSnapshot> snapshot;
    for (std::size_t i = mark; i < peer.got.size() && !snapshot; ++i) {
        if (peer.got[i].type() == MessageType::k_snapshot_part) {
            EXPECT_GT(peer.got[i].tick, tick) << "snapshots start with the next tick";
            EXPECT_FALSE(decodeSnapshotPartHeader(peer.got[i].bytes).base_tick_ns.has_value());
        }
        snapshot = receiver.receive(peer.got[i].bytes);
    }
    ASSERT_TRUE(snapshot.has_value()) << "no snapshot by the next cadence tick";
    EXPECT_EQ(snapshot->sections, k_joined_snapshot_sections);
    EXPECT_EQ(snapshot->world.agents.size(), rig.host.state().agents.size());
}

// `peer` turned delayed at host tick `tick` and gets nothing live from the next tick on.
void expectTurnedDelayed(Rig& rig, Peer const& peer, std::size_t mark, std::uint64_t tick) {
    std::vector<Arrival> const states = peer.ofType(MessageType::k_delay_state, mark);
    ASSERT_EQ(states.size(), 1u);
    EXPECT_EQ(states[0].tick, tick);
    EXPECT_TRUE(states[0].reliable);
    EXPECT_TRUE(decodeDelayState(states[0].bytes).delayed);
    std::vector<Arrival> const match = peer.ofType(MessageType::k_match_state, mark);
    ASSERT_FALSE(match.empty()) << "the tick that turns it delayed sends the redacted state";
    EXPECT_EQ(match.back().tick, tick);
    EXPECT_EQ(encodeMatchState(redactedMatchState(decodeMatchState(match.back().bytes))),
              match.back().bytes);
    std::size_t const after = peer.got.size();
    rig.run(300);
    expectNothingWithheld(peer, after);
}

TEST(GameHostDelaySwitchTest, AJoinersTeamPickTurnsItLiveOnTheNextTick) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.w.got.size();
    Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
    m.rig.step();
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.w, mark, m.rig.ticks));
    std::size_t const live = m.w.got.size();
    m.rig.run(600);
    EXPECT_EQ(m.w.count(MessageType::k_delay_batch, live), 0u) << "batches after the switch";
}

TEST(GameHostDelaySwitchTest, TheOrderHoldsAtEveryOffsetOfTheSnapshotAndTheBroadcastCadence) {
    // The switch falls on the ticks around each kind of broadcast tick and on it.
    for (std::uint64_t const broadcast :
         {k_stats_broadcast_offset_ticks, k_roster_broadcast_offset_ticks,
          k_roster_rebroadcast_ticks}) {
        for (int offset = 0; offset < 2 * k_snapshot_period; ++offset) {
            for (bool const with_id : {true, false}) {
                SCOPED_TRACE(std::to_string(broadcast) + " " + std::to_string(offset) +
                             (with_id ? " with an id" : " without an id"));
                Match m(ModeKind::k_ctf, 2);
                m.rig.runPastCadence();
                m.rig.run(static_cast<int>(broadcast) - k_snapshot_period - 1 + offset);
                Peer& peer = with_id ? m.s : m.w;
                std::size_t const mark = peer.got.size();
                Rig::sendTeam(peer, TeamRequestKind::k_join_team, 1);
                m.rig.step();
                ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, peer, mark, m.rig.ticks));
            }
        }
    }
}

TEST(GameHostDelaySwitchTest, APickWithAHeldSpawnRequestStillEndsOnTheNewestWelcome) {
    auto const interval =
        static_cast<int>(k_spawn_request_min_interval_ns / k_test_tick_ns);  // in ticks
    constexpr int k_held_after = 5;
    ASSERT_GT(interval, k_held_after) << "setup: the second request is held";
    // The pick comes before, on and after the tick that applies the held request.
    for (int pick_after = k_held_after; pick_after <= interval + 3; ++pick_after) {
        SCOPED_TRACE(pick_after);
        Match m(ModeKind::k_ctf, 2);
        m.rig.runPastCadence();
        std::size_t const mark = m.w.got.size();
        std::uint64_t picked = 0;
        for (int t = 0; t < interval + 10; ++t) {
            if (t == 0) Rig::sendSpawn(m.w, -3000);
            if (t == pick_after) Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
            if (t == k_held_after) Rig::sendSpawn(m.w, -4000);
            m.rig.step();
            if (t == pick_after) picked = m.rig.ticks;
        }
        std::optional<std::size_t> const live_at = turnedLiveAt(m.w, mark);
        ASSERT_TRUE(live_at.has_value());
        EXPECT_GE(m.w.got[*live_at].tick, picked);
        EXPECT_LE(m.w.got[*live_at].tick, picked + 1) << "at most the tick of a Welcome is waited";
        expectTheLiveWelcomeIsTheNewest(m.w, mark);
        for (std::size_t i = mark; i < *live_at; ++i) {
            EXPECT_FALSE(isWithheld(m.w.got[i].type()));
        }
    }
}

TEST(GameHostDelaySwitchTest, ASpawnRequestInATeamlessModeGivesAnIdABodyAndTheLiveMatch) {
    Match m(ModeKind::k_ffa, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.w.got.size();
    Rig::sendSpawn(m.w, -3000);
    m.rig.step();
    std::uint64_t const id = m.w.agent_id;
    ASSERT_NE(id, k_unspawned_agent_id);
    EXPECT_TRUE(hasAgent(m.rig.host.state(), id));
    if (!turnedLiveAt(m.w, mark)) m.rig.step();
    std::optional<std::size_t> const live_at = turnedLiveAt(m.w, mark);
    ASSERT_TRUE(live_at.has_value()) << "by the next tick";
    std::vector<Arrival> const seq = liveSequence(m.w, mark);
    ASSERT_GE(seq.size(), 3u);
    EXPECT_TRUE(hasAgent(decodeWelcomeWorld(seq[2].bytes), id));
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.w, mark, m.w.got[*live_at].tick));
}

// What a client keeps that drops everything live until it is told that it is live.
struct KeptByClient {
    std::uint64_t live_tick = 0;
    std::size_t dropped = 0;  // live datagrams that came too early
    std::optional<std::uint64_t> markers;
    std::optional<std::uint64_t> stats;
    std::optional<std::uint64_t> snapshot;
    std::set<std::uint64_t> agents;  // of the newest snapshot
};

std::optional<KeptByClient> keptByClient(Peer const& peer, std::size_t mark) {
    std::optional<std::size_t> const live_at = turnedLiveAt(peer, mark);
    if (!live_at) return std::nullopt;
    KeptByClient out;
    out.live_tick = peer.got[*live_at].tick;
    for (std::size_t i = mark; i < *live_at; ++i) out.dropped += isWithheld(peer.got[i].type());
    TestSnapshotReceiver receiver;
    for (std::size_t i = *live_at; i < peer.got.size(); ++i) {
        Arrival const& a = peer.got[i];
        if (a.type() == MessageType::k_spawn_markers_batch && !out.markers) out.markers = a.tick;
        if (a.type() == MessageType::k_stats_batch && !out.stats) out.stats = a.tick;
        std::optional<ReceivedSnapshot> const snapshot = receiver.receive(a.bytes);
        if (!snapshot) continue;
        if (snapshot->sections == k_joined_snapshot_sections && !out.snapshot) {
            out.snapshot = a.tick;
        }
        out.agents.clear();
        for (PlayerState const& p : snapshot->world.agents) out.agents.insert(p.spawn.agent_id);
    }
    return out;
}

std::set<std::uint64_t> agentsOf(GameHost const& host) {
    std::set<std::uint64_t> out;
    for (PlayerState const& p : host.state().agents) out.insert(p.spawn.agent_id);
    return out;
}

// All the switch sends is lost for a while, at every offset of the snapshot cadence.
TEST(GameHostDelaySwitchTest, ALostSwitchHealsWithinTheCadences) {
    std::size_t dropped = 0;
    for (int offset = 0; offset < 4 * k_snapshot_period; ++offset) {
        SCOPED_TRACE(offset);
        Match m(ModeKind::k_ctf, 2);
        m.rig.runPastCadence();
        m.rig.run(offset);
        std::size_t const mark = m.w.got.size();
        Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
        m.rig.blackout = true;
        m.rig.run(12);
        m.rig.blackout = false;
        m.rig.run(2 * static_cast<int>(k_roster_rebroadcast_ticks));
        std::optional<KeptByClient> const kept = keptByClient(m.w, mark);
        ASSERT_TRUE(kept.has_value()) << "the sequence never arrived";
        dropped += kept->dropped;
        ASSERT_TRUE(kept->markers && kept->stats && kept->snapshot);
        EXPECT_LE(*kept->markers, kept->live_tick + k_roster_rebroadcast_ticks);
        EXPECT_LE(*kept->stats, kept->live_tick + k_roster_rebroadcast_ticks);
        EXPECT_LE(*kept->snapshot, kept->live_tick + static_cast<std::uint64_t>(k_snapshot_period));
        EXPECT_EQ(kept->agents, agentsOf(m.rig.host));
    }
    EXPECT_GT(dropped, 0u) << "setup: nothing live ever overtook the sequence";
}

TEST(GameHostDelaySwitchTest, ALossyReorderingLinkStillEndsWithTheLiveMatch) {
    // A cadence send may itself be lost here, so the times are several cadences.
    constexpr std::uint64_t k_patience = 5 * k_roster_rebroadcast_ticks;
    std::size_t dropped = 0;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        SCOPED_TRACE(seed);
        Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2, egoWorld(),
                LinkConditions{
                    .latency_ticks = 2, .jitter_ticks = 8, .drop_probability = 0.15, .seed = seed});
        (void)rig.host.addBot(Match::bot(1, -6000.0));
        (void)rig.host.addBot(Match::bot(2, 6000.0));
        Peer w{rig.link.client()};
        rig.peers.push_back(&w);
        for (int t = 0; t < 1000 && w.count(MessageType::k_delay_state) == 0; ++t) {
            if (t % 40 == 0) w.link->send(encodeHello());
            rig.step();
        }
        ASSERT_EQ(w.count(MessageType::k_delay_state), 1u) << "setup: it joined delayed";
        rig.run(300);
        std::size_t const mark = w.got.size();
        Rig::sendTeam(w, TeamRequestKind::k_join_team, 1);
        rig.run(static_cast<std::int64_t>(k_patience) + 300);
        std::vector<Arrival> const seq = liveSequence(w, mark);
        ASSERT_GE(seq.size(), 6u);
        constexpr std::array k_order = {MessageType::k_delay_state, MessageType::k_session_info,
                                        MessageType::k_welcome,     MessageType::k_match_state,
                                        MessageType::k_sim_rules,   MessageType::k_agent_loadouts};
        for (std::size_t i = 0; i < k_order.size(); ++i) EXPECT_EQ(seq[i].type(), k_order[i]);
        expectTheLiveWelcomeIsTheNewest(w, mark);
        std::optional<KeptByClient> const kept = keptByClient(w, mark);
        ASSERT_TRUE(kept.has_value());
        dropped += kept->dropped;
        ASSERT_TRUE(kept->markers && kept->stats && kept->snapshot);
        EXPECT_LE(*kept->markers, kept->live_tick + k_patience);
        EXPECT_LE(*kept->stats, kept->live_tick + k_patience);
        EXPECT_LE(*kept->snapshot, kept->live_tick + k_patience);
        EXPECT_EQ(kept->agents, agentsOf(rig.host));
    }
    EXPECT_GT(dropped, 0u) << "setup: nothing live ever overtook the sequence";
}

// --- refusals ----------------------------------------------------------------------------------

TEST(GameHostDelayedRefusalTest, ASuitRefusalTellsTheCountOnlyToALiveJoiner) {
    Match m(ModeKind::k_tdm, 2);
    for (double const x_mm : {20'000.0, 24'000.0, 28'000.0}) {
        PlayerState heavy = makeAgent(x_mm, 0.0, 0, suit::SuitType::k_heavy);
        heavy.spawn.team_id = 2;
        (void)m.rig.host.addBot(heavy);
    }
    m.rig.runPastCadence();
    std::string const bare =
        spawnRefusalLine(SpawnRefusal{SpawnRefusalKind::k_suit_full, 2, suit::SuitType::k_heavy, 0},
                         /*show_cap=*/false);
    auto const refusals = [&](Peer const& peer) {
        std::vector<std::string> out;
        for (Arrival const& a : peer.ofType(MessageType::k_chat_line)) {
            std::string const text = decodeChatLine(a.bytes).text;
            if (text.starts_with(bare)) out.push_back(text);
        }
        return out;
    };
    // Delayed: the pick and the request reach the host in one poll().
    for (Peer* peer : {&m.w, &m.s}) {
        SCOPED_TRACE(peer == &m.w ? "without an agent id" : "with an agent id");
        Rig::sendTeam(*peer, TeamRequestKind::k_join_team, 2);
        for (Bytes& out : peer->stream.drainOutgoing(++peer->now_ticks)) {
            peer->link->send(std::move(out));
        }
        Rig::sendSpawn(*peer, 9000, /*reserve_only=*/false, suit::SuitType::k_heavy);
        m.rig.run(3);
        EXPECT_EQ(refusals(*peer), std::vector<std::string>{bare});
        EXPECT_EQ(peer->count(MessageType::k_respawn_refused), 1u);
    }
    // Live: the pick has turned it live before it asks.
    Rig::sendTeam(m.c, TeamRequestKind::k_join_team, 2);
    m.rig.run(3);
    ASSERT_FALSE(delayStatesOf(m.c).back().delayed) << "setup";
    Rig::sendSpawn(m.c, 9000, /*reserve_only=*/false, suit::SuitType::k_heavy);
    m.rig.run(3);
    std::vector<std::string> const live = refusals(m.c);
    ASSERT_EQ(live.size(), 1u);
    EXPECT_TRUE(live[0].starts_with(bare + " (")) << live[0];
}

TEST(GameHostDelaySwitchTest, AnAdminLoginTurnsASpectatorLive) {
    for (bool const with_id : {true, false}) {
        SCOPED_TRACE(with_id ? "with an agent id" : "without an agent id");
        Match m(ModeKind::k_ctf, 2);
        Peer& peer = with_id ? m.s : m.w;
        Rig::sendTeam(peer, TeamRequestKind::k_spectate);
        m.rig.runPastCadence();
        std::size_t const mark = peer.got.size();
        Rig::say(peer, ChatScope::k_all, "/admin " + k_password);
        m.rig.step();
        ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, peer, mark, m.rig.ticks));
    }
}

TEST(GameHostDelaySwitchTest, ForceSpectateAndForceTeamSwitchBothWays) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.p.got.size();
    ASSERT_TRUE(m.rig.host.forceSpectate(m.p.agent_id));
    m.rig.step();
    ASSERT_NO_FATAL_FAILURE(expectTurnedDelayed(m.rig, m.p, mark, m.rig.ticks));
    expectBatchesFollowTheHost(m.rig, batchesOf(m.p, mark));

    std::size_t const back = m.p.got.size();
    ASSERT_TRUE(m.rig.host.forceTeam(m.p.agent_id, 2));
    m.rig.step();
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.p, back, m.rig.ticks));
}

TEST(GameHostDelaySwitchTest, AModeChangeToDuelTurnsAWatcherWithoutAnIdLive) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.runPastCadence();
    std::size_t const mark = m.w.got.size();
    m.rig.host.setModeRules(rulesWithWarmup(ModeKind::k_duel, 600));
    m.rig.host.changeMap("flat2", standsMap(), egoWorld());
    m.rig.host.resetTeamsForNewMode();
    ASSERT_FALSE(m.rig.host.joinerDelayed(m.peerOfW()));
    m.rig.step();
    std::vector<Arrival> const seq = liveSequence(m.w, mark);
    ASSERT_FALSE(seq.empty());
    EXPECT_EQ(seq[0].tick, m.rig.ticks);
    m.rig.run(20);
    EXPECT_GT(m.w.count(MessageType::k_snapshot_part, mark), 0u);
}

TEST(GameHostDelaySwitchTest, APickAndASpawnRequestTogetherGiveALiveJoinerWithItsBody) {
    Match m(ModeKind::k_ctf, 2);
    Rig::say(m.p, ChatScope::k_team, "to team one only");
    m.rig.host.postLocalChat(ChatScope::k_all, "to all while it was delayed");
    m.rig.runPastCadence();
    std::size_t const mark = m.w.got.size();
    // The pick goes out ahead of the request, so one poll() takes both.
    Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
    for (Bytes& out : m.w.stream.drainOutgoing(++m.w.now_ticks)) m.w.link->send(std::move(out));
    Rig::sendSpawn(m.w, -3000);
    TickPoint const tick = m.rig.host.state().tick;
    m.rig.step();
    std::uint64_t const id = m.w.agent_id;
    ASSERT_NE(id, k_unspawned_agent_id);
    std::vector<Arrival> const welcomes = m.w.ofType(MessageType::k_welcome, mark);
    ASSERT_GE(welcomes.size(), 2u) << "the request's own, then the live sequence's";
    ASSERT_FALSE(welcomes[0].reliable);
    expectBareWelcome(m.rig, m.w, welcomes[0].bytes, id, tick);
    std::vector<Arrival> const seq = liveSequence(m.w, mark);
    ASSERT_GE(seq.size(), 6u);
    EXPECT_TRUE(hasAgent(decodeWelcomeWorld(seq[2].bytes), id));

    // The team lines of its new team follow the full loadout set, once; other chat stays unsent.
    auto const not_loadouts = std::find_if(seq.begin() + 5, seq.end(), [](Arrival const& a) {
        return a.type() != MessageType::k_agent_loadouts;
    });
    ASSERT_NE(not_loadouts, seq.end());
    EXPECT_EQ(countLine({*not_loadouts}, "to team one only"), 1u);
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.w, mark, m.rig.ticks));
    m.rig.run(300);
    EXPECT_EQ(countLine(m.w.got, "to team one only"), 1u);
    EXPECT_EQ(countLine(m.w.got, "to all while it was delayed"), 0u);
}

TEST(GameHostDelaySwitchTest, APickAndASpawnRequestTogetherDoNotWaitAfterAnEarlierSwitch) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(50);
    Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
    m.rig.step();
    std::uint64_t const first_live = m.rig.ticks;
    ASSERT_FALSE(delayStatesOf(m.w).back().delayed);
    Rig::sendTeam(m.w, TeamRequestKind::k_spectate);
    m.rig.run(2);
    ASSERT_TRUE(delayStatesOf(m.w).back().delayed);

    std::size_t const mark = m.w.got.size();
    Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
    for (Bytes& out : m.w.stream.drainOutgoing(++m.w.now_ticks)) m.w.link->send(std::move(out));
    Rig::sendSpawn(m.w, -3000);
    m.rig.step();
    ASSERT_LT(m.rig.ticks - first_live, k_delay_live_switch_min_ticks) << "setup";
    ASSERT_TRUE(hasAgent(m.rig.host.state(), m.w.agent_id)) << "setup: it has a body";
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.w, mark, m.rig.ticks));
}

TEST(GameHostDelaySwitchTest, ABodyEndsTheWaitForASecondSwitch) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(300);
    std::size_t mark = m.s.got.size();
    ASSERT_TRUE(m.rig.host.forceTeam(m.s.agent_id, 1));
    m.rig.step();
    std::uint64_t const first_live = m.rig.ticks;
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(m.rig, m.s, mark, first_live));
    ASSERT_TRUE(m.rig.host.forceSpectate(m.s.agent_id));
    m.rig.step();
    ASSERT_TRUE(delayStatesOf(m.s).back().delayed) << "a switch to delayed never waits";

    mark = m.s.got.size();
    ASSERT_TRUE(m.rig.host.forceTeam(m.s.agent_id, 1));
    m.rig.run(3);
    ASSERT_LT(m.rig.ticks - first_live, k_delay_live_switch_min_ticks) << "setup";
    EXPECT_TRUE(delayStatesOf(m.s, mark).empty()) << "a second switch without a body waits";
    expectNothingWithheld(m.s, mark);

    Rig::sendSpawn(m.s, -3000);
    m.rig.run(2);
    ASSERT_LT(m.rig.ticks - first_live, k_delay_live_switch_min_ticks) << "setup";
    ASSERT_TRUE(hasAgent(m.rig.host.state(), m.s.agent_id)) << "setup: it has a body";
    ASSERT_EQ(delayStatesOf(m.s, mark).size(), 1u);
    EXPECT_FALSE(delayStatesOf(m.s, mark)[0].delayed);
}

TEST(GameHostDelaySwitchTest, AlternatingPicksGetTheLiveSequenceAtMostOncePerInterval) {
    Match m(ModeKind::k_ctf, 2);
    m.rig.run(50);
    std::size_t const mark = m.w.got.size();
    std::uint64_t const start = m.rig.ticks;
    for (int t = 0; t <= 3 * k_ticks_per_s; ++t) {  // ends on a pick
        bool const delayed_before = delayStatesOf(m.w).back().delayed;
        std::size_t const at = m.w.got.size();
        if (t % 2 == 0) {
            Rig::sendTeam(m.w, TeamRequestKind::k_join_team, 1);
        } else {
            Rig::sendTeam(m.w, TeamRequestKind::k_spectate);
        }
        m.rig.step();
        if (delayed_before && delayStatesOf(m.w, at).empty()) expectNothingWithheld(m.w, at);
    }
    std::uint64_t const last_pick = m.rig.ticks;
    m.rig.run(static_cast<std::int64_t>(k_delay_live_switch_min_ticks) + 1);
    std::vector<std::uint64_t> live_at;
    for (Arrival const& a : m.w.ofType(MessageType::k_delay_state, mark)) {
        if (!decodeDelayState(a.bytes).delayed) live_at.push_back(a.tick);
    }
    ASSERT_GE(live_at.size(), 2u);
    EXPECT_EQ(live_at[0], start + 1) << "the first switch never waits";
    for (std::size_t i = 1; i < live_at.size(); ++i) {
        EXPECT_GE(live_at[i] - live_at[i - 1], k_delay_live_switch_min_ticks);
    }
    EXPECT_FALSE(delayStatesOf(m.w).back().delayed) << "ending on the pick it is live";
    EXPECT_LE(live_at.back(), last_pick + k_delay_live_switch_min_ticks);
}

// --- a team without a body ----------------------------------------------------------------------

// From `mark` on `peer` was told once that it is delayed, and right behind it, once, that it is on
// `team`; returns the host tick of the first.
std::uint64_t expectToldDelayedOnTeam(Peer const& peer, std::size_t mark, std::uint8_t team) {
    std::vector<Arrival> reliable;
    for (std::size_t i = mark; i < peer.got.size(); ++i) {
        MessageType const type = peer.got[i].type();
        if (peer.got[i].reliable && type != MessageType::k_delay_batch) {
            reliable.push_back(peer.got[i]);
        }
    }
    auto const state = std::find_if(reliable.begin(), reliable.end(), [](Arrival const& a) {
        return a.type() == MessageType::k_delay_state;
    });
    EXPECT_EQ(peer.count(MessageType::k_delay_state, mark), 1u);
    EXPECT_EQ(peer.count(MessageType::k_team_assigned, mark), 1u);
    if (state == reliable.end() || state + 1 == reliable.end()) {
        ADD_FAILURE() << "no k_delay_state, or nothing behind it";
        return 0;
    }
    EXPECT_TRUE(decodeDelayState(state->bytes).delayed);
    Arrival const& next = *(state + 1);
    if (next.type() != MessageType::k_team_assigned) {
        ADD_FAILURE() << "type " << static_cast<int>(next.type()) << " follows the k_delay_state";
        return state->tick;
    }
    TeamAssignedData const assigned = decodeTeamAssigned(next.bytes);
    EXPECT_EQ(assigned.team_id, team);
    EXPECT_FALSE(assigned.forced);
    return state->tick;
}

TEST(GameHostBodilessSwitchTest, TheJoinerIsToldItIsDelayedAndItsTeamAndABodyTurnsItLive) {
    constexpr std::uint8_t k_team = 2;
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id ? "with an agent id" : "without an agent id");
        Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
        Peer w{rig.link.client()};
        if (with_id) {
            rig.joinSpectator(w, "idler", 1, 3000);
        } else {
            rig.hello(w);
        }
        rig.run(200);
        Rig::sendTeam(w, TeamRequestKind::k_join_team, k_team);
        rig.run(k_team_bodiless_live_ticks - 1);
        ASSERT_FALSE(delayStatesOf(w).back().delayed) << "live until its time is used up";

        std::size_t mark = w.got.size();
        for (int t = 0; t < 3 && delayStatesOf(w, mark).empty(); ++t) rig.step();
        std::uint64_t const turned = expectToldDelayedOnTeam(w, mark, k_team);
        ASSERT_NO_FATAL_FAILURE(expectTurnedDelayed(rig, w, mark, turned));
        expectBatchesFollowTheHost(rig, batchesOf(w, mark));

        // Every later k_delay_state{true} names the team again.
        rig.helloAgain(w, 77);
        mark = w.got.size();
        rig.run(3);
        (void)expectToldDelayedOnTeam(w, mark, k_team);

        mark = w.got.size();
        Rig::sendSpawn(w, -3000);
        rig.step();
        ASSERT_TRUE(hasAgent(rig.host.state(), w.agent_id)) << "setup: it has a body";
        for (int t = 0; t < 3 && !turnedLiveAt(w, mark); ++t) rig.step();
        ASSERT_TRUE(turnedLiveAt(w, mark).has_value()) << "within three ticks of its body";
        ASSERT_NO_FATAL_FAILURE(expectTurnedLive(rig, w, mark, w.got[*turnedLiveAt(w, mark)].tick));
        rig.run(300);
        EXPECT_EQ(delayStatesOf(w, mark).size(), 1u) << "it stays live with its body";
    }
}

TEST(GameHostBodilessSwitchTest, ASpectatorIsNotToldATeam) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
    Peer s{rig.link.client()};
    Peer w{rig.link.addClient()};
    rig.join(s, "player", 1, 3000);
    std::size_t const mark = s.got.size();
    Rig::sendTeam(s, TeamRequestKind::k_spectate);
    rig.hello(w);
    rig.run(200);
    ASSERT_EQ(delayStatesOf(s, mark).size(), 1u) << "setup: it went to watch";
    ASSERT_TRUE(delayStatesOf(s, mark)[0].delayed);
    ASSERT_TRUE(delayStatesOf(w).back().delayed) << "setup: it only said Hello";
    rig.helloAgain(s, 5);
    rig.helloAgain(w, 6);
    rig.run(200);
    EXPECT_EQ(delayStatesOf(s, mark).size(), 2u);
    EXPECT_EQ(s.count(MessageType::k_team_assigned, mark), 0u);
    EXPECT_EQ(w.count(MessageType::k_team_assigned), 0u);
}

// --- answers to team requests -------------------------------------------------------------------

std::vector<TeamAssignedData> teamsTold(Peer const& peer, std::size_t from) {
    std::vector<TeamAssignedData> out;
    for (Arrival const& a : peer.ofType(MessageType::k_team_assigned, from)) {
        out.push_back(decodeTeamAssigned(a.bytes));
    }
    return out;
}

// Sends one team request, gives it more time than one more costs, and returns the teams `peer` was
// told since.
std::vector<TeamAssignedData> answersTo(Rig& rig, Peer& peer, TeamRequestKind kind,
                                        std::uint8_t team = 0) {
    std::size_t const mark = peer.got.size();
    Rig::sendTeam(peer, kind, team);
    rig.run((k_team_request_refill_ns / k_test_tick_ns) + 20);
    return teamsTold(peer, mark);
}

void expectOneAnswer(std::vector<TeamAssignedData> const& answers, std::uint8_t team) {
    ASSERT_EQ(answers.size(), 1u);
    EXPECT_EQ(answers[0].team_id, team);
    EXPECT_FALSE(answers[0].forced);
}

// `peer` joins, had a body before when `with_id`, and has used up its time without one on team 1.
void joinUsedUpOnTeamOne(Rig& rig, Peer& peer, bool with_id) {
    if (with_id) {
        rig.joinSpectator(peer, "idler", 1, 3000);
    } else {
        rig.hello(peer);
    }
    rig.run(200);
    Rig::sendTeam(peer, TeamRequestKind::k_join_team, 1);
    rig.run(k_team_bodiless_live_ticks + 10);
    ASSERT_TRUE(delayStatesOf(peer).back().delayed) << "setup: it is delayed on its team";
}

TEST(GameHostTeamAnswerTest, EveryRequestOfADelayedJoinerIsAnsweredOnceWithItsTeam) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id ? "with an agent id" : "without an agent id");
        Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
        Peer w{rig.link.client()};
        ASSERT_NO_FATAL_FAILURE(joinUsedUpOnTeamOne(rig, w, with_id));
        std::size_t const states = delayStatesOf(w).size();

        expectOneAnswer(answersTo(rig, w, TeamRequestKind::k_join_team, 2), 2);
        expectOneAnswer(answersTo(rig, w, TeamRequestKind::k_join_team, 2), 2);
        expectOneAnswer(answersTo(rig, w, TeamRequestKind::k_spectate), k_spectator_team);
        expectOneAnswer(answersTo(rig, w, TeamRequestKind::k_join_team, 1), 1);
        std::vector<TeamAssignedData> const automatic =
            answersTo(rig, w, TeamRequestKind::k_auto_team);
        ASSERT_EQ(automatic.size(), 1u);
        EXPECT_FALSE(automatic[0].forced);
        EXPECT_TRUE(automatic[0].team_id == 1 || automatic[0].team_id == 2);
        EXPECT_EQ(delayStatesOf(w).size(), states) << "setup: it was delayed all along";
    }
}

TEST(GameHostTeamAnswerTest, AnIgnoredPickOfADelayedJoinerIsNotAnswered) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
    Peer w{rig.link.client()};
    ASSERT_NO_FATAL_FAILURE(joinUsedUpOnTeamOne(rig, w, /*with_id=*/false));
    EXPECT_TRUE(answersTo(rig, w, TeamRequestKind::k_join_team, 4).empty());
}

TEST(GameHostTeamAnswerTest, APickThatTurnsAWatcherLiveIsAnsweredOnce) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id ? "with an agent id" : "without an agent id");
        Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
        Peer w{rig.link.client()};
        if (with_id) {
            rig.joinSpectator(w, "watcher", 1, 3000);
        } else {
            rig.hello(w);
        }
        rig.run(200);
        ASSERT_TRUE(delayStatesOf(w).back().delayed) << "setup";
        expectOneAnswer(answersTo(rig, w, TeamRequestKind::k_join_team, 2), 2);
        EXPECT_FALSE(delayStatesOf(w).back().delayed);
    }
}

TEST(GameHostTeamAnswerTest, ALiveJoinerIsToldOnlyItsAutomaticTeam) {
    for (bool const with_id : {false, true}) {
        SCOPED_TRACE(with_id ? "with an agent id" : "without an agent id");
        Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
        Peer p{rig.link.client()};
        if (with_id) {
            rig.join(p, "player", 1, 3000);
        } else {
            rig.hello(p);
            Rig::sendTeam(p, TeamRequestKind::k_join_team, 1);
        }
        rig.run(200);
        ASSERT_FALSE(delayStatesOf(p).back().delayed) << "setup";
        EXPECT_TRUE(answersTo(rig, p, TeamRequestKind::k_join_team, 2).empty());
        EXPECT_TRUE(answersTo(rig, p, TeamRequestKind::k_join_team, 2).empty());
        EXPECT_EQ(answersTo(rig, p, TeamRequestKind::k_auto_team).size(), 1u);
        EXPECT_FALSE(delayStatesOf(p).back().delayed) << "setup";
        EXPECT_TRUE(answersTo(rig, p, TeamRequestKind::k_spectate).empty());
    }
}

// The answer to a pick finds the outbox full; by the time it has room the joiner spectates.
TEST(GameHostTeamAnswerTest, AnOwedAnswerOfAnIdlessJoinerThatWentToSpectateNamesTheSpectators) {
    Rig rig(rulesWithWarmup(ModeKind::k_ctf, 600), 2);
    Peer w{rig.link.client()};
    ASSERT_NO_FATAL_FAILURE(joinUsedUpOnTeamOne(rig, w, /*with_id=*/false));
    std::size_t const mark = w.got.size();
    w.acking = false;
    // The replies to its own login lines are what a host sends a joiner without an id privately.
    for (int t = 0; t < 300 && rig.host.reliableSendsRefused() == 0; ++t) {
        for (int i = 0; i < 10; ++i) Rig::say(w, ChatScope::k_all, "/admin nope");
        rig.step();
    }
    std::uint64_t const refused = rig.host.reliableSendsRefused();
    ASSERT_GT(refused, 0u) << "setup: its outbox never filled";
    rig.run(20);  // every login line has been answered
    std::uint64_t const before = rig.host.reliableSendsRefused();
    Rig::sendTeam(w, TeamRequestKind::k_join_team, 2);
    rig.run(5);
    ASSERT_GT(rig.host.reliableSendsRefused(), before) << "setup: the answer was not refused";
    Rig::sendTeam(w, TeamRequestKind::k_spectate);
    rig.run(5);
    ASSERT_TRUE(teamsTold(w, mark).empty()) << "setup";
    w.acking = true;
    rig.run(300);
    ASSERT_EQ(rig.host.joinerCount(), 1u) << "setup: it was released";
    expectOneAnswer(teamsTold(w, mark), k_spectator_team);
    EXPECT_EQ(rig.host.reliableRestates(), 1u);
}

// --- delay 0 and the record feed ---------------------------------------------------------------

TEST(GameHostDelayZeroTest, NoJoinerIsToldOfADelayAndASpectatorSeesTheMatchLive) {
    Match m(ModeKind::k_ctf, 0);
    std::size_t const from = m.w.got.size();
    for (int t = 0; t < 450; ++t) {
        m.act(t);
        m.rig.step();
    }
    m.rig.helloAgain(m.w, 5);
    m.rig.run(5);
    for (Peer const* peer : {&m.p, &m.w, &m.s, &m.c}) {
        EXPECT_EQ(peer->count(MessageType::k_delay_state), 0u);
        EXPECT_EQ(peer->count(MessageType::k_delay_batch), 0u);
    }
    for (MessageType const type :
         {MessageType::k_snapshot_part, MessageType::k_game_events, MessageType::k_match_summary,
          MessageType::k_agent_loadouts, MessageType::k_stats_batch, MessageType::k_sim_rules}) {
        EXPECT_GT(m.w.count(type, from), 0u) << static_cast<int>(type);
    }
}

TEST(GameHostDelayZeroTest, TheRecordFeedIsTheSameWithAndWithoutADelay) {
    Match none(ModeKind::k_ctf, 0);
    Match delayed(ModeKind::k_ctf, 2);
    ASSERT_EQ(none.rig.ticks, delayed.rig.ticks);
    std::set<MessageType> types;
    std::size_t spectator_lines = 0;
    for (Match* m : {&none, &delayed}) {
        EXPECT_TRUE(m->rig.host.takeRecordFeed().empty()) << "the feed is off";
        m->rig.host.setRecordFeed(true);
    }
    for (int t = 0; t < 500; ++t) {
        for (Match* m : {&none, &delayed}) {
            m->act(t);
            if (t == 260) Rig::say(m->s, ChatScope::k_all, "a spectator's line");
            if (t == 430) m->rig.host.changeMap("flat2", standsMap(), egoWorld());
            m->rig.step();
        }
        std::vector<Bytes> const a = none.rig.host.takeRecordFeed();
        std::vector<Bytes> const b = delayed.rig.host.takeRecordFeed();
        ASSERT_TRUE(a == b) << "tick " << t << ": " << a.size() << " and " << b.size();
        for (Bytes const& dg : b) {
            types.insert(messageType(dg));
            spectator_lines += countLine({Arrival{0, dg}}, "a spectator's line");
        }
    }
    EXPECT_EQ(spectator_lines, 1u) << "a spectator's line is in the feed, only the ring lacks it";
    for (MessageType const type :
         {MessageType::k_chat_line, MessageType::k_voice_line, MessageType::k_match_event,
          MessageType::k_match_summary, MessageType::k_game_events, MessageType::k_roster,
          MessageType::k_agent_loadouts}) {
        EXPECT_TRUE(types.contains(type)) << "setup: never fed type " << static_cast<int>(type);
    }
}

// --- smoke -------------------------------------------------------------------------------------

// Delay 2 s, 20 s of a match with a kill and a map change: the spectator's batches rebuild the
// host's worlds, then it picks a team and gets the live match in full.
TEST(GameHostDelayStreamSmokeTest, SmokeASpectatorWatchesThePastThenPicksATeamAndIsLive) {
    Rig rig(rulesWithWarmup(ModeKind::k_tdm, 0), 2);
    Peer p{rig.link.client()};
    Peer w{rig.link.addClient()};
    rig.join(p, "player", 2, 3000);
    rig.hello(w);
    rig.goLive();
    std::size_t deaths = 0;
    for (int t = 0; t < 20 * k_ticks_per_s; ++t) {
        rig.host.setLocalInput(egoInput(t));
        if (t == 300) p.stream.send(encodeSuicideRequest());
        if (t == 1003) rig.host.changeMap("flat2", standsMap(), egoWorld());
        rig.step();
        deaths += rig.host.events().deaths.size();
    }
    ASSERT_GT(deaths, 0u) << "setup: nobody died";
    std::vector<SentBatch> const batches = batchesOf(w);
    ASSERT_NO_FATAL_FAILURE(expectBatchesFollowTheHost(rig, batches));
    EXPECT_EQ(batches.front().batch.map_generation, 0u);
    EXPECT_EQ(batches.back().batch.map_generation, 1u);
    std::vector<Arrival> const recorded = recordedIn(batches);
    EXPECT_TRUE(std::any_of(recorded.begin(), recorded.end(), [](Arrival const& a) {
        return a.type() == MessageType::k_match_event &&
               decodeMatchEvent(a.bytes).kind == MatchEventKind::k_kill;
    }));
    std::uint64_t const end = batches.back().batch.first_tick + batches.back().batch.tick_count;
    EXPECT_LT(static_cast<std::int64_t>(rig.ticks - end),
              rig.delayTicks() + k_delay_batch_max_ticks)
        << "it lags further behind than the delay";
    expectNothingWithheld(w);

    std::size_t const mark = w.got.size();
    Rig::sendTeam(w, TeamRequestKind::k_join_team, 1);
    rig.step();
    ASSERT_NO_FATAL_FAILURE(expectTurnedLive(rig, w, mark, rig.ticks));
}

}  // namespace
}  // namespace unbound
