/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/udp_channel.hpp"

#include <array>
#include <cstdio>
#include <memory>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/siphash.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"

namespace unbound {

namespace {

// The receive buffer: UDP's max payload, so a stranger's oversize datagram is read whole and
// then judged, never truncated into something that looks valid. receive() leaves it uncleared, so
// only the bytes a datagram filled may be read.
constexpr std::size_t k_max_datagram = 65536;

// The admission token's wire size: a plain 8-byte little-endian value
// trailing the app's own payload -- see UdpChannel's class comment.
constexpr std::size_t k_token_bytes = 8;
static_assert(k_token_bytes == k_transport_trailer_bytes);
// The host's tag travels where a client's datagram has its token, so it fits the same reserve.
static_assert(UdpChannel::k_host_tag_bytes <= k_transport_trailer_bytes);
// Reserved leading byte for the server's out-of-band token-challenge reply.
// MessageType (net/messages.hpp) starts numbering at 1, so 0 can never
// collide with a real app message and is consumed entirely inside this
// transport -- the app never sees it.
constexpr std::byte k_token_challenge_tag{0};

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("UdpChannel: ") + what + ": " +
                             platform::lastSocketErrorText());
}

// Four words of the OS's own randomness, with no generator in between.
SipHashKey randomSessionSecret() {
    std::random_device rd;
    auto const half = [&rd] {
        auto const low = static_cast<std::uint32_t>(rd());
        auto const high = static_cast<std::uint32_t>(rd());
        return static_cast<std::uint64_t>(low) | (static_cast<std::uint64_t>(high) << 32);
    };
    std::uint64_t const k0 = half();
    std::uint64_t const k1 = half();
    return SipHashKey{k0, k1};
}

std::uint32_t randomMessageId() {
    std::random_device rd;
    return static_cast<std::uint32_t>(rd());
}

void putTokenLE(std::vector<std::byte>& out, std::uint64_t token) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<std::byte>((token >> (8 * i)) & 0xFFU));
}

std::uint64_t getTokenLE(std::byte const* p) {
    std::uint64_t v = 0;
    for (int i = 0; i < 8; ++i)
        v |= static_cast<std::uint64_t>(std::to_integer<std::uint8_t>(p[i])) << (8 * i);
    return v;
}

// SplitMix64's finalizer: a bijection that spreads every input bit, for hostTag alone. Not a
// cryptographic hash, and it need not be: it takes the token, never the session secret. Whoever
// reads a tag reads the traffic, and with it the token, already, and the token gives no way back
// to the secret (see tokenForAddress). Both ends compute the tag, so the function is part of the
// wire protocol.
std::uint64_t avalanche(std::uint64_t x) {
    x ^= x >> 30;
    x *= 0xBF58476D1CE4E5B9ULL;
    x ^= x >> 27;
    x *= 0x94D049BB133111EBULL;
    x ^= x >> 31;
    return x;
}

// The admission token for one specific peer address: bound to (address,
// port), not a single value shared by the whole session -- a token minted
// for A is worthless presented from spoofed B, because the server never
// computes/accepts that value for B. See UdpChannel's class comment.
// SipHash-2-4 of the 6 bytes `addr`, `port` (as in sockaddr_in, each least significant byte
// first), so nobody who collects tokens can work out `secret`.
std::uint64_t tokenForAddress(SipHashKey const& secret, std::uint32_t addr, std::uint16_t port) {
    std::array<std::byte, sizeof(addr) + sizeof(port)> message{};
    for (std::size_t i = 0; i < sizeof(addr); ++i) {
        message[i] = static_cast<std::byte>((addr >> (8 * i)) & 0xFFU);
    }
    for (std::size_t i = 0; i < sizeof(port); ++i) {
        message[sizeof(addr) + i] = static_cast<std::byte>((port >> (8 * i)) & 0xFFU);
    }
    return sipHash24(secret, message);
}

// Whether the last k_token_bytes of a received datagram equal `token`. False
// on anything too short to hold one.
bool hasValidToken(std::byte const* data, std::size_t n, std::uint64_t token) {
    return n >= k_token_bytes && getTokenLE(data + (n - k_token_bytes)) == token;
}

// Writes `tag` little-endian over the last k_host_tag_bytes of `datagram`.
void writeHostTagLE(std::vector<std::byte>& datagram, std::uint32_t tag) {
    std::size_t const start = datagram.size() - UdpChannel::k_host_tag_bytes;
    for (std::size_t i = 0; i < UdpChannel::k_host_tag_bytes; ++i) {
        datagram[start + i] = static_cast<std::byte>((tag >> (8 * i)) & 0xFFU);
    }
}

