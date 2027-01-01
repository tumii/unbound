/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runClientThread watching a delayed match: real client threads against a GameHost with a spectator
// delay over loopback UDP, the host paced at one tick per 10 ms (client_session.hpp, "Delayed";
// game_host.hpp, "Delayed joiners" and "Delay switch").

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/spectator_message.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/session/delayed_spool.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

constexpr std::int64_t k_ticks_per_s = 1'000'000'000 / k_physics_tick_ns;
constexpr int k_delay_s = 2;
// How far behind the delay a picture that has caught up may still play: an error of the playout
// head up to the resync bound is steered away slowly, not jumped over.
constexpr std::int64_t k_most_lag_ticks =
    ((k_delay_playout_ns + k_delay_resync_ns).numerical_value_in(ns) / k_physics_tick_ns) +
    (2 * k_delay_batch_max_ticks);
constexpr milliseconds k_patience{6000};
constexpr double k_stand_x_mm = 9000.0;
std::string const k_first_map = "maps/ubdev_testbed.map.ubd";
std::string const k_password = "pw";

// The host's end of the link: cuts it, loses and reorders datagrams, spoils batches, and counts
// what the clients send.
class ImpairedChannel final : public Channel {
   public:
    explicit ImpairedChannel(Channel& inner) : m_inner(inner) {}

    bool cut = false;             // nothing passes, either way
    double drop_probability = 0;  // each way
    int jitter_ticks = 0;         // extra delay per datagram towards the clients, uniform
    // Batches that start in [first, second) arrive as a message that does not decode.
    std::pair<std::uint64_t, std::uint64_t> spoiled{0, 0};
    std::size_t spoiled_count = 0;
    // From the k_delay_state that ends a delay on, everything the host sends waits behind it.
    bool hold_after_live = false;
    std::optional<std::uint64_t> live_seq;  // that message's reliable seq, once it passed
    // With hold_after_live: that k_delay_state waits too, and only k_game_events pass from it on.
    bool events_overtake = false;
    std::set<std::uint64_t> overtaking_fires;  // the rounds whose k_fire did
    bool hold_all = false;                     // what the host sends waits for release()
    int hellos = 0;                            // every Hello a client sent, passed on or not
    int welcomes = 0;                  // every plain Welcome the host sent, passed on or not
    bool loses_session_infos = false;  // the plain ones
    PeerId last_peer = PeerId::k_none;

    void sendTo(PeerId peer, Bytes payload) override {
        welcomes += !payload.empty() && messageType(payload) == MessageType::k_welcome ? 1 : 0;
        if (lost() || losesAsAnInfo(payload)) return;
        spoil(payload);
        if (heldBack(payload)) return;
        if (hold_all) {
            m_waiting.emplace_back(peer, std::move(payload));
            return;
        }
        if (jitter_ticks == 0) return m_inner.sendTo(peer, std::move(payload));
        std::uniform_int_distribution<int> extra(0, jitter_ticks);
        m_held.push_back({m_tick + extra(m_rng), peer, std::move(payload)});
    }
    void broadcast(Bytes payload) override {
        if (!lost() && !losesAsAnInfo(payload)) m_inner.broadcast(std::move(payload));
    }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> out;
        for (Datagram& d : m_inner.receive()) {
            if (d.bytes.empty()) continue;
            hellos += messageType(d.bytes) == MessageType::k_hello ? 1 : 0;
            last_peer = d.from;
            if (!lost()) out.push_back(std::move(d));
        }
        return out;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    // One host tick: passes on the held datagrams that are due.
    void tick() {
        ++m_tick;
        std::vector<Held> later;
        for (Held& h : m_held) {
            if (h.due > m_tick) {
                later.push_back(std::move(h));
            } else {
                m_inner.sendTo(h.peer, std::move(h.payload));
            }
        }
        m_held = std::move(later);
    }
    // Ends hold_all: passes on what waited, in order.
    void release() {
        hold_all = false;
        for (auto& [peer, payload] : m_waiting) m_inner.sendTo(peer, std::move(payload));
        m_waiting.clear();
    }
    // A plain datagram to the peer last heard from.
    void sendRaw(Bytes payload) { m_inner.sendTo(last_peer, std::move(payload)); }

   private:
    struct Held {
        std::int64_t due;
        PeerId peer;
        Bytes payload;
    };
    bool losesAsAnInfo(Bytes const& payload) const {
        return loses_session_infos && !payload.empty() &&
               messageType(payload) == MessageType::k_session_info;
    }
    bool lost() {
        return cut || std::uniform_real_distribution<double>(0.0, 1.0)(m_rng) < drop_probability;
    }
    // Cuts out of a bundle what waits behind the end of the delay; true for a plain datagram that
    // waits whole.
    bool heldBack(Bytes& payload) {
        if (!hold_after_live || payload.empty()) return false;
        if (messageType(payload) != MessageType::k_reliable) return live_seq.has_value();
        ReliableBundle bundle = decodeReliableBundle(payload);
        for (ReliableEntry const& entry : bundle.entries) {
            if (live_seq || entry.more || entry.bytes.empty() ||
                entry.bytes.front() != static_cast<std::byte>(MessageType::k_delay_state)) {
                continue;
            }
            if (!decodeDelayState(entry.bytes).delayed) live_seq = entry.seq;
        }
        if (!live_seq) return false;
        std::erase_if(bundle.entries, [&](ReliableEntry const& e) {
            if (!events_overtake) return e.seq > *live_seq;
            if (e.seq < *live_seq) return false;
            if (e.bytes.empty() ||
                e.bytes.front() != static_cast<std::byte>(MessageType::k_game_events)) {
                return true;
            }
            for (NetGameEvent const& event : decodeGameEvents(e.bytes)) {
                if (event.kind == NetEventKind::k_fire) {
                    overtaking_fires.insert(event.projectile_id);
                }
            }
            return false;
        });
        payload = encodeReliableBundle(bundle);
        return false;
    }
    void spoil(Bytes& payload) {
        if (spoiled.first == spoiled.second || payload.empty() ||
            messageType(payload) != MessageType::k_reliable) {
            return;
        }
        ReliableBundle bundle = decodeReliableBundle(payload);
        bool inside_a_payload = false;
        bool changed = false;
        for (ReliableEntry& entry : bundle.entries) {
            bool const whole = !inside_a_payload && !entry.more;
            inside_a_payload = entry.more;
            if (!whole || entry.bytes.size() < 2 ||
                messageType(entry.bytes) != MessageType::k_delay_batch) {
                continue;
            }
            std::uint64_t const tick = decodeDelayBatch(entry.bytes).first_tick;
            if (tick < spoiled.first || tick >= spoiled.second) continue;
            entry.bytes.resize(1);
            changed = true;
            ++spoiled_count;
        }
        if (changed) payload = encodeReliableBundle(bundle);
    }

    Channel& m_inner;
    std::mt19937 m_rng{7};
    std::int64_t m_tick = 0;
    std::vector<Held> m_held;
    std::vector<std::pair<PeerId, Bytes>> m_waiting;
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

ModeRules longWarmup(ModeKind kind) {
    ModeRules rules = rulesFor(kind);
    rules.warmup_s = 600;
    return rules;
}

// One client thread and the buffers around it.
struct Client {
    LatchedInputBuffer input;
    SnapshotBuffer<SessionView> views;
    SnapshotBuffer<RespawnRequest> respawn;
    SnapshotBuffer<IdentityRequest> identity;
    SnapshotBuffer<TeamRequest> team;
    SnapshotBuffer<SuicideRequest> suicide;
    SnapshotBuffer<ChatRequest> chat;
    SnapshotBuffer<PlaybackCommand> playback;
    SnapshotBuffer<KillCamRequest> killcam;
    SoundQueue sounds;
    SoundSceneQueue scenes;
    std::uint64_t requests = 0;

    // What observe() has seen of the published views.
    std::shared_ptr<SessionView const> last;
    std::set<std::uint64_t> world_epochs;
    std::set<std::uint64_t> round_epochs;
    std::vector<SoundEvent> heard;
    bool failed = false;

    std::jthread thread;  // last: joined before the buffers it reads die

