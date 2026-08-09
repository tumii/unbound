#include "src/unbound/net/udp_channel.hpp"

#include <stdexcept>
#include <utility>

#include "src/unbound/platform/socket.hpp"

namespace unbound {

namespace {

// UDP's max payload; a serialized snapshot is far smaller for the prototype.
constexpr std::size_t k_max_datagram = 65536;

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("UdpChannel: ") + what + ": " +
                             platform::lastSocketErrorText());
}

}  // namespace

UdpChannel::UdpChannel(std::uint16_t local_port) {
    platform::initSockets();
    m_fd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (!platform::isValidSocket(m_fd)) fail("socket");
    if (!platform::setNonBlocking(m_fd)) fail("set O_NONBLOCK");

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
      m_query_first_byte(other.m_query_first_byte),
      m_query_responder(std::move(other.m_query_responder)) {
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
        m_query_first_byte = other.m_query_first_byte;
        m_query_responder = std::move(other.m_query_responder);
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
    m_peers.push_back(Peer{k_server_peer, addr.s_addr /* already network order */, htons(port)});
    m_peers_fixed = true;
}

void UdpChannel::sendToAddress(std::uint32_t addr, std::uint16_t port,
                               std::vector<std::byte> const& bytes) {
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    dest.sin_addr.s_addr = addr;
    dest.sin_port = port;
    // Best-effort, exactly like the wire: a failed send is silently dropped,
    // indistinguishable from a datagram lost in flight.
    ::sendto(m_fd, bytes.data(), bytes.size(), 0, reinterpret_cast<sockaddr*>(&dest), sizeof(dest));
}

void UdpChannel::sendTo(PeerId peer, std::vector<std::byte> payload) {
    for (Peer const& p : m_peers) {
        if (p.id != peer) continue;
        sendToAddress(p.addr, p.port, payload);
        return;
    }
}

void UdpChannel::broadcast(std::vector<std::byte> payload) {
    for (Peer const& p : m_peers) sendToAddress(p.addr, p.port, payload);
}

void UdpChannel::disconnect(PeerId peer) {
    // Connectionless: forgetting the address is the whole disconnect. The same
    // client may come back, and is then admitted as a new peer.
    std::erase_if(m_peers, [peer](Peer const& p) { return p.id == peer; });
}

std::vector<Datagram> UdpChannel::receive() {
    std::vector<Datagram> out;
    std::vector<std::byte> buf(k_max_datagram);
    for (;;) {
        sockaddr_in src{};
        platform::SocketLen src_len = sizeof(src);
        platform::SocketSSize const n = ::recvfrom(m_fd, buf.data(), buf.size(), 0,
                                                   reinterpret_cast<sockaddr*>(&src), &src_len);
        if (n < 0) {
            // EINTR is a retry; anything else -- nothing more queued, or a real
            // error -- ends this drain pass.
            if (platform::lastSocketError() == platform::SocketError::k_interrupted) continue;
            break;
        }
        PeerId from = PeerId::k_none;
        for (Peer const& p : m_peers) {
            if (src.sin_addr.s_addr == p.addr && src.sin_port == p.port) {
                from = p.id;
                break;
            }
        }
        if (from == PeerId::k_none) {
            // Out-of-band query (server browser ping): answer the sender
            // directly, never admit, never deliver.
            if (m_query_first_byte && n >= 1 &&
                std::to_integer<std::uint8_t>(buf[0]) == *m_query_first_byte && m_query_responder) {
                std::vector<std::byte> const reply = m_query_responder();
                ::sendto(m_fd, reply.data(), reply.size(), 0, reinterpret_cast<sockaddr*>(&src),
                         src_len);
                continue;
            }
            if (m_peers_fixed) continue;  // client side: strangers can't inject
            // Server side: admit the sender as a new peer. With a latch filter
            // set, only the app's handshake byte may do so; any other stranger
            // datagram is dropped before it reaches the protocol.
            if (m_latch_first_byte &&
                (n < 1 || std::to_integer<std::uint8_t>(buf[0]) != *m_latch_first_byte)) {
                continue;
            }
            if (m_peers.size() >= k_max_peers) continue;  // slot bound, see the header
            from = PeerId{m_next_peer_id++};
            m_peers.push_back(Peer{from, src.sin_addr.s_addr, src.sin_port});
        }
        out.push_back(Datagram{from, std::vector<std::byte>(buf.begin(), buf.begin() + n)});
    }
    return out;
}

}  // namespace unbound
