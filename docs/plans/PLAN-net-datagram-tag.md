# PLAN-net-datagram-tag: a client believes only datagrams its host has signed off

Status: ready
Branch: feature/netcode-review
Pair: normal
Backlog source: none; second half of piece NR-8 of `docs/plans/PLAN-RUNWAY-netcode-review.md`, findings L4 and C4 (only the buffer of `UdpChannel::receive`) of `/ai/unbound/docs/reports/2026-12-22-netcode-review.md` (untracked, main checkout). Needs `PLAN-net-compact-datagrams.md` merged.
Concept sources: none (netcode; no design row is touched)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**The boundary to the first plan:** no message format changes here; this plan works in `net/udp_channel.*`, at the places that open a channel, and in the joined client's test for a silent host.

## Goal

Today anyone who knows a player's address and port can send that player datagrams with the server's address as the sender. One forged snapshot part with a tick far in the future is enough: the client then ignores every real snapshot until the next map change, and no timeout ends it.
After this plan the host ends its datagrams with a 4-byte tag that only host and client can compute, and the client drops what lacks it. It costs 0.1 KB/s per client, 0.4 % of the downlink. The two message kinds that go untagged can no longer make a dead host look alive.
Also, `UdpChannel::receive` no longer clears 64 KiB on every call.

## Scope

- In:
  - a tag on every host datagram to an admitted peer, except the two message kinds that carry their own proof or must stay readable across versions;
  - its check in the client's channel, before reassembly, with a counter;
  - a token challenge is ignored behind a verified datagram of the same `receive()` call;
  - the joined client counts an untagged datagram as a sign of life only when it carries its stream's epoch;
  - every place that opens a client or host channel, and the test relays;
  - the receive buffer;
  - ISSUE 26-12-11-69 closes.
- Out:
  - the direction client to host: it has the 8-byte token already;
  - protection against someone who can read the traffic; encryption; a cryptographic hash (see "Follow-ups");
  - the server browser's queries and their replies.

## Current state

**What the client checks today** (`net/udp_channel.cpp`, `receive`): the source address and port, nothing else. Both can be forged by anyone whose provider lets him. The client's port is ephemeral, but it can be tried out: about 28,000 values.

**What each kind of host datagram risks:**

| Datagram | Forged by someone who cannot read the traffic |
|---|---|
| `k_reliable` | Dropped: it carries the stream's 32-bit epoch, the client's own random nonce (`client_session.cpp`, `joiner_link.hello_nonce`) |
| `k_snapshot_part` | Accepted. `SnapshotIntake::add` drops every part at or below the newest completed tick, so one valid part with a huge tick ends all updates until the map changes. It must name the map generation, a small count: 0 on a server's first map |
| `k_session_info` | Accepted: throws the client into the map wait. From its re-Hello on it honours a raw `k_join_refused`, which ends the session (ISSUE 26-12-11-69) |
| `k_join_refused`, raw | Honoured only while the client shakes hands again (`acceptsUnauthenticatedControl`) |
| `k_pong`, `k_match_state`, `k_roster`, ... | Accepted: false displays |
| Token challenge (`0x00` + 8 bytes) | Accepted only while shaking hands (`setAcceptChallenge`), and there at any time: `receive()` takes each one it meets, also one behind the Welcome that ends the handshake. The session closes the window only before its next `receive()` |

**The test for a silent host.** After 3 s without a datagram the joined client declares an outage (`client_session.cpp`, `k_server_timeout`). `last_server_datagram` is renewed by every datagram `link.receive()` returns, before anything looks into it. So a forged `k_reliable` of one byte every two seconds is dropped, but keeps the client from ever noticing that its host is gone. A raw refusal does the same.

**The token.** `tokenForAddress(secret, address, port)` is a pure 64-bit function of a random secret per channel. The host sends it to a stranger in the challenge; the client puts it behind every datagram. So both sides already share a value per connection that a stranger cannot know.

