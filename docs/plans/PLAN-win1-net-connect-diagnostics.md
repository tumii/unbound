# PLAN-win1-net-connect-diagnostics: say why a connect fails, and stop Windows UDP resets from stalling the drain

Status: ready
High pair: no
Run mode: unattended. Series order: win1 → win2 (interactive) → win3 → win4 → win5 → win6 (interactive). Strictly consecutive.
Backlog source: docs/backlog/housekeeping.md
Concept sources: none in `csvs/` (infrastructure). `docs/TARGET.md` "Client / server split"; PLAN-ship-v0 decision "playtested with at least three real joiners on a real link".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Draft lines this plan derives from (quoted, housekeeping.md):

> two-machine test over the Internet did NOT work. Windows machine could connect to self host via dedicated serve and connect to localhost, but neither Windows could find the Linux server, nor the other way around (tested with IPv4 on default port)
> • I then tested connecting to my own Internet ipv4 -> fails
> • I then tested connecting to my own intranet ipv4 -> works (still shows the 10ms fake delay?)

## Goal

The Internet test failed silently: the client shows "Connecting to …" forever and neither side prints anything useful. The developer confirmed (2026-09-20) that no UDP port was forwarded on either router, so the most likely cause is plain NAT, not a defect — but today nobody can tell from the screen. This plan makes both ends say what they see, and removes the one real Windows defect found while reading the code, so that PLAN-win2's human test produces a diagnosis instead of another shrug.

## Scope

- In:
  1. Windows: a UDP socket no longer reports `WSAECONNRESET` on `recvfrom` after an ICMP port-unreachable, and the receive drain no longer stops at such an error.
  2. `--connect <x>` with a string that is not an IPv4 literal ends with a readable message and exit code 2 before any window opens, instead of an exception on the net thread.
  3. The connecting box shows elapsed seconds and, from 5 s without any datagram from the host, a fixed four-line checklist.
  4. Host (`--host` and `--serve`) prints its LAN IPv4 addresses and the port at start-up, and one line for the first datagram from each new source address.
- Out (do not add): hostname/DNS resolution, IPv6, UPnP (PLAN-win3), relay/hole punching, a connect timeout that gives up (the forever-retry is deliberate, `session.cpp` handshake comment), any wire-format change, any change to the measured ping.
- Not a defect, leave alone: the "10 ms" ping on a LAN. On the joining path the ping is measured (`session.cpp` `case MessageType::k_pong`, `rtt_ewma_ns`), not faked; the 60 ms `k_simulated_ping_ms` only applies to the local single-player path. Pongs are consumed once per 10 ms net tick, so a sub-millisecond LAN round trip reads as up to one tick. The orchestrator records this sentence in ISSUES "Netcode polish" when the plan lands; no code.

## Current state

- `src/unbound/net/udp_channel.cpp`: `UdpChannel(port)` binds `INADDR_ANY`; `connectTo` calls `fail("inet_pton")` (throws `std::runtime_error`) on a non-literal; `receive()` loops on `recvfrom` and on `n < 0` does `continue` only for `SocketError::k_interrupted`, else `break`.
- `src/unbound/platform/socket_types.hpp`: `enum class SocketError { k_none, k_would_block, k_interrupted, k_in_progress, k_not_connected, k_other }`. `socket.hpp` declares `initSockets`, `closeSocket`, `setNonBlocking`, `setReceiveTimeout`, `lastSocketError`, `lastSocketErrorText`; arms `socket_posix.cpp` / `socket_windows.cpp`, chosen by `select()` with no default arm.
- Winsock behaviour being fixed: after a `sendto` to a closed port, the ICMP reply makes the *next* `recvfrom` on that socket fail with `WSAECONNRESET` although datagrams from other peers are queued behind it. On a host this means one departed joiner costs every other joiner's input for that drain pass, repeatedly.
- `src/unbound/app/session.cpp` joining client: handshake sends Hello every 500 ms forever; prints `[net] connecting to udp/<host>:<port> ...` once. `SessionViewBuilder` (`app/session_view.hpp`) publishes `NetworkPing`, `SessionInfo` etc. to the render thread.
- `src/unbound/app/shell_panels.hpp`: `drawConnectingBox(host, port, w, h)`; called from `main.cpp` while `AppMode::k_connecting`; also called by `tools/scene_viewer`.
- `src/unbound/app/cli_args.hpp`: `parseNetConfig`, dependency-free, shared by both binaries.
- MAP.md: `platform` is below `net`; `app` is above both. No new package edge is needed.

