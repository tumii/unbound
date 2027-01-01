/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// runClientThread between a map change's session info and its Welcome (client_session.hpp: "The
// first Hello of that wait goes out 500 ms after the new map is loaded, the next ones every
// 500 ms"): a real client thread against a GameHost over loopback UDP, one host tick per 10 ms. The
// new map is a tiny file or, for a slow load, a named pipe the test feeds late. On the same link:
// remote rounds of a late joiner, of one whose uplink stalls, the sound of a remote blast, what
// arrives in one batch behind the handshake's Welcome, and a client that cannot load the server's
// map ("A map that does not load ... ends the thread").

#include <fcntl.h>
#include <gtest/gtest.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/reliable_bundle.hpp"
#include "src/unbound/net/round_listing.hpp"
#include "src/unbound/net/row_batches.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/client_session.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/sync/varint.hpp"
#include "src/unbound/testing/meeting_discs.hpp"
#include "src/unbound/testing/net_test_util.hpp"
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
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using Bytes = std::vector<std::byte>;
using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// The bounds around the documented 500 ms.
constexpr milliseconds k_no_hello_before{400};
constexpr milliseconds k_hello_by{700};
constexpr milliseconds k_slow_load{700};
// Longer than the 3 s of silence that are an outage for a client with a world.
constexpr milliseconds k_past_an_outage{4000};
constexpr milliseconds k_patience{5000};
std::string const k_first_map = "flat";
std::string const k_new_stem = "map_wait";
std::string const k_new_map = "maps/map_wait.map.ubd";
std::string const k_password = "pw";

bool carries(Bytes const& message, MessageType type) {
    return !message.empty() && message.front() == static_cast<std::byte>(type);
}

// The host's end of the link: notes when each Hello arrives and, while `hold` is set, keeps every
// datagram that carries a Welcome, plain or in a reliable bundle, until release().
class WelcomeHoldingChannel final : public Channel {
   public:
    explicit WelcomeHoldingChannel(Channel& inner) : m_inner(inner) {}

    bool hold = false;
    std::vector<Clock::time_point> hellos;
    std::vector<std::optional<std::uint32_t>> nonces;  // of the same Hellos

    // Loses this share of what the host sends, never a Welcome that `hold` keeps.
    int loss_percent = 0;
    // The rounds whose k_fire went out past a held Welcome.
    std::set<std::uint64_t> fires_past_the_welcome;
    // Loses every message it is true for: a plain datagram whole, a bundled one cut out of its
    // bundle, so the stream sends it again.
    std::function<bool(Bytes const&, bool bundled)> loses;
    // The events that went out in a bundle, by the seq of their first copy, and what the client
    // acked in a bundle or a k_inputs.
    std::map<std::uint64_t, std::vector<NetGameEvent>> events_sent;
    std::uint64_t acked = 0;
    // The seqs it named as arrived past a gap (net/reliable_ack.hpp).
    std::set<std::uint64_t> acked_past_a_gap;
    // The snapshot ticks the k_inputs named, in the order they came.
    std::vector<std::int64_t> named_snapshots;
    // How many k_inputs came, and how many bundles without an entry.
    std::size_t inputs = 0;
    std::size_t bare_acks = 0;
    // Sends every round listing as one of the next map generation; the seqs of those.
    bool misdates_listings = false;
    std::set<std::uint64_t> misdated;
    // While set, keeps back every bundled batch with an event it is true for, until those batches
    // hold a k_fire and a k_explosion; then they leave together in one bundle, and it is unset.
    std::function<bool(NetGameEvent const&)> gathers;
    // Loses everything the client sends; its Hellos are still noted.
    bool loses_uplink = false;
    // Keeps the next plain session info back until a plain Welcome went out ahead of it.
    bool swaps_the_next_info = false;
    int infos_swapped = 0;
    // Takes the map name out of every plain Welcome.
    bool strips_map_names = false;
    // What the host sends waits for flush(), which sends it in one go.
    bool queues = false;
    // The peer of the newest plain Welcome.
    std::optional<PeerId> welcomed;
    // The team requests that came, by stream epoch.
    std::map<std::uint32_t, TeamRequestData> team_requests;

    void sendTo(PeerId peer, Bytes payload) override {
        if (loses && !passes(payload)) return;
        if (carries(payload, MessageType::k_welcome)) welcomed = peer;
        if (queues) {
            m_queue.emplace_back(peer, std::move(payload));
            return;
        }
        if (swaps_the_next_info && carries(payload, MessageType::k_session_info)) {
            m_late_info = std::move(payload);
            swaps_the_next_info = false;
            return;
        }
        if (m_late_info && carries(payload, MessageType::k_welcome)) {
            m_inner.sendTo(peer, std::move(payload));
            m_inner.sendTo(peer, *std::exchange(m_late_info, std::nullopt));
            ++infos_swapped;
            return;
        }
        if (strips_map_names && carries(payload, MessageType::k_welcome)) {
            payload = encodeWelcome(decodeWelcomeAgentId(payload), decodeWelcomeWorld(payload),
                                    decodeWelcomeMapGeneration(payload),
                                    decodeWelcomeStreamEpoch(payload),
                                    decodeWelcomeActionSeqFloor(payload));
        }
        if (gathers) gather(peer, payload);
        if (misdates_listings) misdateListings(payload);
        if (hold && carriesAWelcome(payload)) {
            m_held.emplace_back(peer, std::move(payload));
        } else if (static_cast<int>(m_random() % 100) >= loss_percent) {
            if (hold && !m_held.empty()) noteFires(payload);
            m_inner.sendTo(peer, std::move(payload));
        }
    }
    void broadcast(Bytes payload) override {
        if (loses && !passes(payload)) return;
        if (queues) {
            m_queue.emplace_back(std::nullopt, std::move(payload));
        } else {
            m_inner.broadcast(std::move(payload));
        }
    }
    std::vector<Datagram> receive() override {
        std::vector<Datagram> got = m_inner.receive();
        for (Datagram const& d : got) {
            if (!d.bytes.empty() && messageType(d.bytes) == MessageType::k_hello) {
                hellos.push_back(Clock::now());
                nonces.push_back(decodeHelloNonce(d.bytes));
            }
            if (loses_uplink) continue;
            if (!d.bytes.empty() && messageType(d.bytes) == MessageType::k_reliable) {
                ReliableBundle const bundle = decodeReliableBundle(d.bytes);
                acked = std::max(acked, bundle.ack);
                noteAckedPastAGap(bundle.ack, bundle.received_mask);
                if (bundle.entries.empty()) ++bare_acks;
                for (ReliableEntry const& e : bundle.entries) {
                    if (!carries(e.bytes, MessageType::k_team_request)) continue;
                    team_requests[bundle.epoch] = decodeTeamRequest(e.bytes);
                }
            }
            if (!d.bytes.empty() && messageType(d.bytes) == MessageType::k_inputs) {
                UplinkAcks const acks = decodeInputsMessage(d.bytes).acks;
                acked = std::max(acked, acks.reliable.ack);
                noteAckedPastAGap(acks.reliable.ack, acks.reliable.received_mask);
                if (acks.snapshot_tick_ns) named_snapshots.push_back(*acks.snapshot_tick_ns);
                ++inputs;
            }
        }
        if (loses_uplink) got.clear();
        return got;
    }
    void disconnect(PeerId peer) override { m_inner.disconnect(peer); }

    void flush() {
        for (auto& [peer, payload] : m_queue) {
            if (peer) {
                m_inner.sendTo(*peer, std::move(payload));
            } else {
                m_inner.broadcast(std::move(payload));
            }
        }
        m_queue.clear();
    }
    [[nodiscard]] std::size_t heldCount() const { return m_held.size(); }
    void release() {
        hold = false;
        for (auto& [peer, payload] : m_held) m_inner.sendTo(peer, std::move(payload));
        m_held.clear();
    }
    // Passes on the held plain Welcomes of `generation` and goes on holding the rest.
    void releaseWelcomesOf(std::uint32_t generation) {
        std::erase_if(m_held, [&](auto& held) {
            if (!carries(held.second, MessageType::k_welcome) ||
                decodeWelcomeMapGeneration(held.second) != generation) {
                return false;
            }
            m_inner.sendTo(held.first, std::move(held.second));
            return true;
        });
    }
    // Sends a copy of the newest held plain Welcome of stream `epoch` with a map name length no
    // decoder takes; false when there is none.
    bool sendSpoiledWelcome(std::uint32_t epoch) {
        for (auto it = m_held.rbegin(); it != m_held.rend(); ++it) {
            Bytes spoiled = it->second;
            if (!carries(spoiled, MessageType::k_welcome) ||
                decodeWelcomeStreamEpoch(spoiled) != epoch) {
                continue;
            }
            Bytes floor;
            appendVarint(floor, decodeWelcomeActionSeqFloor(spoiled));
            // Behind the type, agent id, generation, epoch and the floor.
            spoiled[1 + 8 + 4 + 4 + floor.size()] = std::byte{65};
            EXPECT_THROW((void)decodeWelcomeMapName(spoiled), std::runtime_error);
            m_inner.sendTo(it->first, std::move(spoiled));
            return true;
        }
        return false;
    }
    // Loses what is held back and holds nothing more.
    void discard() {
        hold = false;
        m_held.clear();
    }