**Room.** `k_transport_trailer_bytes` (8) is reserved in both directions (`net/fragment.hpp`), and the host uses none of it.

**The buffer.** `receive()` makes a `std::vector<std::byte>` of 65536 bytes per call, which clears it. That costs 1 to 3 µs per call (**estimate**: 64 KiB at 20 to 60 GB/s); the host's tick takes 440 to 470 µs. So this is tidying, not a speed-up: at most half a percent of the tick.

### Is the tag worth it?

Yes, in the form below, and only just. The attacker it is built against knows a player's address from outside the game, for example from a voice chat or an earlier server, and tries the about 28,000 ports. The server's operator is not meant: he can falsify the match anyway.

`after1.txt` of NR-6b (32 clients, 30 s): the clients received 24,771 datagrams that are no bundles, 25.8 per client and second.

| What is tagged | Datagrams per client and second | Cost at 4 bytes | Share of 26.0 KB/s |
|---|---|---|---|
| All | 122 | 488 B/s | 1.8 % |
| All but `k_reliable` and `k_join_refused` | 25.8 | 103 B/s | 0.4 % |

NR-7 took about 2.3 KB/s off the downlink, so the share is now 0.4 % of 23.7. For that price a stranger can no longer end or freeze a match with a single packet. Such an attacker is rare, so 0.4 % is a fair price and 1.8 % would not be.

## Design

### Decisions

Nobody could be asked while this was written; the developer delegated these.

1. **The tag is 4 bytes, the low 32 bits of `avalanche(token)`, little-endian, at the end of the datagram.** It is as hard to guess as the epoch that protects the reliable stream; more would not help the weakest point. It is not a piece of the token itself.
2. **Nothing new is negotiated.** The client knows the token from the challenge, the host computes it from the address. No message, no state per epoch, no change to Hello or Welcome.
3. **`k_reliable` is not tagged**: its epoch does the same job. **`k_join_refused` is not tagged**: a client of another game version must be able to read it, and a full server sends it to strangers. The client goes on honouring a raw one only while it shakes hands. Neither counts as a sign of life without proof (see "The test for a silent host" under "Rules").
4. **The channel does not know message types.** The caller passes the first bytes that go untagged, from one shared constant.
5. **The tag is per wire datagram.** Each fragment has one, and it is checked before reassembly. Fragments start with `0xFF`, so a fragmented message is always tagged, whatever its type.
6. **Fail silently, count.** A datagram with a wrong tag is dropped like one from a stranger.
7. **Both ends turn it on explicitly** (`setHostTags`). A channel for queries does not, so the server browser is unaffected.

### Rules

**Host** (a channel with `setLatchFilter` and `setHostTags`): `sendTo` and `broadcast` append the tag of the receiving peer to each wire datagram whose first byte is not exempt. The challenge, the full reply and the query replies stay as they are.
Without the latch filter there are no tokens, so nothing is tagged.

**Client** (a channel with `connectTo` and `setHostTags`), for a datagram from its peer:
1. A challenge (9 bytes, first `0x00`): as today, except that it is ignored when a datagram has passed rule 4 earlier in the same `receive()` call.
2. No token learned yet: as today, everything passes. A server that enforces tokens never sends more than a challenge or a refusal before that.
3. First byte exempt: passes unchanged.
4. Otherwise it must be at least 5 bytes long and end in the tag of the learned token. If so, the 4 bytes are cut off; if not, it is dropped and counted.

The exception in rule 1 keeps a forged token out of a running session. Only the raw Welcome ends a handshake: while the window is open the session does not read `k_reliable`. The Welcome must pass rule 4, so the right token is in place at that moment. A challenge behind it in the same call is ignored, and `setAcceptChallenge(false)` runs before the next call. A handshake that loses a real challenge to this rule gets another one for its next Hello.

An empty datagram fails rule 4. After the buffer change the buffer holds rubbish at first, so no byte may be read before `n` is checked; today's code keeps to that.

