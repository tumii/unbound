/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/net_stats.hpp"

#include <cstdio>

#include "unbound/common/game_version.hpp"

namespace unbound {

std::string netStatsLine(NetWindowStats const& stats) {
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer),
                  "net in=%.1fkB/s out=%.1fkB/s peers=%zu admitted=%llu admit_drops=%llu "
                  "send_failures=%llu version_refused=%u",
                  static_cast<double>(stats.bytes_in) / 1000.0 / stats.seconds,
                  static_cast<double>(stats.bytes_out) / 1000.0 / stats.seconds, stats.peers,
                  static_cast<unsigned long long>(stats.admitted),
                  static_cast<unsigned long long>(stats.admit_drops),
                  static_cast<unsigned long long>(stats.send_failures),
                  static_cast<unsigned>(stats.refusals.count));
    std::string line = buffer;
    if (stats.refusals.count > 0) {
        line += " (last ";
        line += stats.refusals.last_version ? formatGameVersion(*stats.refusals.last_version)
                                            : std::string("none");
        line += ")";
    }
    return line;
}

}  // namespace unbound