   private:
    void noteAckedPastAGap(std::uint64_t ack, std::uint32_t received_mask) {
        for (std::uint64_t i = 0; i < 32; ++i) {
            if (((received_mask >> i) & 1U) != 0) acked_past_a_gap.insert(ack + 2 + i);
        }
    }
    static bool carriesAWelcome(Bytes const& payload) {
        if (payload.empty()) return false;
        if (messageType(payload) == MessageType::k_welcome) return true;
        if (messageType(payload) != MessageType::k_reliable) return false;
        ReliableBundle const bundle = decodeReliableBundle(payload);
        return std::ranges::any_of(bundle.entries, [](ReliableEntry const& e) {
            return !e.bytes.empty() &&
                   e.bytes.front() == static_cast<std::byte>(MessageType::k_welcome);
        });
    }
    // Cuts what `loses` names out of `payload`; false when nothing is left of a plain datagram.
    bool passes(Bytes& payload) {
        if (payload.empty()) return true;
        if (messageType(payload) != MessageType::k_reliable) return !loses(payload, false);
        ReliableBundle bundle = decodeReliableBundle(payload);
        std::erase_if(bundle.entries, [&](ReliableEntry const& e) { return loses(e.bytes, true); });
        for (ReliableEntry const& e : bundle.entries) {
            if (carries(e.bytes, MessageType::k_game_events)) {
                events_sent.try_emplace(e.seq, decodeGameEvents(e.bytes));
            }
        }
        payload = encodeReliableBundle(bundle);
        return true;
    }
    // Moves what `gathers` names from `payload` to m_gathered, and sends that once it is complete.
    void gather(PeerId peer, Bytes& payload) {
        if (!carries(payload, MessageType::k_reliable)) return;
        ReliableBundle bundle = decodeReliableBundle(payload);
        std::erase_if(bundle.entries, [&](ReliableEntry const& e) {
            if (!carries(e.bytes, MessageType::k_game_events)) return false;
            std::vector<NetGameEvent> const events = decodeGameEvents(e.bytes);
            if (std::ranges::none_of(events, gathers)) return false;
            for (NetGameEvent const& event : events) m_gathered_kinds.insert(event.kind);
            m_gathered.emplace(e.seq, e);
            return true;
        });
        payload = encodeReliableBundle(bundle);
        if (!m_gathered_kinds.contains(NetEventKind::k_fire) ||
            !m_gathered_kinds.contains(NetEventKind::k_explosion)) {
            return;
        }
        bundle.entries.clear();
        for (auto const& [seq, entry] : m_gathered) bundle.entries.push_back(entry);
        m_inner.sendTo(peer, encodeReliableBundle(bundle));
        m_gathered.clear();
        m_gathered_kinds.clear();
        gathers = nullptr;
    }
    void misdateListings(Bytes& payload) {
        if (!carries(payload, MessageType::k_reliable)) return;
        ReliableBundle bundle = decodeReliableBundle(payload);
        for (ReliableEntry& e : bundle.entries) {
            if (!carries(e.bytes, MessageType::k_round_listing)) continue;
            RoundListing listing = decodeRoundListing(e.bytes);
            ++listing.map_generation;
            e.bytes = encodeRoundListing(listing);
            misdated.insert(e.seq);
        }
        payload = encodeReliableBundle(bundle);
    }
    void noteFires(Bytes const& payload) {
        if (payload.empty() || messageType(payload) != MessageType::k_reliable) return;
        for (ReliableEntry const& entry : decodeReliableBundle(payload).entries) {
            if (entry.bytes.empty() ||
                entry.bytes.front() != static_cast<std::byte>(MessageType::k_game_events)) {
                continue;
            }
            for (NetGameEvent const& e : decodeGameEvents(entry.bytes)) {
                if (e.kind == NetEventKind::k_fire) fires_past_the_welcome.insert(e.projectile_id);
            }
        }
    }
    Channel& m_inner;
    std::mt19937 m_random{0x5EED};
    std::vector<std::pair<PeerId, Bytes>> m_held;
    std::vector<std::pair<std::optional<PeerId>, Bytes>> m_queue;  // no peer: a broadcast
    std::optional<Bytes> m_late_info;
    // By seq.
    std::map<std::uint64_t, ReliableEntry> m_gathered;
    std::set<NetEventKind> m_gathered_kinds;
};

class ClientMapWaitTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_udp.emplace(0);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback UDP here: " << e.what();
        }
        // The client finds the new map under the working directory (platform/paths.hpp).
        m_old_directory = std::filesystem::current_path();
        std::filesystem::path const directory =
            std::filesystem::path(::testing::TempDir()) /
            ::testing::UnitTest::GetInstance()->current_test_info()->name();
        std::filesystem::remove_all(directory);
        std::filesystem::create_directories(directory / "maps");
        std::filesystem::current_path(directory);

        m_link.emplace(*m_udp);
        m_host.emplace(
            m_map, m_start_world, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", k_first_map, 8, /*local_player_is_playing=*/false);
        m_host->setAdminPassword(k_password);
        if (m_before_the_join) m_before_the_join();
        m_client = std::jthread([this](std::stop_token stop) {
            runClientThread(std::move(stop), &m_input, &m_view, &m_respawn, &m_identity, &m_team,
                            &m_suicide, &m_chat, &m_sounds, &m_scenes, &m_map, k_first_map,
                            "127.0.0.1", m_udp->localPort(), PlayerIdentity{},
                            /*replay_buffer=*/nullptr, m_replay_settings,
                            /*playback_commands=*/nullptr, /*spawn_release_buffer=*/nullptr,
                            /*killcam_requests=*/nullptr, /*kill_cam=*/false, nullptr, nullptr,
                            nullptr);
            m_client_returned = true;
        });
        if (!m_waits_for_the_join) return;
        ASSERT_TRUE(until([&] { return m_view.read().connect.connected; })) << "never connected";
        run(milliseconds(100));
    }
    void TearDown() override {
        // A load still blocked on the pipe ends with it.
        if (m_pipe < 0) m_pipe = ::open(k_new_map.c_str(), O_WRONLY | O_NONBLOCK);
        if (m_pipe >= 0) ::close(m_pipe);
        m_client = {};
        if (!m_old_directory.empty()) std::filesystem::current_path(m_old_directory);
    }

    // --- time, one host tick per 10 ms ---

    void step() {
        m_next = std::max(m_next + milliseconds(10), Clock::now() - milliseconds(50));
        std::this_thread::sleep_until(m_next);
        m_host->poll();
        if (m_behind_the_welcome && m_link->welcomed) {
            std::exchange(m_behind_the_welcome, nullptr)();
        }
        m_host->tick();
        m_link->flush();
    }
    void run(milliseconds span) {
        auto const end = Clock::now() + span;
        while (Clock::now() < end) step();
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

    // --- the map change ---

    // The host goes to the new map, whose file loads at once.
    void changeToASmallMap() {
        saveMap(m_map, k_new_map);
        m_host->changeMap(k_new_stem, m_map, WorldState{});
    }
    // The host goes to the new map and the client's load of it takes k_slow_load; `loaded` is when
    // the last byte of the file came.
    void changeToASlowMap(Clock::time_point& loaded) {
        std::string const file = "source.map.ubd";
        saveMap(m_map, file);
        std::ifstream in(file, std::ios::binary);
        std::string const bytes{std::istreambuf_iterator<char>(in),
                                std::istreambuf_iterator<char>()};
        ASSERT_EQ(::mkfifo(k_new_map.c_str(), 0600), 0);
        m_host->changeMap(k_new_stem, m_map, WorldState{});
        // Opening the write end succeeds once the client has the read end open.
        ASSERT_TRUE(until([&] {
            m_pipe = ::open(k_new_map.c_str(), O_WRONLY | O_NONBLOCK);
            return m_pipe >= 0;
        })) << "the client never loaded the new map";
        run(k_slow_load);
        ASSERT_EQ(::write(m_pipe, bytes.data(), bytes.size()), static_cast<ssize_t>(bytes.size()));
        ::close(std::exchange(m_pipe, -1));
        loaded = Clock::now();
    }

    // --- bots ---

    // A bot at `x_mm` with a disc launcher in its second slot.
    static PlayerState discBot(double x_mm, std::uint64_t id) {
        PlayerState bot = makeAgent(x_mm, 0.0, id);
        bot.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            weapon::WeaponType::k_disc_launcher_m;
        return bot;
    }
    // Lets bot `id` shoot at `aim` until its first round is out, and returns that round's id.
    std::optional<std::uint64_t> fireOnce(std::uint64_t id, Vec3Point<ExactLength> aim) {
        PlayerInputState shoot;
        shoot.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shoot.controls.fire_held = true;
        shoot.intents.fire_pressed = true;
        shoot.controls.aim_target = aim;
        m_host->setBotInput(id, shoot);
        std::optional<std::uint64_t> round;
        (void)until([&] {
            for (FireEvent const& f : m_host->events().fires) round = f.projectile_id;
            return round.has_value();
        });
        m_host->setBotInput(id, PlayerInputState{});
        return round;
    }

    // Hello number `seen` (from 0) comes no sooner than k_no_hello_before after `from`, and by
    // k_hello_by after it.
    void expectHelloAfter(Clock::time_point from, std::size_t seen) {
        ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
        EXPECT_GE(m_link->hellos[seen] - from, k_no_hello_before);
        EXPECT_LE(m_link->hellos[seen] - from, k_hello_by);
    }

    // The client asks for a body at `x_mm`.
    void requestABody(double x_mm) {
        Loadout const loadout = defaultLoadout(suit::SuitType::k_light);
        m_respawn.publish(RespawnRequest{++m_requests,
                                         makeSpawnState(m_map, x_mm, 0.0, loadout, 0 * ns), loadout,
                                         Slice{}, Vec3d{1.0, 0.0, 0.0}, /*reserve_only=*/false});
    }
    // The client gets a body.
    void expectItSpawns() {
        requestABody(0.0);
        EXPECT_TRUE(until([&] { return m_view.read().local.has_body; })) << "no body";
    }
    // Nobody stops the client: it says which map it cannot load, returns, and its leave, not the
    // host's timeout, frees its place.
    void expectItLeavesForWantOfTheNewMap() {
        ASSERT_TRUE(until([&] { return m_client_returned.load(); })) << "it stays";
        ConnectProgress const progress = m_view.read().connect;
        EXPECT_EQ(progress.refusal, ConnectRefusal::k_map_missing);
        EXPECT_EQ(progress.missing_map, k_new_map);
        TickPoint const returned = m_host->state().tick;
        auto const waited = [&] { return m_host->state().tick - returned; };
        auto const well_before_the_timeout = k_client_timeout_ticks / 2 * k_physics_tick_ns * ns;
        EXPECT_TRUE(until(
            [&] { return m_host->joinerCount() == 0 || waited() >= well_before_the_timeout; }));
        EXPECT_EQ(m_host->joinerCount(), 0U) << "the host waits for its timeout";
        EXPECT_LT(waited(), well_before_the_timeout);
    }
    // Nothing reaches the client until it has declared an outage and said Hello again.
    void cutTheLinkUntilItSaysHello() {
        std::size_t const hellos = m_link->hellos.size();
        m_link->loses = [](Bytes const&, bool) { return true; };
        m_link->loss_percent = 100;
        ASSERT_TRUE(until([&] { return m_link->hellos.size() > hellos; })) << "no outage declared";
        m_link->loses = nullptr;
    }
    // A host of generation 0 on the new map takes the place of the one there is.
    void restartTheHostOnTheNewMap() {
        m_host.emplace(
            m_map, WorldState{}, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", k_new_map, 8, /*local_player_is_playing=*/false);
    }
    // The client is in the new map's match: a spawn request gets it a body there.
    void expectItSpawnsOnTheNewMap() {
        expectItSpawns();
        EXPECT_EQ(m_view.read().session.map_name, k_new_map);
    }

    [[nodiscard]] bool showsAgent(std::uint64_t id) const {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.others,
                                   [&](PlayerState const& a) { return a.spawn.agent_id == id; });
    }
    [[nodiscard]] bool showsLine(std::string_view text) const {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.chat, [&](auto const& line) { return line.text == text; });
    }

    // The host is on the new map before the client joins, and the client meets the Welcome of its
    // handshake ahead of the session info. From a derived fixture's constructor.
    void joinTheNewMapWelcomeFirst() {
        m_before_the_join = [this] {
            changeToASmallMap();
            m_link->swaps_the_next_info = true;
        };
    }

    // `then` runs right after the host has answered the client's first Hello; what it sends leaves
    // in one go with that answer. From a derived fixture's constructor.
    void behindTheHandshakesWelcome(std::function<void()> then) {
        m_before_the_join = [this] { m_link->queues = true; };
        m_behind_the_welcome = std::move(then);
    }

    GameMap const m_map = makeFlatMap();
    std::function<void()> m_behind_the_welcome;
    // For a derived fixture: the host's first world, and what happens in it before the client
    // joins.
    WorldState m_start_world;
    std::function<void()> m_before_the_join;
    // Cleared by a derived fixture whose client may leave instead of joining.
    bool m_waits_for_the_join = true;
    replay::Settings m_replay_settings;
    std::filesystem::path m_old_directory;
    std::optional<UdpChannel> m_udp;
    std::optional<WelcomeHoldingChannel> m_link;
    std::optional<GameHost> m_host;
    int m_pipe = -1;
    Clock::time_point m_next = Clock::now();
    LatchedInputBuffer m_input;
    SnapshotBuffer<SessionView> m_view;
    SnapshotBuffer<RespawnRequest> m_respawn;
    std::uint64_t m_requests = 0;
    SnapshotBuffer<IdentityRequest> m_identity;
    SnapshotBuffer<TeamRequest> m_team;
    SnapshotBuffer<SuicideRequest> m_suicide;
    SnapshotBuffer<ChatRequest> m_chat;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    std::atomic<bool> m_client_returned = false;
    std::jthread m_client;  // last: joined before the buffers it reads die
};