    void join(int team_id) {
        team.publish(TeamRequest{++requests, static_cast<std::uint8_t>(team_id)});
    }
    void spectate() { team.publish(TeamRequest{++requests, 0, /*spectate=*/true}); }
    void say(std::string text) {
        chat.publish(ChatRequest{++requests, ChatScope::k_all, std::move(text)});
    }
    void command(PlaybackCommandKind kind, std::int64_t value_ns = 0) {
        playback.publish(PlaybackCommand{++requests, kind, value_ns});
    }
    void requestKillCam(KillCamRequestKind kind, std::uint64_t agent = 0,
                        TickPoint tick = tickFromNanos(0)) {
        killcam.publish(KillCamRequest{++requests, kind, agent, tick});
    }
    [[nodiscard]] SessionView view() const { return views.read(); }
};

bool showsAWorld(SessionView const& v) {
    return !v.others->empty() || !v.projectiles->empty() || !v.deployables->empty() ||
           !v.flags->empty();
}
bool hasDelayedPicture(SessionView const& v) {
    return v.delay.delayed && !v.delay.starts_at_ns && !v.others->empty();
}
bool watchesDelayed(SessionView const& v) {
    return hasDelayedPicture(v) && v.replay_playback.active;
}
bool showsAgent(SessionView const& v, std::uint64_t id) {
    return std::any_of(v.others->begin(), v.others->end(),
                       [&](PlayerState const& a) { return a.spawn.agent_id == id; });
}
bool showsLine(SessionView const& v, std::string_view text) {
    return std::any_of(v.chat->begin(), v.chat->end(),
                       [&](ChatLineTag const& l) { return l.text == text; });
}
bool showsMarkerOf(SessionView const& v, std::uint64_t id) {
    return std::any_of(v.spawn_markers->begin(), v.spawn_markers->end(),
                       [&](SpawnMarkerTag const& m) { return m.agent_id == id; });
}

class DelayedClientTest : public ::testing::Test {
   protected:
    // What the host's world was after one tick.
    struct Past {
        std::string map_name;
        std::int64_t world_ns = 0;
        std::vector<std::pair<std::uint64_t, std::int64_t>> x_mm;  // per agent id
    };

    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        m_link.emplace(*m_udp);
    }
    void TearDown() override {
        for (auto& c : m_clients) c->thread = {};
    }