## Design

- `platform/socket_types.hpp`: add `k_connection_reset` to `SocketError` (before `k_other`). Windows maps `WSAECONNRESET` and `WSAENETRESET` to it; POSIX maps `ECONNREFUSED` to it (Linux reports it only on connected UDP sockets; harmless).
- `platform/socket.hpp`: add `disableUdpConnectionReset` and `localIpv4Addresses` (sketch below). Windows arm: `WSAIoctl(SIO_UDP_CONNRESET, FALSE)` (needs `<mstcpip.h>`), and `GetAdaptersAddresses(AF_INET)` (link `iphlpapi.lib` via `linkopts` inside the existing windows `select()` arm in `platform/BUILD.bazel`). POSIX arm: returns `true`; `getifaddrs`.
- `net/udp_channel.cpp`: constructor calls `disableUdpConnectionReset(m_fd)` after `setNonBlocking` (result ignored: belt), and `receive()` treats `k_connection_reset` like `k_interrupted` (braces), bounded to 64 consecutive error iterations per call so a broken socket cannot spin.
- `net/udp_channel.hpp`: add static `isIpv4Literal`. `connectTo` keeps throwing; the app checks first.
- `app/connect_progress.hpp` (new pure leaf, no ImGui, no net): the data the box needs and the text it shows.
- `app/session_view.hpp`: `SessionView` gains `ConnectProgress connect`; builder gains `setConnectProgress`. The joining client's handshake loop sets it after every Hello and publishes; on first Welcome it sets `connected = true`.
- `app/shell_panels.hpp`: `drawConnectingBox` gains a `ConnectProgress const&` parameter; `tools/scene_viewer` passes a default-constructed one.
- `main.cpp` (both `app:main` and `app:server_main` entry points where `--connect`/host start is handled): literal check; host banner. The banner and first-datagram lines use `std::printf("[net] …")` like the existing ones.
- Threads: `ConnectProgress` travels through the existing `SnapshotBuffer<SessionView>` hand-off; no new shared state. The first-datagram log lives in `UdpChannel::receive` on the net thread only (a `bool logged` on the new `Peer`), printed by the caller is not possible without API change, so `UdpChannel` prints it itself behind `setLogNewPeers(bool)` (default false; host paths turn it on, tests do not).
- Numbers: hint after **5 s** (ten unanswered Hellos at the existing 500 ms cadence; engineering choice), error-iteration bound **64** (engineering choice; larger than any realistic burst of resets per 10 ms). Both as named constants beside their use.
- No config keys, no bindings, no wire-format change.

### Public API sketch

```cpp
// platform/socket.hpp
/// \brief Stops a UDP socket from surfacing ICMP port-unreachable as a receive error.
/// \detail Windows: SIO_UDP_CONNRESET off; returns false if the ioctl fails (the socket stays
///   usable). POSIX: nothing to do, returns true. Calling it on a TCP socket is harmless.
/// \pre isValidSocket(socket).
[[nodiscard]] bool disableUdpConnectionReset(SocketHandle socket);

/// \brief Dotted-quad IPv4 addresses of this machine's up, non-loopback interfaces, in OS order.
/// \detail Empty when none or when the OS query fails; never throws. Link-local 169.254/16
///   addresses are omitted.
[[nodiscard]] std::vector<std::string> localIpv4Addresses();

// net/udp_channel.hpp, inside class UdpChannel
/// \brief True iff \p host is a dotted-quad IPv4 literal connectTo accepts ("10.0.0.2").
/// \detail False for "", hostnames, IPv6 literals, "1.2.3", "1.2.3.4:7777", leading/trailing
///   spaces. Pure; opens no socket.
[[nodiscard]] static bool isIpv4Literal(std::string const& host);

/// \brief When on, receive() prints one "[net] first datagram from a.b.c.d:port" line per newly
///   admitted peer. Default off.
void setLogNewPeers(bool on);

// app/connect_progress.hpp
/// \brief What the joining client knows about its handshake, published to the render thread.
struct ConnectProgress {
    bool connected = false;        ///< a Welcome has arrived at least once
    std::uint32_t hellos_sent = 0; ///< since this connect attempt began
    double seconds_waiting = 0.0;  ///< since the first Hello; frozen once connected
};

/// \brief The lines the connecting box shows under "Connecting to host:port ...".
/// \detail connected: empty. seconds_waiting < 5: one line "waiting for the host (N s)".
///   Otherwise that line plus exactly four checklist lines, in this order: host running and on
///   the same release; UDP port <port> forwarded on the host's router; host firewall allows
///   unbound; you are not connecting to your own public address from inside your own network.
///   N is floor(seconds_waiting). Pure.
/// \pre progress.seconds_waiting >= 0.
[[nodiscard]] std::vector<std::string> connectHintLines(ConnectProgress const& progress,
                                                        std::uint16_t port);
```