TEST_F(ClientMapWaitTest, WithoutAWelcomeItRepeatsItsHelloAndRecovers) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    auto const changed = Clock::now();
    changeToASmallMap();
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(changed, seen));
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(m_link->hellos[seen], seen + 1));
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

// Without a world to play in there are no inputs to carry an ack: bundles without entries do, until
// the Hello of the wait asks for a new stream.
TEST_F(ClientMapWaitTest, WhileItWaitsItAcksInBundlesAndAfterItsHelloNotAtAll) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    WorldState world;
    world.agents = {discBot(0.0, 100)};
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);
    PlayerInputState shoot;
    shoot.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    shoot.controls.fire_held = true;
    shoot.intents.fire_pressed = true;
    shoot.controls.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, 400'000 * mm};
    m_host->setBotInput(100, shoot);
    run(milliseconds(100));
    std::size_t const inputs = m_link->inputs;
    std::size_t const bare_acks = m_link->bare_acks;
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; }));
    EXPECT_EQ(m_link->inputs, inputs) << "it has no world to send inputs for";
    EXPECT_GT(m_link->bare_acks, bare_acks);

    run(milliseconds(50));  // what was on its way
    std::size_t const after_the_hello = m_link->bare_acks;
    run(milliseconds(300));
    EXPECT_EQ(m_link->bare_acks, after_the_hello);
    EXPECT_EQ(m_link->inputs, inputs);
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

// A Welcome that does not decode answers nothing: the client neither takes up its stream nor stops
// asking, and what the host sends meanwhile is not lost.
TEST_F(ClientMapWaitTest, AWelcomeWithAMalformedMapNameChangesNothing) {
    expectItSpawns();  // only a joiner with an agent id gets the host's chat
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
    ASSERT_TRUE(m_link->nonces[seen].has_value());
    std::uint32_t const nonce = *m_link->nonces[seen];
    run(milliseconds(50));  // what was on its way
    std::size_t const inputs = m_link->inputs;
    std::size_t const bare_acks = m_link->bare_acks;
    ASSERT_TRUE(m_link->sendSpoiledWelcome(nonce)) << "test setup: no Welcome for that Hello";
    m_host->postLocalChat(ChatScope::k_all, "sent behind it");
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen + 1; })) << "it stopped asking";
    EXPECT_EQ(m_link->nonces.back(), nonce) << "still the same Hello episode";
    EXPECT_EQ(m_link->bare_acks, bare_acks) << "it acks a stream it was not welcomed to";
    EXPECT_EQ(m_link->inputs, inputs);
    m_link->release();
    expectItSpawnsOnTheNewMap();
    EXPECT_TRUE(until([&] { return showsLine("sent behind it"); })) << "the line was lost";
}

// The client has acked the shot, so the host sends it no second time: the copy it keeps for the
// Welcome is the only one, and a Welcome it refuses neither uses that up nor drops it.
TEST_F(ClientMapWaitTest, AShotKeptForTheWelcomeOutlivesAMalformedOne) {
    constexpr std::uint64_t k_bot = 100;
    std::uint32_t const epoch = m_link->nonces.back().value();
    std::size_t const hellos = m_link->hellos.size();
    // The stream's own Welcome never comes, so the plain one that is held is the only one.
    m_link->loses = [](Bytes const& message, bool bundled) {
        return bundled && carries(message, MessageType::k_welcome);
    };
    m_link->hold = true;
    WorldState world;
    world.agents = {discBot(0.0, k_bot)};
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);
    std::optional<std::uint64_t> const round =
        fireOnce(k_bot, Vec3Point<ExactLength>{0 * mm, 0 * mm, 400'000 * mm});
    ASSERT_TRUE(round.has_value()) << "test setup: nobody fired";
    ASSERT_TRUE(until([&] {
        return std::ranges::any_of(m_link->events_sent, [&](auto const& batch) {
            return m_link->acked_past_a_gap.contains(batch.first) &&
                   std::ranges::any_of(batch.second, [&](NetGameEvent const& e) {
                       return e.kind == NetEventKind::k_fire && e.projectile_id == *round;
                   });
        });
    })) << "test setup: the shot was never acked";
    auto const shows_the_round = [&] {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.projectiles,
                                   [&](auto const& p) { return p.spawn.id == *round; }) ||
               std::ranges::any_of(*v.ended_rounds, [&](auto const& r) { return r.id == *round; });
    };

    ASSERT_TRUE(m_link->sendSpoiledWelcome(epoch)) << "test setup: no Welcome of the stream";
    run(milliseconds(50));
    EXPECT_FALSE(shows_the_round()) << "it plays on a Welcome that does not decode";
    // A Hello would restart the stream, which drops what is kept.
    ASSERT_EQ(m_link->hellos.size(), hellos) << "test setup: too slow";
    m_link->release();
    EXPECT_TRUE(until(shows_the_round)) << "the shot was lost";
}

// Without a client no outage is declared: the wait stays one Hello episode, with one nonce.
TEST_F(ClientMapWaitTest, ASilentHostDuringTheWaitIsNoOutage) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
    m_link->loss_percent = 100;
    run(k_past_an_outage);
    ASSERT_GT(m_link->nonces.size(), seen + 1) << "it stopped asking";
    for (std::size_t i = seen; i < m_link->nonces.size(); ++i) {
        EXPECT_EQ(m_link->nonces[i], m_link->nonces[seen]) << "Hello " << i;
    }
    m_link->loss_percent = 0;
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

TEST_F(ClientMapWaitTest, TheWaitCountsFromTheEndOfASlowLoad) {
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    Clock::time_point loaded;
    ASSERT_NO_FATAL_FAILURE(changeToASlowMap(loaded));
    ASSERT_NO_FATAL_FAILURE(expectHelloAfter(loaded, seen));
    m_link->release();
    expectItSpawnsOnTheNewMap();
}

TEST_F(ClientMapWaitTest, ASlowLoadWithTheWelcomeAlreadyInTheSocketSendsNoHello) {
    std::size_t const seen = m_link->hellos.size();
    Clock::time_point loaded;
    ASSERT_NO_FATAL_FAILURE(changeToASlowMap(loaded));
    run(k_hello_by);
    EXPECT_EQ(m_link->hellos.size(), seen);
    expectItSpawnsOnTheNewMap();
    EXPECT_EQ(m_link->hellos.size(), seen);
}