    // A dedicated host in a long ctf warmup with a bot per team, both walking to and fro.
    void startHost(int delay_s, ModeKind kind = ModeKind::k_ctf) {
        m_past.clear();
        m_map_name = k_first_map;
        m_delay_s = delay_s;
        m_host.emplace(
            m_map, WorldState{}, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", k_first_map, 8, /*local_player_is_playing=*/false);
        m_host->setModeRules(longWarmup(kind));
        m_host->setAdminPassword(k_password);
        if (delay_s > 0) m_host->setSpectatorDelay(delay_s);
        m_bots = {m_host->addBot(bot(m_map, 1, -40'000.0)),
                  m_host->addBot(bot(m_map, 2, 40'000.0))};
    }
    static PlayerState bot(GameMap const& map, std::uint8_t team, double x_mm) {
        PlayerState b =
            makeSpawnState(map, x_mm, 0.0, defaultLoadout(suit::SuitType::k_light), 0 * ns);
        b.spawn.team_id = team;
        b.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            weapon::WeaponType::k_chaingun_s;
        return b;
    }

    Client& startClient(std::string const& name = "watcher") {
        Client& c = *m_clients.emplace_back(std::make_unique<Client>());
        PlayerIdentity identity;
        identity.name = name;
        replay::Settings settings;
        settings.live_buffer = true;
        settings.record_on_start = m_record_into.has_value();
        settings.directory = m_record_into.value_or("");
        c.thread = std::jthread(runClientThread, &c.input, &c.views, &c.respawn, &c.identity,
                                &c.team, &c.suicide, &c.chat, &c.sounds, &c.scenes, &m_map,
                                k_first_map, std::string("127.0.0.1"), m_udp->localPort(), identity,
                                /*replay_buffer=*/nullptr, settings, &c.playback,
                                /*spawn_release_buffer=*/nullptr, &c.killcam,
                                /*kill_cam=*/false, nullptr, nullptr, nullptr);
        return c;
    }
    // A client on `team` with a body.
    Client& startPlayer(std::string const& name, int team, double x_mm) {
        Client& c = startClient(name);
        c.join(team);
        EXPECT_TRUE(until([&] { return c.view().connect.connected; })) << name;
        run(20);  // the pick has reached the host
        spawn(c, x_mm);
        EXPECT_TRUE(until([&] { return c.view().local.has_body; })) << name << " never spawned";
        return c;
    }
    void spawn(Client& c, double x_mm) {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_medium);
        c.respawn.publish(RespawnRequest{++c.requests,
                                         makeSpawnState(m_map, x_mm, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    }

    // Takes a player with a body off the field and back onto team 1 without one, until its time is
    // used up and it is shown the delayed match as a member of team 1.
    void idleUntilDelayedOnTeamOne(Client& c) {
        c.spectate();
        ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
        c.join(1);
        ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
        ASSERT_TRUE(until([&] { return c.view().local.server_team == 1; }));
        ASSERT_FALSE(c.view().local.has_body);
        runFast(k_team_bodiless_live_ticks);
        ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); })) << "it stayed live";
        ASSERT_TRUE(until([&] { return c.view().local.server_team == 1; }));
        ASSERT_TRUE(c.view().local.agent_id.has_value());
    }

    // --- time ------------------------------------------------------------------------------------

    std::int64_t now() const { return static_cast<std::int64_t>(m_past.size()); }
    std::int64_t delayTicks() const { return m_delay_s * k_ticks_per_s; }

    // One host tick, not paced.
    void tickHost() {
        bool const right = now() / 100 % 2 == 0;
        for (std::size_t i = 0; i < m_bots.size(); ++i) {
            PlayerInputState in;
            if (i == 0 && m_fire_from && now() >= *m_fire_from)
                in = egoInput(static_cast<int>(now()));
            in.controls.move_right = right;
            in.controls.move_left = !right;
            m_host->setBotInput(m_bots[i], in);
        }
        m_host->poll();
        m_host->tick();
        m_link->tick();
        for (FireEvent const& f : m_host->events().fires) m_fired |= f.owner == m_bots.front();
        Past past{m_map_name, toNanos(m_host->state().tick), {}};
        for (PlayerState const& a : m_host->state().agents) {
            past.x_mm.emplace_back(a.spawn.agent_id, toMillimeters(a.live.body.position.x));
        }
        m_past.push_back(std::move(past));
    }
    // Lets the host play on without waiting. Before any client joins.
    void warm(std::int64_t ticks) {
        for (std::int64_t t = 0; t < ticks; ++t) tickHost();
    }
    // One host tick at its wall time, then a look at every client's view.
    void step() {
        m_next = std::max(m_next + milliseconds(10), Clock::now() - milliseconds(50));
        std::this_thread::sleep_until(m_next);
        tickHost();
        for (auto& c : m_clients) observe(*c);
    }
    void run(int ticks) {
        for (int t = 0; t < ticks; ++t) step();
    }
    // Host ticks at ten times their pace, for a wait too long for the wall clock. The clients keep
    // up: they answer every snapshot, which keeps them admitted.
    void runFast(std::int64_t ticks) {
        for (std::int64_t t = 0; t < ticks; ++t) {
            std::this_thread::sleep_for(milliseconds(1));
            tickHost();
            for (auto& c : m_clients) observe(*c);
        }
        m_next = Clock::now();
    }
    template <typename Done>
    [[nodiscard]] bool until(Done done, milliseconds budget = k_patience) {
        auto const deadline = Clock::now() + budget;
        while (Clock::now() < deadline) {
            if (done()) return true;
            step();
        }
        return done();
    }

    // --- what every published view must hold -----------------------------------------------------

    // The host tick after which the world was what `v` shows; nullopt when its map never had it.
    std::optional<std::int64_t> tickShown(SessionView const& v) const {
        for (std::int64_t i = now() - 1; i >= 0; --i) {
            Past const& p = m_past[static_cast<std::size_t>(i)];
            if (p.map_name == v.session.map_name && p.world_ns <= toNanos(v.world_tick)) return i;
        }
        return std::nullopt;
    }
    // How old the shown world is, in host ticks.
    std::int64_t ageOf(SessionView const& v) const {
        std::optional<std::int64_t> const shown = tickShown(v);
        return shown ? now() - 1 - *shown : -1;
    }

    // A delayed client never shows anything younger than the delay, and an epoch that changes is
    // new.
    void observe(Client& c) {
        for (SoundEvent const& e : c.sounds.drain()) c.heard.push_back(e);
        std::shared_ptr<SessionView const> const v = c.views.readShared();
        if (v == c.last) return;
        if (c.failed) return;
        if (v->delay.delayed && showsAWorld(*v) && ageOf(*v) < delayTicks()) {
            c.failed = true;
            ADD_FAILURE() << "at host tick " << now() << " a delayed client showed a world of "
                          << ageOf(*v) << " ticks ago";
        }
        auto const is_new = [](std::set<std::uint64_t>& seen, std::uint64_t before,
                               std::uint64_t value) {
            return seen.insert(value).second || value == before;
        };
        std::uint64_t const world = c.last ? c.last->world_epoch : v->world_epoch;
        std::uint64_t const round = c.last ? c.last->round_epoch : v->round_epoch;
        if (!is_new(c.world_epochs, world, v->world_epoch) ||
            !is_new(c.round_epochs, round, v->round_epoch)) {
            c.failed = true;
            ADD_FAILURE() << "at host tick " << now() << " an old epoch came back: world "
                          << v->world_epoch << ", round " << v->round_epoch;
        }
        c.last = v;
    }

    // `v` shows every bot where the host had it at that world's time.
    void expectTheHostsPast(SessionView const& v) const {
        std::optional<std::int64_t> const shown = tickShown(v);
        ASSERT_TRUE(shown.has_value());
        for (std::uint64_t const id : m_bots) {
            auto const it = std::find_if(v.others->begin(), v.others->end(),
                                         [&](auto const& a) { return a.spawn.agent_id == id; });
            ASSERT_NE(it, v.others->end()) << "bot " << id << " is not shown";
            // The picture runs between two recorded worlds, five ticks apart.
            std::int64_t low = std::numeric_limits<std::int64_t>::max();
            std::int64_t high = std::numeric_limits<std::int64_t>::min();
            for (std::int64_t i = std::max<std::int64_t>(0, *shown - 6);
                 i <= std::min(now() - 1, *shown + 6); ++i) {
                for (auto const& [agent, x] : m_past[static_cast<std::size_t>(i)].x_mm) {
                    if (agent != id) continue;
                    low = std::min(low, x);
                    high = std::max(high, x);
                }
            }
            std::int64_t const x = toMillimeters(it->live.body.position.x);
            EXPECT_GE(x, low - 1);
            EXPECT_LE(x, high + 1);
        }
    }

    // Cuts the link until a client has declared the connection lost and says Hello.
    void cutUntilHello() {
        m_link->cut = true;
        int const hellos = m_link->hellos;
        ASSERT_TRUE(until([&] { return m_link->hellos > hellos; })) << "setup: no outage declared";
    }

    // The client shows the live match: a young world with both bots and the flags, moving on.
    void expectLive(Client& c) {
        EXPECT_TRUE(until([&] {
            SessionView const v = c.view();
            return !v.delay.delayed && showsAgent(v, m_bots[0]) && showsAgent(v, m_bots[1]) &&
                   v.flags->size() == m_host->state().flags.size() &&
                   std::abs(ageOf(v)) < k_ticks_per_s / 2;
        })) << "the live match never showed; delayed "
            << c.view().delay.delayed << ", agents " << c.view().others->size() << ", flags "
            << c.view().flags->size() << ", age " << ageOf(c.view());
        SessionView const before = c.view();
        EXPECT_FALSE(before.delay.starts_at_ns.has_value());
        run(30);
        SessionView const after = c.view();
        EXPECT_GT(toNanos(after.world_tick - before.world_tick), 0) << "the picture stands still";
        EXPECT_LT(std::abs(ageOf(after)), k_ticks_per_s / 2);
    }

    GameMap const m_map = standsMap();
    std::optional<UdpChannel> m_udp;
    std::optional<ImpairedChannel> m_link;
    std::optional<GameHost> m_host;
    std::vector<std::uint64_t> m_bots;
    std::string m_map_name;
    int m_delay_s = 0;
    std::optional<std::filesystem::path> m_record_into;  // clients record there from the start
    std::optional<std::int64_t> m_fire_from;  // the host tick from which on the first bot fires
    bool m_fired = false;                     // it has
    std::vector<Past> m_past;
    Clock::time_point m_next = Clock::now();
    std::vector<std::unique_ptr<Client>> m_clients;
};

// --- joining and watching ------------------------------------------------------------------------

TEST_F(DelayedClientTest, SmokeAYoungServerCountsDownThenItsMatchFollowsAndAnAdminTurnsLive) {
    startHost(k_delay_s);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
    SessionView const waiting = c.view();
    EXPECT_EQ(waiting.delay.delay_s, k_delay_s);
    ASSERT_TRUE(waiting.delay.starts_at_ns.has_value());
    std::int64_t const due = *waiting.delay.starts_at_ns;
    EXPECT_GT(due, nowNs());
    EXPECT_LE(due, nowNs() + (std::int64_t{k_delay_s + 1} * 1'000'000'000));
    EXPECT_FALSE(showsAWorld(waiting)) << "only the empty map";
    EXPECT_EQ(waiting.local.bodiless_kind, ui::BodilessKind::k_owed) << "no team picked yet";

    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    SessionView const first = c.view();
    EXPECT_LE(nowNs(), due + 1'000'000'000) << "the countdown promised it earlier";
    EXPECT_EQ(first.local.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_FALSE(first.local.agent_id.has_value());
    EXPECT_TRUE(first.replay_playback.live && first.replay_playback.at_live);
    EXPECT_NE(first.world_epoch, waiting.world_epoch);
    EXPECT_NE(first.round_epoch, waiting.round_epoch);

    // It goes on for a second: never backwards, at the pace of the match, the host's past.
    SessionView last = first;
    for (int t = 0; t < 100; ++t) {
        step();
        SessionView const v = c.view();
        ASSERT_GE(toNanos(v.world_tick), toNanos(last.world_tick));
        ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(v));
        last = v;
    }
    EXPECT_GT(toNanos(last.world_tick - first.world_tick), 500'000'000);
    EXPECT_EQ(last.world_epoch, first.world_epoch);
    EXPECT_TRUE(until([&] { return ageOf(c.view()) <= delayTicks() + k_ticks_per_s; }));
    EXPECT_EQ(last.flags->size(), m_host->state().flags.size());

    SessionView const delayed = c.view();
    c.say("/admin " + k_password);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    SessionView const live = c.view();
    EXPECT_GT(live.world_epoch, delayed.world_epoch);
    EXPECT_GT(live.round_epoch, delayed.round_epoch);
    EXPECT_EQ(live.local.bodiless_kind, ui::BodilessKind::k_watching) << "it still watches";
}

TEST_F(DelayedClientTest, ChatAndSoundsComeWithTheirPictureAndAPrivateLineAtOnce) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startPlayer("watcher", 1, 0.0);
    std::uint64_t const id = c.view().local.agent_id.value();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    c.heard.clear();

    m_fire_from = now();
    m_host->broadcastServerLine("said now");
    m_host->deliverPrivateChat(id, std::vector<std::string>{"for you alone"});
    ASSERT_TRUE(until([&] { return showsLine(c.view(), "for you alone"); }));
    EXPECT_LT(now() - *m_fire_from, delayTicks()) << "a private line does not wait";

    auto const fired = [&] {
        return std::any_of(c.heard.begin(), c.heard.end(), [&](SoundEvent const& e) {
            return e.kind == SoundKind::k_fire && e.source_id == m_bots[0];
        });
    };
    ASSERT_TRUE(until([&] { return showsLine(c.view(), "said now") || fired(); }));
    EXPECT_GE(now() - *m_fire_from, delayTicks()) << "the match's lines and sounds wait";
    EXPECT_TRUE(until([&] { return showsLine(c.view(), "said now"); }));
    ASSERT_TRUE(m_fired) << "setup: the bot never fired";
    EXPECT_TRUE(until(fired)) << "the delayed shots are silent";
    SessionView const v = c.view();
    EXPECT_TRUE(showsLine(v, "for you alone")) << "the live lines stay beside the streamed ones";
    EXPECT_GE(tickShown(v).value_or(0), *m_fire_from - 1) << "the sound came before its picture";
}

// Shots of the live match that arrive while the client is still delayed show once it is live: not
// before, and not lost.
TEST_F(DelayedClientTest, LiveShotsThatOvertakeTheEndOfTheDelayShowAfterIt) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    m_link->hold_after_live = true;
    m_link->events_overtake = true;
    c.join(1);
    ASSERT_TRUE(until([&] { return m_link->live_seq.has_value(); })) << "setup: never live";
    m_fire_from = now();
    ASSERT_TRUE(until([&] { return !m_link->overtaking_fires.empty(); }))
        << "setup: no shot overtook the end of the delay";
    m_fire_from.reset();
    run(5);  // the shots have reached the client, and no later one stands in for them
    std::set<std::uint64_t> const early = m_link->overtaking_fires;
    ASSERT_TRUE(c.view().delay.delayed) << "setup: the client knows of no live match yet";

    std::set<std::uint64_t> seen;
    auto const note = [&] {
        SessionView const v = c.view();
        for (ProjectileState const& p : *v.projectiles) seen.insert(p.spawn.id);
        for (EndedRound const& r : *v.ended_rounds) seen.insert(r.id);
    };
    note();
    EXPECT_TRUE(seen.empty()) << "a live shot showed in the delayed picture";
    m_link->hold_after_live = false;
    EXPECT_TRUE(until([&] {
        note();
        return std::ranges::includes(seen, early);
    })) << seen.size()
        << " rounds seen, " << early.size() << " came early";
    EXPECT_FALSE(c.view().delay.delayed);
}

// --- picking a team, spawning, spectating again --------------------------------------------------

TEST_F(DelayedClientTest, AJoinerPicksSpawnsSpectatesAndPlaysAgain) {
    startHost(k_delay_s);
    warm(300);
    Client& mate = startPlayer("mate", 1, -5000.0);
    std::uint64_t const mate_id = mate.view().local.agent_id.value();
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    SessionView const choosing = c.view();
    EXPECT_EQ(choosing.local.bodiless_kind, ui::BodilessKind::k_owed);
    EXPECT_FALSE(choosing.replay_playback.active) << "the team screen lies over the match";
    // The match state comes on the host's two-second cadence.
    EXPECT_TRUE(until([&] {
        SessionView const v = c.view();
        return v.team_count == rulesFor(ModeKind::k_ctf).team_count &&
               v.match.mode == ModeKind::k_ctf;
    })) << "the team screen has no teams to offer";

    SessionView before = choosing;
    double x_mm = 3000.0;
    for (int round = 0; round < 2; ++round) {
        SCOPED_TRACE(round);
        c.join(1);
        ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
        ASSERT_NO_FATAL_FAILURE(expectLive(c));
        spawn(c, x_mm);
        ASSERT_TRUE(until([&] { return c.view().local.has_body; })) << "no body with the delay on";
        ASSERT_NO_FATAL_FAILURE(expectLive(c));
        SessionView const playing = c.view();
        EXPECT_GT(playing.world_epoch, before.world_epoch);
        EXPECT_GT(playing.round_epoch, before.round_epoch);
        EXPECT_FALSE(playing.replay_playback.active);
        EXPECT_TRUE(until([&] { return c.view().local.server_team == 1; }));
        EXPECT_TRUE(showsAgent(playing, mate_id));
        EXPECT_TRUE(until([&] { return showsMarkerOf(c.view(), mate_id); }))
            << "the team-mate's spawn marker is missing";
        ASSERT_TRUE(playing.local.agent_id.has_value());

        c.spectate();
        ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
        EXPECT_FALSE(c.view().local.has_body);
        ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
        SessionView const watching = c.view();
        EXPECT_EQ(watching.local.bodiless_kind, ui::BodilessKind::k_watching);
        EXPECT_EQ(watching.local.server_team, k_spectator_team);
        EXPECT_GT(watching.world_epoch, playing.world_epoch);
        EXPECT_GT(watching.round_epoch, playing.round_epoch);
        run(50);
        before = c.view();
        ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(before));
        x_mm += 3000.0;
    }
    EXPECT_FALSE(mate.view().delay.delayed);
    EXPECT_TRUE(mate.view().local.has_body) << "the other player plays on";
}

TEST_F(DelayedClientTest, APlayerMovedToTheSpectatorsIsDelayedUntilItIsMovedBack) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startPlayer("player", 1, 0.0);
    SessionView const playing = c.view();
    std::uint64_t const id = playing.local.agent_id.value();
    ASSERT_TRUE(m_host->forceSpectate(id));
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    SessionView const watching = c.view();
    EXPECT_FALSE(watching.local.has_body);
    EXPECT_EQ(watching.local.server_team, k_spectator_team);
    EXPECT_GT(watching.local.forced_team_moves, playing.local.forced_team_moves);
    ASSERT_TRUE(m_host->forceTeam(id, 2));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(c.view().local.server_team, 2);
}

// A player that picks a team and never spawns uses up its time, watches the match late as a member
// of its team, and plays live once it asks for a body.
TEST_F(DelayedClientTest, SmokeAPlayerWithoutABodyIsDelayedOnItsTeamUntilItSpawns) {
    startHost(/*delay_s=*/1);
    ASSERT_TRUE(m_host->requestLocalTeam(2)) << "setup: the host talks to team 2";
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
    c.join(1);
    ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));

    runFast(k_team_bodiless_live_ticks);
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); })) << "it stayed live";
    // The view's team comes back with the message behind the delay state.
    EXPECT_TRUE(until([&] { return c.view().local.server_team == 1; }));
    SessionView const late = c.view();
    EXPECT_EQ(late.local.bodiless_kind, ui::BodilessKind::k_owed);
    EXPECT_FALSE(late.replay_playback.active);
    EXPECT_GE(ageOf(late), delayTicks());
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(late));

    m_host->postLocalChat(ChatScope::k_team, "to team two");
    m_host->postLocalChat(ChatScope::k_all, "to all");
    ASSERT_TRUE(until([&] { return showsLine(c.view(), "to all"); }));
    run(20);
    EXPECT_FALSE(showsLine(c.view(), "to team two"));
    EXPECT_EQ(c.view().local.server_team, 1);

    spawn(c, 3000.0);
    ASSERT_TRUE(until([&] { return c.view().local.has_body; })) << "no body while delayed";
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_TRUE(c.view().local.has_body);
    EXPECT_EQ(c.view().local.server_team, 1);
}

