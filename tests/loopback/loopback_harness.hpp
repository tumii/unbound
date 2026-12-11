/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tests/loopback/impair_relay.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/poll_state.hpp"

namespace unbound::loopback {

/// \brief The wait every blocking harness call allows by default.
inline constexpr std::chrono::milliseconds k_default_budget{3000};

/// \brief The listen host a harness runs.
struct HostSpec {
    /// Map file relative to the runfiles root (the test lists it in `data`); empty = a flat
    ///   2 km test map at z = 0.
    std::string map_path;
    /// The served map's name as clients learn it (SessionInfo::map_name).
    std::string map_name = "test";
    ModeKind mode = ModeKind::k_tdm;
    double respawn_delay_s = 1.0;
    int bots = 0;
    int bot_team = 0;
    std::string host_name = "host";
    /// ServeSettings::admin_password; empty = generated.
    std::string admin_password;
    /// Seeds the relay.
    std::uint64_t seed = 1;
};

/// \brief A listen host (player 0, runHostThread) and joining clients (players 1..N,
///   runClientThread) in one process, each client behind its own ImpairRelay route.
/// \detail Wall clock: the threads pace themselves at the sim tick; a test waits for a state
///   with waitFor and asserts bands, never exact ticks. Every method is called from one thread
///   (the test's). The destructor stops the input driver, the clients (last added first), the
///   relay, then the host. Network failures to open a socket throw std::runtime_error from the
///   constructor or addClient (a test GTEST_SKIPs on it). Every request method publishes with a
///   fresh request id, counted per player and per kind from 1. A `who` out of range is a
///   precondition violation (undefined).
class LoopbackHarness {
   public:
    /// \brief Starts the host thread and the relay. The host's player has no team and no body.
    /// \detail The map is `loadMap(spec.map_path)` (relative to the working directory, the
    ///   runfiles root under bazel test), or the flat map when the path is empty. The host
    ///   serves `spec.map_name` with rulesFor(spec.mode) on a free loopback port.
    explicit LoopbackHarness(HostSpec spec);
    /// \brief Stops the input driver, the clients (last added first), the relay, then the host.
    ~LoopbackHarness();

    LoopbackHarness(LoopbackHarness const&) = delete;
    LoopbackHarness& operator=(LoopbackHarness const&) = delete;
    LoopbackHarness(LoopbackHarness&&) = delete;
    LoopbackHarness& operator=(LoopbackHarness&&) = delete;

    /// \brief Starts a client thread named `name` behind a new relay route and waits until its
    ///   view shows connect.connected; returns its player index (1, 2, ...).
    /// \detail Returns std::nullopt when the budget ends first (the client keeps running and
    ///   still counts in clientCount()).
    std::optional<std::size_t> addClient(std::string name, Impairment up = {}, Impairment down = {},
                                         std::chrono::milliseconds budget = k_default_budget);
    /// \brief ImpairRelay::setImpairment on client `who`'s route.
    /// \pre 1 <= who <= clientCount().
    void setImpairment(std::size_t who, Impairment up, Impairment down);
    /// \brief The number of clients added so far.
    [[nodiscard]] std::size_t clientCount() const;

    /// \brief Publishes a TeamRequest for `team`. For the host (who == 0) it then waits until the
    ///   view shows local.server_team == team and returns false when the budget ends first; for a
    ///   joining client (who >= 1) it returns true once the request is published, without
    ///   waiting.
    /// \detail A joining client without a body has no agent id, so its view's server_team stays 0
    ///   until it spawns; the picked team becomes observable in the client's view after spawn.
    ///   `budget` is unused for a client.
    /// \pre who <= clientCount().
    bool pickTeam(std::size_t who, std::uint8_t team,
                  std::chrono::milliseconds budget = k_default_budget);
    /// \brief Publishes a spectate TeamRequest; returns at once.
    /// \pre who <= clientCount().
    void spectate(std::size_t who);
    /// \brief Publishes a RespawnRequest at (x_m, y_m) on the map's surface with `loadout`
    ///   (initial_state = makeSpawnState(map, x_m, y_m, loadout, 0 ns), direction +x, not
    ///   reserve-only) and waits until the view shows local.has_body; false when the budget
    ///   ends first.
    /// \detail (x_m, y_m) is a hint: in team modes the host places the spawn itself, so the body
    ///   may appear elsewhere.
    /// \pre who <= clientCount(); in a mode with teams, pickTeam(who, ...) was called before
    ///   (for the host: returned true). The host builds no body before a team: a spawn request
    ///   sent earlier is not replayed.
    bool spawn(std::size_t who, double x_m, double y_m, Loadout const& loadout,
               std::chrono::milliseconds budget = k_default_budget);
    /// \brief Publishes a ChatRequest; a line starting with '/' is a command, as typed in the
    ///   chat field. Returns at once.
    /// \pre who <= clientCount().
    void say(std::size_t who, std::string text, ChatScope scope = ChatScope::k_all);
    /// \brief Publishes a SuicideRequest. Returns at once.
    /// \pre who <= clientCount().
    void suicide(std::size_t who);
    /// \brief Publishes a PollActionRequest. Returns at once.
    /// \pre who <= clientCount().
    void pollAction(std::size_t who, PollAction action);

