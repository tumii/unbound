/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/frame_server.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <thread>

#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/serve/request_guard.hpp"

namespace unbound {
namespace {

using Clock = std::chrono::steady_clock;

constexpr int k_listen_backlog = 16;
constexpr std::size_t k_receive_chunk_bytes = 16'384;
constexpr std::chrono::microseconds k_send_retry{100};

enum class RequestState { k_incomplete, k_unreadable, k_complete };

/// \brief What the front of a connection's bytes holds.
struct ParsedRequest {
    RequestState state = RequestState::k_incomplete;
    FrameRequest request;
    /// The header lines, a view into the parsed bytes.
    std::string_view headers;
    /// The whole request's length in bytes.
    std::size_t size = 0;
};

/// \brief Reads "<method> <target> HTTP/1.x" into `request`; false when `line` has another shape.
bool readRequestLine(std::string_view line, FrameRequest* request) {
    std::size_t const first = line.find(' ');
    if (first == 0 || first == std::string_view::npos) return false;
    std::size_t const second = line.find(' ', first + 1);
    if (second == first + 1 || second == std::string_view::npos) return false;
    if (!line.substr(second + 1).starts_with("HTTP/1.")) return false;
    request->method = std::string(line.substr(0, first));
    request->target = std::string(line.substr(first + 1, second - first - 1));
    return true;
}

/// \brief The body's length as `headers` give it, 0 without a Content-Length; nullopt when it
/// cannot
///   be told.
std::optional<std::size_t> bodyLength(std::string_view headers) {
    if (findHeader(headers, "transfer-encoding").count != 0) return std::nullopt;
    HeaderMatch const length = findHeader(headers, "content-length");
    if (length.count == 0) return 0;
    std::size_t bytes = 0;
    char const* const end = length.value.data() + length.value.size();
    auto const [parsed_end, error] = std::from_chars(length.value.data(), end, bytes);
    if (length.count != 1 || error != std::errc{} || parsed_end != end) return std::nullopt;
    return bytes;
}

/// \brief The request at the front of `received`.
ParsedRequest parseRequest(std::string_view received) {
    constexpr std::string_view k_line_end = "\r\n";
    constexpr std::string_view k_head_end = "\r\n\r\n";
    ParsedRequest parsed;
    std::size_t const head_end = received.find(k_head_end);
    if (head_end == std::string_view::npos) {
        if (received.size() > k_frame_server_max_request_bytes) {
            parsed.state = RequestState::k_unreadable;
        }
        return parsed;
    }
    std::size_t const line_end = received.find(k_line_end);
    parsed.headers = received.substr(line_end + k_line_end.size(), head_end - line_end);
    std::optional<std::size_t> const body_bytes = bodyLength(parsed.headers);
    std::size_t const body_begin = head_end + k_head_end.size();
    if (!readRequestLine(received.substr(0, line_end), &parsed.request) || !body_bytes ||
        body_begin > k_frame_server_max_request_bytes ||
        *body_bytes > k_frame_server_max_request_bytes - body_begin) {
        parsed.state = RequestState::k_unreadable;
        return parsed;
    }
    parsed.size = body_begin + *body_bytes;
    if (received.size() < parsed.size) return parsed;
    parsed.request.body = std::string(received.substr(body_begin, *body_bytes));
    parsed.state = RequestState::k_complete;
    return parsed;
}

/// \brief Whether the request asks for its connection to be closed after the answer.
bool asksToClose(std::string_view headers) {
    constexpr std::string_view k_close = "close";
    return std::ranges::equal(
        findHeader(headers, "connection").value, k_close, [](char given, char wanted) {
            return given == wanted || (given >= 'A' && given <= 'Z' && given - 'A' + 'a' == wanted);
        });
}

/// \brief Sends all of `bytes` on the non-blocking `socket`; false when the client is gone or has
///   not taken them by `deadline`.
bool sendAll(platform::SocketHandle socket, std::span<std::uint8_t const> bytes,
             Clock::time_point deadline) {
    while (!bytes.empty()) {
        platform::SocketSSize const sent =
            ::send(socket, platform::sendBuffer(bytes.data()), platform::bufferLen(bytes.size()),
                   platform::k_send_no_signal);
        if (sent > 0) {
            bytes = bytes.subspan(static_cast<std::size_t>(sent));
            continue;
        }
        platform::SocketError const error = platform::lastSocketError();
        if (error == platform::SocketError::k_interrupted) continue;
        if (error != platform::SocketError::k_would_block || Clock::now() >= deadline) return false;
        std::this_thread::sleep_for(k_send_retry);
    }
    return true;
}

/// \brief Sends `reply` with the headers every answer carries, and those that let the page on
///   `origin` read it when there is one; false as sendAll.
bool sendReply(platform::SocketHandle socket, FrameReply const& reply,
               std::optional<std::string_view> origin, bool closing) {
    std::string head = "HTTP/1.1 " + reply.status + "\r\nContent-Type: " + reply.content_type +
                       "\r\nContent-Length: " + std::to_string(reply.body.size()) +
                       "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff"
                       "\r\nVary: Origin\r\n";
    if (origin) {
        head += "Access-Control-Allow-Origin: " + std::string(*origin) +
                "\r\nAccess-Control-Expose-Headers: X-Frame-Width, X-Frame-Height, "
                "X-Frame-Micros\r\n";
    }
    for (auto const& [name, value] : reply.headers) head += name + ": " + value + "\r\n";
    if (closing) head += "Connection: close\r\n";
    head += "\r\n";
    std::vector<std::uint8_t> const head_bytes(head.begin(), head.end());
    Clock::time_point const deadline = Clock::now() + k_frame_server_io_limit;
    return sendAll(socket, head_bytes, deadline) && sendAll(socket, reply.body, deadline);
}

/// \brief The answer to a request that does not come from the panel's page.
FrameReply refusal() {
    constexpr std::string_view k_text = "request from another page refused\n";
    FrameReply reply;
    reply.status = "403 Forbidden";
    reply.body.assign(k_text.begin(), k_text.end());
    return reply;
}

}  // namespace

FrameServer::FrameServer(std::uint16_t panel_port) : m_panel_port(panel_port) {
    platform::initSockets();
    m_listener = platform::openTcpSocketNoInherit();
    auto const fail = [this](std::string const& what) {
        std::string const reason = platform::lastSocketErrorText();
        platform::closeSocket(m_listener);
        throw std::runtime_error("frame server: " + what + ": " + reason);
    };
    if (!platform::isValidSocket(m_listener)) fail("socket");
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    platform::SocketLen length = sizeof(address);
    if (::bind(m_listener, reinterpret_cast<sockaddr*>(&address), length) != 0) fail("bind");
    if (::listen(m_listener, k_listen_backlog) != 0) fail("listen");
    if (::getsockname(m_listener, reinterpret_cast<sockaddr*>(&address), &length) != 0) {
        fail("getsockname");
    }
    if (!platform::setNonBlocking(m_listener)) fail("non-blocking mode");
    m_port = ntohs(address.sin_port);
}

FrameServer::~FrameServer() {
    for (Connection const& connection : m_connections) platform::closeSocket(connection.socket);
    platform::closeSocket(m_listener);
}

std::uint16_t FrameServer::port() const { return m_port; }

void FrameServer::receive(Connection* connection) {
    std::array<char, k_receive_chunk_bytes> chunk{};
    constexpr std::size_t k_most = k_frame_server_max_request_bytes + 1;
    while (!connection->ended && connection->received.size() < k_most) {
        std::size_t const wanted = std::min(chunk.size(), k_most - connection->received.size());
        platform::SocketSSize const got = ::recv(
            connection->socket, platform::recvBuffer(chunk.data()), platform::bufferLen(wanted), 0);
        if (got > 0) {
            connection->active_at = Clock::now();
            if (connection->received.empty()) connection->begun_at = connection->active_at;
            connection->received.append(chunk.data(), static_cast<std::size_t>(got));
            continue;
        }
        if (got < 0) {
            platform::SocketError const error = platform::lastSocketError();
            if (error == platform::SocketError::k_interrupted) continue;
            if (error == platform::SocketError::k_would_block) return;
            connection->received.clear();
        }
        connection->ended = true;
    }
}

bool FrameServer::serve(Connection* connection, Handler const& handler, std::size_t* handed) const {
    ParsedRequest const parsed = parseRequest(connection->received);
    if (parsed.state == RequestState::k_unreadable) return false;
    if (parsed.state == RequestState::k_incomplete) {
        return !connection->ended &&
               (connection->received.empty() ||
                Clock::now() - connection->begun_at < k_frame_server_io_limit);
    }
    std::optional<std::string_view> const origin = panelPageOrigin(parsed.headers, m_panel_port);
    if (!origin) {
        static_cast<void>(sendReply(connection->socket, refusal(), std::nullopt, true));
        return false;
    }
    ++*handed;
    bool const closing = asksToClose(parsed.headers);
    bool const taken = sendReply(connection->socket, handler(parsed.request), origin, closing);
    connection->received.erase(0, parsed.size);
    connection->active_at = Clock::now();
    connection->begun_at = connection->active_at;
    return taken && !closing;
}

void FrameServer::makeRoom() {
    if (m_connections.size() < k_frame_server_max_connections) return;
    for (Connection& connection : m_connections) receive(&connection);
    auto const silent = std::ranges::min_element(m_connections, {}, &Connection::active_at);
    platform::closeSocket(silent->socket);
    m_connections.erase(silent);
}

std::size_t FrameServer::poll(Handler const& handler) {
    std::size_t handed = 0;
    for (std::size_t i = 0; i < m_connections.size();) {
        receive(&m_connections[i]);
        if (serve(&m_connections[i], handler, &handed)) {
            ++i;
            continue;
        }
        platform::closeSocket(m_connections[i].socket);
        m_connections.erase(m_connections.begin() + static_cast<std::ptrdiff_t>(i));
    }
    for (std::size_t accepted = 0; accepted < k_frame_server_max_connections; ++accepted) {
        Connection connection;
        connection.socket = platform::acceptNoInherit(m_listener);
        if (!platform::isValidSocket(connection.socket)) break;
        int const on = 1;
        ::setsockopt(connection.socket, IPPROTO_TCP, TCP_NODELAY, platform::sendBuffer(&on),
                     static_cast<platform::SocketLen>(sizeof(on)));
        connection.active_at = Clock::now();
        if (platform::setNonBlocking(connection.socket)) {
            receive(&connection);
            if (serve(&connection, handler, &handed)) {
                makeRoom();
                m_connections.push_back(std::move(connection));
                continue;
            }
        }
        platform::closeSocket(connection.socket);
    }
    return handed;
}

}  // namespace unbound