**The test for a silent host** (`session/client_session.cpp`, the receive loop of the main loop): `last_server_datagram` is renewed only when `provesHostAlive(joiner_link, raw)` (API sketch). The call stands where the assignment stands today, before the `try`. A refusal never counts: outside a handshake it is ignored, and inside one it ends the session. While the client waits for the Welcome of a new Hello the result does not matter: it is in the outage already, or has no `client` and skips the test, and the Welcome itself counts.
An honest host is never taken for dead by this: its snapshots, pongs and match states are tagged and count.

### The cases

| Case | What happens |
|---|---|
| Join | Hello, challenge, Hello with token, tagged answers. The tag costs no round trip |
| Retransmitted or doubled Hello | the challenge and the tag are functions of the address: always the same. A late Hello without a token from an admitted peer is dropped, as today |
| Reconnect to the same host | same address, same token, same tag, also when the host has released the client meanwhile |
| Host restarted | new secret. The new host drops what the client sends, since it is no Hello, and answers nothing. The client hears nothing for 3 s, declares the outage, honours the challenge to its next Hello, and has the new token and tag. Forged datagrams do not delay this: tagged kinds fail rule 4, the others are no sign of life |
| The client's address or port changes (NAT) | the old token is wrong for the new address; the client goes the same way as after a restart. Datagrams for the old address no longer count |
| Map change | same token and tag. The window opens only when the Welcome is 500 ms late and the client says Hello again; a forged session info can no longer cause that |
| Refused join | the refusal is untagged, from the host and from the full channel alike, so the client reads it with or without a token |
| Forged challenge while a handshake runs | the client learns a wrong token, and until the right one comes its forger can sign datagrams for it. The real Welcome then fails rule 4, and a forged one lacks the nonce, so no session starts on that token. As a stranger to the host the client gets the right token with its next Hello; as an admitted peer it first waits until the host releases it (5 s) |
| Forged challenge behind the Welcome | in the same `receive()` call ignored by rule 1, later by the closed window |
| Client and host of different versions | the refusal is untagged both ways, so the message about the version appears |

### What it does not protect against

- **Anyone who can read the traffic**: the same Wi-Fi, a router, the provider. The token travels in the clear in the challenge and behind every uplink datagram.
- **Anything forged while a real handshake runs**: the first join, an outage, a map wait after its re-Hello. The attacker cannot bring that moment about by forging, but he can hit it:
  - A raw refusal ends the attempt.
  - Before the first challenge everything passes. After a forged challenge the forger can compute the tag. Either way he can show the client false data (a map, a roster, a match state) until the real host's answer to a Hello replaces it.
  - Whoever goes on sending forged challenges keeps the client out for that long.
- **Pure guessing.** At most 2^32 tries, 2^31 on average, since the tag never changes within a connection. At 10,000 per second for the right port that is about 2.5 days. The client reads at most 1024 datagrams per 10 ms loop (`k_max_datagrams_per_receive`), so no flood gets below about 5.8 hours, and one that fast crowds out the real traffic from its first second. The epoch of `k_reliable` is as long.
- **Someone who works out the host's secret.** The mix is SplitMix64, not a cryptographic hash. A player gets the token of his own address and could attack the secret offline. This holds for the admission token today.
- **Floods.** The tag does not make a full line emptier.

### The receive buffer

`auto const buf = std::make_unique_for_overwrite<std::byte[]>(k_max_datagram);` in `receive()`; `recvfrom` gets `buf.get()` and `k_max_datagram`. No member: a member would add 64 KiB to every channel and a line to both move functions. The size stays, because an oversize datagram must be read whole and then judged.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `UdpChannel::k_host_tag_bytes` | 4 | `net/udp_channel.hpp` | decision 1; `static_assert` that it is at most `k_transport_trailer_bytes` |
| `k_untagged_host_messages` | `k_reliable`, `k_join_refused` | `net/host_tag.hpp` | decision 3 |