// A player with an agent id that is delayed on its team hears from no stats row what became of a
// team request: the host's answer names the team.
TEST_F(DelayedClientTest, ATeamRequestWhileDelayedOnATeamShowsItsTeam) {
    startHost(/*delay_s=*/1);
    Client& c = startPlayer("idler", 1, 0.0);
    ASSERT_NO_FATAL_FAILURE(idleUntilDelayedOnTeamOne(c));

    c.join(2);
    EXPECT_TRUE(until([&] { return c.view().local.server_team == 2; })) << "from team 1 to 2";
    EXPECT_TRUE(c.view().delay.delayed);
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_owed);

    c.spectate();
    EXPECT_TRUE(until([&] { return watchesDelayed(c.view()); })) << "no playback of the match";
    EXPECT_EQ(c.view().local.server_team, k_spectator_team);
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_watching);

    c.join(1);
    EXPECT_TRUE(until([&] { return c.view().local.server_team == 1; })) << "from the spectators";
    EXPECT_TRUE(c.view().delay.delayed) << "its time without a body is used up";
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_owed);
    EXPECT_TRUE(until([&] { return !c.view().replay_playback.active; }));
}

// A client without a body goes to spectate when the host has already turned it delayed on its team,
// before it hears of that: the older k_team_assigned must not win over its request.
class DelayedClientRaceTest : public DelayedClientTest,
                              public ::testing::WithParamInterface<bool> {};

TEST_P(DelayedClientRaceTest, SpectatingWhileTheDelayOnItsTeamIsUnderWayEndsWatching) {
    startHost(/*delay_s=*/1);
    Client& c = GetParam() ? startPlayer("idler", 1, 0.0) : startClient();
    if (GetParam()) c.spectate();
    ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
    auto const host_delays = [&] { return m_host->joinerDelayed(m_link->last_peer); };
    c.join(1);
    ASSERT_TRUE(until([&] { return !host_delays(); }));
    std::int64_t const picked = now();  // the pick's tick was the first without a body
    ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
    runFast(picked + k_team_bodiless_live_ticks - 5 - now());
    ASSERT_FALSE(host_delays()) << "setup: a few ticks are left";

    m_link->hold_all = true;
    ASSERT_TRUE(until(host_delays));
    run(3);
    ASSERT_FALSE(c.view().delay.delayed) << "setup: the client has not heard of it";
    c.spectate();
    run(15);
    ASSERT_FALSE(c.view().delay.delayed) << "setup";
    m_link->release();

    EXPECT_TRUE(until([&] {
        return watchesDelayed(c.view()) && c.view().local.server_team == k_spectator_team;
    })) << "team "
        << int{c.view().local.server_team};
    run(50);
    EXPECT_TRUE(watchesDelayed(c.view()));
    EXPECT_EQ(c.view().local.server_team, k_spectator_team);
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_watching);
}

INSTANTIATE_TEST_SUITE_P(WithAndWithoutAnId, DelayedClientRaceTest, ::testing::Bool(),
                         [](auto const& info) { return info.param ? "WithId" : "WithoutId"; });

