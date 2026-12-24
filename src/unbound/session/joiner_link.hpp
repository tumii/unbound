/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/client/input_lead.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/reliable_stream.hpp"
#include "unbound/state/controls.hpp"

// A joining client's link to its host: which world it holds, and the rules by which a Welcome
// replaces it and a game-event batch belongs to it. Shared by the session's joining client and
// the stress client.

namespace unbound {

/// \brief What a joining client knows about the world it holds, which host stream it holds, and
///   why the next Welcome may replace it.
/// \detail The thread sets awaiting_map_welcome, sets connection_lost only through
///   declareConnectionLost and map_wait_hello_sent only through noteMapWaitHello, and steps
///   hello_nonce through beginHelloEpisode (after seeding it once); adoptWelcome clears the three
///   flags, keeps hello_nonce and sets the rest.
struct JoinerLink {
    std::uint32_t map_generation = 0;               ///< the generation of the last adopted Welcome
    std::int64_t last_welcome_ns = -1;              ///< its world tick (ns); -1 before the first
    std::uint64_t local_id = k_unspawned_agent_id;  ///< the agent id the client plays
    bool connection_lost = false;                   ///< a declared outage: the host went silent
    bool awaiting_map_welcome = false;  ///< an announced map change dropped the held world
    bool map_wait_hello_sent = false;   ///< a re-Hello went out while awaiting that Welcome
    std::uint32_t hello_nonce = 0;      ///< the newest Hello episode's nonce
    std::uint32_t stream_epoch = 0;  ///< the epoch of the host stream held (0 before any Welcome)
};

/// \brief The four facts of a k_welcome that decide its adoption.
struct WelcomeFacts {
    std::uint64_t agent_id = k_unspawned_agent_id;  ///< decodeWelcomeAgentId
    std::uint32_t map_generation = 0;               ///< decodeWelcomeMapGeneration
    std::int64_t world_tick_ns = 0;                 ///< toNanos(decodeWelcomeWorld(...).tick)
    std::uint32_t stream_epoch = 0;                 ///< decodeWelcomeStreamEpoch
};

/// \brief How an adopted Welcome replaces the held world.
struct WelcomeAdoption {
    bool was_reconnect = false;   ///< adopted while connection_lost
    bool was_map_change = false;  ///< adopted while awaiting_map_welcome, or of a new generation
    bool first_real_id = false;   ///< local_id went from k_unspawned_agent_id to a real id
    /// \brief Whether the client keeps what it knows of the world it held (merges the Welcome
    ///   with its last snapshot, keeps cached loadouts and mine edges): neither a reconnect nor a
    ///   map change.
    [[nodiscard]] bool keepsWorld() const { return !was_reconnect && !was_map_change; }
};

/// \brief Decides whether `welcome` replaces the world `link` holds, and updates `link` when it
///   does.
/// \detail A Welcome is stale, and nullopt is returned with `link` unchanged, when
///   `welcome.stream_epoch` differs from `link.hello_nonce` while `awaitsHelloAnswer(link)`, or
///   from `link.stream_epoch` otherwise. This is checked before the tick rule, so an outage or a
///   map wait accepts any tick only from the Welcome answering the newest Hello.
///   A Welcome of the expected epoch is stale exactly when all of these hold:
///   - `!link.connection_lost`;
///   - `!link.awaiting_map_welcome`;
///   - `welcome.map_generation == link.map_generation`;
///   - `welcome.world_tick_ns <= link.last_welcome_ns`.
///   That is a UDP duplicate or reorder of an already adopted world.
///   Otherwise it is adopted:
///   - the result has `was_reconnect = link.connection_lost`;
///   - `was_map_change = link.awaiting_map_welcome || welcome.map_generation !=
///     link.map_generation`;
///   - `first_real_id = link.local_id == k_unspawned_agent_id && welcome.agent_id !=
///     k_unspawned_agent_id`;
///   - `link` becomes {welcome.map_generation, welcome.world_tick_ns, welcome.agent_id, false,
///     false, false, link.hello_nonce (kept), welcome.stream_epoch}, so `awaitsHelloAnswer(link)`
///     is then false.
///   A declared outage or a pending map Welcome accepts any tick, since a restarted host's or a
///   new map's clock starts near zero. So does a new generation. An unspawned-id Welcome is
///   decided by the same rule. On a fresh link (`JoinerLink{}`: `last_welcome_ns` -1, both
///   epochs 0, so not awaiting) a Welcome of epoch 0 and generation 0 is stale only when its tick
///   is at most -1. Pure.
[[nodiscard]] std::optional<WelcomeAdoption> adoptWelcome(JoinerLink& link,
                                                          WelcomeFacts const& welcome);

/// \brief Copies of each k_leave a quitting client sends.
inline constexpr int k_leave_repeats = 3;

/// \brief Begins a Hello episode: `link.hello_nonce` steps by one (wrapping from UINT32_MAX to
///   0), and once more when the result equals `link.stream_epoch`; returns the new nonce.
/// \detail So after it `awaitsHelloAnswer(link)` is true. Changes nothing else. Pure on `link`.
[[nodiscard]] std::uint32_t beginHelloEpisode(JoinerLink& link);

/// \brief Whether the client awaits the Welcome of its newest Hello episode:
///   `link.hello_nonce != link.stream_epoch`. Pure.
[[nodiscard]] bool awaitsHelloAnswer(JoinerLink const& link);

/// \brief Whether a Welcome carrying `welcome_epoch` starts the stream of the client's newest
///   Hello episode: `awaitsHelloAnswer(link) && welcome_epoch == link.hello_nonce`. Pure.
/// \detail The client resets its reliable stream to `welcome_epoch` when this holds, before it
///   unwraps any later datagram.
[[nodiscard]] bool welcomeRestartsStream(JoinerLink const& link, std::uint32_t welcome_epoch);

/// \brief Declares an outage: sets `link.connection_lost`; when it was not set, begins a Hello
///   episode (beginHelloEpisode). Returns `link.hello_nonce`, the nonce every outage Hello
///   carries.
/// \detail A second call while `connection_lost` is set changes nothing and returns the same
///   nonce. Pure on `link`.
[[nodiscard]] std::uint32_t declareConnectionLost(JoinerLink& link);

/// \brief Notes a re-Hello sent while awaiting a map-change Welcome: sets
///   `link.map_wait_hello_sent`; when it was not set, begins a Hello episode
///   (beginHelloEpisode). Returns `link.hello_nonce`, the nonce that re-Hello carries.
/// \detail A second call while `map_wait_hello_sent` is set changes nothing and returns the
///   same nonce. Pure on `link`.
[[nodiscard]] std::uint32_t noteMapWaitHello(JoinerLink& link);

/// \brief The epochs a quitting client names in its k_leave copies, in this order:
///   `{stream_epoch}` when `!awaitsHelloAnswer(link)`; `{hello_nonce, stream_epoch}` when it
///   awaits an answer and a Welcome was adopted before (`link.last_welcome_ns >= 0`);
///   `{hello_nonce}` when it awaits one and none was. Pure.
/// \detail While awaiting, the host holds either the old stream or the new one; naming both
///   reaches whichever it holds.
[[nodiscard]] std::vector<std::uint32_t> leaveEpochs(JoinerLink const& link);

/// \brief Whether a k_game_events batch or k_round_listing stamped `map_generation` belongs to the
///   world `link` holds: `map_generation == link.map_generation`. A batch of an older generation is
///   one the host's reliable stream still resends from a map it has changed away from; one of a
///   newer generation came before its Welcome (the session holds it, session/held_game_events.hpp).
///   Pure.
[[nodiscard]] bool acceptsGameEvents(JoinerLink const& link, std::uint32_t map_generation);

/// \brief Ages after its first send, in ticks, at which a joined client sends an unacked reliable
///   payload again, whatever its round-trip timeout.
/// \detail A copy sent k ticks after the first reaches the host at lateness about `k - m`, m the
///   effective lead margin (at least k_min_lead_margin_ticks - 1 in practice; larger on a jittery
///   link), and the host accepts an action up to lateness
///   `k_action_late_window_ticks - 1`. The tail from `k_action_late_window_ticks - 1` to the last
///   offset `k_action_late_window_ticks + k_min_lead_margin_ticks + 1` is contiguous, so for every
///   m from 1 to `k_min_lead_margin_ticks + 2` and every burst of b lost ticks with
///   `b <= k_action_late_window_ticks - 1 + m` some offset lies in
///   `[b, k_action_late_window_ticks - 1 + m]`: the copy that is accepted late after such a burst
///   still is; a larger margin only makes every copy arrive earlier. Strictly increasing, all at
///   least 1.
inline constexpr std::array<std::int64_t, 12> k_joined_client_early_resend_offsets{
    1, 2, 3, 5, 8, 12, 16, 19, 20, 21, 22, 23};
static_assert(k_joined_client_early_resend_offsets.back() ==
              k_action_late_window_ticks + k_min_lead_margin_ticks + 1);
static_assert(
    [] {
        std::int64_t expected = k_action_late_window_ticks - 1;
        bool in_tail = false;
        for (std::int64_t const offset : k_joined_client_early_resend_offsets) {
            if (offset == expected) in_tail = true;
            if (!in_tail) continue;
            if (offset != expected) return false;
            ++expected;
        }
        return in_tail;
    }(),
    "the early-resend tail must be contiguous from the late window's last accepted age");

/// \brief A joined client's retransmission timeout before its first round-trip sample, ticks.
inline constexpr std::int64_t k_joined_client_initial_rto_ticks = 20;
/// \brief Floor of a joined client's computed timeout, ticks.
inline constexpr std::int64_t k_joined_client_min_rto_ticks = 10;
/// \brief Ceiling of a joined client's computed and backed-off timeout, ticks.
inline constexpr std::int64_t k_joined_client_max_rto_ticks = 100;
/// \brief The most copies by rules 3 and 4 (loss resends, timeout resends and ride-along copies
///   together) one drain of a joined client's stream sends: the every-tick resend's former cap, so
///   a blackout's expired payloads all ride along in one drain while they number at most this many.
inline constexpr std::size_t k_joined_client_max_resends_per_drain = 64;

/// \brief The reliable-stream configuration of every joined client: the session's and the
///   stress client's.
/// \detail early_resend_offsets = k_joined_client_early_resend_offsets, ride_along_expired true,
///   initial_rto_ticks, min_rto_ticks and max_rto_ticks the three k_joined_client_*_rto_ticks
///   values, max_resends_per_drain = k_joined_client_max_resends_per_drain (64, not the default
///   16), unordered is deliversOnArrival (net/unordered_delivery.hpp), every other field
///   (max_outbox, receive_window, max_reorder_bytes, max_bundle_bytes, max_payload_bytes) the
///   ReliableStreamConfig default. Pure.
[[nodiscard]] ReliableStreamConfig joinedClientReliableConfig();

/// \brief A ping round trip in whole ticks, rounded up: `ceil(sample_ns / k_physics_tick_ns)`.
/// \pre `sample_ns >= 0`.
/// \detail 0 gives 0; 1 ns gives 1; exactly one tick gives 1; one tick plus 1 ns gives 2. Pure.
[[nodiscard]] std::int64_t pingRttTicks(std::int64_t sample_ns);

/// \brief Whether the host's reliable stream for this client is about to restart:
///   `link.connection_lost || link.map_wait_hello_sent`. Pure.
/// \detail True after a declared outage or a re-Hello sent while awaiting a map-change Welcome:
///   the host resets its stream for us on that Hello, and the client resets its own at the
///   Welcome. While true the client neither unwraps k_reliable bundles nor drains its reliable
///   stream. `awaiting_map_welcome` alone gives false: a map change keeps the stream.
[[nodiscard]] bool awaitsReliableRestart(JoinerLink const& link);

/// \brief Whether a joined client honours the server datagrams that no sequence protects: a raw
///   k_join_refused (one not delivered by the reliable stream) and the transport's token
///   challenge (UdpChannel::setAcceptChallenge).
/// \detail True exactly while `link.connection_lost || link.map_wait_hello_sent` (the same
///   states as awaitsReliableRestart): the client has sent a Hello that restarts the host's
///   stream for it, so it is re-handshaking and the reliable path cannot carry a refusal.
///   Otherwise an admitted client takes both only from the reliable stream or not at all, so a
///   forged datagram from the server's address can neither end its session nor replace its
///   token. Nor can a forged one from a sender who cannot read the traffic bring that window
///   about: a k_session_info, which starts the map wait, needs the host's tag
///   (UdpChannel::setHostTags). `awaiting_map_welcome` alone does not count. Before the first
///   Welcome (the handshake) the session honours both without asking. Pure.
[[nodiscard]] bool acceptsUnauthenticatedControl(JoinerLink const& link);

/// \brief Whether a datagram the joined client's channel delivered shows that its host is alive:
///   only such a one restarts the client's wait for an outage.
/// \detail By the first byte of `raw`:
///   - k_join_refused: false. Anyone can forge one.
///   - k_reliable: true exactly when `raw` holds a whole epoch (decodeReliableBundleEpoch) and it
///     equals `link.stream_epoch`. The rest of the bundle is not looked at.
///   - any other, one that names no message type included: true. The channel has checked its host
///     tag (UdpChannel::setHostTags).
///   An empty `raw` gives false. Never throws. Pure.
[[nodiscard]] bool provesHostAlive(JoinerLink const& link, std::vector<std::byte> const& raw);

}  // namespace unbound