The largest payload is 1192 bytes, so a tagged datagram has at most 1196 of the 1200 allowed.

### Public API sketch

`src/unbound/net/udp_channel.hpp`:

```cpp
    /// \brief Bytes of the tag behind a host datagram, see setHostTags.
    static constexpr std::size_t k_host_tag_bytes = 4;

    /// \brief The tag a host puts behind its datagrams to the peer whose admission token is
    ///   `token`; on the wire little-endian. Pure.
    [[nodiscard]] static std::uint32_t hostTag(std::uint64_t token);

    /// \brief Turns on the proof of origin on datagrams from host to client. Both ends must call
    ///   it with the same bytes, before the first datagram is sent or received.
    /// \pre `untagged_first_bytes` holds neither the challenge tag 0x00 nor k_fragment_tag.
    /// \detail Judged per wire datagram, so each fragment on its own. A datagram whose first byte
    ///   is in `untagged_first_bytes` travels unchanged.
    ///   Host (a channel with setLatchFilter): sendTo and broadcast append hostTag of the receiving
    ///   peer's own token to every other datagram. Challenges, the full reply and query replies
    ///   are never tagged. Without setLatchFilter nothing is tagged.
    ///   Client (a channel with connectTo): once a token is learned, every other datagram from the
    ///   peer that is no challenge must be at least 1 + k_host_tag_bytes long and end in hostTag of
    ///   the learned token; receive() removes the tag before reassembly. One that does not is
    ///   dropped: not delivered, not in bytesReceived, no effect on reassembly, counted in
    ///   hostTagDrops(). Before a token is learned, everything passes unchanged.
    ///   A challenge that comes behind a datagram whose tag was right in the same receive() call
    ///   is ignored, also while challenges are accepted (setAcceptChallenge): not delivered, the
    ///   learned token unchanged, not counted. A datagram that travels untagged has no such effect.
    ///   It proves that the sender knows the token, so it stops a sender who cannot read the
    ///   traffic; it does not stop one who can.
    ///   The setting survives a move of the channel. A second call replaces the bytes.
    void setHostTags(std::span<std::uint8_t const> untagged_first_bytes);

    /// \brief Datagrams from the connectTo peer dropped for a missing or wrong tag, since
    ///   construction.
    [[nodiscard]] std::uint64_t hostTagDrops() const;
```
Private: `std::optional<std::bitset<256>> m_untagged_first_bytes`, `std::uint64_t m_host_tag_drops` (both in both move functions), and `std::uint32_t host_tag` in `Peer`, set at admission. `broadcast` builds the datagrams once and rewrites the last 4 bytes per peer. Whether a tag was right in this call is a local of `receive()`.

`setAcceptChallenge`, "On (the default)": add "With setHostTags, one behind a rightly tagged datagram of the same receive() call is ignored."

`src/unbound/net/host_tag.hpp` (new, header only, target `//src/unbound/net:host_tag`, dep `:messages`):

```cpp
/// \brief The first bytes a host's datagrams travel untagged with (UdpChannel::setHostTags): host
///   and client pass the same list.
/// \detail k_reliable carries its stream's epoch, the client's own random nonce, as proof.
///   k_join_refused must be readable by a client of another game version; a joined client takes a
///   raw one only while acceptsUnauthenticatedControl. Each kind here needs its own case in
///   provesHostAlive (session/joiner_link.hpp).
inline constexpr std::array<std::uint8_t, 2> k_untagged_host_messages{...};
```

`src/unbound/session/joiner_link.hpp` (the target gains `//src/unbound/net:reliable_bundle`):

