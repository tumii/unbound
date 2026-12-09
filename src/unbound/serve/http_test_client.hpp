/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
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

}  // namespace unbound