    /// \brief From now on, player `who` is driven by the `--do` actions `actions` (the
    ///   scene_script grammar, agent 0 = this player, t = 0 at this call), one input per
    ///   10 ms tick; replaces any earlier play of `who`.
    /// \detail Every tick index from the last published one up to the elapsed time is published
    ///   in order, so an edge (fire@500, jump@0) is never skipped by a late wake-up. Returns the
    ///   parse error (parseSceneArgs's text) instead of starting, or "aim_at, aim_lead and
    ///   aim_point need the scene runner" for a script holding one of those. On an error an
    ///   earlier play of `who` keeps running. Returns std::nullopt when the play started.
    /// \pre who <= clientCount().
    [[nodiscard]] std::optional<std::string> play(std::size_t who, std::string_view actions);
    /// \brief Stops driving `who`; the last published input stays in effect. No effect when
    ///   `who` is not being driven.
    /// \pre who <= clientCount().
    void stop(std::size_t who);

    /// \brief The latest view player `who` published (a default SessionView before its first).
    /// \pre who <= clientCount().
    [[nodiscard]] SessionView view(std::size_t who) const;
    /// \brief formatPresentedView(view(who)).
    /// \pre who <= clientCount().
    [[nodiscard]] std::string dump(std::size_t who) const;
    /// \brief Polls view(who) every 2 ms until `done` holds; false when the budget ends first.
    /// \detail `done` is checked once more at the deadline.
    /// \pre who <= clientCount().
    bool waitFor(std::size_t who, std::function<bool(SessionView const&)> const& done,
                 std::chrono::milliseconds budget = k_default_budget) const;

   private:
    /// \brief One player's request and view buffers, request counters and session thread.
    /// \detail The thread is the last member, so it is stopped and joined before the buffers it
    ///   uses are destroyed.
    struct Player {
        LatchedInputBuffer input;
        SnapshotBuffer<SessionView> view;
        SnapshotBuffer<RespawnRequest> respawn;
        SnapshotBuffer<IdentityRequest> identity;
        SnapshotBuffer<ConstraintRequest> constraint;
        SnapshotBuffer<TeamRequest> team;
        SnapshotBuffer<SuicideRequest> suicide;
        SnapshotBuffer<ChatRequest> chat;
        SnapshotBuffer<PollActionRequest> poll;
        SoundQueue sounds;
        SoundSceneQueue scenes;
        std::uint64_t team_ids = 0;
        std::uint64_t respawn_ids = 0;
        std::uint64_t chat_ids = 0;
        std::uint64_t suicide_ids = 0;
        std::uint64_t poll_ids = 0;
        std::size_t route = 0;
        std::jthread thread;
    };

    /// \brief One running play: its script, the input buffer it feeds, its start and the last
    ///   tick index published (-1 before the first).
    struct Play {
        tools::SceneScript script;
        LatchedInputBuffer* input = nullptr;
        std::chrono::steady_clock::time_point start;
        std::int64_t last_tick = -1;
    };

    /// \brief The input driver's loop: every 10 ms, publishes every due tick of every play.
    void driveLoop(std::stop_token const& stop);

    /// \brief Player `who`'s state.
    [[nodiscard]] Player& player(std::size_t who) const;

    HostSpec m_spec;
    GameMap m_map;
    std::vector<std::unique_ptr<Player>> m_players;
    std::unique_ptr<ImpairRelay> m_relay;
    std::mutex m_plays_mutex;
    std::map<std::size_t, Play> m_plays;
    std::jthread m_driver;
};

}  // namespace unbound::loopback