// LocalPlayerView::agent_id: the player's own id with or without a body, but none while it watches
// a playback, which the delayed picture is.
TEST_F(DelayedClientTest, AWatcherWithAnAgentIdPublishesItExceptOverTheDelayedPicture) {
    startHost(k_delay_s);
    Client& c = startPlayer("player", 1, 0.0);
    std::optional<std::uint64_t> const id = c.view().local.agent_id;
    ASSERT_TRUE(id.has_value());
    c.spectate();
    SessionView waiting;
    ASSERT_TRUE(until([&] {
        waiting = c.view();
        return waiting.delay.starts_at_ns.has_value();
    }));
    EXPECT_EQ(waiting.local.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_EQ(waiting.local.agent_id, id) << "before the picture shows";
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    EXPECT_EQ(c.view().local.agent_id, std::nullopt) << "with the delayed picture";
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(c.view().local.agent_id, id) << "live again";
}

TEST_F(DelayedClientTest, WithoutADelayALiveWatcherPublishesItsAgentId) {
    startHost(0);
    Client& c = startPlayer("player", 1, 0.0);
    std::optional<std::uint64_t> const id = c.view().local.agent_id;
    ASSERT_TRUE(id.has_value());
    c.spectate();
    ASSERT_TRUE(
        until([&] { return c.view().local.bodiless_kind == ui::BodilessKind::k_watching; }));
    EXPECT_FALSE(c.view().delay.delayed);
    EXPECT_EQ(c.view().local.agent_id, id);
}

// A k_delay_state that says delayed starts the delay anew, also while already delayed.
TEST_F(DelayedClientTest, ASecondDelayStateForgetsThePictureAndCountsDownAgain) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    SessionView const before = c.view();
    m_link->sendRaw(encodeDelayState({.delayed = true, .delay_s = 9, .starts_in_s = 7}));
    ASSERT_TRUE(until([&] { return c.view().delay.delay_s == 9; }));
    SessionView const after = c.view();
    ASSERT_TRUE(after.delay.starts_at_ns.has_value());
    EXPECT_LE(*after.delay.starts_at_ns, nowNs() + 7'000'000'000);
    EXPECT_GT(*after.delay.starts_at_ns, nowNs() + 5'000'000'000);
    EXPECT_FALSE(showsAWorld(after)) << "the old picture is gone";
    EXPECT_GT(after.world_epoch, before.world_epoch);
    EXPECT_GT(after.round_epoch, before.round_epoch);
    EXPECT_EQ(after.local.bodiless_kind, ui::BodilessKind::k_watching);
}

// What is still in flight from the live match when the delay starts is dropped, and a session info
// does not change the map shown.
TEST_F(DelayedClientTest, LiveDatagramsThatArriveWhileDelayedShowNothing) {
    startHost(k_delay_s);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return c.view().delay.starts_at_ns.has_value(); }));
    std::string const map_name = c.view().session.map_name;
    std::uint64_t const world_epoch = c.view().world_epoch;
    std::vector<ScoreEntryData> rows(1);
    rows[0].agent_id = 55;
    for (Bytes& dg : encodeStatsBatches(rows, 1000)) m_link->sendRaw(std::move(dg));
    std::vector<SpawnMarkerEntryData> markers(1);
    markers[0].agent_id = 55;
    for (Bytes& dg : encodeSpawnMarkerBatches(markers, 1000)) m_link->sendRaw(std::move(dg));
    m_link->sendRaw(encodeSpectators(SpectatorList{.total = 1, .names = {"live"}}));
    SessionInfoData other;
    other.map_name = "maps/ubd_cave.map.ubd";
    m_link->sendRaw(encodeSessionInfo(other));
    m_link->sendRaw(encodeChatLine(
        ChatLine{k_server_chat_agent_id, ChatScope::k_all, "after them", std::nullopt}));
    ASSERT_TRUE(until([&] { return showsLine(c.view(), "after them"); })) << "setup";
    SessionView const v = c.view();
    ASSERT_TRUE(v.delay.starts_at_ns.has_value()) << "setup: still without a picture";
    EXPECT_TRUE(v.stats->empty());
    EXPECT_FALSE(showsMarkerOf(v, 55));
    EXPECT_TRUE(*v.spectators == SpectatorList{});
    EXPECT_FALSE(showsAWorld(v));
    EXPECT_EQ(v.session.map_name, map_name);
    EXPECT_EQ(v.world_epoch, world_epoch);
    EXPECT_TRUE(until([&] { return hasDelayedPicture(c.view()); })) << "the session goes on";
}

// The live list goes with the live match, and the delayed picture brings the one of its own moment.
TEST_F(DelayedClientTest, TheSpectatorListIsEmptyUntilThePictureAndThenAsOldAsIt) {
    startHost(/*delay_s=*/3);
    Client const& lurker = startClient("lurker");
    ASSERT_TRUE(until([&] { return lurker.view().connect.connected; }));  // so it joins first
    Client& c = startPlayer("player", 1, 0.0);
    SpectatorList const before{.total = 1, .names = {"lurker"}};
    // Only now possible: the player alone was on the list once already, before it spawned.
    SpectatorList const after{.total = 3, .names = {"lurker", "player", "late"}};
    ASSERT_TRUE(until([&] { return *c.view().spectators == before; })) << "setup: a live list";

    c.spectate();
    ASSERT_TRUE(until([&] { return c.view().delay.delayed; }));
    std::int64_t const joined = now();
    (void)startClient("late");
    int waited = 0;
    ASSERT_TRUE(until([&] {
        SessionView const v = c.view();
        if (!v.delay.starts_at_ns) return true;
        ++waited;
        EXPECT_TRUE(*v.spectators == SpectatorList{}) << "without a picture";
        return HasFailure();
    }));
    ASSERT_GT(waited, 0) << "setup: the picture was there at once";
    ASSERT_TRUE(m_host->spectators() == after) << "setup";
    EXPECT_TRUE(until([&] { return *c.view().spectators == before; })) << "the past's list";
    EXPECT_TRUE(until([&] { return *c.view().spectators == after; })) << "the change never showed";
    EXPECT_GE(now() - joined, delayTicks()) << "it showed before the delay had passed";
}

// --- a map and a mode change ---------------------------------------------------------------------

class DelayedClientMapTest : public DelayedClientTest {
   protected:
    // The host goes to another map, the cave unless told otherwise, with a bot per team there.
    void changeMap(std::string const& stem = "ubd_cave") {
        std::string const file = "maps/" + stem + ".map.ubd";
        GameMap const map = loadMap(file);
        m_host->changeMap(stem, map, worldWithBots(map));
        m_map_name = file;
        m_bots = {900, 901};
    }
    // A host without a delay, freshly started on the cave.
    void startHostOnTheCave() {
        GameMap const map = loadMap(m_k_second_map);
        startHost(0);
        m_host.emplace(
            map, worldWithBots(map), &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", m_k_second_map, 8, /*local_player_is_playing=*/false);
        m_host->setModeRules(longWarmup(ModeKind::k_ctf));
        m_map_name = m_k_second_map;
        m_bots = {900, 901};
    }
    static WorldState worldWithBots(GameMap const& map) {
        WorldState world;
        std::uint64_t id = 900;
        for (std::uint8_t const team : {1, 2}) {
            PlayerState b = bot(map, team, team == 1 ? -4000.0 : 4000.0);
            b.spawn.agent_id = id++;
            world.agents.push_back(b);
        }
        return world;
    }
    std::string const m_k_second_map = "maps/ubd_cave.map.ubd";
};

TEST_F(DelayedClientMapTest, AMapChangeShowsOneDelayLaterWithoutAHello) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    run(20);
    SessionView const before = c.view();
    int const hellos = m_link->hellos;
    std::vector<std::uint64_t> const old_bots = m_bots;
    changeMap();
    std::int64_t const changed = now();
    while (c.view().session.map_name == k_first_map && now() < changed + (4 * delayTicks())) {
        SessionView const v = c.view();
        ASSERT_TRUE(v.delay.delayed);
        ASSERT_TRUE(showsAgent(v, old_bots[0])) << "the old map's match plays on";
        ASSERT_EQ(v.world_epoch, before.world_epoch);
        step();
    }
    EXPECT_GE(now() - changed, delayTicks());
    SessionView const after = c.view();
    ASSERT_EQ(after.session.map_name, m_k_second_map) << "the new map never showed";
    EXPECT_LE(now() - changed, delayTicks() + k_ticks_per_s);
    EXPECT_TRUE(showsAgent(after, 900));
    EXPECT_FALSE(showsAgent(after, old_bots[0]));
    EXPECT_GT(after.world_epoch, before.world_epoch);
    EXPECT_GT(after.round_epoch, before.round_epoch);
    EXPECT_EQ(after.local.bodiless_kind, ui::BodilessKind::k_watching);
    run(50);
    EXPECT_GT(toNanos(c.view().world_tick), toNanos(after.world_tick)) << "the new match plays";
    EXPECT_EQ(c.view().world_epoch, after.world_epoch);
    EXPECT_EQ(m_link->hellos, hellos);

    c.join(1);
    EXPECT_TRUE(until([&] {
        return !c.view().delay.delayed && showsAgent(c.view(), 900) &&
               std::abs(ageOf(c.view())) < k_ticks_per_s / 2;
    })) << "the live match of the new map never showed";
}

