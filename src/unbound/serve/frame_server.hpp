/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/platform/socket_types.hpp"

// The loopback HTTP server behind the live model viewer: the configure page asks it for frames from
// another port than the page's own, over connections it keeps open.
namespace unbound {

/// \brief The most connections a FrameServer keeps open.
inline constexpr std::size_t k_frame_server_max_connections = 8;

/// \brief The longest request a FrameServer reads, request line and headers included, bytes.
inline constexpr std::size_t k_frame_server_max_request_bytes = 65'536;

/// \brief How long a FrameServer waits for the rest of a begun request, and how long a client may
///   take over one answer.
inline constexpr std::chrono::milliseconds k_frame_server_io_limit{2'000};

/// \brief One request a FrameServer hands to its caller.
struct FrameRequest {
    std::string method;
    std::string target;
    std::string body;
};

/// \brief The answer to one FrameRequest.
struct FrameReply {
    std::string status = "200 OK";  ///< code and reason
    std::string content_type = "text/plain";
    /// Further header lines as name and value, without line ends.
    std::vector<std::pair<std::string, std::string>> headers;
    std::vector<std::uint8_t> body;
};

/// \brief A small HTTP/1.1 server on 127.0.0.1 for the pages of one configure panel. It never
///   waits for a client that sends nothing: several connections stay open side by side and are
///   served from the caller's own loop.
/// \detail Connections are kept open between requests (each answer carries Content-Length) until
///   the client closes, a request carries `Connection: close` (any case), or a rule below closes
///   them. A client that closes only its sending side still gets the answers to the requests it
///   completed. Every answer to an accepted request carries, beside the reply's own headers,
///   Cache-Control: no-store, X-Content-Type-Options: nosniff, Vary: Origin,
///   Access-Control-Allow-Origin with the request's Origin, and Access-Control-Expose-Headers:
///   X-Frame-Width, X-Frame-Height, X-Frame-Micros.
///   Closed without an answer: a request above k_frame_server_max_request_bytes, headers included;
///   a request without a readable request line ("<method> <target> HTTP/1.x") or whose length is
///   not readable (a Content-Length that is no plain decimal number or is given twice, or any
///   Transfer-Encoding); a request begun but not complete within k_frame_server_io_limit; a client
///   that does not take its whole answer within that time. A connection on which no request was
///   begun is never closed for its silence; when one more than k_frame_server_max_connections would
///   be open, the one silent for longest (since its last byte or its last answer) is closed.
class FrameServer {
   public:
    using Handler = std::function<FrameReply(FrameRequest const&)>;

    /// \brief Binds 127.0.0.1 on a port the OS picks; serves pages of the panel on `panel_port`.
    /// \detail No socket of it is inherited by child processes.
    /// \throws std::runtime_error on socket failure.
    explicit FrameServer(std::uint16_t panel_port);
    /// \brief Closes the listening socket and every connection.
    ~FrameServer();
    FrameServer(FrameServer const&) = delete;
    FrameServer& operator=(FrameServer const&) = delete;

    /// \brief The bound port.
    [[nodiscard]] std::uint16_t port() const;

    /// \brief Takes what has arrived, answers every complete request and returns without waiting
    /// for
    ///   more; the number of requests handed to `handler`.
    /// \detail At most one request per connection and call, so two busy clients take turns. A
    ///   request for which panelPageOrigin gives nothing is answered 403 text/plain "request from
    ///   another page refused\n" without any Access-Control header, its connection closed, and
    ///   neither handed to `handler` nor counted. Blocks only inside `handler` and while a client
    ///   takes its answer.
    std::size_t poll(Handler const& handler);

   private:
    /// \brief One open connection and what has arrived on it.
    struct Connection {
        platform::SocketHandle socket = platform::k_invalid_socket;
        /// Received and not yet answered, from the start of a request.
        std::string received;
        /// When the request at the front of `received` began.
        std::chrono::steady_clock::time_point begun_at;
        /// The last byte or the last answer.
        std::chrono::steady_clock::time_point active_at;
        /// The client sends no more.
        bool ended = false;
    };

    /// \brief Moves what waits on `connection`'s socket into `received`, up to one byte above
    ///   k_frame_server_max_request_bytes.
    static void receive(Connection* connection);

    /// \brief Answers the request at the front of `connection`, if it is complete, and adds 1 to
    ///   `*handed` when `handler` had it; whether the connection stays open.
    bool serve(Connection* connection, Handler const& handler, std::size_t* handed) const;

    /// \brief Closes the connection silent for longest when the limit is reached, with what waits
    ///   on every connection received first.
    void makeRoom();

    platform::SocketHandle m_listener = platform::k_invalid_socket;
    std::uint16_t m_port = 0;
    std::uint16_t m_panel_port = 0;
    std::vector<Connection> m_connections;
};

}  // namespace unbound
