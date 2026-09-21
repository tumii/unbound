# PLAN-win3-upnp-port-mapping: the host opens its own UDP port on the home router

Status: ready (start only after PLAN-win2's table shows Internet play works with a manual forward)
High pair: no
Run mode: unattended for the code; the router behaviour is confirmed in PLAN-win6.
Backlog source: docs/backlog/housekeeping.md ("two-machine test over the Internet did NOT work …")
Concept sources: none in `csvs/`. Developer decision 2026-09-20: "Also UPnP/NAT-PMP auto-forward". PLAN-ship-v0: the client's `--host` / `--serve` cover hosting for v0.
Owner of the plan: planner + developer.

## Goal

A non-technical player who starts `--host` or `--serve` should be joinable from the Internet without opening the router's admin page. On start the host asks the LAN's gateway, via UPnP IGD, to forward the UDP game port to itself, reports the public address to give to friends, and removes the mapping on exit. When the router refuses or has UPnP off, the host says so and points at the manual forward.

## Scope

- In: UPnP IGD (v1/v2) UDP port mapping through the vendored `miniupnpc` library; request on host start, release on clean exit, renew before lease expiry; result shown on the host console and as one host-side chat/system line in a windowed host; a `server` config key to turn it off.
- Out: NAT-PMP / PCP (separate library; follow-up only if PLAN-win6 finds routers that need it), IPv6 pinholes, relay or hole punching, any change to the joining client, the WebSocket channel's TCP port, retry loops beyond the one renewal timer.

## Current state

- Host paths live in `src/unbound/app/session.cpp` (host thread main) and `src/unbound/app/server_main.cpp` (`app:server_main`, links no SDL); both construct `UdpChannel(port)`.
- PLAN-win1 added `platform::localIpv4Addresses()` and the host banner `[net] hosting on udp/<port>; LAN addresses: …`.
- Server config domain: `configs/default.server.cfg`, parsed in `src/unbound/config/` (`GameConfig`, `loadGameConfigFromDomains`); follow the pattern of the neighbouring `net_port` key for parsing, default seeding and the browser panel listing.
- Third-party code is vendored under `third_party/<name>/` with an `http_archive` in `MODULE.bazel` and a `BUILD.<name>.bazel` overlay (see `third_party/sdl3`, `third_party/stb`).
- MAP.md: `net` depends on `platform` and `core` only; `app` may depend on `net`.

## Design

- `third_party/miniupnpc/`: `http_archive` of the upstream release tarball `miniupnpc-2.3.3.tar.gz` from `https://miniupnp.tuxfamily.org/files/` (mirror: GitHub `miniupnp/miniupnp` tag `miniupnpc_2_3_3`). The coder pins the `sha256` it downloads and records it in the commit message. BSD-3-Clause; add the licence file to `third_party/miniupnpc/LICENSE`. Built as a plain `cc_library` from its `src/*.c` (no CMake): exclude `upnpc.c`, `listdevices.c`, `test*.c`, `minihttptestserver.c`, the Python module. Defines `MINIUPNP_STATICLIB`; generate `miniupnpcstrings.h` with a `genrule`/`write_file` (OS string "unbound", version string "2.3.3"). Windows arm links `ws2_32.lib iphlpapi.lib`. Its warnings are silenced with `copts` on that target only. If 2.3.3 is not retrievable, the newest 2.3.x is acceptable; the API used below is stable since 2.2.8 except `UPNP_GetValidIGD`, which gained a WAN-address out-parameter in 2.2.8 — code against the pinned version only.
- `src/unbound/net/port_mapping.hpp/.cpp` (new target `net:port_mapping`, deps `@miniupnpc`, `platform:socket`): the only file that includes miniupnpc headers. Blocking calls (discovery waits up to 2 s).
- `src/unbound/app/host_port_mapping.hpp/.cpp` (new): owns one `std::jthread` that requests the mapping, sleeps until half the lease, renews, and releases on stop. The sim and net threads never call miniupnpc. Result text reaches the console via `std::printf("[net] …")`, and the windowed host via the existing host-side system chat line path (the one `/map` announcements use); if that path is not reachable from the host thread without new plumbing, console only — do not add plumbing.
- Config: `upnp=1` in `default.server.cfg` (1 = try, 0 = never). CLI: none.
- Numbers: discovery timeout **2000 ms** (miniupnpc's customary value), lease **3600 s** (common router maximum that survives a session; some routers only accept 0 = permanent, so on error 725 retry once with lease 0), renew at **lease/2**, description string `"unbound"`. Named constants in `host_port_mapping.cpp`.
- No wire-format change, no bindings.

### Public API sketch

```cpp
// net/port_mapping.hpp
namespace unbound::net {

enum class PortMappingStatus {
    k_mapped,          ///< the gateway accepted the mapping
    k_no_gateway,      ///< no UPnP IGD answered within the timeout (UPnP off, or not a home router)
    k_refused,         ///< a gateway answered and rejected the mapping (conflict, policy)
    k_double_nat,      ///< mapped, but the gateway's own WAN address is private/CGNAT (RFC 1918, 100.64/10)
};

struct PortMappingResult {
    PortMappingStatus status = PortMappingStatus::k_no_gateway;
    std::string external_address;  ///< dotted quad; empty unless k_mapped or k_double_nat
    std::uint16_t external_port = 0;
    std::uint32_t lease_seconds = 0;  ///< 0 = permanent
    std::string detail;               ///< gateway error text or code, for the log; may be empty
};

/// \brief Asks the LAN's UPnP gateway to forward UDP \p port to this machine, same external port.
/// \detail Blocks up to \p discovery_timeout plus a few HTTP round trips on the LAN. Never throws.
///   A lease the gateway rejects as "only permanent leases supported" is retried once with 0.
///   An existing identical mapping for this machine counts as k_mapped.
/// \pre port != 0. Call off the sim and net threads.
[[nodiscard]] PortMappingResult requestUdpPortMapping(std::uint16_t port,
                                                      std::uint32_t lease_seconds,
                                                      std::chrono::milliseconds discovery_timeout);

/// \brief Removes the mapping made by requestUdpPortMapping for \p port. Best effort; returns
///   false when no gateway answered or it refused. Never throws.
/// \pre port != 0.
bool releaseUdpPortMapping(std::uint16_t port, std::chrono::milliseconds discovery_timeout);

/// \brief True for RFC 1918, 100.64.0.0/10, 169.254/16 and 127/8 dotted quads; false for any
///   other valid dotted quad and for malformed input. Pure.
[[nodiscard]] bool isPrivateIpv4(std::string const& dotted_quad);

/// \brief The one-line message shown to the host for \p result. Pure.
/// \detail k_mapped: contains external_address and external_port ("give this to your friends").
///   k_double_nat: says the router itself is behind another NAT and Internet joins will not work.
///   k_no_gateway / k_refused: says to forward UDP <port> by hand; k_refused appends detail.
[[nodiscard]] std::string describePortMapping(PortMappingResult const& result, std::uint16_t port);

}  // namespace unbound::net

// app/host_port_mapping.hpp
namespace unbound::app {
/// \brief RAII: starts the mapping thread on construction when \p enabled, stops it and releases
///   the mapping on destruction (bounded by one discovery timeout). Does nothing when !enabled.
/// \pre port != 0.
class HostPortMapping {
public:
    HostPortMapping(bool enabled, std::uint16_t port);
    ~HostPortMapping();
    HostPortMapping(HostPortMapping const&) = delete;
    HostPortMapping& operator=(HostPortMapping const&) = delete;
};
}
```

## Acceptance criteria

- `bazel build //third_party/miniupnpc:miniupnpc` succeeds on Linux; the Windows arm is written (`select()` on `@platforms//os`, no default arm) and first compiled in PLAN-win6.
- Only `net/port_mapping.cpp` includes miniupnpc headers.
- `--host` and `--serve` with `upnp=1` print exactly one `describePortMapping` line within ~3 s of start and never block the first tick on it; with `upnp=0` nothing is attempted and nothing printed.
- Exit (window close, Ctrl-C on the server where a handler exists today) releases the mapping; a killed process leaves a mapping that expires with the lease.
- `upnp` appears in `default.server.cfg`, the browser panel and whatever key listing test covers the server domain.
- `scripts/dependency-graph.sh --check` passes with the one new third-party edge `net → @miniupnpc`; MAP.md "net" gets the header named (orchestrator).

## Test contract

- `isPrivateIpv4`: 10/8, 172.16/12 boundaries (172.15.255.255 false, 172.16.0.0 true, 172.31.255.255 true, 172.32.0.0 false), 192.168/16, 100.64/10 boundaries, 169.254/16, 127/8, a public address, malformed strings → false.
- `describePortMapping`: one case per status; assert the address and port appear for k_mapped, the port appears for the manual-forward cases, `detail` appears for k_refused. No full-sentence assertions.
- `requestUdpPortMapping` / `releaseUdpPortMapping`: not unit-tested against a gateway. One test, tagged `manual` (excluded from `//...`), that calls request+release and prints the result for a human on a real LAN. In the sandbox the only automated assertion allowed: with a 50 ms timeout the call returns (any status) in under 2 s and does not throw.
- `HostPortMapping(false, port)`: constructs and destructs without starting a thread or touching the network (observable: returns immediately; no assertion on internals).
- Must not test: lease or timeout constants, log wording, miniupnpc internals.

## Playtest steps

In PLAN-win6 (rows "UPnP on" / "UPnP off in the router" / `upnp=0`).

## Sequencing

1. `third_party/miniupnpc` archive, overlay BUILD, licence; builds alone.
2. `net:port_mapping` with the two pure functions + tests.
3. The two blocking functions + the `manual` test.
4. `upnp` config key (parse, default file, panel, tests).
5. `app:host_port_mapping`; construct it in the two host paths after the `UdpChannel` is bound.

Not parallel with anything (the series is consecutive).

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function has `\brief`; `\pre` where real.
- [x] Every number has a source.
- [x] New edge named: `net → @miniupnpc`; `app → net:port_mapping`. No cycle.
- [x] Simulation invariants untouched (no sim code; the mapping thread shares no sim state).
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
- Not checked: the miniupnpc download URL, version availability and sha256 (network not used while planning); that its sources compile warning-tolerantly under clang-21 and clang-cl; the exact hook for a host-side system chat line.