TEST_F(DelayedClientMapTest, APickWithinTheDelayAfterAMapChangeIsLiveOnTheNewMap) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    changeMap();
    run(20);
    EXPECT_EQ(c.view().session.map_name, k_first_map);
    c.join(1);
    ASSERT_TRUE(until([&] {
        return !c.view().delay.delayed && c.view().session.map_name == m_k_second_map &&
               showsAgent(c.view(), 900);
    })) << "delayed "
        << c.view().delay.delayed << " on " << c.view().session.map_name;
    spawn(c, 0.0);
    EXPECT_TRUE(until([&] { return c.view().local.has_body; })) << "no body on the new map";
}

// "When a delay ends the published session info is at once the last one received during it."
TEST_F(DelayedClientMapTest, TheFirstLiveViewAfterAMapChangeAlreadyNamesTheNewMap) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    changeMap();
    run(20);
    ASSERT_EQ(c.view().session.map_name, k_first_map) << "setup: the delayed picture is older";
    m_link->hold_after_live = true;
    c.join(1);
    ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
    ASSERT_TRUE(m_link->live_seq.has_value()) << "setup: the end of the delay came through";
    for (int t = 0; t < 30; ++t) {
        SessionView const v = c.view();
        ASSERT_FALSE(v.delay.delayed);
        ASSERT_EQ(v.session.map_name, m_k_second_map) << t;
        ASSERT_FALSE(showsAWorld(v)) << "setup: the live match is held back";
        step();
    }
    m_link->hold_after_live = false;
    ASSERT_TRUE(until([&] {
        EXPECT_EQ(c.view().session.map_name, m_k_second_map);
        return showsAgent(c.view(), 900) || HasFailure();
    }));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
}

// The host sends a delayed client no Welcome at a map change, and its session info loads nothing.
TEST_F(DelayedClientMapTest, AMissingMapEndsTheSessionOnceTheClientIsLiveAgain) {
    std::string const missing = "maps/not_here.map.ubd";
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    m_host->changeMap("not_here", m_map, worldWithBots(m_map));
    m_map_name = missing;
    m_bots = {900, 901};
    ASSERT_TRUE(until([&] { return c.view().session.map_name == missing; }))
        << "the delayed match never reached the new map";
    ASSERT_TRUE(c.view().delay.delayed) << "setup";
    EXPECT_EQ(c.view().connect.refusal, ConnectRefusal::k_none) << "it left while delayed";
    EXPECT_EQ(m_host->joinerCount(), 1U);

    c.join(1);
    ASSERT_TRUE(until([&] { return c.view().connect.refusal != ConnectRefusal::k_none; }))
        << "it stayed on a map it does not have";
    EXPECT_EQ(c.view().connect.refusal, ConnectRefusal::k_map_missing);
    EXPECT_EQ(c.view().connect.missing_map, missing);
    EXPECT_TRUE(until([&] { return m_host->joinerCount() == 0; },
                      milliseconds(k_client_timeout_ticks * 10 / 2)))
        << "the host waits for its timeout";
}

TEST_F(DelayedClientMapTest, AModeChangeReachesTheWatcherOneDelayLater) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    run(20);
    std::uint32_t const before = c.view().local.mode_changes;
    m_host->setModeRules(longWarmup(ModeKind::k_tdm));
    changeMap();
    m_host->resetTeamsForNewMode();
    std::int64_t const changed = now();
    ASSERT_TRUE(until([&] { return c.view().local.mode_changes != before; }));
    EXPECT_EQ(c.view().local.mode_changes, before + 1);
    EXPECT_GE(now() - changed, delayTicks());
    EXPECT_TRUE(until([&] { return c.view().local.bodiless_kind == ui::BodilessKind::k_owed; }))
        << "the mode change ends watching by choice";
    EXPECT_TRUE(c.view().delay.delayed);
}

// A delayed client is not told whether a shootout round runs, so on a team it is never shown as
// waiting for its turn: it belongs on the spawn screen and can ask for a body.
TEST_F(DelayedClientMapTest, APlayerDelayedOnItsTeamInAShootoutIsOwedABody) {
    startHost(/*delay_s=*/1);
    Client& c = startPlayer("idler", 1, 0.0);
    ASSERT_NO_FATAL_FAILURE(idleUntilDelayedOnTeamOne(c));
    m_host->setModeRules(longWarmup(ModeKind::k_shootout));
    changeMap();
    m_host->resetTeamsForNewMode();
    ASSERT_TRUE(until([&] {
        SessionView const v = c.view();
        return hasDelayedPicture(v) && v.match.mode == ModeKind::k_shootout;
    }));
    run(20);
    EXPECT_TRUE(c.view().delay.delayed);
    EXPECT_EQ(c.view().local.server_team, 1);
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_owed);

    spawn(c, 3000.0);
    ASSERT_TRUE(until([&] { return c.view().local.has_body; })) << "no body in the warmup";
    EXPECT_TRUE(until([&] { return !c.view().delay.delayed; }));
}

// --- gaps, loss, reconnects ----------------------------------------------------------------------

TEST_F(DelayedClientTest, AGapInTheStreamGoesOnAtTheNextKeyWithoutAHello) {
    startHost(k_delay_s);
    // The host's second key batch: nearly due when the client joins.
    constexpr std::uint64_t k_key_tick = replay::k_keyframe_period_ticks;
    warm(static_cast<std::int64_t>(k_key_tick) + delayTicks() - 120);
    m_link->spoiled = {k_key_tick - 60, k_key_tick};
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    int const hellos = m_link->hellos;
    std::uint64_t const world_epoch = c.view().world_epoch;
    ASSERT_TRUE(until([&] { return m_link->spoiled_count > 0; }));
    ASSERT_LT(tickShown(c.view()).value_or(0), static_cast<std::int64_t>(k_key_tick));
    EXPECT_TRUE(until([&] {
        return tickShown(c.view()).value_or(0) > static_cast<std::int64_t>(k_key_tick) + 20;
    })) << "the picture never went on after the gap";
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(c.view()));
    EXPECT_EQ(c.view().world_epoch, world_epoch) << "the key continues the stream";
    EXPECT_EQ(m_link->hellos, hellos);
    EXPECT_TRUE(c.view().replay_playback.at_live);
}

TEST_F(DelayedClientTest, ABlackoutShorterThanTheTimeoutIsCaughtUpWithoutAHello) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    run(20);
    int const hellos = m_link->hellos;
    std::uint64_t const world_epoch = c.view().world_epoch;
    m_link->cut = true;
    run(120);
    m_link->cut = false;
    std::int64_t const back = now();
    EXPECT_TRUE(until([&] {
        return tickShown(c.view()).value_or(0) > back - delayTicks() &&
               ageOf(c.view()) <= delayTicks() + k_most_lag_ticks;
    })) << "it never caught up; age "
        << ageOf(c.view());
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(c.view()));
    EXPECT_EQ(c.view().world_epoch, world_epoch);
    EXPECT_EQ(m_link->hellos, hellos);
}

TEST_F(DelayedClientTest, OverALossyReorderingLinkItWatchesPicksSpawnsAndWatchesAgain) {
    startHost(k_delay_s);
    warm(300);
    m_link->drop_probability = 0.12;
    m_link->jitter_ticks = 5;
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    run(50);
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(c.view()));
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    spawn(c, 3000.0);
    ASSERT_TRUE(until([&] { return c.view().local.has_body; }));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    run(50);
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(c.view()));
}

class DelayedClientReconnectTest : public DelayedClientTest {
   protected:
    void loseTheHost(Client& c) {
        ASSERT_NO_FATAL_FAILURE(cutUntilHello());
        EXPECT_TRUE(c.view().delay.delayed) << "the outage alone ends nothing";
    }
    // Host ticks until the client shows nothing of the old host's match any more. What it shows
    // before is not looked at: m_past holds the new host's match only.
    void reachTheNewHost(Client& c) {
        std::uint64_t const old_epoch = c.view().world_epoch;
        auto const deadline = Clock::now() + milliseconds(15'000);
        while (c.view().world_epoch == old_epoch) {
            ASSERT_LT(Clock::now(), deadline) << "it never reconnected";
            std::this_thread::sleep_for(milliseconds(10));
            tickHost();
        }
        m_next = Clock::now();
    }
};

TEST_F(DelayedClientReconnectTest, ToTheSameHostItIsDelayedAgain) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    SessionView const before = c.view();
    ASSERT_NO_FATAL_FAILURE(loseTheHost(c));
    m_link->cut = false;
    std::int64_t const back = now();
    ASSERT_TRUE(until([&] {
        return watchesDelayed(c.view()) && c.view().world_epoch != before.world_epoch &&
               tickShown(c.view()).value_or(0) > back - delayTicks();
    })) << "delayed "
        << c.view().delay.delayed << ", world epoch " << c.view().world_epoch << ", age "
        << ageOf(c.view());
    SessionView const after = c.view();
    EXPECT_GT(after.world_epoch, before.world_epoch);
    EXPECT_GT(after.round_epoch, before.round_epoch);
    EXPECT_EQ(after.delay, (DelayView{.delayed = true, .delay_s = k_delay_s}));
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(after));
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
}

