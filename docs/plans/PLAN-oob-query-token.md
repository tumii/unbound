# PLAN-oob-query-token: out-of-band queries answer only a sender that proved its address

Status: ready
Pair: normal (a transport-level rule change in `UdpChannel`'s out-of-band path and its two client callers; small, but it is a wire behaviour change, so not `low`)
Backlog source: docs/backlog/ship-v0-and-packaging.md, "Known stale or open from the audit", verbatim: "Row 10: [26-10-26-01](../issues/high-26-10-26-01-oob-terrain-reply-amplification.md): Out-of-band terrain query is a reflection amplifier It gates a public v0 and has no plan." Carved out of that draft as its own plan (planning runway item 2); the rest of the draft stays there.
Concept sources: `docs/TARGET.md` "Deployment shape" (a client that can host on the open Internet). No `guidance/` CSV row covers transport security; no deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Any host or dedicated server reachable from the Internet must not be usable as a reflector. Today a spoofed 1-byte `k_overview_terrain_request` makes it send about 16 KB of fragments to the claimed victim address, and `k_overview_request` and `k_server_info_request` do the same on a smaller scale. After this plan, an out-of-band query is answered in full only when it carries the token bound to the sender's own address and port, the same SYN-cookie token the Hello handshake already uses. An unverified query gets at most the 9-byte token challenge, never more bytes than it sent. This closes the last open item that gates a public v0 (issue 26-10-26-01).

## Scope

- In:
  - Server side: `UdpChannel`'s out-of-band query path requires the token trailer and answers an unverified query with the challenge, or with nothing when the query is too short.
  - Client side: a new `UdpChannel::sendQuery` that appends the learned token (or a zero placeholder) to a query.
  - The browser panel's three queries (`/query`, `/overview`, `/overview_terrain` in `serve/config_server.cpp`) send through `sendQuery` and resend until answered.
  - The `/overview` wait budget rises to the `/query` one, because every answer now takes two round trips.
  - Closes issue 26-10-26-01.
- Out:
  - Changing the Hello handshake. A 1-byte token-less Hello still draws the 9-byte challenge. That is a 9-byte reply to a 29-byte IP packet, with no amplification worth a change; the decision is recorded in the class Doxygen.
  - Reusing a token across panel queries (each HTTP request opens a fresh `UdpChannel` on a fresh port, so each one does its own round trip).
  - Rate limiting.
  - The WebSocket channel (TCP, no spoofed sources) and `LoopbackLink`.
  - The panel's server-address display problem from `playtest-findings-10-28.md`.
  - The rest of `ship-v0-and-packaging.md`.

## Current state

- `src/unbound/net/udp_channel.hpp`/`.cpp` (`//src/unbound/net:net`):
  - `setQueryResponder(request_first_byte, responder)`. In `receive()`, a datagram from a non-peer whose first byte has a responder gets `responder()`'s bytes through `wireDatagrams(reply, false)` (fragmented when large), sent to `src`. No token is checked, and `setLatchFilter` plays no part.
  - The token machinery is already in the `.cpp`'s anonymous namespace:
    - `k_token_bytes` (8, `static_assert`ed equal to `k_transport_trailer_bytes` in `net/fragment.hpp`);
    - `k_token_challenge_tag` (`std::byte{0}`);
    - `tokenForAddress(m_session_secret, addr, port)`;
    - `hasValidToken(data, n, token)` (the last 8 bytes, little-endian);
    - `putTokenLE`.
  - The challenge datagram is `k_token_challenge_tag` followed by the 8-byte token, 9 bytes. A `connectTo` channel's `receive()` consumes a 9-byte challenge from its fixed peer into `m_learned_token` and never delivers it.
  - `m_session_secret` is minted at construction whether or not the latch is on.
- `src/unbound/app/session.cpp`: the dedicated server and the listen host each call `link.setLatchFilter(k_hello)`. They register three responders:
  - `k_server_info_request` -> `encodeServerInfo(host.serverInfo())`;
  - `k_overview_request` -> `encodeOverview(buildOverviewFrame(...))`;
  - `k_overview_terrain_request` -> the pre-encoded terrain, linked `// ISSUE 26-10-26-01 Out-of-band terrain query is a reflection amplifier` at the dedicated-server block.
- `src/unbound/net/messages.cpp`: the three request encoders are 1 byte each (`encodeServerInfoRequest`, `encodeOverviewRequest`, `encodeOverviewTerrainRequest`).
- `src/unbound/serve/config_server.cpp` (`//src/unbound/serve:serve`): the only senders of these queries.
  - `queryGameServer` sends `encodeServerInfoRequest()` once and polls 40 x 10 ms.
  - `queryOutOfBand` (shared by `queryOverview`, budget 20 polls, and `queryOverviewTerrain`, budget 40) sends once and polls.
  - All three open a fresh `UdpChannel`, call `connectTo` and use `channel.send(request)`.
  - The endpoint comments in `config_server.hpp` give "~200 ms budget" for `/overview` and "~400 ms" for `/overview_terrain`.
  - The watch page polls `/overview` every 500 ms (`config_page.html`, `setInterval(pollOverview, 500)`).
- Tests that send queries with a plain `send` (the coder updates them as the behaviour change requires):
  - `src/unbound/net/udp_channel_test.cc` `LargeQueryReplyReachesAConnectToQuerierWhole`, which sends once;
  - `src/unbound/net/udp_session_test.cc`: the server-info query test and the overview test (both resend in loops), and the unregistered-terrain check.
  - `config_server_test.cc` only exercises the offline path (`127.0.0.1:9`).

## Design

- Modules: `net` (`udp_channel`), `serve` (`config_server.cpp`, the `config_server.hpp` comment), `app` (`session.cpp`: link removal only). No new target or dependency edge.
- Threads: unchanged. The responders still run inside the server's `receive()`. The panel's queries run on the HTTP handler thread as today.
- Wire: each of the three query requests is the request byte plus an 8-byte little-endian trailer, the sender's token. Replies are unchanged.
  - The trailer is added by the transport (`sendQuery`), not by `net/messages.cpp`: the encoders and their `messages_test` stay as they are.
  - Both ends must come from the same build, which the dev magic and the matched-pair rule already require. An old panel's 1-byte query gets no answer.
- Numbers:
  - Query length floor: 1 + `k_token_bytes` = 9 bytes. Engineering choice: the challenge is 9 bytes, so a reply to an unverified sender never exceeds its request.
  - Resend period: every 5 polls (50 ms). Engineering choice: one LAN round trip fits inside 10 ms, and a 150 ms Internet round trip still gets the challenge and the answer within the budget.
  - Budget: `/overview` rises from 20 to 40 polls (~400 ms), the same as `/query` and `/overview_terrain`. Engineering choice: the answer needs two round trips, and 400 ms still fits inside the page's 500 ms poll.

### Public API sketch

`src/unbound/net/udp_channel.hpp`, the `setQueryResponder` Doxygen becomes:

```cpp
    /// \brief Server side, OUT-OF-BAND queries: a non-peer datagram whose first byte equals
    ///   `request_first_byte` is a query; it never admits a peer, never reaches the protocol
    ///   layer and never disturbs a served session.
    /// \detail A query must end in the 8-byte token bound to its sender's own (address, port)
    ///   (the same token the Hello handshake uses, see the class comment), whether or not
    ///   setLatchFilter was called. Per query datagram of n bytes from address A:
    ///   - n < 9 (shorter than the request byte plus the token): dropped, no reply.
    ///   - the last 8 bytes equal A's token: answered with `responder()`'s bytes, fragmented as
    ///     every outgoing payload is.
    ///   - otherwise: answered with the 9-byte token challenge (the challenge tag byte, then A's
    ///     token, little-endian) and nothing else, so a reply to an unverified sender is never
    ///     longer than its request.
    ///   One responder PER request byte (a second call with the same byte replaces the first);
    ///   different bytes coexist. A non-peer datagram whose first byte has no responder is
    ///   dropped as before. A token-less Hello still draws the 9-byte challenge whatever its
    ///   length: the challenge is the only reply an unverified sender can get anywhere.
    void setQueryResponder(std::uint8_t request_first_byte,
                           std::function<std::vector<std::byte>()> responder);
```

(The body stays inline or moves to the `.cpp`, whichever keeps the header clean.)

New client-side member, next to `connectTo`:

```cpp
    /// \brief Client side: sends one out-of-band query to the connectTo peer: `request` followed
    ///   by the 8-byte token this channel has learned from that server's challenge, or 8 zero
    ///   bytes before one is learned, as ONE datagram (never fragmented).
    /// \pre connectTo was called. `request` is non-empty, `request[0]` is not the fragment tag
    ///   and `request.size() + 8 <= k_max_datagram_bytes`; a violation sends nothing.
    /// \detail A first query (no token yet) draws the server's challenge; receive() consumes it
    ///   and learns the token, so the caller's next sendQuery is answered. Callers resend until
    ///   the reply arrives. Counts towards bytesSent like any datagram.
    void sendQuery(std::vector<std::byte> const& request);
```

The class comment's "Peering" list gains one line after the admission-token bullet: "- Out-of-band queries (setQueryResponder) carry the same address-bound token as a trailer (sendQuery); an unverified one gets only the 9-byte challenge."

`src/unbound/serve/config_server.hpp` endpoint comments: `/overview` "~400 ms budget". `/query`, `/overview` and `/overview_terrain` each add "(two round trips: the token challenge, then the answer)".

`src/unbound/serve/config_server.cpp` (file-local functions, no header API): `queryGameServer` and `queryOutOfBand` call `channel.sendQuery(request)` before the first poll and again every 5th poll while no wanted reply has arrived. Use one shared file-local helper for that loop so the two functions don't drift. `queryOverview` passes 40 polls.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/net/udp_channel.hpp` | `//src/unbound/net:net` | 58 |
| `src/unbound/serve/config_server.hpp` (comment only) | `//src/unbound/serve:serve` | 8 |
| `session.cpp` (link removal) | `//src/unbound/app:session` | 34 |

About 1000 cc targets in the tree; none of these is near "most of it".

Size: 5 production files (`udp_channel.hpp`, `udp_channel.cpp`, `config_server.hpp`, `config_server.cpp`, `session.cpp`), 2 test files updated for the behaviour change, 1 issue file deleted, three modules (`app` for one comment line only). About 40 coder turns.

### Derived data

- None. No kernel hash, snapshot, `net/messages.hpp` layout, map or replay change.
- Out-of-band query datagrams grow by 8 bytes; `k_max_datagram_bytes` is untouched.

## Acceptance criteria

1. A query datagram with no trailer, or one shorter than 9 bytes, gets no reply and admits no peer.
2. A 9-byte (or longer) query with a wrong trailer gets exactly one 9-byte challenge datagram, and nothing else for that query. This holds for every registered request byte (server info, overview, overview terrain), with and without `setLatchFilter`.
3. A query whose trailer is the sender's own token gets the responder's full reply. Large replies are fragmented and reassemble whole on a `connectTo` querier.
4. A token learned on one port, sent from another port of the same host, draws the challenge, not the reply.
5. `sendQuery` twice (with a `receive()` between) on a fresh `connectTo` channel gets the reply. `peerCount()` on the server stays 0.
6. `/query`, `/overview` and `/overview_terrain` against a live host on `127.0.0.1` answer `ok` within their budgets. Against a dead port they answer the same offline errors as today.
7. `rg -n 'ISSUE 26-10-26-01' src` is empty and `docs/issues/high-26-10-26-01-oob-terrain-reply-amplification.md` is deleted.
8. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

`UdpChannel` query path (loopback UDP, skip as the existing tests do when no loopback socket is available; a raw socket peer can send hand-made datagrams, as `NoDatagramOnTheWireExceedsTheDatagramLimit` does):
- Classes by datagram:
  - 1 byte (request byte only): nothing comes back within the wait.
  - 8 bytes: nothing.
  - 9 bytes with a zero trailer: one 9-byte datagram whose first byte is 0 (the challenge).
  - 9 bytes with the token taken from that challenge, from the same socket: the reply.
  - The same token from a second socket: the challenge again.
- A query byte with no responder, with a valid token: no reply.
- Latch on and latch off: the same results.
- The server never counts a querier as a peer.
- Boundary: a reply of 16 000 bytes reaches a `connectTo` querier whole after `sendQuery`, `receive()`, `sendQuery` (rewrite of `LargeQueryReplyReachesAConnectToQuerierWhole`).

`sendQuery`:
- Before a token is learned, the datagram on the wire is `request` plus 8 zero bytes; after the challenge it ends in the learned token. Observe this with a raw socket standing in as the server.
- A `request` that would exceed `k_max_datagram_bytes` with the trailer sends nothing.
- An empty `request` sends nothing.

`udp_session_test` (existing host-level tests): the server-info and overview queries are sent with `sendQuery` inside their existing resend loops and still arrive. The unregistered terrain request still gets nothing.

Smoke: the existing `udp_session_test` overview test after the switch to `sendQuery`. It runs a real `GameHost` behind a latched `UdpChannel`, a served joiner keeps converging, and a stranger's server info and overview queries are answered.

Do not test:
- `tokenForAddress`'s values or its mix.
- The resend period or poll budgets as exact numbers (only "answers within the endpoint's budget on loopback").
- Packet timing.

## Playtest steps

- Panel against a real host, LAN and Internet:
  - Machine A runs `./play --host` on `drop`.
  - From machine B (LAN, then over the Internet with the port forwarded), open the browser panel's play tab, enter A's address and query it: the server's name, map and players show.
  - Open the watch view: the minimap terrain draws and the dots move at the page's usual rate.
  - Wrong: "offline: no answer", a blank terrain, or a visibly slower watch than before.
- Dedicated server: the same with `./play --serve` on A.

## Sequencing

1. `net/udp_channel.hpp`/`.cpp`:
   - Add `sendQuery`.
   - Change the query branch of `receive()` to the three-way rule; reuse `hasValidToken`, `tokenForAddress` and the challenge construction, factoring the challenge into one file-local helper shared with the Hello path.
   - Update the Doxygen and the class comment.
   - Update `udp_channel_test.cc` and `udp_session_test.cc` call sites from `send` to `sendQuery`, adding a resend where a test sent only once. Commit. The tree is green: the panel's queries go unanswered from here until step 2, but no test covers a live panel query.
2. `serve/config_server.cpp` (`sendQuery`, the shared resend loop, the `/overview` budget) and `config_server.hpp` comments. Commit.
3. `app/session.cpp`: remove `// ISSUE 26-10-26-01 …`; delete the issue file. Commit.

Steps 1 and 2 ship together in one merge (a merge with step 1 alone would leave the panel unable to query). This plan touches `app/session.cpp` for one comment line; it does not conflict with `PLAN-match-rules-1` beyond a trivial rebase, so either order works.

## Out of scope / follow-ups

- A panel-side token cache per server address (one round trip per query instead of two). No issue exists for it yet. When this plan lands, the orchestrator files `docs/issues/low-<YY-MM-DD>-<NN>-panel-query-two-round-trips.md` with:
  - Area: serve, net.
  - Where: `src/unbound/serve/config_server.cpp` (`queryGameServer`, `queryOutOfBand`).
  - Text: "Every browser-panel query opens a fresh UdpChannel on a fresh port, so it pays the token challenge first: two round trips per /query, /overview and /overview_terrain, and the watch view's /overview budget is 400 ms against a 500 ms poll. On a slow link the watch can miss polls."
  - Done when: the panel keeps one channel (and its learned token) per watched server address, so a query takes one round trip, or the developer accepts the two.
  - Link it at the shared resend helper in `config_server.cpp`.
- `ship-v0-and-packaging.md`'s other open rows (Linux tarball, P-WIN-05, the v0 playtest gates) stay in that draft for a later planning session.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (9-byte floor from the challenge size; 50 ms resend and 400 ms budget stated as engineering choices).
- [x] Every "Current state" claim is cited from code read for this plan (`udp_channel.cpp` `receive`, `wireDatagrams`, token helpers; `session.cpp` responders and latch; `config_server.cpp` query functions; `config_page.html` poll period; `messages.cpp` request encoders).
- [x] No geometric premise; derived data listed (none).
- [x] Playtest steps carry no IDs; the issue ID exists; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; 5 production files; the shared header (`net:net`, 58) is edited in one step.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
