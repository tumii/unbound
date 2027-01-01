/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/connect_progress.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

#include "unbound/common/file_kinds.hpp"

namespace unbound {

std::string versionMismatchText(GameVersion server) {
    return "server is " + formatGameVersion(server) + ", you are " +
           formatGameVersion(k_game_version);
}

std::string mapMissingText(std::string_view map_name) {
    return "cannot load the server's map \"" + std::string(mapStemOfPath(map_name)) + "\"";
}

std::string connectBoxTitle(ConnectProgress const& progress, std::string const& host,
                            std::uint16_t port) {
    std::string const address = host + ":" + std::to_string(port);
    if (progress.refusal == ConnectRefusal::k_none) return "Connecting to " + address + " ...";
    if (progress.refusal == ConnectRefusal::k_map_missing) return "left " + address;
    return address + (progress.connected ? " ended the session" : " refused the join");
}

std::vector<std::string> connectHintLines(ConnectProgress const& progress, std::uint16_t port) {
    if (progress.refusal != ConnectRefusal::k_none) {
        std::string reason = "the server is full";
        if (progress.refusal == ConnectRefusal::k_kicked) {
            reason = "you were kicked";
        } else if (progress.refusal == ConnectRefusal::k_version_mismatch) {
            reason = versionMismatchText(progress.server_version);
        } else if (progress.refusal == ConnectRefusal::k_map_missing) {
            reason = mapMissingText(progress.missing_map);
        }
        return {reason, "close the window to quit"};
    }
    if (progress.connected) return {};
    assert(progress.seconds_waiting >= 0.0);
    constexpr double k_hint_after_seconds = 5.0;
    auto const whole_seconds =
        static_cast<std::uint64_t>(std::floor(std::max(0.0, progress.seconds_waiting)));
    std::vector<std::string> lines;
    lines.push_back("waiting for the host (" + std::to_string(whole_seconds) + " s)");
    if (progress.seconds_waiting < k_hint_after_seconds) return lines;
    lines.push_back("host running and on the same release");
    lines.push_back("UDP port " + std::to_string(port) + " forwarded on the host's router");
    lines.push_back("host firewall allows unbound");
    lines.push_back(
        "you are not connecting to your own public address from inside your own network");
    return lines;
}

}  // namespace unbound
