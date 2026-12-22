/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/http_test_client.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <sstream>
#include <string>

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

std::optional<std::string> httpRequestWithHeaders(std::uint16_t port, std::string const& method,
                                                  std::string const& target,
                                                  std::string const& headers,
                                                  std::string const& body) {
    platform::initSockets();
    platform::SocketHandle const fd = platform::openTcpSocketNoInherit();
    if (!platform::isValidSocket(fd)) return std::nullopt;
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool ok = platform::setReceiveTimeout(fd, std::chrono::seconds(10)) &&
              ::connect(fd, reinterpret_cast<sockaddr const*>(&address), sizeof(address)) == 0;
    std::string const request = method + " " + target + " HTTP/1.1\r\n" + headers +
                                "Content-Length: " + std::to_string(body.size()) + "\r\n\r\n" +
                                body;
    for (std::size_t sent = 0; ok && sent < request.size();) {
        platform::SocketSSize const n =
            ::send(fd, platform::sendBuffer(request.data() + sent),
                   platform::bufferLen(request.size() - sent), platform::k_send_no_signal);
        ok = n > 0;
        if (ok) sent += static_cast<std::size_t>(n);
    }
    std::string response;
    std::array<char, 4096> chunk{};
    while (ok) {
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(chunk.data()), platform::bufferLen(chunk.size()), 0);
        if (n == 0) break;
        ok = n > 0;
        if (ok) response.append(chunk.data(), static_cast<std::size_t>(n));
    }
    platform::closeSocket(fd);
    if (!ok) return std::nullopt;
    return response;
}

std::string ownHeaders(std::uint16_t port, std::string const& host) {
    std::string const address = host + ":" + std::to_string(port);
    return "Host: " + address + "\r\nOrigin: http://" + address + "\r\n";
}

std::map<std::string, std::string> foreignHeaders(std::uint16_t port) {
    std::string const suffix = ":" + std::to_string(port) + "\r\n";
    std::string const own_host = "Host: 127.0.0.1" + suffix;
    return {{"the Origin of another site", own_host + "Origin: http://example.com\r\n"},
            {"the Origin of another local port", own_host + "Origin: http://127.0.0.1\r\n"},
            {"a null Origin", own_host + "Origin: null\r\n"},
            {"a Host re-pointed at 127.0.0.1",
             "Host: example.com" + suffix + "Origin: http://example.com" + suffix},
            {"a foreign Host without an Origin", "Host: example.com" + suffix}};
}

}  // namespace unbound