// A Hello of the wait would restart the stream, which ends the admin hold (game_host.hpp).
TEST_F(ClientMapWaitTest, AnAdminWithoutAnAgentIdStaysAdminWhenTheWelcomeIsLate) {
    m_chat.publish(ChatRequest{/*request_id=*/1, ChatScope::k_all, "/admin " + k_password});
    ASSERT_TRUE(until([&] { return showsLine("you are admin"); })) << "test setup: no admin";
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    run(milliseconds(200));
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    m_link->release();
    run(k_hello_by);
    EXPECT_EQ(m_link->hellos.size(), seen);
    expectItSpawnsOnTheNewMap();
    ASSERT_EQ(m_host->clientIds().size(), 1u);
    EXPECT_TRUE(m_host->isAdmin(m_host->clientIds().front()));
}

// The shots reach the client ahead of the Welcome of their world; it must not lose them. The bots
// stop firing before the Welcome is let through, so no later event can stand in for an early one.
TEST_F(ClientMapWaitTest, ShotsFiredBeforeALateWelcomeAreSeenAfterItOverALossyLink) {
    constexpr std::uint64_t k_bot = 100;
    constexpr int k_bots = 4;
    WorldState world;
    for (int i = 0; i < k_bots; ++i) {
        world.agents.push_back(discBot(5'000.0 * i, k_bot + static_cast<std::uint64_t>(i)));
    }
    m_link->loss_percent = 10;
    m_link->hold = true;
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);

    std::set<std::uint64_t> fired;
    std::set<std::uint64_t> seen;
    auto const note = [&] {
        for (NetGameEvent const& e : toNetEvents(m_host->events())) {
            if (e.kind == NetEventKind::k_fire) fired.insert(e.projectile_id);
        }
        SessionView const v = m_view.read();
        if (v.session.map_name != k_new_map) return;
        for (ProjectileState const& p : *v.projectiles) seen.insert(p.spawn.id);
        for (EndedRound const& r : *v.ended_rounds) seen.insert(r.id);
    };
    for (int i = 0; i < k_bots; ++i) {
        PlayerInputState shoot;
        shoot.intents.select_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        shoot.controls.fire_held = true;
        shoot.intents.fire_pressed = true;
        // Upwards, so nobody is hit and the discs fly on.
        shoot.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(5'000 * i), 0 * mm,
                                                           exactLengthFromMm(400'000)};
        m_host->setBotInput(k_bot + static_cast<std::uint64_t>(i), shoot);
    }
    for (int t = 0; t < 25; ++t) {
        step();
        note();
    }
    for (int i = 0; i < k_bots; ++i) {
        m_host->setBotInput(k_bot + static_cast<std::uint64_t>(i), PlayerInputState{});
    }
    ASSERT_FALSE(fired.empty()) << "test setup: nobody fired";
    ASSERT_GT(m_link->heldCount(), 0u) << "test setup: the Welcome was held back";
    ASSERT_FALSE(m_link->fires_past_the_welcome.empty()) << "test setup: no shot overtook it";
    EXPECT_TRUE(seen.empty()) << "the client has no Welcome yet";

    m_link->release();
    EXPECT_TRUE(until([&] {
        note();
        return std::ranges::includes(seen, fired);
    })) << seen.size()
        << " rounds seen of " << fired.size();
}

// The new world's plain Welcome arrives and the client plays on in it; its session info comes only
// later through the stream. A round ends before that and its k_fire comes after: the end is
// remembered, so the round never flies. The control run loses the end too and shows that the round
// would fly on without it.
TEST_F(ClientMapWaitTest, AnEndThatOvertakesItsShotOnANewMapStillEndsTheRound) {
    constexpr std::uint64_t k_shooter = 100;
    constexpr std::uint64_t k_target = 101;
    for (bool const loses_the_end : {true, false}) {
        SCOPED_TRACE(loses_the_end ? "control: the end is lost" : "the end arrives");
        // Each run is a map change of its own, to a map the client does not have yet.
        std::string const stem = k_new_stem + (loses_the_end ? "_control" : "");
        std::string const file = "maps/" + stem + ".map.ubd";
        bool loses_the_welcome = true;
        bool loses_the_fire = true;
        m_link->events_sent.clear();
        m_link->loses = [&](Bytes const& message, bool bundled) {
            if (carries(message, MessageType::k_session_info)) return loses_the_welcome;
            if (carries(message, MessageType::k_welcome)) return bundled && loses_the_welcome;
            if (!carries(message, MessageType::k_game_events)) return false;
            return std::ranges::any_of(decodeGameEvents(message), [&](NetGameEvent const& e) {
                return e.kind == NetEventKind::k_fire ? loses_the_fire : loses_the_end;
            });
        };
        WorldState world;
        world.agents = {discBot(0.0, k_shooter), discBot(30'000.0, k_target)};
        saveMap(m_map, file);
        std::size_t const hellos = m_link->hellos.size();
        m_host->changeMap(stem, m_map, world);

        std::optional<std::uint64_t> const round =
            fireOnce(k_shooter, Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 1'000 * mm});
        ASSERT_TRUE(round.has_value()) << "test setup: nobody fired";
        auto const ends_it = [&](NetGameEvent const& e) {
            return e.projectile_id == *round &&
                   (e.kind == NetEventKind::k_explosion || e.kind == NetEventKind::k_despawn);
        };
        ASSERT_TRUE(until([&] {
            return std::ranges::any_of(toNetEvents(m_host->events()), ends_it);
        })) << "test setup: the round never ended";
        run(milliseconds(100));
        bool const end_sent = std::ranges::any_of(m_link->events_sent, [&](auto const& batch) {
            return std::ranges::any_of(batch.second, ends_it);
        });
        ASSERT_EQ(end_sent, !loses_the_end) << "test setup";
        ASSERT_NE(m_view.read().session.map_name, file) << "test setup: the session info is late";

        loses_the_welcome = false;
        ASSERT_TRUE(until([&] {
            SessionView const v = m_view.read();
            return v.session.map_name == file && v.others->size() == 2;
        })) << "the client never got onto the new map";
        ASSERT_EQ(m_link->hellos.size(), hellos) << "test setup: the stream started over";

        loses_the_fire = false;
        bool flew = false;
        auto const note = [&] {
            SessionView const v = m_view.read();
            flew |= std::ranges::any_of(
                *v.projectiles, [&](ProjectileState const& p) { return p.spawn.id == *round; });
        };
        auto const fire_acked = [&] {
            note();
            return std::ranges::any_of(m_link->events_sent, [&](auto const& batch) {
                return batch.first <= m_link->acked &&
                       std::ranges::any_of(batch.second, [&](NetGameEvent const& e) {
                           return e.kind == NetEventKind::k_fire && e.projectile_id == *round;
                       });
            });
        };
        if (loses_the_end) {
            // The lost end keeps the ack below it, so the round itself is the sign.
            EXPECT_TRUE(until([&] {
                note();
                return flew;
            })) << "test setup: the round is gone without its end too";
        } else {
            ASSERT_TRUE(until(fire_acked)) << "test setup: the k_fire never arrived";
            for (int t = 0; t < 30; ++t) {
                step();
                note();
            }
            EXPECT_FALSE(flew) << "the round flew on past its end";
        }
        m_link->loses = nullptr;
        run(milliseconds(100));
    }
}

// The new host runs under the generation the client held before the change, and its clock starts
// over: its snapshots are older than those the client had from the old host.
TEST_F(ClientMapWaitTest, SmokeAHostThatRestartsDuringTheWaitIsSeenMovingAtOnce) {
    constexpr std::uint64_t k_mover = 100;
    ASSERT_EQ(m_host->mapGeneration(), 0U);
    while (m_host->state().tick < tickFromNanos(400 * k_physics_tick_ns)) step();
    TickPoint const old_tick = m_host->state().tick;

    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
    ASSERT_GT(m_link->heldCount(), 0U) << "test setup: the Welcome was held back";
    m_link->discard();
    m_link->named_snapshots.clear();
    std::set<std::int64_t> sent_snapshots;
    m_link->loses = [&](Bytes const& message, bool) {
        if (carries(message, MessageType::k_snapshot_part)) {
            sent_snapshots.insert(decodeSnapshotPartHeader(message).tick_ns);
        }
        return false;
    };

    WorldState world;
    world.agents = {makeAgent(0.0, 0.0, k_mover)};
    m_host.emplace(
        m_map, world, &*m_link,
        [this](Loadout const& l, double x, double y) {
            return makeSpawnState(m_map, x, y, l, 0 * ns);
        },
        256, 5);
    m_host->configureServerInfo("test", k_new_map, 8, /*local_player_is_playing=*/false);
    ASSERT_EQ(m_host->mapGeneration(), 0U);

    auto const shown_at = [&]() -> std::optional<Vec3Point<ExactLength>> {
        SessionView const v = m_view.read();
        if (v.session.map_name != k_new_map) return std::nullopt;
        for (PlayerState const& a : *v.others) {
            if (a.spawn.agent_id == k_mover) return a.live.body.position;
        }
        return std::nullopt;
    };
    ASSERT_TRUE(until([&] { return shown_at().has_value(); }))
        << "the client never showed the new host's agent";
    // It starts to walk only now, so nothing in the Welcome's world makes it move.
    Vec3Point<ExactLength> const start = *shown_at();
    PlayerInputState walk;
    walk.controls.move_right = true;
    m_host->setBotInput(k_mover, walk);
    auto const moved = [&](Vec3Point<ExactLength> const& p) {
        return p.x - start.x > 1'000 * mm || start.x - p.x > 1'000 * mm;
    };
    EXPECT_TRUE(until([&] {
        std::optional<Vec3Point<ExactLength>> const at = shown_at();
        return (at && moved(*at)) || m_host->state().tick >= old_tick;
    }));
    EXPECT_LT(m_host->state().tick, old_tick) << "it stood still until the old host's tick";
    ASSERT_FALSE(m_link->named_snapshots.empty()) << "it acks no snapshot of the new host";
    for (std::int64_t const tick : m_link->named_snapshots) {
        EXPECT_TRUE(sent_snapshots.contains(tick)) << tick << " is no snapshot of the new host";
    }
    m_link->loses = nullptr;
}

class WelcomeFirstJoinTest : public ClientMapWaitTest {
   protected:
    WelcomeFirstJoinTest() { joinTheNewMapWelcomeFirst(); }
};

TEST_F(WelcomeFirstJoinTest, AJoinThatMeetsTheWelcomeBeforeTheSessionInfoPlaysOnItsMap) {
    ASSERT_EQ(m_link->infos_swapped, 1) << "test setup";
    expectItSpawnsOnTheNewMap();
    for (std::optional<std::uint32_t> const& nonce : m_link->nonces) {
        EXPECT_EQ(nonce, m_link->nonces.front()) << "it had to join again";
    }
}

// --- a map the client cannot load ---

// Which of the two messages that name the map reaches the client; the other one is lost.
enum class NamedBy : std::uint8_t { k_session_info, k_welcome };

std::string nameOf(::testing::TestParamInfo<NamedBy> const& param) {
    return param.param == NamedBy::k_welcome ? "Welcome" : "SessionInfo";
}

// The client has no file of the new map.
template <typename Base>
class MissingMap : public Base, public ::testing::WithParamInterface<NamedBy> {
   protected:
    // From here on only the message GetParam() names gets through.
    void loseTheOtherMessage() {
        MessageType const lost =
            GetParam() == NamedBy::k_welcome ? MessageType::k_session_info : MessageType::k_welcome;
        this->m_link->loses = [lost](Bytes const& message, bool) { return carries(message, lost); };
    }
    void changeToTheMissingMap() {
        ASSERT_FALSE(std::filesystem::exists(k_new_map)) << "test setup";
        this->m_host->changeMap(k_new_stem, this->m_map, WorldState{});
    }
};

using MissingMapChangeTest = MissingMap<ClientMapWaitTest>;

TEST_F(ClientMapWaitTest, SmokeAMapChangeToAMapWithoutAFileEndsTheSession) {
    expectItSpawns();
    ASSERT_FALSE(std::filesystem::exists(k_new_map)) << "test setup";
    m_host->changeMap(k_new_stem, m_map, WorldState{});
    ASSERT_NO_FATAL_FAILURE(expectItLeavesForWantOfTheNewMap());
    EXPECT_TRUE(m_view.read().connect.connected) << "a session ended, not a join";
}

TEST_P(MissingMapChangeTest, EitherMessageThatNamesTheMapEndsTheSession) {
    expectItSpawns();
    loseTheOtherMessage();
    ASSERT_NO_FATAL_FAILURE(changeToTheMissingMap());
    expectItLeavesForWantOfTheNewMap();
}

INSTANTIATE_TEST_SUITE_P(NamedBy, MissingMapChangeTest,
                         ::testing::Values(NamedBy::k_session_info, NamedBy::k_welcome), nameOf);

TEST_F(ClientMapWaitTest, AMapFileThatDoesNotDecodeEndsTheSession) {
    std::ofstream(k_new_map, std::ios::binary) << "this is no map";
    ASSERT_THROW((void)loadMap(k_new_map), std::runtime_error) << "test setup";
    m_host->changeMap(k_new_stem, m_map, WorldState{});
    expectItLeavesForWantOfTheNewMap();
}

// The host is on the missing map before the client says Hello.
class MissingMapJoinTest : public MissingMap<ClientMapWaitTest> {
   protected:
    MissingMapJoinTest() {
        m_waits_for_the_join = false;
        m_before_the_join = [this] {
            changeToTheMissingMap();
            loseTheOtherMessage();
        };
    }
};

TEST_P(MissingMapJoinTest, TheClientLeaves) { expectItLeavesForWantOfTheNewMap(); }

INSTANTIATE_TEST_SUITE_P(NamedBy, MissingMapJoinTest,
                         ::testing::Values(NamedBy::k_session_info, NamedBy::k_welcome), nameOf);

// The handshake ends on a map the client has; the session info right behind it, in the same batch,
// names the missing one. The Welcome of that map is lost.
class MissingMapBehindTheWelcomeTest : public ClientMapWaitTest {
   protected:
    MissingMapBehindTheWelcomeTest() {
        m_waits_for_the_join = false;
        behindTheHandshakesWelcome([this] {
            m_link->loses = [](Bytes const& message, bool) {
                return carries(message, MessageType::k_welcome) &&
                       decodeWelcomeMapGeneration(message) == 1;
            };
            m_host->changeMap(k_new_stem, m_map, WorldState{});
        });
    }
};

TEST_F(MissingMapBehindTheWelcomeTest, TheClientLeaves) {
    ASSERT_NO_FATAL_FAILURE(expectItLeavesForWantOfTheNewMap());
    EXPECT_EQ(m_host->mapGeneration(), 1U) << "test setup";
    EXPECT_TRUE(m_view.read().connect.connected) << "test setup: the handshake's Welcome came";
}

using MissingMapReconnectTest = MissingMap<ClientMapWaitTest>;

TEST_P(MissingMapReconnectTest, AHostThatComesBackOnAMapWithoutAFileIsLeft) {
    expectItSpawns();
    ASSERT_NO_FATAL_FAILURE(cutTheLinkUntilItSaysHello());
    restartTheHostOnTheNewMap();
    loseTheOtherMessage();
    m_link->loss_percent = 0;
    expectItLeavesForWantOfTheNewMap();
}

INSTANTIATE_TEST_SUITE_P(NamedBy, MissingMapReconnectTest,
                         ::testing::Values(NamedBy::k_session_info, NamedBy::k_welcome), nameOf);

// --- what arrives in one batch behind the handshake's Welcome ---

class MapChangeBehindTheWelcomeTest : public ClientMapWaitTest {
   protected:
    MapChangeBehindTheWelcomeTest() {
        behindTheHandshakesWelcome([this] { changeToASmallMap(); });
    }
};

TEST_F(MapChangeBehindTheWelcomeTest, TheClientJoinsOnTheNewMap) {
    ASSERT_EQ(m_host->mapGeneration(), 1U) << "test setup";
    expectItSpawnsOnTheNewMap();
}

class LostMapChangeBehindTheWelcomeTest : public ClientMapWaitTest {
   protected:
    LostMapChangeBehindTheWelcomeTest() {
        behindTheHandshakesWelcome([this] {
            m_hellos = m_link->hellos.size();
            // The new map's Welcome, plain and in the stream, until the client asks again.
            m_link->loses = [this](Bytes const& message, bool) {
                return carries(message, MessageType::k_welcome) &&
                       decodeWelcomeMapGeneration(message) == 1 &&
                       m_link->nonces.back() == m_link->nonces.front();
            };
            changeToASmallMap();
        });
    }
    std::size_t m_hellos = 0;
};

TEST_F(LostMapChangeBehindTheWelcomeTest, TheClientAsksAgainAndJoinsOnTheNewMap) {
    ASSERT_EQ(m_host->mapGeneration(), 1U) << "test setup";
    ASSERT_TRUE(until([&] { return m_link->nonces.back() != m_link->nonces.front(); }))
        << "it never said Hello for the new map";
    EXPECT_GT(m_link->hellos.size(), m_hellos);
    expectItSpawnsOnTheNewMap();
}

// Everything that comes again later is lost from then on, so a view that shows it has it from the
// batch of the Welcome.
class ListsBehindTheWelcomeTest : public ClientMapWaitTest {
   protected:
    static constexpr std::uint64_t k_marked = 4242;
    static constexpr std::string_view k_line = "behind the welcome";

    ListsBehindTheWelcomeTest() {
        behindTheHandshakesWelcome([this] {
            SpawnMarkerEntryData entry;
            entry.agent_id = k_marked;
            m_link->sendTo(*m_link->welcomed,
                           encodeSpawnMarkerBatches(std::span(&entry, 1), /*set=*/1000).front());
            ChatLine line;
            line.text = k_line;
            m_link->sendTo(*m_link->welcomed, encodeChatLine(line));
            m_link->loses = [](Bytes const& message, bool) {
                return std::ranges::any_of(
                    k_repeated, [&](MessageType type) { return carries(message, type); });
            };
        });
        m_before_the_join = [this] {
            m_link->queues = true;
            AgentIdentity identity;
            identity.name = "lister";
            m_host->setBotIdentity(m_host->addBot(makeAgent(5'000.0, 0.0)), identity);
        };
    }
    static constexpr std::array k_repeated = {
        MessageType::k_roster_batch, MessageType::k_spectators, MessageType::k_spawn_markers_batch,
        MessageType::k_match_state};
};

TEST_F(ListsBehindTheWelcomeTest, TheyAreInTheViewWithoutARepeat) {
    EXPECT_TRUE(until([&] { return !m_view.read().roster->empty(); })) << "no roster";
    EXPECT_TRUE(until([&] { return m_view.read().spectators->total > 0; })) << "no spectators";
    EXPECT_TRUE(until([&] { return !m_view.read().spawn_markers->empty(); })) << "no markers";
    EXPECT_TRUE(until([&] { return m_view.read().match.mode_announced; })) << "no match state";
    SessionView const v = m_view.read();
    ASSERT_EQ(v.roster->size(), 1U);
    EXPECT_EQ(v.roster->front().name, "lister");
    ASSERT_EQ(v.spawn_markers->size(), 1U);
    EXPECT_EQ(v.spawn_markers->front().agent_id, k_marked);
}

// --- a team picked before a map change ---

class TeamMapWaitTest : public ClientMapWaitTest {
   protected:
    TeamMapWaitTest() {
        m_before_the_join = [this] { setTeamRules(); };
    }
    void setTeamRules() {
        ModeRules rules = rulesFor(ModeKind::k_tdm);
        rules.warmup_s = 600;  // no phase change in the test
        m_host->setModeRules(rules);
    }
    // The client picks team 2, then loses the host, which comes back on the new map; no session
    // info gets through from there on, and no pick has come since.
    void pickThenReconnectToTheNewMap() {
        m_team.publish(TeamRequest{.request_id = 1, .team_id = 2});
        ASSERT_TRUE(until([&] { return !m_link->team_requests.empty(); })) << "test setup: no pick";
        ASSERT_NO_FATAL_FAILURE(cutTheLinkUntilItSaysHello());
        m_link->team_requests.clear();
        restartTheHostOnTheNewMap();
        setTeamRules();
        m_link->loses = [](Bytes const& message, bool) {
            return carries(message, MessageType::k_session_info);
        };
        m_link->loss_percent = 0;
    }
};

// The host restarts while the client waits for a map's Welcome, so nobody there knows the pick.
TEST_F(TeamMapWaitTest, AHelloOfTheWaitAnsweredWithoutAnAgentIdRepeatsThePick) {
    m_team.publish(TeamRequest{.request_id = 1, .team_id = 2});
    ASSERT_TRUE(until([&] { return !m_link->team_requests.empty(); })) << "test setup: no pick";
    std::size_t const seen = m_link->hellos.size();
    m_link->hold = true;
    changeToASmallMap();
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > seen; })) << "no Hello at all";
    m_link->discard();
    restartTheHostOnTheNewMap();
    setTeamRules();

    ASSERT_TRUE(until([&] { return m_link->team_requests.contains(*m_link->nonces.back()); }))
        << "the client repeated no pick";
    ASSERT_NE(m_link->nonces.back(), m_link->nonces.front()) << "test setup";
    TeamRequestData const repeated = m_link->team_requests.at(*m_link->nonces.back());
    EXPECT_EQ(repeated.kind, TeamRequestKind::k_join_team);
    EXPECT_EQ(repeated.team_id, 2);
    expectItSpawnsOnTheNewMap();
    EXPECT_EQ(m_view.read().local.state.spawn.team_id, 2);
}

// Only the Welcome of the restarted host names its map.
TEST_F(TeamMapWaitTest, AReconnectToAHostOnAMapTheClientHasRepeatsThePick) {
    saveMap(m_map, k_new_map);
    ASSERT_NO_FATAL_FAILURE(pickThenReconnectToTheNewMap());
    ASSERT_TRUE(until([&] { return !m_link->team_requests.empty(); })) << "no pick came again";
    EXPECT_EQ(m_link->team_requests.begin()->second.team_id, 2);
}

// The test above is the control.
TEST_F(TeamMapWaitTest, AReconnectToAHostOnAMissingMapRepeatsNoPick) {
    ASSERT_NO_FATAL_FAILURE(pickThenReconnectToTheNewMap());
    ASSERT_NO_FATAL_FAILURE(expectItLeavesForWantOfTheNewMap());
    EXPECT_TRUE(m_link->team_requests.empty()) << "it picked a team on its way out";
}

// --- a Welcome loads the map it names ---

// Two maps the client finds on its disk: "open", and "walled", the same with a wall far down the
// shooter's line of fire. A client that flies a round on "walled" sounds its blast at the wall.
class WalledMapClientTest : public ClientMapWaitTest {
   protected:
    static constexpr std::uint64_t k_shooter = 100;
    static constexpr std::uint64_t k_next_shooter = 101;
    static constexpr double k_wall_x_mm = 200'000.0;
    static constexpr double k_wall_half_x_mm = 1'000.0;
    std::string const m_open = "open";
    std::string const m_walled = "walled";

    WalledMapClientTest() {
        m_before_the_join = [this] { saveBothMaps(); };
    }
    void saveBothMaps() {
        for (std::string const& stem : {m_open, m_walled}) saveMap(mapOf(stem), fileOf(stem));
    }
    static std::string fileOf(std::string const& stem) { return "maps/" + stem + ".map.ubd"; }
    [[nodiscard]] GameMap mapOf(std::string const& stem) const {
        GameMap map = makeFlatMap();
        if (stem != m_walled) return map;
        StructurePrimitive wall;
        wall.kind = StructureKind::k_box;
        wall.center_x_mm = k_wall_x_mm;
        wall.half_x_mm = k_wall_half_x_mm;
        wall.half_y_mm = 50'000.0;
        wall.half_z_mm = 100'000.0;
        map.structures.push_back(wall);
        return map;
    }
    // A host of generation 0 on `stem` takes the place of the one there is.
    void startHostOn(std::string const& stem, std::uint64_t shooter) {
        WorldState world;
        world.agents = {discBot(0.0, shooter)};
        m_host.emplace(
            loadMap(fileOf(stem)), world, &*m_link,
            [this](Loadout const& l, double x, double y) {
                return makeSpawnState(m_map, x, y, l, 0 * ns);
            },
            256, 5);
        m_host->configureServerInfo("test", fileOf(stem), 8, /*local_player_is_playing=*/false);
    }
    void changeTo(std::string const& stem, std::uint64_t shooter) {
        WorldState world;
        world.agents = {discBot(0.0, shooter)};
        m_host->changeMap(stem, loadMap(fileOf(stem)), world);
    }
    [[nodiscard]] bool isOn(std::string const& stem, std::uint64_t shooter) const {
        return m_view.read().session.map_name == fileOf(stem) && showsAgent(shooter);
    }
    // `shooter` fires down the line of the wall, high enough to clear the ground.
    void fireAtTheWall(std::uint64_t shooter) {
        m_round = fireOnce(shooter, Vec3Point<ExactLength>{400'000 * mm, 0 * mm, 60'000 * mm});
        ASSERT_TRUE(m_round.has_value()) << "test setup: nobody fired";
    }
    [[nodiscard]] bool hostHasTheRound() const {
        return std::ranges::any_of(m_host->state().projectiles, [&](ProjectileState const& p) {
            return p.spawn.id == *m_round;
        });
    }
    [[nodiscard]] bool clientShowsTheRound() const { return shownX().has_value(); }
    [[nodiscard]] std::optional<double> shownX() const {
        SessionView const v = m_view.read();
        for (ProjectileState const& p : *v.projectiles) {
            if (p.spawn.id == *m_round) {
                return static_cast<double>(toMillimeters(p.live.position.x));
            }
        }
        return std::nullopt;
    }
    [[nodiscard]] bool showsItBeyondTheWall() const {
        return shownX().value_or(0.0) > k_wall_x_mm + (2 * k_wall_half_x_mm);
    }
    // Whether the client has sounded a blast of the round so far.
    bool heardItsBlast() {
        for (SoundEvent const& e : m_sounds.drain()) {
            m_heard |= e.kind == SoundKind::k_explosion && e.object_id == m_round;
        }
        return m_heard;
    }
    // Every session info is lost, and the Welcome in the reliable stream; the plain Welcome
    // arrives.
    void loseAllButThePlainWelcome() {
        m_link->loses = [](Bytes const& message, bool bundled) {
            return carries(message, MessageType::k_session_info) ||
                   (bundled && carries(message, MessageType::k_welcome));
        };
    }
    std::optional<std::uint64_t> m_round;
    bool m_heard = false;
};

TEST_F(WalledMapClientTest, SmokeAWelcomeAheadOfItsSessionInfoIsPlayedOnTheMapItNames) {
    changeTo(m_walled, k_shooter);
    ASSERT_TRUE(until([&] { return isOn(m_walled, k_shooter); })) << "test setup";
    std::size_t const hellos = m_link->hellos.size();
    loseAllButThePlainWelcome();
    changeTo(m_open, k_next_shooter);
    ASSERT_NO_FATAL_FAILURE(fireAtTheWall(k_next_shooter));
    EXPECT_TRUE(until([&] { return showsItBeyondTheWall() || heardItsBlast(); }));
    EXPECT_FALSE(heardItsBlast()) << "it flew into the wall of the map before";
    EXPECT_TRUE(showsItBeyondTheWall());
    ASSERT_TRUE(hostHasTheRound()) << "test setup: the round is over";
    ASSERT_EQ(m_view.read().session.map_name, fileOf(m_walled)) << "test setup: an info arrived";

    m_link->loses = nullptr;
    ASSERT_TRUE(until([&] { return isOn(m_open, k_next_shooter); })) << "the info never arrived";
    run(milliseconds(50));
    ASSERT_TRUE(hostHasTheRound()) << "test setup: the round is over";
    EXPECT_TRUE(clientShowsTheRound()) << "the session info dropped the client";
    EXPECT_FALSE(heardItsBlast());
    EXPECT_EQ(m_link->hellos.size(), hellos);
}

// Also the control of the test above: without the name the round meets the wall.
TEST_F(WalledMapClientTest, AWelcomeThatNamesNoMapKeepsTheLoadedOne) {
    changeTo(m_walled, k_shooter);
    ASSERT_TRUE(until([&] { return isOn(m_walled, k_shooter); })) << "test setup";
    loseAllButThePlainWelcome();
    m_link->strips_map_names = true;
    changeTo(m_open, k_next_shooter);
    ASSERT_NO_FATAL_FAILURE(fireAtTheWall(k_next_shooter));
    EXPECT_TRUE(until([&] { return showsItBeyondTheWall() || heardItsBlast(); }));
    EXPECT_TRUE(heardItsBlast());
    EXPECT_TRUE(hostHasTheRound()) << "test setup: the blast is the host's";
}

// The Welcome that answers a spawn request comes after the session info of the next map: until that
// map's own Welcome the old world plays on, on the old map.
TEST_F(WalledMapClientTest, ALateWelcomeOfTheOldWorldIsPlayedOnTheOldMap) {
    changeTo(m_open, k_shooter);
    ASSERT_TRUE(until([&] { return isOn(m_open, k_shooter); })) << "test setup";
    run(milliseconds(100));
    std::uint32_t const old_generation = m_host->mapGeneration();
    m_link->hold = true;
    requestABody(-30'000.0);
    ASSERT_TRUE(until([&] { return m_link->heldCount() > 0; })) << "test setup: no Welcome";
    ASSERT_NO_FATAL_FAILURE(fireAtTheWall(k_shooter));
    ASSERT_TRUE(until([&] { return clientShowsTheRound(); })) << "test setup";

    std::size_t const hellos = m_link->hellos.size();
    auto const changed = Clock::now();
    changeTo(m_walled, k_next_shooter);
    ASSERT_TRUE(until([&] { return m_view.read().session.map_name == fileOf(m_walled); }));
    m_link->loses = [](Bytes const& message, bool) {
        return carries(message, MessageType::k_session_info);
    };
    run(milliseconds(50));
    ASSERT_FALSE(clientShowsTheRound()) << "test setup: the session info drops the client";
    m_link->releaseWelcomesOf(old_generation);
    ASSERT_LT(Clock::now() - changed, k_no_hello_before) << "test setup: too slow";

    EXPECT_TRUE(until([&] { return showsItBeyondTheWall() || heardItsBlast(); }))
        << "the old world does not play on";
    EXPECT_FALSE(heardItsBlast()) << "it flew into the wall of the next map";
    ASSERT_EQ(m_link->hellos.size(), hellos) << "test setup: the old Welcome came too late";

    m_link->loses = nullptr;
    m_link->release();
    EXPECT_TRUE(until([&] { return isOn(m_walled, k_next_shooter) && !clientShowsTheRound(); }))
        << "the client never got onto the next map";
}

class RestartedHostClientTest : public WalledMapClientTest {
   protected:
    RestartedHostClientTest() {
        m_before_the_join = [this] {
            saveBothMaps();
            startHostOn(m_walled, k_shooter);
        };
    }
};

// Both hosts count from generation 0, so only the name tells the maps apart.
TEST_F(RestartedHostClientTest, AHostThatComesBackOnAnotherMapIsPlayedOnThatMap) {
    ASSERT_TRUE(until([&] { return isOn(m_walled, k_shooter); })) << "test setup";
    std::size_t const hellos = m_link->hellos.size();
    m_link->loses = [](Bytes const&, bool) { return true; };
    m_link->loss_percent = 100;
    ASSERT_TRUE(until([&] { return m_link->hellos.size() > hellos; })) << "no outage declared";

    ASSERT_EQ(m_host->mapGeneration(), 0U);
    startHostOn(m_open, k_next_shooter);
    ASSERT_EQ(m_host->mapGeneration(), 0U);
    loseAllButThePlainWelcome();
    m_link->loss_percent = 0;
    ASSERT_TRUE(until([&] { return showsAgent(k_next_shooter); })) << "it never reconnected";
    ASSERT_NO_FATAL_FAILURE(fireAtTheWall(k_next_shooter));
    EXPECT_TRUE(until([&] { return showsItBeyondTheWall() || heardItsBlast(); }));
    EXPECT_FALSE(heardItsBlast()) << "it flew into the wall of the map before";
    EXPECT_TRUE(hostHasTheRound()) << "test setup: the round is over";
    EXPECT_EQ(m_view.read().session.map_name, fileOf(m_walled)) << "test setup: an info arrived";
}

// --- one sound per blast ---

class RemoteBlastClientTest : public ClientMapWaitTest {
   protected:
    static constexpr std::uint64_t k_shooter = 100;
    RemoteBlastClientTest() { m_start_world.agents = {discBot(0.0, k_shooter)}; }

    // How many blasts of one round the client sounds. The round ends on the ground, away from
    // every agent, so the client's own flight of it detonates too.
    int blastSoundsOfOneRound() {
        std::optional<std::uint64_t> const round =
            fireOnce(k_shooter, Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 0 * mm});
        EXPECT_TRUE(round.has_value()) << "test setup: nobody fired";
        int sounds = 0;
        auto const listen = [&] {
            for (SoundEvent const& e : m_sounds.drain()) {
                if (e.kind == SoundKind::k_explosion && e.object_id == round) ++sounds;
            }
            return sounds > 0;
        };
        EXPECT_TRUE(until(listen)) << "the blast was never heard";
        for (int t = 0; t < 50; ++t) {
            step();
            (void)listen();
        }
        return sounds;
    }
};

TEST_F(RemoteBlastClientTest, ABlastTheClientForeseesSoundsOnce) {
    EXPECT_EQ(blastSoundsOfOneRound(), 1);
}

// The client learns of the shot and of its blast at once: the blast sounds from the server's
// event, and the flight the client then catches up with detonates as well.
TEST_F(RemoteBlastClientTest, ABlastThatArrivesWithItsShotSoundsOnce) {
    m_link->gathers = [](NetGameEvent const& e) { return e.owner == k_shooter; };
    EXPECT_EQ(blastSoundsOfOneRound(), 1);
    EXPECT_FALSE(m_link->gathers) << "test setup: the shot and its blast did not come together";
}

// --- a join while a round flies ---

class LateJoinClientTest : public ClientMapWaitTest {
   protected:
    static constexpr std::uint64_t k_shooter = 100;
    LateJoinClientTest() {
        m_start_world.agents = {discBot(30'000.0, k_shooter)};
        m_before_the_join = [this] {
            // Upwards, so the disc hits nothing.
            m_round =
                fireOnce(k_shooter, Vec3Point<ExactLength>{30'000 * mm, 0 * mm, 400'000 * mm});
            // Its k_fire is over before the client says Hello.
            run(milliseconds(100));
        };
    }
    [[nodiscard]] bool hostHasTheRound() const {
        return std::ranges::any_of(m_host->state().projectiles, [&](ProjectileState const& p) {
            return p.spawn.id == *m_round;
        });
    }
    [[nodiscard]] bool clientShowsTheRound() const {
        SessionView const v = m_view.read();
        return std::ranges::any_of(
            *v.projectiles, [&](ProjectileState const& p) { return p.spawn.id == *m_round; });
    }
    std::optional<std::uint64_t> m_round;
};

// Only a round listing can tell the client of the round, and its first spawn must not drop it.
TEST_F(LateJoinClientTest, ARoundFiredBeforeTheJoinIsShownAndSurvivesTheFirstSpawn) {
    ASSERT_TRUE(m_round.has_value()) << "test setup: nobody fired";
    EXPECT_TRUE(until([&] { return clientShowsTheRound(); }, milliseconds(1000)))
        << "the client never learned of the round";
    ASSERT_FALSE(m_view.read().local.has_body) << "test setup: spawned too early";

    expectItSpawns();
    run(milliseconds(200));
    ASSERT_TRUE(hostHasTheRound()) << "test setup: the round is over";
    EXPECT_TRUE(clientShowsTheRound()) << "the first spawn dropped the round";
}

class MisdatedListingClientTest : public LateJoinClientTest {
   protected:
    MisdatedListingClientTest() {
        m_before_the_join = [this, fire = m_before_the_join] {
            fire();
            m_link->misdates_listings = true;
        };
    }
};

// The test above is the control: the same round shows from a listing of the held generation.
TEST_F(MisdatedListingClientTest, AListingOfAnotherMapGenerationIsDropped) {
    ASSERT_TRUE(m_round.has_value()) << "test setup: nobody fired";
    ASSERT_TRUE(until([&] {
        return !m_link->misdated.empty() && *m_link->misdated.begin() <= m_link->acked;
    })) << "test setup: the listing never arrived";
    for (int t = 0; t < 30; ++t) {
        step();
        ASSERT_FALSE(clientShowsTheRound());
    }
    EXPECT_TRUE(hostHasTheRound()) << "test setup: the round is over";
}

// --- a stalled uplink ---

// Discs of an absent agent, all of one age, that meet in pairs high up, one pair every 10 ticks: no
// client foresees their end, since it flies each round by itself.
class MeetingDiscsClientTest : public ClientMapWaitTest {
   protected:
    MeetingDiscsClientTest() {
        for (std::int64_t ticks = 100; ticks <= 500; ticks += 10) {
            addMeetingDiscs(m_start_world, ticks);
        }
    }
    [[nodiscard]] std::set<std::uint64_t> hostRounds() const {
        std::set<std::uint64_t> out;
        for (ProjectileState const& p : m_host->state().projectiles) out.insert(p.spawn.id);
        return out;
    }
    [[nodiscard]] std::set<std::uint64_t> shownRounds() const {
        std::set<std::uint64_t> out;
        SessionView const v = m_view.read();
        for (ProjectileState const& p : *v.projectiles) out.insert(p.spawn.id);
        return out;
    }
    static std::set<std::uint64_t> common(std::set<std::uint64_t> const& a,
                                          std::set<std::uint64_t> const& b) {
        std::set<std::uint64_t> out;
        std::ranges::set_intersection(a, b, std::inserter(out, out.end()));
        return out;
    }
};

TEST_F(MeetingDiscsClientTest, AListingEndsTheRoundsWhoseEndsAStalledUplinkCost) {
    expectItSpawns();
    ASSERT_TRUE(until([&] { return !common(shownRounds(), hostRounds()).empty(); }))
        << "test setup: the client shows no disc";
    std::size_t const hellos = m_link->hellos.size();

    // Nothing is acked, so the lines fill the host's outbox until it sheds events.
    m_link->loses_uplink = true;
    TickPoint const stalled = m_host->state().tick;
    std::uint64_t const shed = m_host->gameEventBatchesShed();
    auto const fill = [&] {
        for (int line = 0; line < 6; ++line) m_host->postLocalChat(ChatScope::k_all, "filler");
        step();
    };
    for (int t = 0; t < k_client_timeout_ticks / 2 && m_host->gameEventBatchesShed() == shed; ++t) {
        fill();
    }
    ASSERT_GT(m_host->gameEventBatchesShed(), shed) << "test setup: no event was shed";
    std::set<std::uint64_t> const before = hostRounds();
    for (int t = 0; t < 40; ++t) step();
    std::set<std::uint64_t> const after = hostRounds();
    std::set<std::uint64_t> lost_ends;
    std::ranges::set_difference(before, after, std::inserter(lost_ends, lost_ends.end()));
    lost_ends = common(lost_ends, shownRounds());
    ASSERT_FALSE(lost_ends.empty()) << "the client shows no disc the host no longer has";
    ASSERT_LT(m_host->state().tick - stalled, k_client_timeout_ticks * k_physics_tick_ns * ns)
        << "test setup: the host let the client go";

    m_link->loses_uplink = false;
    EXPECT_TRUE(until([&] { return common(shownRounds(), lost_ends).empty(); }))
        << common(shownRounds(), lost_ends).size() << " ended discs fly on";
    EXPECT_FALSE(common(shownRounds(), hostRounds()).empty())
        << "no disc of the same age is left: the ended ones only ran out of lifetime";
    EXPECT_EQ(m_link->hellos.size(), hellos) << "test setup: the stream started over";
    EXPECT_EQ(m_host->joinerCount(), 1U);
}

// --- recording ---

// Stops `client` and returns the files in `directory`.
std::vector<replay::DecodedReplay> filesOf(std::jthread& client, std::string const& directory) {
    client = {};
    std::vector<replay::DecodedReplay> out;
    for (auto const& entry : std::filesystem::directory_iterator(directory)) {
        std::ifstream in(entry.path(), std::ios::binary);
        std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                      std::istreambuf_iterator<char>()};
        out.push_back(replay::decodeReplay(std::as_bytes(std::span<char const>(chars))));
    }
    return out;
}

class RecordedClientMapWaitTest : public ClientMapWaitTest {
   protected:
    RecordedClientMapWaitTest() {
        m_replay_settings.record_on_start = true;
        m_replay_settings.directory = "recordings";
    }
    // Stops the client and returns its files.
    std::vector<replay::DecodedReplay> allFiles() {
        return filesOf(m_client, m_replay_settings.directory);
    }
    // The same, one per map, by map stem.
    std::map<std::string, replay::DecodedReplay> files() {
        std::map<std::string, replay::DecodedReplay> out;
        for (replay::DecodedReplay& file : allFiles()) {
            std::string const stem = file.header.map_stem;
            EXPECT_TRUE(out.emplace(stem, std::move(file)).second) << "two files of " << stem;
        }
        return out;
    }
};

// How many records of `file` hold the k_fire of `round`.
std::ptrdiff_t recordsOfTheFire(replay::DecodedReplay const& file, std::uint64_t round) {
    return std::ranges::count_if(file.records, [&](replay::Record const& r) {
        return r.kind == replay::RecordKind::k_message &&
               carries(r.payload, MessageType::k_game_events) &&
               std::ranges::any_of(decodeGameEvents(r.payload), [&](NetGameEvent const& e) {
                   return e.kind == NetEventKind::k_fire && e.projectile_id == round;
               });
    });
}

// The shot reaches the client while it still records the old map.
TEST_F(RecordedClientMapWaitTest, AnEarlyShotIsRecordedOnceAndOnlyInTheNewMapsFile) {
    constexpr std::uint64_t k_shooter = 100;
    m_link->loses = [](Bytes const& message, bool) {
        return carries(message, MessageType::k_session_info) ||
               carries(message, MessageType::k_welcome);
    };
    WorldState world;
    world.agents = {discBot(0.0, k_shooter)};
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);
    std::optional<std::uint64_t> const round =
        fireOnce(k_shooter, Vec3Point<ExactLength>{0 * mm, 0 * mm, 400'000 * mm});
    ASSERT_TRUE(round.has_value()) << "test setup: nobody fired";
    run(milliseconds(200));
    ASSERT_TRUE(std::ranges::any_of(m_link->events_sent, [&](auto const& batch) {
        return std::ranges::any_of(batch.second, [&](NetGameEvent const& e) {
            return e.kind == NetEventKind::k_fire && e.projectile_id == *round;
        });
    })) << "test setup: the shot never went out ahead of the Welcome";

    m_link->loses = nullptr;
    ASSERT_TRUE(until([&] {
        SessionView const v = m_view.read();
        return v.session.map_name == k_new_map &&
               std::ranges::any_of(*v.projectiles,
                                   [&](ProjectileState const& p) { return p.spawn.id == *round; });
    })) << "the early shot never showed";
    run(milliseconds(100));

    std::map<std::string, replay::DecodedReplay> const by_map = files();
    ASSERT_EQ(by_map.size(), 2u) << "one file per map";
    ASSERT_TRUE(by_map.contains(k_new_stem));
    for (auto const& [stem, file] : by_map) {
        EXPECT_EQ(recordsOfTheFire(file, *round), stem == k_new_stem ? 1 : 0) << stem;
    }
}

// The new world is played, and recorded, before its session info names the map.
TEST_F(RecordedClientMapWaitTest, AWorldAheadOfItsSessionInfoIsRecordedInItsOwnMapsFile) {
    constexpr std::uint64_t k_shooter = 100;
    m_link->loses = [](Bytes const& message, bool bundled) {
        return carries(message, MessageType::k_session_info) ||
               (bundled && carries(message, MessageType::k_welcome));
    };
    WorldState world;
    world.agents = {discBot(0.0, k_shooter)};
    saveMap(m_map, k_new_map);
    m_host->changeMap(k_new_stem, m_map, world);
    std::optional<std::uint64_t> const round =
        fireOnce(k_shooter, Vec3Point<ExactLength>{0 * mm, 0 * mm, 400'000 * mm});
    ASSERT_TRUE(round.has_value()) << "test setup: nobody fired";
    ASSERT_TRUE(until([&] {
        SessionView const v = m_view.read();
        return std::ranges::any_of(*v.projectiles,
                                   [&](ProjectileState const& p) { return p.spawn.id == *round; });
    })) << "the shot never showed";
    run(milliseconds(100));
    ASSERT_NE(m_view.read().session.map_name, k_new_map) << "test setup: an info arrived";

    m_link->loses = nullptr;
    ASSERT_TRUE(until([&] { return m_view.read().session.map_name == k_new_map; }));
    run(milliseconds(100));

    std::map<std::string, replay::DecodedReplay> const by_map = files();
    ASSERT_EQ(by_map.size(), 2u) << "one file per map";
    ASSERT_TRUE(by_map.contains(k_new_stem));
    for (auto const& [stem, file] : by_map) {
        EXPECT_EQ(recordsOfTheFire(file, *round), stem == k_new_stem ? 1 : 0) << stem;
    }
}

class RecordedListsBehindTheWelcomeTest : public ListsBehindTheWelcomeTest {
   protected:
    RecordedListsBehindTheWelcomeTest() {
        m_replay_settings.record_on_start = true;
        m_replay_settings.directory = "recordings";
    }
};

// A chat line: unlike the lists, no keyframe of the recording states it again.
TEST_F(RecordedListsBehindTheWelcomeTest, AMessageIsRecordedOnce) {
    ASSERT_TRUE(until([&] { return showsLine(k_line); })) << "the line never showed";
    run(milliseconds(100));
    std::vector<replay::DecodedReplay> const files = filesOf(m_client, m_replay_settings.directory);
    ASSERT_EQ(files.size(), 1U);
    EXPECT_EQ(std::ranges::count_if(files.front().records,
                                    [](replay::Record const& r) {
                                        return r.kind == replay::RecordKind::k_message &&
                                               carries(r.payload, MessageType::k_chat_line);
                                    }),
              1);
}

class RecordedWelcomeFirstJoinTest : public RecordedClientMapWaitTest {
   protected:
    RecordedWelcomeFirstJoinTest() { joinTheNewMapWelcomeFirst(); }
};

// The handshake's Welcome begins the map's file, so the session info behind it begins none and the
// restart's Welcome begins the second.
TEST_F(RecordedWelcomeFirstJoinTest, ARestartAfterAWelcomeFirstJoinBeginsASecondFile) {
    constexpr std::uint64_t k_bot = 100;
    ASSERT_EQ(m_link->infos_swapped, 1) << "test setup";
    ASSERT_TRUE(until([&] { return m_view.read().session.map_name == k_new_map; }));
    run(milliseconds(200));
    WorldState world;
    world.agents = {discBot(0.0, k_bot)};
    m_host->changeMap(k_new_stem, m_map, world);
    ASSERT_TRUE(until([&] { return showsAgent(k_bot); })) << "it never saw the restarted match";
    run(milliseconds(200));

    std::vector<std::string> stems;
    for (replay::DecodedReplay const& file : allFiles()) stems.push_back(file.header.map_stem);
    EXPECT_EQ(stems, (std::vector<std::string>{k_new_stem, k_new_stem}));
}

using RecordedMissingMapChangeTest = MissingMap<RecordedClientMapWaitTest>;

TEST_P(RecordedMissingMapChangeTest, OnlyTheMapThatLoadedHasAFile) {
    loseTheOtherMessage();
    ASSERT_NO_FATAL_FAILURE(changeToTheMissingMap());
    ASSERT_NO_FATAL_FAILURE(expectItLeavesForWantOfTheNewMap());
    std::vector<std::string> stems;
    for (replay::DecodedReplay const& file : allFiles()) stems.push_back(file.header.map_stem);
    EXPECT_EQ(stems, (std::vector<std::string>{k_first_map}));
}

INSTANTIATE_TEST_SUITE_P(NamedBy, RecordedMissingMapChangeTest,
                         ::testing::Values(NamedBy::k_session_info, NamedBy::k_welcome), nameOf);

class RecordedMissingMapJoinTest : public MissingMap<RecordedClientMapWaitTest> {
   protected:
    RecordedMissingMapJoinTest() {
        m_waits_for_the_join = false;
        m_before_the_join = [this] {
            changeToTheMissingMap();
            loseTheOtherMessage();
        };
    }
};

TEST_P(RecordedMissingMapJoinTest, NoFileIsBegun) {
    ASSERT_NO_FATAL_FAILURE(expectItLeavesForWantOfTheNewMap());
    std::filesystem::path const directory = m_replay_settings.directory;
    EXPECT_TRUE(!std::filesystem::exists(directory) || std::filesystem::is_empty(directory));
}

INSTANTIATE_TEST_SUITE_P(NamedBy, RecordedMissingMapJoinTest,
                         ::testing::Values(NamedBy::k_session_info, NamedBy::k_welcome), nameOf);

}  // namespace
}  // namespace unbound