TEST_F(DelayedClientReconnectTest, ToAHostWithoutADelayItIsLive) {
    startHost(k_delay_s);
    warm(300);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }));
    SessionView const before = c.view();
    ASSERT_NO_FATAL_FAILURE(loseTheHost(c));
    startHost(0);  // the server was restarted without a delay
    warm(50);
    m_link->cut = false;
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    SessionView const after = c.view();
    EXPECT_GT(after.world_epoch, before.world_epoch);
    EXPECT_GT(after.round_epoch, before.round_epoch);
    EXPECT_EQ(after.delay, DelayView{});
    EXPECT_EQ(after.local.bodiless_kind, ui::BodilessKind::k_watching);
}

TEST_F(DelayedClientReconnectTest, APlayerWhoKnewADelayForgetsItAtAHostWithoutOne) {
    startHost(k_delay_s);
    Client& c = startPlayer("player", 1, 0.0);
    SessionView const before = c.view();
    ASSERT_EQ(before.delay, (DelayView{.delayed = false, .delay_s = k_delay_s})) << "setup";
    ASSERT_NO_FATAL_FAILURE(cutUntilHello());
    startHost(0);
    warm(50);
    m_link->cut = false;
    ASSERT_TRUE(until([&] { return c.view().world_epoch != before.world_epoch; }))
        << "setup: it never reconnected";
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(c.view().delay, DelayView{});
}

// The new host counts its mode changes from 0, below what the client has counted at the old one.
TEST_F(DelayedClientReconnectTest, ARestartedHostsModeChangesAreCountedOnTopOfTheOldOnes) {
    auto const change_mode = [&] {
        m_host->setModeRules(longWarmup(ModeKind::k_ctf));
        m_host->resetTeamsForNewMode();
    };
    // The match state goes out on a cadence and shows one delay later.
    constexpr milliseconds k_long_patience{15'000};
    startHost(/*delay_s=*/1);
    warm(200);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }, k_long_patience));
    // Past the next repeat of the match state, so that the client surely has its baseline.
    constexpr auto k_cadence = static_cast<std::int64_t>(k_roster_rebroadcast_ticks);
    std::int64_t const repeated = (now() / k_cadence + 1) * k_cadence;
    ASSERT_TRUE(until([&] { return tickShown(c.view()).value_or(0) > repeated; }, k_long_patience));
    std::uint32_t const at_first = c.view().local.mode_changes;
    change_mode();
    ASSERT_TRUE(
        until([&] { return c.view().local.mode_changes == at_first + 1; }, k_long_patience));
    c.spectate();
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }, k_long_patience));

    ASSERT_NO_FATAL_FAILURE(loseTheHost(c));
    startHost(/*delay_s=*/1);
    warm(200);
    m_link->cut = false;
    ASSERT_NO_FATAL_FAILURE(reachTheNewHost(c));
    ASSERT_TRUE(until([&] { return watchesDelayed(c.view()); }, k_long_patience))
        << "it no longer watches by choice";
    std::int64_t const pictured = now();
    ASSERT_TRUE(until([&] { return tickShown(c.view()).value_or(0) > pictured; }, k_long_patience));
    EXPECT_EQ(c.view().local.mode_changes, at_first + 1);
    EXPECT_TRUE(watchesDelayed(c.view()));

    change_mode();
    std::int64_t const changed = now();
    ASSERT_TRUE(
        until([&] { return c.view().local.mode_changes != at_first + 1; }, k_long_patience));
    EXPECT_EQ(c.view().local.mode_changes, at_first + 2);
    EXPECT_GE(now() - changed, delayTicks());
    EXPECT_TRUE(c.view().delay.delayed);
}

// --- recording -----------------------------------------------------------------------------------

class DelayedClientRecordingTest : public DelayedClientMapTest {
   protected:
    void SetUp() override {
        DelayedClientMapTest::SetUp();
        ::testing::TestInfo const* const info =
            ::testing::UnitTest::GetInstance()->current_test_info();
        m_record_into =
            std::filesystem::path(::testing::TempDir()) / "client_delay_replays" / info->name();
        std::filesystem::remove_all(*m_record_into);
    }
    // A recording player who went to watch, with the delayed picture up.
    Client& startWatcher() {
        startHost(k_delay_s);
        warm(300);
        Client& c = startPlayer("player", 1, 0.0);
        run(20);
        c.spectate();
        EXPECT_TRUE(until([&] { return watchesDelayed(c.view()); }));
        return c;
    }
    // Stops the client and names the map of each of its files, with " unreadable" behind it when a
    // reader does not open the file.
    std::multiset<std::string> filesOf(Client& c) {
        c.thread = {};
        std::multiset<std::string> stems;
        for (auto const& entry : std::filesystem::directory_iterator(*m_record_into)) {
            std::ifstream in(entry.path(), std::ios::binary);
            std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                          std::istreambuf_iterator<char>()};
            replay::DecodedReplay file =
                replay::decodeReplay(std::as_bytes(std::span<char const>(chars)));
            std::string stem = file.header.map_stem;
            try {
                (void)replay::ReplayReader(std::move(file));
            } catch (std::runtime_error const&) {
                stem += " unreadable";
            }
            stems.insert(stem);
        }
        return stems;
    }
    // A watcher who lost its host finds it again without a delay on the cave, and records its world
    // before a session info names that map.
    void expectOneFilePerMapAfterAReconnect(Client& c, std::vector<Past> old_past) {
        // Until it hears from the new host the client shows the old one's match.
        m_past = std::move(old_past);
        m_link->loses_session_infos = true;
        m_link->cut = false;
        ASSERT_TRUE(until([&] { return !c.view().delay.delayed && showsAgent(c.view(), 900); }))
            << "it never reconnected";
        run(50);
        ASSERT_EQ(c.view().session.map_name, k_first_map) << "setup: an info arrived";
        m_link->loses_session_infos = false;
        ASSERT_TRUE(until([&] { return c.view().session.map_name == m_k_second_map; }));
        ASSERT_NO_FATAL_FAILURE(expectLive(c));
        EXPECT_EQ(filesOf(c), (std::multiset<std::string>{"ubd_cave", "ubdev_testbed"}));
    }
};

TEST_F(DelayedClientRecordingTest, AHostBackOnAnotherMapOfTheSameGenerationLeavesOneFilePerMap) {
    Client& c = startWatcher();
    ASSERT_NO_FATAL_FAILURE(cutUntilHello());
    ASSERT_EQ(m_host->mapGeneration(), 0u) << "setup";
    std::vector<Past> const past = m_past;
    startHostOnTheCave();
    ASSERT_EQ(m_host->mapGeneration(), 0u) << "setup";
    ASSERT_NO_FATAL_FAILURE(expectOneFilePerMapAfterAReconnect(c, past));
}

TEST_F(DelayedClientRecordingTest, AHostBackOnAnotherMapOfAnotherGenerationLeavesOneFilePerMap) {
    Client& c = startWatcher();
    ASSERT_NO_FATAL_FAILURE(cutUntilHello());
    std::vector<Past> const past = m_past;
    startHost(0);
    changeMap();
    ASSERT_NE(m_host->mapGeneration(), 0u) << "setup";
    ASSERT_NO_FATAL_FAILURE(expectOneFilePerMapAfterAReconnect(c, past));
}

TEST_F(DelayedClientRecordingTest, AMapChangeDuringAnOutageLeavesOneReadableFilePerMap) {
    Client& c = startWatcher();
    ASSERT_NO_FATAL_FAILURE(cutUntilHello());
    changeMap();
    m_link->cut = false;
    ASSERT_TRUE(until(
        [&] { return watchesDelayed(c.view()) && c.view().session.map_name == m_k_second_map; }));
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(filesOf(c), (std::multiset<std::string>{"ubd_cave", "ubdev_testbed"}));
}

TEST_F(DelayedClientRecordingTest, ASpawnRequestAfterAMapChangeLeavesOneReadableFilePerMap) {
    Client& c = startWatcher();
    changeMap();
    run(20);
    int const welcomes = m_link->welcomes;
    spawn(c, 0.0);
    ASSERT_TRUE(until([&] { return m_link->welcomes > welcomes; })) << "setup: no Welcome";
    run(20);
    ASSERT_TRUE(c.view().delay.delayed) << "setup: the Welcome came to a delayed client";
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(filesOf(c), (std::multiset<std::string>{"ubd_cave", "ubdev_testbed"}));
}

