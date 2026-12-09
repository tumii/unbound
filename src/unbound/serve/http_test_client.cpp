/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/http_test_client.hpp"

#include <cstddef>
#include <sstream>

#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/platform/socket_types.hpp"

namespace unbound {

std::optional<std::string> httpRequest(std::uint16_t port, std::string const& method,
                                       std::string const& target, std::string const& body) {
    platform::initSockets();
    platform::SocketHandle const fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (!platform::isValidSocket(fd)) return std::nullopt;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        platform::closeSocket(fd);
        return std::nullopt;
    }
    std::ostringstream request;
    request << method << " " << target << " HTTP/1.1\r\nHost: 127.0.0.1\r\n"
            << "Content-Length: " << body.size() << "\r\n\r\n"
            << body;
    std::string const text = request.str();
    if (::send(fd, platform::sendBuffer(text.data()), platform::bufferLen(text.size()), 0) !=
        static_cast<platform::SocketSSize>(text.size())) {
        platform::closeSocket(fd);
        return std::nullopt;
    }
    std::string response;
    char buf[4096];
    for (;;) {
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0);
        if (n <= 0) break;  // Connection: close -- EOF ends the response
        response.append(buf, static_cast<std::size_t>(n));
    }
    platform::closeSocket(fd);
    return response;
}

}  // namespace unbound
