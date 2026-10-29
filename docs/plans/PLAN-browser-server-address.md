# PLAN-browser-server-address: the connect page shows a running server again

Status: draft (cluster from the 10-28 playtest; needs a repro and the Windows fix branch first)
Pair: normal (expected)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullets "page did not show the server on the correct address anymore (offline, no answer, from self (when dedicated server was started) and joiner), but we could connect by pressing connect regardless" and "there is a fix on claude/clever-hypatia-1dim0t for windows, apply it"
Concept sources: guidance/unbound - menus.csv / netcode.csv server browser rows (quote in the session).
Owner of the plan: planner + developer.

## Goal (draft)

The browser panel's connect page answers "online: <name>" for a reachable server on the machine that started it and on a joiner's machine, as it did before, so players can see whether the server is up before they connect.

## Facts found in planning

- The status comes from `POST /query` (`serve/config_server.hpp` ~227: asks the server `k_server_info`), formatted by `serverInfoText` ("online:"/"full:", map, players). `UdpChannel` answers strangers' read-only queries; tokenless Hellos get a SYN-cookie challenge (STATUS "Netcode"). A query path broken by the challenge or by a fragmentation change would show "no answer" while a real connect still works.
- Branch `claude/clever-hypatia-1dim0t` is not in this checkout's refs (it was not found locally; it needs a `git fetch` by the developer or orchestrator). Whether it touches this path is unknown.
- Related: ISSUE 26-07-09-00 (server browser stats summary), ISSUE 26-08-04-06 (server status tab).

## Open questions

- Was the playtest on Windows only, or also Linux? Which address was typed (127.0.0.1, LAN IP, public IP through UPnP)?
- Apply the hypatia fix first (orchestrator merge), then re-test; plan only what is still broken.
