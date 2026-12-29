/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <atomic>
#include <bitset>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/net/siphash.hpp"
#include "src/unbound/platform/socket_types.hpp"
#include "unbound/game/player_limit.hpp"

namespace unbound {

/// \brief A real, non-blocking UDP socket behind the Channel interface -- the
///   production transport that LoopbackLink stands in for during tests and local
///   simulated-ping play.
/// \detail
///   Datagram size: every outgoing payload goes through fragmentPayload (net/fragment.hpp) with a
///   per-channel message id counter that starts at a random value: up to k_max_whole_payload_bytes
///   it is one datagram, unchanged; a larger one travels as fragments. No datagram on the wire
///   exceeds k_max_datagram_bytes, admission token included (the token is appended to EACH
///   fragment, and checked and stripped per datagram before reassembly). A host's tag (below) uses
///   the same reserve of k_transport_trailer_bytes. receive() passes every
///   datagram from a known peer through that peer's FragmentAssembler and returns only whole
///   messages, so the Channel contract holds for any payload up to k_max_message_bytes, both ways.
///   Out-of-band query replies are fragmented the same way; a connectTo channel reassembles them.
///   A fragment never admits a peer. disconnect() discards the peer's partials. A payload over
///   k_max_message_bytes is not sent (oversizeDrops).
///
///   Peering, via sendto/recvfrom (the socket is never connect()ed):
///   - Client side: connectTo(host, port) fixes the single peer (k_server_peer)
///     up front. receive() keeps that peer and DROPS datagrams from anyone else
///     (a third party must not be able to inject snapshots).
///   - Server side: leave the peer set empty; receive() ADMITS each new sender
///     as its own peer (up to k_max_peers) and tags every arrival with it, so N
///     clients never share a slot. A client rejoining on a fresh ephemeral port
///     is simply a new peer -- the host retires the stale one on its own
///     liveness timeout. With setLatchFilter, only a datagram starting with the
///     given byte (the app's Hello) may admit a new peer, and every other
///     stranger datagram is dropped -- so a stray packet can neither open a slot
///     nor reach the protocol layer.
///   - Admission token: every channel mints a random 128-bit per-session secret at
///     construction; setLatchFilter turns on token enforcement for admission
///     (out-of-band queries require the token always). The token itself is NOT
///     one shared value -- it is bound to the sender's exact (address, port),
///     so a token minted for one address is worthless presented from another,
///     and it is SipHash-2-4 of that address under the secret, so tokens do not
///     give the secret away (see m_session_secret and udp_channel.cpp's
///     tokenForAddress). A Hello
///     without the right trailing 8 bytes never allocates a Peer -- the socket
///     answers it directly (out-of-band, like a TCP SYN cookie) with that
///     address's own token instead, so a legitimate client's OWN channel
///     learns it from that reply and attaches it to its next retry
///     automatically (see sendTo/broadcast); nothing in net/messages.hpp or
///     the app needs to know a token exists. A forged Hello from a spoofed
///     source never sees that reply (it was addressed to the address it
///     claimed, not the sender) and so can never learn the one token that
///     would work -- it costs the server one comparison and one reply
///     datagram, never a slot.
///     Once admitted, every further datagram from that peer is checked the
///     same way and dropped (not the peer -- just that one datagram) on a
///     mismatch.
///   - Out-of-band queries (setQueryResponder) carry the same address-bound token as a trailer
///     (sendQuery); an unverified one gets only the 9-byte challenge.
///     A client channel learns a token from a challenge only while setAcceptChallenge allows it.
///   - Host tag (setHostTags, both ends): the way back from host to client. The host ends its
///     datagrams to an admitted peer with a 4-byte tag computed from that peer's admission token,
///     and a client that has learned its token drops what lacks the tag. Someone who forges the
///     host's address but cannot read the traffic knows neither, so none of his datagrams gets
///     past, except the kinds the app lets travel untagged. It does not stop who can read the
///     traffic, nor forgeries before the first challenge or, through a forged challenge, while
///     challenges are accepted.
///   - Full table (setFullReply): while k_max_peers peers exist, a sender whose datagram would
///     otherwise open a peer gets the reply the app set, or silence without one.
///
///   sendTo() to an unknown peer, and broadcast() with no peers, are silent
///   no-ops.
class UdpChannel : public Channel {
   public:
    /// \brief Peers beyond the largest session, so a Hello still reaches the host of a full one and
    ///   gets the host's own answer (another version, or full).
    static constexpr std::size_t k_spare_peers = 8;
    /// \brief At most this many concurrent peers on one server socket -- the bound on what a Hello
    ///   flood can allocate.
    static constexpr std::size_t k_max_peers = k_max_connections + k_spare_peers;