## Acceptance criteria

- `SocketError::k_connection_reset` exists; both OS arms map to it as stated; no `#ifdef` above `platform/`.
- `UdpChannel::receive` continues past `k_connection_reset` and `k_interrupted`, stops on anything else, and stops after 64 consecutive error returns.
- `./play --connect not-an-ip` prints one line naming the bad value and that an IPv4 address is required, exits 2, opens no window. Same for `unbound-server`'s argument path if it accepts `--connect` (it does not today: then nothing to do there).
- The connecting box shows the waiting line immediately and the four checklist lines from 5 s; they disappear on connect.
- `--host` and `--serve` print `[net] hosting on udp/<port>; LAN addresses: a, b` (or `none found`) once at start.
- Host prints one first-datagram line per new source; joining clients and tests print none.
- `bazel test //...` green; `scripts/dependency-graph.sh --check` unchanged.

## Test contract

- `isIpv4Literal`: valid ("0.0.0.0", "255.255.255.255", "127.0.0.1"); invalid classes: empty, hostname, IPv6, three octets, octet 256, port suffix, surrounding whitespace.
- `connectHintLines`: connected → empty for any other field values; boundaries 0, 4.999, 5.0, large; line count is 1 below 5 s and 5 from 5 s; the port number appears in the forwarding line; N is floored. Do not assert full sentence wording beyond the port number and the count.
- `localIpv4Addresses`: every returned string satisfies `isIpv4Literal`, none starts with "127." or "169.254."; emptiness is allowed (sandbox). Do not assert a specific address or count.
- `disableUdpConnectionReset`: returns true on a fresh UDP socket on Linux.
- `UdpChannel` drain: on Linux the reset cannot be provoked on an unconnected socket; test instead that after sending to a closed loopback port, a datagram from a live second channel is still received in the same `receive()` call (passes today on Linux, guards the Windows arm when `test.ps1` runs there).
- Smoke: existing `udp_session_test` keeps passing unchanged; add one case where the client's `ConnectProgress` is `connected == false` with `hellos_sent >= 2` when no host exists for 1.2 s, and `connected == true` after a host appears — only if `session_test`'s existing harness exposes `SessionView`; otherwise assert through the handshake helper the coder factors out. Must not test: the 5 s and 64 constants by value, log text, ImGui output.

## Playtest steps

Covered by PLAN-win2 (it is the playtest of this plan). Linux-only quick check for the orchestrator: `./play --connect 10.255.255.1` → waiting line counts up, checklist at 5 s; `./play --connect foo` → message, exit 2.

## Sequencing

1. `socket_types.hpp` enum value + both `lastSocketError` arms. Build.
2. `socket.hpp` two functions + both arms + `iphlpapi` linkopt in the windows arm + tests. Build, test.
3. `udp_channel`: `isIpv4Literal`, `setLogNewPeers`, constructor call, drain change + tests.
4. `app/connect_progress.hpp/.cpp` + BUILD target + test.
5. `session_view` field + joining-client publish; `drawConnectingBox` parameter; `main.cpp` and `tools/scene_viewer` call sites in the same commit (signature change).
6. `main.cpp`: literal check, host banner, `setLogNewPeers(true)` on the two host paths.

Windows arms cannot be compiled on the Linux box; keep them minimal and mirror the existing style in `socket_windows.cpp`. They are first compiled in PLAN-win2 step 1.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (`app` → `net` → `platform` already exist).
- [x] Simulation invariants hold (nothing under `physics/`, `world/`, `sync/` is touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked: the Windows arms (`SIO_UDP_CONNRESET`, `GetAdaptersAddresses`) were not compiled; `SessionViewBuilder`'s internals were read only at its header.
