/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The dedicated server's per-window network summary: traffic, admissions and refusals.

#include <cstddef>
#include <cstdint>
#include <string>

#include "src/unbound/server/game_host.hpp"

namespace unbound {

/// \brief One log window of a server socket.
struct NetWindowStats {
    double seconds = 0.0;             ///< window length
    std::uint64_t bytes_in = 0;       ///< received in the window
    std::uint64_t bytes_out = 0;      ///< sent in the window
    std::size_t peers = 0;            ///< peers at the window's end
    std::uint64_t admitted = 0;       ///< new peers admitted in the window
    std::uint64_t admit_drops = 0;    ///< admissions refused by the rate limit
    std::uint64_t send_failures = 0;  ///< sends the OS refused
    VersionRefusals refusals;         ///< version-mismatch refusals
};

/// \brief "net in=<i>kB/s out=<o>kB/s peers=<p> admitted=<a> admit_drops=<d>
///   send_failures=<f> version_refused=<r>", the rates bytes / 1000 / seconds with one decimal;
///   when refusals.count > 0 followed by " (last <formatGameVersion(v)>)" or " (last none)" for
///   a Hello without a version. Pure.
/// \pre seconds > 0.
[[nodiscard]] std::string netStatsLine(NetWindowStats const& stats);

}  // namespace unbound