    /// \brief The most datagrams one receive() call reads off the socket; the rest stay queued
    ///   for the next call.
    /// \detail Several times what 32 clients send in one host tick, so it never holds back honest
    ///   traffic; under a flood it keeps one receive() call short enough for the caller's loop to
    ///   go on ticking.
    static constexpr std::size_t k_max_datagrams_per_receive = 1024;

    /// \brief Verified out-of-band queries answered per source IPv4 address (any port) within one
    ///   k_query_window; further verified queries from that address are dropped unanswered.
    /// \detail A browser panel asks a few times a second, so several watchers behind one address
    ///   stay under it; it bounds the reply bytes one address can draw from the host's uplink.
    static constexpr std::size_t k_query_answers_per_window = 16;
    /// \brief The window k_query_answers_per_window counts over, starting at an address's first
    ///   answered query after the previous window ended.
    static constexpr std::chrono::milliseconds k_query_window{1000};
    /// \brief Addresses the query limit tracks at once; while every tracked address is inside its
    ///   window, a verified query from an untracked address is dropped unanswered.
    static constexpr std::size_t k_query_limit_addresses = 256;

    /// \brief New peers admitted per (address, port) within one k_admission_window; further
    ///   admissions from that pair are dropped (no peer, no reply) until its window ends.
    /// \detail A window starts at the pair's first admission after its previous window ended. Up
    ///   to k_admission_limit_entries pairs are tracked; when all of them are inside their window
    ///   a new pair is dropped too. Only server-side admissions count (a connectTo channel admits
    ///   nobody). Keyed by port as well as address, so players behind one NAT are never limited
    ///   together.
    static constexpr std::size_t k_admissions_per_window = 3;
    /// \brief The window k_admissions_per_window counts over.
    static constexpr std::chrono::milliseconds k_admission_window{10'000};
    /// \brief (address, port) pairs the admission limit tracks at once.
    static constexpr std::size_t k_admission_limit_entries = 256;

    /// \brief Binds a non-blocking UDP socket on all interfaces to `local_port`
    ///   (0 = OS-assigned ephemeral).
    /// \throws std::runtime_error on failure.
    explicit UdpChannel(std::uint16_t local_port = 0);
    ~UdpChannel() override;

    UdpChannel(UdpChannel&& other) noexcept;
    UdpChannel& operator=(UdpChannel&& other) noexcept;
    UdpChannel(UdpChannel const&) = delete;
    UdpChannel& operator=(UdpChannel const&) = delete;

    /// \brief The actually-bound local port (resolves an ephemeral 0 to the real
    ///   value), so the peer can be told where to send.
    std::uint16_t localPort() const;

    /// \brief Fix the single peer explicitly (client side): sends target it and
    ///   receive() drops everyone else.
    void connectTo(std::string const& host, std::uint16_t port);

    /// \brief Client side: sends one out-of-band query to the connectTo peer: `request` followed
    ///   by the 8-byte token this channel has learned from that server's challenge, or 8 zero
    ///   bytes before one is learned, as ONE datagram (never fragmented).
    /// \pre connectTo was called. `request` is non-empty, `request[0]` is not the fragment tag
    ///   and `request.size() + 8 <= k_max_datagram_bytes`; a violation sends nothing.
    /// \detail A first query (no token yet) draws the server's challenge; receive() consumes it
    ///   and learns the token, so the caller's next sendQuery is answered. Callers resend until
    ///   the reply arrives. Counts towards bytesSent like any datagram. While challenges are
    ///   accepted (setAcceptChallenge), receive() treats every 9-byte datagram from the peer whose
    ///   first byte is the challenge tag 0x00 as a challenge: it is never delivered and its last
    ///   8 bytes replace the learned token (setHostTags names the one exception).
    void sendQuery(std::vector<std::byte> const& request);

    /// \brief True iff \p host is a dotted-quad IPv4 literal connectTo accepts ("10.0.0.2").
    /// \detail False for "", hostnames, IPv6 literals, "1.2.3", "1.2.3.4:7777", leading/trailing
    ///   spaces. Pure; opens no socket.
    [[nodiscard]] static bool isIpv4Literal(std::string const& host);

    /// \brief When on, receive() prints "[net] first datagram from a.b.c.d:port" for a newly
    ///   admitted peer. Default off.
    /// \detail The line prints for the first admission of a pair's k_admission_window only; later
    ///   admissions in the same window print nothing. When that pair's previous window ended with
    ///   admissions dropped by the limit, "[net] a.b.c.d:port: <n> joins dropped by the rate
    ///   limit" prints first, <n> being exactly that previous window's drop count. A pair whose
    ///   expired window was evicted to make room in the full table (k_admission_limit_entries)
    ///   prints no drop line; its drops still count in admissionDrops().
    void setLogNewPeers(bool on) { m_log_new_peers = on; }

    /// \brief Client side (connectTo): whether receive() consumes a token challenge from the peer.
    /// \detail On (the default): every 9-byte datagram from the connectTo peer whose first byte is
    ///   the challenge tag is consumed: never delivered, and its last 8 bytes replace the learned
    ///   token. With setHostTags, one behind a rightly tagged datagram of the same receive() call
    ///   is ignored. Off: such a datagram is dropped: never delivered and the learned token
    ///   unchanged. Every other datagram is unaffected either way. On a channel without connectTo
    ///   it has no effect.
    void setAcceptChallenge(bool accept) { m_accept_challenge = accept; }

    /// \brief Server side: only datagrams whose first byte equals `first_byte`
    ///   may admit a NEW peer; other datagrams from unknown senders are dropped.
    /// \detail The transport stays protocol-agnostic -- the app passes its own
    ///   handshake byte (MessageType::k_hello). Also switches on the per-session
    ///   admission token (see the class comment): every datagram that could open
    ///   or use a slot is now required to carry it.
    void setLatchFilter(std::uint8_t first_byte) { m_latch_first_byte = first_byte; }

    /// \brief Bytes of the tag behind a host datagram, see setHostTags.
    static constexpr std::size_t k_host_tag_bytes = 4;

    /// \brief The tag a host puts behind its datagrams to the peer whose admission token is
    ///   `token`; on the wire little-endian. Pure.
    [[nodiscard]] static std::uint32_t hostTag(std::uint64_t token);

    /// \brief Turns on the proof of origin on datagrams from host to client. Both ends must call
    ///   it with the same bytes, before the first datagram is sent or received.
    /// \pre `untagged_first_bytes` holds neither the challenge tag 0x00 nor k_fragment_tag.
    /// \detail Judged per wire datagram, so each fragment on its own. A datagram whose first byte
    ///   is in `untagged_first_bytes` travels unchanged.
    ///   Host (a channel with setLatchFilter): sendTo and broadcast append hostTag of the receiving
    ///   peer's own token to every other datagram; an empty payload travels empty. Challenges, the
    ///   full reply and query replies are never tagged. Without setLatchFilter nothing is tagged.
    ///   Client (a channel with connectTo): once a token is learned, every other datagram from the
    ///   peer that is no challenge must be at least 1 + k_host_tag_bytes long and end in hostTag of
    ///   the learned token; receive() removes the tag before reassembly. One that does not, an
    ///   empty one included, is dropped: not delivered, not in bytesReceived, no effect on
    ///   reassembly, counted in hostTagDrops(). Before a token is learned, everything passes
    ///   unchanged.
    ///   A challenge that comes behind a datagram whose tag was right in the same receive() call
    ///   is ignored, also while challenges are accepted (setAcceptChallenge): not delivered, the
    ///   learned token unchanged, not counted. A datagram that travels untagged has no such effect.
    ///   Every 9-byte datagram starting with 0x00 counts as a challenge, so a payload of 5 bytes
    ///   starting with 0x00 does not arrive; no MessageType starts so.
    ///   It proves that the sender knows the token, so it stops a sender who cannot read the
    ///   traffic; it does not stop one who can.
    ///   The setting, the learned token and hostTagDrops() survive a move of the channel. A second
    ///   call replaces the bytes.
    void setHostTags(std::span<std::uint8_t const> untagged_first_bytes);

    /// \brief Datagrams from the connectTo peer dropped for a missing or wrong tag, since
    ///   construction.
    [[nodiscard]] std::uint64_t hostTagDrops() const { return m_host_tag_drops; }

    /// \brief Server side: what a sender gets whose verified first datagram finds a full table.
    /// \detail Only with setLatchFilter on. A datagram that would open a new peer (right first
    ///   byte, the sender's own token) while k_max_peers peers exist is answered with `reply`, sent
    ///   once to its source address as one datagram without a token trailer; no peer opens, and it
    ///   counts neither as an admission nor as an admission drop. A datagram without the right
    ///   token gets only the challenge. Admitted peers are not affected. Without a reply set, or
    ///   with an empty one, such a datagram is dropped unanswered. A second call replaces the
    ///   reply. The reply survives a move of the channel.
    /// \pre `reply` is at most k_max_datagram_bytes long, does not start with the fragment tag, and
    ///   is not a 9-byte datagram starting with 0x00 (a client would take that for a challenge).
    void setFullReply(std::vector<std::byte> reply) { m_full_reply = std::move(reply); }

    /// \brief Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte equals
    ///   `request_first_byte` is a query; it never admits a peer, never reaches the protocol
    ///   layer and never disturbs a served session.
    /// \detail A query must end in the 8-byte token bound to its sender's own (address, port)
    ///   (the same token the Hello handshake uses, see the class comment), whether or not
    ///   setLatchFilter was called. Per query datagram of n bytes from address A:
    ///   - n < 9 (shorter than the request byte plus the token): dropped, no reply.
    ///   - the last 8 bytes equal A's token: answered with `responder()`'s bytes, fragmented as
    ///     every outgoing payload is and carrying no token trailer, while A's address is within
    ///     k_query_answers_per_window answers this k_query_window (k_query_limit_addresses); else
    ///     dropped, unanswered and without running the responder.
    ///   - otherwise: answered with the 9-byte token challenge (the challenge tag byte, then A's
    ///     token, little-endian) and nothing else, so a reply to an unverified sender is never
    ///     longer than its request.
    ///   One responder PER request byte (a second call with the same byte replaces the first);
    ///   different bytes coexist. A non-peer datagram whose first byte has no responder is
    ///   dropped. A token-less Hello still draws the 9-byte challenge whatever its
    ///   length: the challenge is the only reply an unverified sender can get anywhere.
    ///   The challenge tag is byte 0x00, which no MessageType uses. No responder reply may be a
    ///   9-byte datagram starting with 0x00: a connectTo querier would take it for a challenge.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder);

    [[nodiscard]] bool hasPeer() const { return !m_peers.empty(); }
    [[nodiscard]] std::size_t peerCount() const { return m_peers.size(); }

    void sendTo(PeerId peer, std::vector<std::byte> payload) override;
    void broadcast(std::vector<std::byte> payload) override;

    /// \brief Drains the datagrams currently queued on the socket, at most
    ///   k_max_datagrams_per_receive read per call (the rest wait for the next call).
    /// \detail A receive error that is interrupted (EINTR) or a connection-reset
    ///   (`SocketError::k_connection_reset` -- the Windows ICMP-port-unreachable
    ///   artefact described in the class comment) is skipped, not fatal: the drain keeps going,
    ///   so datagrams from OTHER peers already queued behind the one that produced the error are
    ///   still returned in this same call. Any other error ends the drain. The number of
    ///   consecutive such skipped errors is bounded, so a socket that returns nothing but errors
    ///   still returns control to the caller instead of spinning forever -- callers must not rely
    ///   on the exact bound, only that draining terminates.
    std::vector<Datagram> receive() override;
    void disconnect(PeerId peer) override;

    /// \brief Outgoing payloads (sendTo, broadcast, query replies) not sent because they exceed
    ///   k_max_message_bytes, since construction.
    /// \detail The first such drop also prints one line to stdout, "[net] dropped an outgoing
    ///   message of <n> bytes: over the <k_max_message_bytes>-byte limit"; later drops only count.
    ///   A broadcast counts once, however many peers it targeted.
    [[nodiscard]] std::uint64_t oversizeDrops() const { return m_oversize_drops; }

    /// \brief New peers admitted since construction.
    [[nodiscard]] std::uint64_t admissions() const { return m_admissions; }
    /// \brief Admissions refused by the k_admissions_per_window limit since construction.
    [[nodiscard]] std::uint64_t admissionDrops() const { return m_admission_drops; }

    /// \brief Outgoing datagrams (sendTo, broadcast, sendQuery, query replies, challenges and
    ///   full replies) the socket refused, a full send buffer among the reasons, since
    ///   construction.
    /// \detail Each counts once per datagram (a fragmented payload's fragments count apart). The
    ///   first also prints one line to stdout, "[net] an outgoing datagram of <n> bytes was not
    ///   sent: <reason>"; later ones only count. A refused datagram adds nothing to bytesSent.
    [[nodiscard]] std::uint64_t sendFailures() const {
        return m_send_failures.load(std::memory_order_relaxed);
    }

    /// \brief The send buffer the constructor asks the OS for, in bytes.
    static constexpr int k_requested_send_buffer_bytes = 4 * 1024 * 1024;
    /// \brief The receive buffer the constructor asks the OS for, in bytes.
    static constexpr int k_requested_receive_buffer_bytes = 1024 * 1024;
    /// \brief The socket's buffer sizes as the OS granted them after the constructor asked for
    ///   k_requested_send_buffer_bytes and k_requested_receive_buffer_bytes
    ///   (platform::requestSocketBuffers; Linux caps the grant at net.core.wmem_max / rmem_max).
    [[nodiscard]] platform::SocketBufferSizes socketBuffers() const { return m_socket_buffers; }

    /// Payload bytes the socket accepted for sending (every datagram, its token or tag included),
    /// since construction. A move of the channel keeps the count.
    std::uint64_t bytesSent() const { return m_bytes_sent.load(std::memory_order_relaxed); }
    /// \brief Wire payload bytes of the datagrams accepted from peers, each with its token or tag,
    ///   since construction. A move of the channel keeps the count.
    /// \detail A fragment counts when it arrives, whether or not its message ever completes; on a
    ///   server so does the datagram that admits its sender. Nothing else counts: challenges,
    ///   queries, and whatever is dropped for its sender, token or tag.
    std::uint64_t bytesReceived() const { return m_bytes_received.load(std::memory_order_relaxed); }

   private:
    struct Peer {
        PeerId id = PeerId::k_none;
        std::uint32_t addr = 0;       // network byte order
        std::uint16_t port = 0;       // network byte order
        std::uint32_t host_tag = 0;   ///< hostTag of this peer's token; unused on a client
        FragmentAssembler assembler;  ///< this peer's incomplete incoming messages
    };

    void sendToAddress(std::uint32_t addr, std::uint16_t port, std::vector<std::byte> const& bytes);
    /// \brief The wire datagrams for one outgoing payload (fragmentPayload with the next message
    ///   id), each with the learned admission token appended when `with_token` and one is known
    ///   (client side); empty for a payload over k_max_message_bytes, which counts and logs the
    ///   drop (oversizeDrops).
    std::vector<std::vector<std::byte>> wireDatagrams(std::vector<std::byte> const& payload,
                                                      bool with_token);

    /// \brief Whether a host datagram with this first byte carries a tag; false without
    ///   setHostTags.
    [[nodiscard]] bool isTaggedKind(std::byte first_byte) const;
    /// \brief Whether sendTo and broadcast tag `datagram`, a wire datagram with or without its tag
    ///   already behind it; see setHostTags.
    [[nodiscard]] bool leavesTagged(std::vector<std::byte> const& datagram) const;

    platform::SocketHandle m_fd = platform::k_invalid_socket;
    std::vector<Peer> m_peers;
    bool m_peers_fixed = false;  // connectTo was called -> admit nobody else
    std::uint32_t m_next_peer_id = 1;
    /// \brief The first byte a datagram from an unknown address must carry to be admitted; see
    ///   setLatchFilter.
    std::optional<std::uint8_t> m_latch_first_byte;
    /// \brief The first bytes that travel without a tag; unset = no tags, see setHostTags.
    std::optional<std::bitset<256>> m_untagged_first_bytes;
    std::uint64_t m_host_tag_drops = 0;   ///< see hostTagDrops
    std::vector<std::byte> m_full_reply;  ///< see setFullReply; empty = no reply
    /// \brief Whether each newly admitted peer is logged; see setLogNewPeers.
    bool m_log_new_peers = false;
    /// \brief Whether a verified query from `addr` may be answered now under
    ///   k_query_answers_per_window; counts the answer when it may.
    bool admitQueryAnswer(std::uint32_t addr);
    struct QueryWindow {
        std::chrono::steady_clock::time_point start;
        std::size_t answered = 0;
    };
    // See k_query_answers_per_window: per source address (network byte order).
    std::unordered_map<std::uint32_t, QueryWindow> m_query_windows;
    struct AdmissionWindow {
        std::chrono::steady_clock::time_point start;
        std::size_t admitted = 0;
        std::size_t dropped = 0;
    };
    struct AdmissionDecision {
        bool admit = false;
        bool first_of_window = false;    ///< the first admission of the pair's window
        std::size_t dropped_before = 0;  ///< drops of the pair's previous window, if this is first
    };
    /// \brief Whether a new peer at (`addr`, `port`) may be admitted now under
    ///   k_admissions_per_window; counts the admission or the drop.
    AdmissionDecision admitNewPeer(std::uint32_t addr, std::uint16_t port);
    // See k_admissions_per_window: keyed on (address << 16 | port), network byte order.
    std::unordered_map<std::uint64_t, AdmissionWindow> m_admission_windows;
    std::uint64_t m_admissions = 0;       ///< see admissions
    std::uint64_t m_admission_drops = 0;  ///< see admissionDrops
    // See setQueryResponder: one responder per request first byte, keyed on it.
    std::unordered_map<std::uint8_t, std::function<std::vector<std::byte>()>> m_query_responders;
    // The per-session 128-bit secret, the SipHash-2-4 key admission tokens are
    // derived with (see the class comment and udp_channel.cpp's
    // tokenForAddress), never sent or logged: minted once, up front,
    // whether or not setLatchFilter ever turns on enforcement -- cheap, and
    // keeps the enable/disable logic entirely in one place (the latch check).
    // Server side only. Binding each token to (address, port) rather than
    // handing out this value itself is what makes the round trip mean
    // something: it stops blind/spoofed floods, which is the
    // attack vector. It does NOT stop an attacker with many addresses it can
    // actually receive at (a real botnet) -- each such address can still
    // complete its own round trip and claim its own slot, same as any other
    // legitimate joiner. That residual is accepted; nothing short of
    // per-connection proof-of-work or an external identity system closes it,
    // and neither fits this prototype.
    SipHashKey m_session_secret;
    // Client side only: the token this channel has learned -- for ITS OWN
    // address -- from the server's out-of-band challenge reply, attached to
    // every outgoing datagram from then on. Unset until the first reply
    // arrives.
    std::optional<std::uint64_t> m_learned_token;
    bool m_accept_challenge = true;       ///< see setAcceptChallenge
    std::uint32_t m_next_message_id = 0;  ///< the next fragmentPayload id; random at construction
    std::uint64_t m_oversize_drops = 0;   ///< see oversizeDrops
    bool m_oversize_logged = false;       ///< the first oversize drop has printed its line
    platform::SocketBufferSizes m_socket_buffers;   ///< see socketBuffers
    bool m_send_failure_logged = false;             ///< the first send failure has printed its line
    std::atomic<std::uint64_t> m_send_failures{0};  ///< see sendFailures
    std::atomic<std::uint64_t> m_bytes_sent{0};
    std::atomic<std::uint64_t> m_bytes_received{0};
};

}  // namespace unbound
