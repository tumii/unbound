/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <string>

/// \file
/// \brief A minimal blocking HTTP/1.1 client for tests that drive a ConfigServer over loopback,
///   the way the browser does, without any host tool or proxy in the way.
namespace unbound {

/// \brief Sends one `method target` request with `body` (and its Content-Length) to
///   127.0.0.1:`port` and reads until the server closes the connection.
/// \return The full response (status line, headers and body), or nullopt when the connection or
///   the send failed.
[[nodiscard]] std::optional<std::string> httpRequest(std::uint16_t port, std::string const& method,
                                                     std::string const& target,
                                                     std::string const& body = {});

/// \brief Like httpRequest, but sends `headers` (whole lines, each ending in "\r\n") in place of a
///   Host header of its own; only Content-Length is added.
/// \return The full response, or nullopt when the connection, the send or the receive failed or
///   no answer came within 10 s.
[[nodiscard]] std::optional<std::string> httpRequestWithHeaders(std::uint16_t port,
                                                                std::string const& method,
                                                                std::string const& target,
                                                                std::string const& headers,
                                                                std::string const& body = {});

/// \brief The headers the panel's own page at http://`host`:`port`/ sends with a POST or PUT: Host
///   and Origin, as lines for httpRequestWithHeaders.
[[nodiscard]] std::string ownHeaders(std::uint16_t port, std::string const& host = "127.0.0.1");

/// \brief Header lines that pages from elsewhere send to a panel on `port`, keyed by what is
///   foreign about them. The panel must refuse each of them.
[[nodiscard]] std::map<std::string, std::string> foreignHeaders(std::uint16_t port);

}  // namespace unbound
