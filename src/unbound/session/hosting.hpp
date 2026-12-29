/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// What a hosting session (listen host or dedicated server) advertises and prints.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "src/unbound/platform/socket_types.hpp"
#include "src/unbound/replay/settings.hpp"
#include "unbound/game/player_limit.hpp"

namespace unbound {

/// \brief What a serving session advertises to server browsers (the Play tab's query;
///   answered out-of-band at the transport, see UdpChannel::setQueryResponder).
struct ServeSettings {
    std::string server_name;
    std::string map_name;
    int max_players = 32;
    /// Whether joiners may use the 2D slice view (false for `server_clamp = "no_slice"`);
    /// handed to GameHost::setSliceViewAllowed and the listen host's own SessionInfo.
    bool slice_view_allowed = true;
    /// The served session's replay recording: auto-record, fidelity, ring
    /// (ignored by runDedicatedServer, which has no ring) and the replays directory.
    replay::Settings replay;
    /// The configured password (GameConfig::admin_password), resolved by resolveAdminPassword at
    /// session start; the result goes to GameHost::setAdminPassword.
    std::string admin_password;
    /// GameConfig::spectator_delay_s; handed to GameHost::setSpectatorDelay and to the session's
    /// OverviewLog by runHostThread and runDedicatedServer before the first tick. Always in
    /// 0..300 (the key's range).
    int spectator_delay_s = 0;
    /// GameConfig::max_spectators; handed to GameHost::configureServerInfo, which lowers it to what
    /// fits beside max_players.
    int max_spectators = k_default_max_spectators;
};

/// \brief Prints the "[net] hosting version <V> on udp/<port>; LAN addresses: a, b" banner
///   (V = formatGameVersion(k_game_version)), for both host
///   paths (--host and --serve), then "[net] socket buffers: send <s> B, receive <r> B" from
///   `granted`.
/// \detail "none found" when platform::localIpv4Addresses() is empty (a sandbox, or an
///   unreachable OS query): the port still listens, this is diagnostic only. When either granted
///   size is below its `requested` one, the buffer line ends with "; below the <s> / <r> B asked
///   for: raise net.core.wmem_max and net.core.rmem_max for big matches".
void printHostingBanner(std::uint16_t port, platform::SocketBufferSizes granted,
                        platform::SocketBufferSizes requested);

/// \brief The configured admin_password value that turns admin login off (exact, case-sensitive).
inline constexpr std::string_view k_admin_login_off = "off";

/// \brief Length of a generated admin password.
inline constexpr std::size_t k_generated_admin_password_length = 12;

/// \brief The characters a generated admin password is drawn from: no 0, 1, l, I or O, no
///   whitespace.
inline constexpr std::string_view k_admin_password_alphabet =
    "23456789abcdefghijkmnopqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ";

/// \brief Where a hosted session's admin password came from.
enum class AdminLogin : std::uint8_t {
    k_configured,  ///< the config named a password
    k_generated,   ///< the config left it empty; one was made at start
    k_off,         ///< the config said k_admin_login_off
};

/// \brief A hosted session's admin password and its origin.
struct ResolvedAdminPassword {
    /// \brief What GameHost::setAdminPassword gets; empty exactly when login is off.
    std::string password;
    AdminLogin login = AdminLogin::k_configured;
};

/// \brief The admin password a hosted session uses for the configured value `configured`.
/// \detail
///   - `configured == k_admin_login_off`: {"", k_off}.
///   - `configured` empty: {a password of k_generated_admin_password_length characters, each
///     k_admin_password_alphabet[rng() % its size] for a std::mt19937_64 seeded with `seed`,
///     k_generated}. The same seed gives the same password.
///   - anything else ("OFF", " off" and "offline" included): {configured, k_configured}.
///   Pure.
[[nodiscard]] ResolvedAdminPassword resolveAdminPassword(std::string_view configured,
                                                         std::uint64_t seed);

/// \brief The start-up line a hosting session prints about its admin login, without prefix.
/// \detail k_generated: "admin password: <password> (generated; set admin_password in the
///   server config to choose one, or off)". k_configured: "admin password: set in the server
///   config" (the password itself is never printed). k_off: "admin login is off". Pure.
[[nodiscard]] std::string adminPasswordLine(ResolvedAdminPassword const& resolved);

}  // namespace unbound