```cpp
/// \brief Whether a datagram the joined client's channel delivered shows that its host is alive:
///   only such a one restarts the client's wait for an outage.
/// \detail By the first byte of `raw`:
///   - k_join_refused: false. Anyone can forge one.
///   - k_reliable: true exactly when `raw` holds a whole epoch (decodeReliableBundleEpoch) and it
///     equals `link.stream_epoch`. The rest of the bundle is not looked at.
///   - any other, one that names no message type included: true. The channel has checked its host
///     tag (UdpChannel::setHostTags).
///   An empty `raw` gives false. Never throws. Pure.
[[nodiscard]] bool provesHostAlive(JoinerLink const& link, std::vector<std::byte> const& raw);
```

The class Doxygen of `UdpChannel` gets a paragraph "Host tag"; its sentence on the token trailer says that the tag uses the same reserve. `acceptsUnauthenticatedControl` (`session/joiner_link.hpp`): a forged datagram "from a sender who cannot read the traffic" can no longer open the window either, since `k_session_info` is tagged.

### Where it is turned on

| Place | Why |
|---|---|
| `session/host_session.cpp`, `session/dedicated_server.cpp`, `tests/stress/stress_harness.cpp` | the hosts |
| `session/client_session.cpp` (after `connectTo`), `tests/stress/stress_client.cpp` | the clients |
| `tests/loopback/impair_relay.cpp` (`back`), `session/death_respawn_smoke_test.cc` (`SpawnRequestTap::m_back`), `session/overview_delay_smoke_test.cc` (`joiner`) | they face a real host as a client; without it the 4 bytes would reach their decoders |
| `tests/stress/stress_test.cc` (two hosts with a latch filter) | the stress client expects tags |

Not: `serve/config_server.cpp`, the browser in `host_session_test.cc`, `watcher` in `overview_delay_smoke_test.cc` (queries only); `client_session_test.cc:1239` (its host sends only refusals); hosts without a latch filter.

### Blast radius

`bazel query` was not allowed while this plan was written; the coder adds `bazel query 'rdeps(//..., //src/unbound/net:net)' | wc -l` to the first commit message. By `grep`: `udp_channel.hpp` is included by 26 files, its target named in 77 BUILD lines. One change of that header. `session/joiner_link.hpp` is included by 9 files. `host_tag` is a new leaf. No new package edge.

Size: 11 source files (1 new) in `net`, `session` and `tests/stress` (`stress_client.hpp` for the new count in `StressClientMetrics`), their BUILD deps, one line each at the test relays and test hosts of the table above; about 70 coder turns.

### Derived data

- Wire format: changes (4 bytes behind host datagrams). The game version is cut once, at the branch end.
- Snapshot version, kernel hashes, replays, maps: untouched. Recordings are written above the channel and hold no tag.

## Acceptance criteria

1. Every datagram a host of `runHostThread`, `runDedicatedServer` or the stress harness sends to an admitted peer ends in that peer's tag, unless its first byte is in `k_untagged_host_messages`.
2. Once it has a token, a joined client delivers no other datagram from its server's address without the right tag, whatever its type or length.
3. Challenge, full reply and query replies are byte for byte what they were.
4. No datagram is longer than `k_max_datagram_bytes`; the largest payload and `k_max_message_bytes` are unchanged.
5. `receive()` does not clear its buffer and still reads a 65,000-byte datagram whole.
6. The code holds no link to ISSUE 26-12-11-69, and its file is gone.
7. The runs of step 5 meet the rule there; both sets of lines stand in the message of the last commit.
8. `net/messages.*` and `net/fragment.*` are not in the diff.
9. A challenge behind a rightly tagged datagram of the same `receive()` call never changes the learned token.
10. In the main loop of `runClientThread`, `last_server_datagram` is renewed only by a datagram for which `provesHostAlive` is true.

## Test contract

Do not test: the value of a tag for a given token, private members, the drop's timing. Use `UdpChannel::hostTag` for the expected value. The raw-socket pattern `RawSocket` in `net/udp_channel_test.cc` plays the attacker and the wire tap.