// Whether a received datagram holds at least one byte and then ends in `tag`, little-endian.
bool endsInHostTag(std::byte const* data, std::size_t n, std::uint32_t tag) {
    if (n < 1 + UdpChannel::k_host_tag_bytes) return false;
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < UdpChannel::k_host_tag_bytes; ++i) {
        value |= std::to_integer<std::uint32_t>(data[n - UdpChannel::k_host_tag_bytes + i])
                 << (8 * i);
    }
    return value == tag;
}

// The 9-byte out-of-band token challenge: the reserved tag, then `token` little-endian. The only
// reply an unverified sender ever gets (a token-less Hello or an unverified query).
std::vector<std::byte> challengeDatagram(std::uint64_t token) {
    std::vector<std::byte> challenge;
    challenge.reserve(1 + k_token_bytes);
    challenge.push_back(k_token_challenge_tag);
    putTokenLE(challenge, token);
    return challenge;
}

}  // namespace

UdpChannel::UdpChannel(std::uint16_t local_port)
    : m_session_secret(randomSessionSecret()), m_next_message_id(randomMessageId()) {
    platform::initSockets();
    m_fd = platform::openUdpSocketNoInherit();
    if (!platform::isValidSocket(m_fd)) fail("socket");
    if (!platform::setNonBlocking(m_fd)) fail("set O_NONBLOCK");
    // Best-effort (Windows only; a no-op elsewhere): a failed ioctl leaves the socket usable, just
    // still liable to the ICMP-port-unreachable receive error udp_channel.hpp's receive() also
    // tolerates.
    (void)platform::disableUdpConnectionReset(m_fd);
    // Deep buffers absorb a host's per-cadence burst to every joiner and the inputs that queue
    // up during a long tick; best effort, so a capped grant still leaves a working socket.
    m_socket_buffers = platform::requestSocketBuffers(
        m_fd, platform::SocketBufferSizes{.send_bytes = k_requested_send_buffer_bytes,
                                          .receive_bytes = k_requested_receive_buffer_bytes});

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    // ANY, not LOOPBACK: a loopback bind can only ever hear same-machine
    // peers, which silently breaks real two-machine LAN play. The latch
    // filter (setLatchFilter) is the compensating guard on the open port.
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(local_port);
    if (::bind(m_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
}

UdpChannel::~UdpChannel() { platform::closeSocket(m_fd); }

UdpChannel::UdpChannel(UdpChannel&& other) noexcept
    : m_fd(other.m_fd),
      m_peers(std::move(other.m_peers)),
      m_peers_fixed(other.m_peers_fixed),
      m_next_peer_id(other.m_next_peer_id),
      m_latch_first_byte(other.m_latch_first_byte),
      m_untagged_first_bytes(other.m_untagged_first_bytes),
      m_host_tag_drops(other.m_host_tag_drops),
      m_full_reply(std::move(other.m_full_reply)),
      m_log_new_peers(other.m_log_new_peers),
      m_query_windows(std::move(other.m_query_windows)),
      m_admission_windows(std::move(other.m_admission_windows)),
      m_admissions(other.m_admissions),
      m_admission_drops(other.m_admission_drops),
      m_query_responders(std::move(other.m_query_responders)),
      m_session_secret(other.m_session_secret),
      m_learned_token(other.m_learned_token),
      m_accept_challenge(other.m_accept_challenge),
      m_next_message_id(other.m_next_message_id),
      m_oversize_drops(other.m_oversize_drops),
      m_oversize_logged(other.m_oversize_logged),
      m_socket_buffers(other.m_socket_buffers),
      m_send_failure_logged(other.m_send_failure_logged),
      m_send_failures(other.m_send_failures.load(std::memory_order_relaxed)),
      m_bytes_sent(other.m_bytes_sent.load(std::memory_order_relaxed)),
      m_bytes_received(other.m_bytes_received.load(std::memory_order_relaxed)) {
    other.m_fd = platform::k_invalid_socket;
    other.m_peers.clear();
}

UdpChannel& UdpChannel::operator=(UdpChannel&& other) noexcept {
    if (this != &other) {
        platform::closeSocket(m_fd);
        m_fd = other.m_fd;
        m_peers = std::move(other.m_peers);
        m_peers_fixed = other.m_peers_fixed;
        m_next_peer_id = other.m_next_peer_id;
        m_latch_first_byte = other.m_latch_first_byte;
        m_untagged_first_bytes = other.m_untagged_first_bytes;
        m_host_tag_drops = other.m_host_tag_drops;
        m_full_reply = std::move(other.m_full_reply);
        m_log_new_peers = other.m_log_new_peers;
        m_query_windows = std::move(other.m_query_windows);
        m_admission_windows = std::move(other.m_admission_windows);
        m_admissions = other.m_admissions;
        m_admission_drops = other.m_admission_drops;
        m_query_responders = std::move(other.m_query_responders);
        m_session_secret = other.m_session_secret;
        m_learned_token = other.m_learned_token;
        m_accept_challenge = other.m_accept_challenge;
        m_next_message_id = other.m_next_message_id;
        m_oversize_drops = other.m_oversize_drops;
        m_oversize_logged = other.m_oversize_logged;
        m_socket_buffers = other.m_socket_buffers;
        m_send_failure_logged = other.m_send_failure_logged;
        m_send_failures.store(other.m_send_failures.load(std::memory_order_relaxed),
                              std::memory_order_relaxed);
        m_bytes_sent.store(other.m_bytes_sent.load(std::memory_order_relaxed),
                           std::memory_order_relaxed);
        m_bytes_received.store(other.m_bytes_received.load(std::memory_order_relaxed),
                               std::memory_order_relaxed);
        other.m_fd = platform::k_invalid_socket;
        other.m_peers.clear();
    }
    return *this;
}

std::uint16_t UdpChannel::localPort() const {
    sockaddr_in addr{};
    platform::SocketLen len = sizeof(addr);
    if (::getsockname(m_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0) fail("getsockname");
    return ntohs(addr.sin_port);
}

void UdpChannel::connectTo(std::string const& host, std::uint16_t port) {
    in_addr addr{};
    if (::inet_pton(AF_INET, host.c_str(), &addr) != 1) fail("inet_pton");
    m_peers.clear();
    m_peers.push_back(Peer{.id = k_server_peer,
                           .addr = addr.s_addr,
                           .port = htons(port),
                           .host_tag = 0,
                           .assembler = {}});
    m_peers_fixed = true;
}

bool UdpChannel::isIpv4Literal(std::string const& host) {
    // inet_pton's IPv4 parser only accepts a dotted-quad that consumes the WHOLE string (no
    // trailing garbage, no leading garbage) -- exactly the literal connectTo will also accept.
    in_addr addr{};
    return ::inet_pton(AF_INET, host.c_str(), &addr) == 1;
}

void UdpChannel::sendToAddress(std::uint32_t addr, std::uint16_t port,
                               std::vector<std::byte> const& bytes) {
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = addr;
    dest.sin_port = port;
    // Best-effort, exactly like the wire: a failed send is dropped like a datagram lost in
    // flight, but counted (sendFailures) so a full send buffer shows.
    auto const sent =
        ::sendto(m_fd, platform::sendBuffer(bytes.data()), platform::bufferLen(bytes.size()), 0,
                 reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
    if (sent < 0) {
        std::string const reason = platform::lastSocketErrorText();
        m_send_failures.fetch_add(1, std::memory_order_relaxed);
        if (!m_send_failure_logged) {
            m_send_failure_logged = true;
            std::printf("[net] an outgoing datagram of %zu bytes was not sent: %s\n", bytes.size(),
                        reason.c_str());
        }
        return;
    }
    m_bytes_sent.fetch_add(static_cast<std::uint64_t>(sent), std::memory_order_relaxed);
}

std::vector<std::vector<std::byte>> UdpChannel::wireDatagrams(std::vector<std::byte> const& payload,
                                                              bool with_token) {
    std::vector<std::vector<std::byte>> datagrams = fragmentPayload(payload, m_next_message_id++);
    if (datagrams.empty()) {
        ++m_oversize_drops;
        if (!m_oversize_logged) {
            m_oversize_logged = true;
            std::printf("[net] dropped an outgoing message of %zu bytes: over the %zu-byte limit\n",
                        payload.size(), k_max_message_bytes);
        }
        return datagrams;
    }
    // Client side, once a token is known: every outgoing datagram (each fragment) carries it, so
    // the very next retry after a challenge reply is already admissible (see the class comment).
    // Before it's known (the first Hello or any no-token session), this is a no-op.
    if (with_token && m_peers_fixed && m_learned_token) {
        for (std::vector<std::byte>& d : datagrams) putTokenLE(d, *m_learned_token);
    }
    return datagrams;
}

void UdpChannel::setQueryResponder(std::uint8_t request_first_byte,
                                   std::function<std::vector<std::byte>()> responder) {
    m_query_responders[request_first_byte] = std::move(responder);
}

void UdpChannel::sendQuery(std::vector<std::byte> const& request) {
    if (!m_peers_fixed || m_peers.empty() || request.empty() || request[0] == k_fragment_tag ||
        request.size() + k_token_bytes > k_max_datagram_bytes) {
        return;
    }
    std::vector<std::byte> datagram = request;
    putTokenLE(datagram, m_learned_token.value_or(0));
    sendToAddress(m_peers.front().addr, m_peers.front().port, datagram);
}

std::uint32_t UdpChannel::hostTag(std::uint64_t token) {
    return static_cast<std::uint32_t>(avalanche(token));
}

void UdpChannel::setHostTags(std::span<std::uint8_t const> untagged_first_bytes) {
    m_untagged_first_bytes.emplace();
    for (std::uint8_t const first_byte : untagged_first_bytes) {
        m_untagged_first_bytes->set(first_byte);
    }
}

bool UdpChannel::isTaggedKind(std::byte first_byte) const {
    return m_untagged_first_bytes &&
           !m_untagged_first_bytes->test(std::to_integer<std::size_t>(first_byte));
}

bool UdpChannel::leavesTagged(std::vector<std::byte> const& datagram) const {
    return m_latch_first_byte && !datagram.empty() && isTaggedKind(datagram.front());
}

void UdpChannel::sendTo(PeerId peer, std::vector<std::byte> payload) {
    for (Peer const& p : m_peers) {
        if (p.id != peer) continue;
        for (std::vector<std::byte>& d : wireDatagrams(payload, true)) {
            if (leavesTagged(d)) {
                d.resize(d.size() + k_host_tag_bytes);
                writeHostTagLE(d, p.host_tag);
            }
            sendToAddress(p.addr, p.port, d);
        }
        return;
    }
}

void UdpChannel::broadcast(std::vector<std::byte> payload) {
    if (m_peers.empty()) return;
    std::vector<std::vector<std::byte>> datagrams = wireDatagrams(payload, true);
    for (std::vector<std::byte>& d : datagrams) {
        if (leavesTagged(d)) d.resize(d.size() + k_host_tag_bytes);
    }
    for (Peer const& p : m_peers) {
        for (std::vector<std::byte>& d : datagrams) {
            if (leavesTagged(d)) writeHostTagLE(d, p.host_tag);
            sendToAddress(p.addr, p.port, d);
        }
    }
}

void UdpChannel::disconnect(PeerId peer) {
    // Connectionless: forgetting the address is the whole disconnect. The same
    // client may come back, and is then admitted as a new peer.
    std::erase_if(m_peers, [peer](Peer const& p) { return p.id == peer; });
}

bool UdpChannel::admitQueryAnswer(std::uint32_t addr) {
    auto const now = std::chrono::steady_clock::now();
    auto const expired = [&](QueryWindow const& window) {
        return now - window.start >= k_query_window;
    };
    auto it = m_query_windows.find(addr);
    if (it == m_query_windows.end()) {
        if (m_query_windows.size() >= k_query_limit_addresses) {
            std::erase_if(m_query_windows,
                          [&](auto const& entry) { return expired(entry.second); });
            if (m_query_windows.size() >= k_query_limit_addresses) return false;
        }
        it = m_query_windows.emplace(addr, QueryWindow{now, 0}).first;
    } else if (expired(it->second)) {
        it->second = QueryWindow{now, 0};
    }
    if (it->second.answered >= k_query_answers_per_window) return false;
    ++it->second.answered;
    return true;
}

UdpChannel::AdmissionDecision UdpChannel::admitNewPeer(std::uint32_t addr, std::uint16_t port) {
    auto const now = std::chrono::steady_clock::now();
    auto const expired = [&](AdmissionWindow const& window) {
        return now - window.start >= k_admission_window;
    };
    std::uint64_t const key = (static_cast<std::uint64_t>(addr) << 16) | port;
    AdmissionDecision decision;
    auto it = m_admission_windows.find(key);
    if (it == m_admission_windows.end()) {
        if (m_admission_windows.size() >= k_admission_limit_entries) {
            std::erase_if(m_admission_windows,
                          [&](auto const& entry) { return expired(entry.second); });
            if (m_admission_windows.size() >= k_admission_limit_entries) {
                ++m_admission_drops;
                return decision;
            }
        }
        it = m_admission_windows.emplace(key, AdmissionWindow{now, 0, 0}).first;
    } else if (expired(it->second)) {
        decision.dropped_before = it->second.dropped;
        it->second = AdmissionWindow{now, 0, 0};
    }
    if (it->second.admitted >= k_admissions_per_window) {
        ++it->second.dropped;
        ++m_admission_drops;
        return AdmissionDecision{};
    }
    decision.first_of_window = it->second.admitted == 0;
    ++it->second.admitted;
    ++m_admissions;
    decision.admit = true;
    return decision;
}

std::vector<Datagram> UdpChannel::receive() {
    // On Windows, a sendto to a since-closed peer's port comes back as an ICMP port-unreachable
    // that surfaces on the NEXT recvfrom as WSAECONNRESET/WSAENETRESET (k_connection_reset) --
    // one departed joiner must not stall every other joiner's datagrams queued behind it, so this
    // is a retry exactly like EINTR. Bounded so a socket stuck returning nothing but errors still
    // returns control to the caller instead of spinning forever.
    constexpr std::size_t k_max_consecutive_errors = 64;
    std::vector<Datagram> out;
    bool right_tag_seen_in_this_call = false;
    auto const buf = std::make_unique_for_overwrite<std::byte[]>(k_max_datagram);
    for (std::size_t reads = 0, consecutive_errors = 0; reads < k_max_datagrams_per_receive;) {
        sockaddr_in src{};
        platform::SocketLen src_len = sizeof(src);
        platform::SocketSSize const n =
            ::recvfrom(m_fd, platform::recvBuffer(buf.get()), platform::bufferLen(k_max_datagram),
                       0, reinterpret_cast<sockaddr*>(&src), &src_len);
        if (n < 0) {
            platform::SocketError const error = platform::lastSocketError();
            if (error == platform::SocketError::k_interrupted ||
                error == platform::SocketError::k_connection_reset) {
                if (++consecutive_errors >= k_max_consecutive_errors) break;
                continue;
            }
            break;  // nothing more queued, or a real error -- ends this drain pass
        }
        consecutive_errors = 0;
        ++reads;
        auto const un = static_cast<std::size_t>(n);
        PeerId from = PeerId::k_none;
        Peer* known = nullptr;
        for (Peer& p : m_peers) {
            if (src.sin_addr.s_addr == p.addr && src.sin_port == p.port) {
                from = p.id;
                known = &p;
                break;
            }
        }
        std::size_t payload_len = un;  // trimmed below when a token trailer applies
        if (from != PeerId::k_none) {
            // Client side: the server's out-of-band token-challenge reply,
            // recognized by its reserved tag -- never delivered to the app, and
            // it replaces the learned token only while challenges are accepted
            // (see setAcceptChallenge) and none of this call's datagrams has
            // shown yet that the learned token is right (see setHostTags).
            if (m_peers_fixed && un == 1 + k_token_bytes && buf[0] == k_token_challenge_tag) {
                if (m_accept_challenge && !right_tag_seen_in_this_call)
                    m_learned_token = getTokenLE(&buf[1]);
                continue;
            }
            // Client side, proof of origin (see setHostTags): judged per wire datagram, so a
            // forged fragment never reaches the assembler.
            if (m_peers_fixed && m_untagged_first_bytes && m_learned_token &&
                (un < 1 || isTaggedKind(buf[0]))) {
                if (!endsInHostTag(buf.get(), un, hostTag(*m_learned_token))) {
                    ++m_host_tag_drops;
                    continue;
                }
                right_tag_seen_in_this_call = true;
                payload_len = un - k_host_tag_bytes;
            }
            // Server side, admission-token enforcement on: every datagram from
            // an already-admitted peer is still checked against the token
            // computed for ITS OWN (address, port), so a mismatch (never
            // expected from a real client, since src IS that peer's own
            // address here) is dropped -- the one datagram, not the peer's
            // slot.
            if (m_latch_first_byte) {
                std::uint64_t const expected =
                    tokenForAddress(m_session_secret, src.sin_addr.s_addr, src.sin_port);
                if (!hasValidToken(buf.get(), un, expected)) continue;
                payload_len = un - k_token_bytes;
            }
            m_bytes_received.fetch_add(un, std::memory_order_relaxed);
            std::optional<std::vector<std::byte>> whole =
                known->assembler.accept(std::span<std::byte const>(buf.get(), payload_len));
            if (whole) out.push_back(Datagram{from, std::move(*whole)});
            continue;
        } else {
            // A fragment never admits a peer and is never a query.
            if (un >= 1 && buf[0] == k_fragment_tag) continue;
            // Out-of-band query (server browser ping, minimap overview query, ...): answer the
            // sender directly, never admit, never deliver. One responder per first byte.
            // The full reply goes only to a sender whose trailer is its own address's token; an
            // unverified one gets the 9-byte challenge, never more than it sent (see the header).
            if (un >= 1) {
                auto const it = m_query_responders.find(std::to_integer<std::uint8_t>(buf[0]));
                if (it != m_query_responders.end()) {
                    if (un < 1 + k_token_bytes) continue;
                    std::uint64_t const expected =
                        tokenForAddress(m_session_secret, src.sin_addr.s_addr, src.sin_port);
                    if (!hasValidToken(buf.get(), un, expected)) {
                        sendToAddress(src.sin_addr.s_addr, src.sin_port,
                                      challengeDatagram(expected));
                        continue;
                    }
                    if (!admitQueryAnswer(src.sin_addr.s_addr)) continue;
                    std::vector<std::byte> const reply = it->second();
                    for (std::vector<std::byte> const& d : wireDatagrams(reply, false)) {
                        sendToAddress(src.sin_addr.s_addr, src.sin_port, d);
                    }
                    continue;
                }
            }
            if (m_peers_fixed) continue;  // client side: strangers can't inject
            // Server side: admit the sender as a new peer. With a latch filter
            // set, only the app's handshake byte may do so; any other stranger
            // datagram is dropped before it reaches the protocol.
            if (m_latch_first_byte &&
                (un < 1 || std::to_integer<std::uint8_t>(buf[0]) != *m_latch_first_byte)) {
                continue;
            }
            // A Hello (or the channel's first-ever datagram, latch-less) that
            // could open a new slot must carry the token for THIS SENDER's
            // OWN (address, port) -- see the class comment and
            // tokenForAddress. A missing/wrong one never admits; the server
            // answers with that address's real token instead, out-of-band
            // (so it only ever reaches whoever can actually receive at the
            // address it claims), and a legitimate client's next retry
            // succeeds automatically. Costs the server one comparison and one
            // reply, never a Peer -- and a token minted for this address is
            // useless replayed from any other one.
            if (m_latch_first_byte) {
                std::uint64_t const expected =
                    tokenForAddress(m_session_secret, src.sin_addr.s_addr, src.sin_port);
                if (!hasValidToken(buf.get(), un, expected)) {
                    sendToAddress(src.sin_addr.s_addr, src.sin_port, challengeDatagram(expected));
                    continue;
                }
                payload_len = un - k_token_bytes;
            }
            // Slot bound: a verified sender is told, see setFullReply.
            if (m_peers.size() >= k_max_peers) {
                if (m_latch_first_byte && !m_full_reply.empty()) {
                    sendToAddress(src.sin_addr.s_addr, src.sin_port, m_full_reply);
                }
                continue;
            }
            AdmissionDecision const decision = admitNewPeer(src.sin_addr.s_addr, src.sin_port);
            if (!decision.admit) continue;
            from = PeerId{m_next_peer_id++};
            std::uint64_t const token =
                tokenForAddress(m_session_secret, src.sin_addr.s_addr, src.sin_port);
            m_peers.push_back(Peer{.id = from,
                                   .addr = src.sin_addr.s_addr,
                                   .port = src.sin_port,
                                   .host_tag = hostTag(token),
                                   .assembler = {}});
            if (m_log_new_peers && decision.first_of_window) {
                char address_text[INET_ADDRSTRLEN] = {};
                ::inet_ntop(AF_INET, &src.sin_addr, address_text, sizeof(address_text));
                if (decision.dropped_before > 0) {
                    std::printf("[net] %s:%u: %zu joins dropped by the rate limit\n", address_text,
                                static_cast<unsigned>(ntohs(src.sin_port)),
                                decision.dropped_before);
                }
                std::printf("[net] first datagram from %s:%u\n", address_text,
                            static_cast<unsigned>(ntohs(src.sin_port)));
            }
        }
        m_bytes_received.fetch_add(un, std::memory_order_relaxed);
        out.push_back(Datagram{from, std::vector<std::byte>(buf.get(), buf.get() + payload_len)});
    }
    return out;
}

}  // namespace unbound