TEST_F(DelayedClientRecordingTest, TwoMapChangesDuringTheDelayLeaveNoFileOfTheMapNeverPlayed) {
    Client& c = startWatcher();
    changeMap();
    run(20);
    changeMap("ubd_drop");
    run(20);
    ASSERT_TRUE(c.view().delay.delayed) << "setup";
    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(filesOf(c), (std::multiset<std::string>{"ubd_drop", "ubdev_testbed"}));
}

// The second change comes when the client knows that the delay is over but has no Welcome yet. The
// session info of the first map is a live one then and begins a file, as without a delay.
TEST_F(DelayedClientRecordingTest, AMapChangeWhileTurningLiveLeavesOneReadableFilePerMapPlayed) {
    Client& c = startWatcher();
    changeMap();
    run(20);
    m_link->hold_after_live = true;
    c.join(1);
    ASSERT_TRUE(until([&] { return !c.view().delay.delayed; }));
    changeMap("ubd_drop");
    run(10);
    m_link->hold_after_live = false;
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    std::multiset<std::string> const files = filesOf(c);
    EXPECT_EQ(files.count("ubdev_testbed"), 1u);
    EXPECT_EQ(files.count("ubd_drop"), 1u);
    EXPECT_LE(files.size(), 3u) << "at most one more, of the map in between";
}

// --- rewinding -----------------------------------------------------------------------------------

TEST_F(DelayedClientTest, AWatcherRewindsPausesAndReturnsToTheDelayedNow) {
    startHost(k_delay_s);
    warm(400);
    Client& c = startClient();
    c.spectate();
    ASSERT_TRUE(until([&] {
        SessionView const v = c.view();
        return watchesDelayed(v) && ageOf(v) <= delayTicks() + k_ticks_per_s &&
               v.replay_playback.position_ns - v.replay_playback.start_ns > 1'500'000'000;
    }));
    SessionView const head = c.view();
    c.command(PlaybackCommandKind::k_jump_by, -1'000'000'000);
    ASSERT_TRUE(until([&] { return !c.view().replay_playback.at_live; }));
    c.command(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(until([&] { return c.view().replay_playback.paused; }));
    SessionView const paused = c.view();
    EXPECT_TRUE(paused.replay_playback.active && paused.replay_playback.live);
    EXPECT_LT(toNanos(paused.world_tick), toNanos(head.world_tick));
    EXPECT_TRUE(paused.delay.delayed);
    EXPECT_EQ(paused.world_epoch, head.world_epoch);
    EXPECT_GT(paused.round_epoch, head.round_epoch);
    ASSERT_NO_FATAL_FAILURE(expectTheHostsPast(paused));
    run(30);
    SessionView const later = c.view();
    EXPECT_EQ(later.world_tick, paused.world_tick);
    EXPECT_GT(later.replay_playback.end_ns, paused.replay_playback.end_ns) << "now runs on";

    c.command(PlaybackCommandKind::k_jump_to, std::numeric_limits<std::int64_t>::max());
    ASSERT_TRUE(until([&] { return c.view().replay_playback.at_live; }));
    SessionView const back = c.view();
    EXPECT_GT(toNanos(back.world_tick), toNanos(head.world_tick));
    EXPECT_LE(ageOf(back), delayTicks() + k_most_lag_ticks) << "back at the delayed now";
    EXPECT_EQ(back.world_epoch, head.world_epoch);
    EXPECT_GT(back.round_epoch, later.round_epoch);
}

// --- kill-cam and highlight requests -------------------------------------------------------------

class DelayedClientKillCamTest : public DelayedClientTest {
   protected:
    // Neither a kill-cam nor a highlight runs or has run, for `ticks` host ticks.
    void expectNoneStarts(Client const& c, int ticks) {
        for (int t = 0; t < ticks; ++t) {
            step();
            SessionView const v = c.view();
            ASSERT_FALSE(v.killcam.active) << t;
            ASSERT_FALSE(v.highlight.active) << t;
            ASSERT_EQ(v.killcam.ends, 0u) << t;
            ASSERT_EQ(v.highlight.ends, 0u) << t;
        }
    }
    // Each kind of request in turn, the highlight of the first bot at `tick`.
    void expectRequestsStartNothing(Client& c, TickPoint tick) {
        for (KillCamRequestKind const kind :
             {KillCamRequestKind::k_interact, KillCamRequestKind::k_skip,
              KillCamRequestKind::k_highlight}) {
            SCOPED_TRACE(static_cast<int>(kind));
            c.requestKillCam(kind, m_bots[0], tick);
            ASSERT_NO_FATAL_FAILURE(expectNoneStarts(c, 20));
        }
    }
};

TEST_F(DelayedClientKillCamTest, RequestsDuringTheDelayStartNothingThenOrWhenItEnds) {
    startHost(k_delay_s);
    Client& c = startClient();
    ASSERT_TRUE(until([&] { return c.view().delay.starts_at_ns.has_value(); }));
    ASSERT_NO_FATAL_FAILURE(expectRequestsStartNothing(c, m_host->state().tick));
    ASSERT_TRUE(c.view().delay.starts_at_ns.has_value()) << "setup: still without a picture";

    ASSERT_TRUE(until([&] { return hasDelayedPicture(c.view()); }));
    run(20);
    ASSERT_NO_FATAL_FAILURE(expectRequestsStartNothing(c, c.view().world_tick));
    EXPECT_TRUE(hasDelayedPicture(c.view())) << "the delayed match plays on";

    c.join(1);
    ASSERT_NO_FATAL_FAILURE(expectNoneStarts(c, 100));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));

    // The same request made live, of a moment the live buffer holds, does start one.
    TickPoint const moment = c.view().world_tick;
    run(50);
    c.requestKillCam(KillCamRequestKind::k_highlight, m_bots[0], moment);
    ASSERT_TRUE(until([&] { return c.view().highlight.active; }));
    EXPECT_EQ(c.view().highlight.viewer_id, m_bots[0]);
}

// --- without a delay -----------------------------------------------------------------------------

TEST_F(DelayedClientTest, WithoutADelayASpectatorWithoutAnIdWatchesLiveAndCanRewind) {
    startHost(0);
    warm(100);
    Client& c = startClient();
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    EXPECT_EQ(c.view().local.bodiless_kind, ui::BodilessKind::k_owed);
    SessionView const before = c.view();
    c.spectate();
    ASSERT_TRUE(until([&] {
        SessionView const v = c.view();
        return v.local.bodiless_kind == ui::BodilessKind::k_watching && v.replay_playback.at_live;
    })) << "an id-less spectator must watch";
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    SessionView const watching = c.view();
    EXPECT_EQ(watching.local.server_team, k_spectator_team);
    EXPECT_FALSE(watching.local.agent_id.has_value());
    EXPECT_EQ(watching.delay, DelayView{});
    EXPECT_EQ(watching.world_epoch, before.world_epoch);
    c.command(PlaybackCommandKind::k_jump_by, -300'000'000);
    EXPECT_TRUE(until([&] { return !c.view().replay_playback.at_live; }));

    c.join(1);
    EXPECT_TRUE(until([&] { return c.view().local.bodiless_kind == ui::BodilessKind::k_owed; }));
    ASSERT_NO_FATAL_FAILURE(expectLive(c));
    spawn(c, 0.0);
    EXPECT_TRUE(until([&] { return c.view().local.has_body; }));
    EXPECT_EQ(c.view().delay, DelayView{});
}

// The client hears of a bot's disc and never of its blast, so the blast it shows is the one it led.
TEST_F(DelayedClientTest, WithoutADelayTheLedBlastOfARemoteRoundCarriesItsOwnerAndId) {
    startHost(0);
    warm(100);
    Client& c = startClient();
    ASSERT_NO_FATAL_FAILURE(expectLive(c));

    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.tick = m_host->state().tick;
    fire.owner = m_bots[1];
    fire.projectile_id = (m_bots[1] << 32U) | 77U;
    fire.weapon = weapon::WeaponType::k_disc_launcher_s;
    fire.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5'000 * mm};
    fire.velocity = Vec3<ExactSpeed>{0 * mm / s, 0 * mm / s, -40'000 * mm / s};
    m_link->sendRaw(encodeGameEvents({fire}, m_host->mapGeneration()));

    std::optional<Explosion> blast;
    ASSERT_TRUE(until([&] {
        SessionView const v = c.view();
        for (Explosion const& e : *v.explosions) {
            if (e.projectile_id == fire.projectile_id) blast = e;
        }
        return blast.has_value();
    })) << "the round's blast was never led";
    EXPECT_EQ(blast->owner, fire.owner);
    EXPECT_EQ(blast->source_weapon, fire.weapon);
}

}  // namespace
}  // namespace unbound