**1. Host side.** A raw socket that has shaken hands reads what the host sends:
- payload + tag for an ordinary first byte; payload alone for an exempt one; the same through `sendTo` and `broadcast`;
- two peers get two different tags in one `broadcast`, each `hostTag` of its own token;
- a payload of `k_max_whole_payload_bytes`: one datagram, at most `k_max_datagram_bytes`; one byte more: fragments, each tagged, also when the message's own first byte is exempt;
- challenge, full reply and query replies: unchanged, no tag;
- without the latch filter, or without `setHostTags`: no tag.

**2. Client side.** A raw socket plays the server: it sends a challenge with a token of its choice, then:
- right tag: delivered without it; exempt first byte: delivered unchanged, also when its last 4 bytes happen to be the tag;
- dropped and counted: no tag, each single bit of the tag flipped, the tag of another token, the tag big-endian, a datagram of 0, 1, 4 bytes, one of 5 bytes with a wrong tag;
- a payload of 1 byte with the right tag is delivered;
- before the challenge everything is delivered unchanged and nothing counted;
- a second challenge in a later `receive()` call: while accepted, the new tag counts and the old one no longer; while not accepted, the old one stays;
- in one `receive()` call, challenges accepted: a rightly tagged datagram, then a challenge: the old tag still counts in the next call, the new one does not. The same with a challenge, then a datagram with the old tag: that one is dropped, the new tag counts. An exempt or a wrongly tagged datagram, then a challenge: the new tag counts;
- fragments: a message with one forged fragment among the real ones is still put together from the real ones; forged fragments alone never fill the assembler;
- without `setHostTags`: today's behaviour.

**3. Both together**: a client and a latched host exchange messages of 1 byte, of `k_max_whole_payload_bytes`, and of `k_max_message_bytes` both ways, byte for byte, `hostTagDrops()` 0. The same after both channels were moved by constructor and by assignment. The same after the host's channel is replaced by a new one on the same port, once the client has read what the old one sent and while it accepts challenges.

**4. The receive buffer**: a long datagram followed by a short one gives the short one alone; an empty datagram does no harm.

**5. The joined client on its real thread** (`session/client_session_test`), against a `GameHost` whose channel has the latch filter and `setHostTags`, behind a relay. The relay passes raw bytes unchanged in both directions through two raw sockets (the `RawSocket` pattern), so the host's challenge and tags reach the client, and it adds datagrams of its own without a tag. `ImpairRelay` and `SpawnRequestTap` do not fit: behind them the client learns no token and checks nothing. That the tag does the dropping is shown in part 2; the session does not expose `hostTagDrops()`.
- Nothing added: a normal session, the client gets its body and applies snapshots. The other cases start from this.
- Added while playing: a snapshot part with a tick far ahead, a session info naming another map followed by a raw refusal, a raw refusal alone, a challenge, random bytes that do not start with an exempt byte. After them the client still plays, on the same map, and applies new snapshots.
- Added directly behind the first datagram that starts with `k_welcome`: a challenge with a token of the relay's choice. The client still joins, gets its body and applies new snapshots.
- While playing, the relay stops passing datagrams on and sends the client a one-byte `k_reliable` several times a second: the client says Hello again. Wait for it with a wide deadline. No refusals here: from the outage on one is honoured.

**6. `provesHostAlive`** (`session/joiner_link_test`): a bundle of the stream's epoch, with and without entries: true; of another epoch, also of `hello_nonce` while that differs: false; `k_reliable` with 1 and 4 bytes: false, with exactly 5 bytes and the right epoch: true; a refusal: false, also while `acceptsUnauthenticatedControl`; a snapshot part, a pong, a Welcome, an unknown first byte: true; empty: false.

**7. Version refusal**: a client whose Hello names another version still shows the version refusal against a host with tags.

**Smoke scenario:** case 5 with the forged snapshot part, which freezes the client without this plan.

## Playtest steps

None. The behaviour is invisible, and the hostile cases are tests. No existing step is superseded.

