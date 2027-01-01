/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace unbound {

/// \brief True when an HTTP request to the panel comes from one of its own pages or from a local
///   client that is no browser page.
/// \detail `headers` holds the header lines after the request line, each ending in "\r\n", without
///   the blank line that ends them; a last line without its "\r\n" counts like any other. Names are
///   matched without case; spaces and tabs around a value and between a name and its colon are
///   ignored, so `Origin : x` is an Origin. A line without a colon is no header and is ignored.
///   False when any line, with or without a colon, starts with a space or tab (a folded header).
///   Otherwise true when both hold:
///   - Exactly one `Host` header, whose value is `127.0.0.1` or `localhost` (any case), optionally
///     followed by `:` and one or more digits. The port is not compared with anything.
///   - No `Origin` header, or exactly one whose value equals "http://" + the Host value (any case),
///     port included. "null" and an empty value do not pass.
///   A page of another site fails the second rule on every POST and PUT; a page whose name is
///   re-pointed at 127.0.0.1 (DNS rebinding) fails the first one. A cross-origin GET without an
///   Origin passes: the caller must not change anything on a GET. Pure.
[[nodiscard]] bool isOwnPanelRequest(std::string_view headers);

/// \brief The `Origin` of a request that a page of the panel on `panel_port` sent to another
///   loopback server, or nullopt for a request from anywhere else.
/// \detail `headers` as for isOwnPanelRequest, and read by the same rules (case, blanks, lines
///   without a colon, folded lines). A value only when both hold:
///   - Exactly one `Host` header, whose value is `127.0.0.1` or `localhost` (any case), optionally
///     followed by `:` and one or more digits. The port is not compared with anything.
///   - Exactly one `Origin` header, equal (any case) to "http://127.0.0.1:<panel_port>" or
///     "http://localhost:<panel_port>", the port in plain decimal.
///   The value is returned as it was sent, without the blanks around it. A request without an
///   `Origin` gives nullopt. The view points into `headers`. Pure.
[[nodiscard]] std::optional<std::string_view> panelPageOrigin(std::string_view headers,
                                                              std::uint16_t panel_port);

/// \brief How often a header occurs, and the value of its last occurrence without the blanks
///   around it (empty when it does not occur). The view points into the searched text.
struct HeaderMatch {
    std::size_t count = 0;
    std::string_view value;
};

/// \brief The header `name` (any case) in `headers`, read by isOwnPanelRequest's rules for names,
///   blanks and lines without a colon.
/// \detail A folded line is read as a line of its own; the two guards above refuse a request that
///   has one. Pure.
[[nodiscard]] HeaderMatch findHeader(std::string_view headers, std::string_view name);

}  // namespace unbound