## Sequencing

Every step builds and passes the tests.

1. **The receive buffer.** A commit of its own.
2. **The channel**: `hostTag`, `setHostTags`, `hostTagDrops`, both sides with the exception for challenges, both move functions, the Doxygen of the class and of `setAcceptChallenge`; `net/host_tag.hpp` with its target. Nobody calls it yet.
3. **The test for a silent host**: `provesHostAlive` and its use in `client_session.cpp`; the comment at `k_server_timeout` says which datagrams count. A commit of its own.
4. Baseline, when the orchestrator says the machine is free, 4 jobs at most. Skip it when the final runs of `PLAN-net-compact-datagrams.md` were made on the commit this branch starts from, and use those.
   ```sh
   bazel build //tests/stress:stress_harness //maps:ubd_drop
   run() { bazel-bin/tests/stress/stress_harness --map "$PWD/bazel-bin/maps/ubd_drop.map.ubd" --clients 32 --duration 30 --port 7941 --ping 60 --jitter 5 --loss 0; }
   run; run; run
   ```
   Then **turn it on everywhere in one commit**: the table "Where it is turned on". The harness prints `Host tag drops: <n>` (the sum over the clients) under the line of the refusals. The comment and the file of ISSUE 26-12-11-69 go; `acceptsUnauthenticatedControl` gets its Doxygen.
5. **Measure**: the three runs again, medians, averages over t >= 300.
   - Sanity: `in` per client is within 3 % of the baseline (nothing changes there), and the clients receive 25 to 27 datagrams per second each that are not `k_reliable` (the table "Received payload by type").

   | Outcome | Then |
   |---|---|
   | `Host tag drops: 0`, all 32 clients play, `out` per client at most 0.25 KB/s above the baseline (expected 0.10; single runs differ by 0.10), `refused=0` | done |
   | Drops above 0 | an honest datagram fails: a bug. A few at the start: something is sent before the peer's tag is set; steady: one kind of message is exempt on one side only |
   | `out` more than 0.25 KB/s higher | compare the tables by type: `k_reliable` is being tagged (that would be 0.48), or a run differs; repeat all three once |

For the orchestrator at the merge:
- `docs/status/network.md`: the bullet on `Channel` (the tag, what is exempt, the challenge behind a verified datagram, what the tag does not protect against); the end of the bullet on identity, which links ISSUE 26-12-11-69: the link goes, and the rule for signs of life comes in. `docs/MAP.md`: `net/host_tag.hpp`.
- Runway: the row of this plan.
- An issue file for each of the first two follow-ups.

## Follow-ups

- **A cryptographic mix for the token** (SipHash-2-4 with a 128-bit secret) in place of SplitMix64. It protects admission, queries and the tag at once, costs no byte, and is one function.
- **A host that restarts while a client waits for a new map can leave it without snapshots** (by reading, not reproduced; needs no attacker). If the new host's map generation equals the one the client held, the Welcome case in `client_session.cpp` does not clear `snapshot_intake`: it does so only after a declared outage, and `setMapGeneration` changes nothing for an equal generation. Every tick below the old host's newest is then dropped. The likely fix is to clear it whenever the adopted Welcome brought a new stream epoch (`joiner_link.stream_epoch != held_epoch`).
- Protection against someone who reads the traffic needs a key exchange and a MAC per datagram, 8 to 16 bytes each. Not for this game now.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [ ] The cost of clearing the buffer is an estimate; nothing was measured. The change stands without it. The handshake cases are read from the code, not run; test contract 5 runs them.
- [x] Geometric, manoeuvre or search premises: none.
- [x] Playtest steps: none. ISSUE 26-12-11-69 exists; no "with tests" in coder steps.
- [x] No new dependency edge between packages; no include cycle.
- [ ] Blast radius: direct dependents counted, transitive counts missing (no Bazel during planning; the coder adds them).
- [x] Simulation invariants hold: no kernel code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
