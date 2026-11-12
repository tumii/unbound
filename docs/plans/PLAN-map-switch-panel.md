# PLAN-map-switch-panel: the poll panel shows a pending map switch

Status: ready
Requires: `PLAN-map-switch-hold` merged (`GameHost::pendingMapSwitch`).
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-11.md ("before changing map, the client should show a "switching map to MAPNAME (MODENAME)""). Developer decision in the planning session: use the poll panel.
Concept sources: none (no guidance row on votes or map changes).
Owner of the plan: planner + developer.

Part 2 of 3 (part 1 `PLAN-map-switch-hold`, part 3 `PLAN-map-load-box`).

## Goal

While the host holds a map change, every player's poll panel (the vote and ready panel in the voice-menu element) reads "switching map to <map> (<mode>)" with the seconds left, so the notice is on the HUD and not only in chat.

## Scope

- In: `PollState` carries the pending switch; the `k_poll_state` codec carries it; `GameHost::pollStateFor` fills it; `ui::pollPanelView` shows it ahead of a vote and the ready standing.
- Out: any new message type, banner, sound, or change to the hold itself. No app or shell change: sessions already publish `SessionView::poll` and the HUD already draws `PollPanelView`.

## Why four packages in one plan

The change runs along the existing `k_poll_state` path: one optional member in a leaf datum (`unbound/game`), six lines in one codec (`net`), four in one fill (`server`), one branch in one pure view (`ui`). Seven files. Split by package, the first plan would add a datum nothing sets and the second would be ten lines; the shared-header edit is a step of its own instead (Sequencing step 1).

## Current state

Read at `a52f466`.

- `unbound/game/poll_state.hpp`: `PollState{std::optional<VotePoll> vote; std::optional<ReadyPoll> ready;}`; `samePollStanding` ignores only `vote->idle_remaining_ms`.
- `net/messages.cpp` 898 to 927 `encodePollState`: a flags byte (`k_poll_flag_vote`, `k_poll_flag_ready`), then the vote section (question via `putShortString(payload, text, k_max_chat_text_bytes)`, five bytes, a little-endian u32), then the ready section. `decodePollState` mirrors it and throws `std::runtime_error` on malformed input. `net/messages.hpp` 471 to 487 documents both.
- `server/game_host.cpp` 779 `pollStateFor(agent)` builds the state; 1497 to 1501 sends it to each joiner with an agent id when `!samePollStanding(poll, joiner.last_poll)`. `session/host_session.cpp:405` publishes `host.pollStateFor(k_ego_agent_id)` for the listen host; `session/client_session.cpp:895` publishes the decoded one with its receive time.
- `ui/poll_panel.cpp`: `pollPanelView(state, age_ns, menu_reachable, menu_key_name)`: a vote wins over ready; the vote's time is `ceil(max(0, idle_remaining_ms - age_ns / 1e6) / 1000)` + " s".
- STATUS "Server, admission, commands" (poll panel). Open issue `26-11-11-03` (poll panel contrast and unstaged states) is not closed here.

## Design

- `unbound/game/poll_state.hpp` (leaf data): new `MapSwitchPoll` and `PollState::map_switch`; `samePollStanding` also ignores `map_switch->remaining_ms`.
- `net/messages.{hpp,cpp}`: flag `k_poll_flag_map_switch = 4`; the section follows the ready section: map as a short string, mode as a short string (both bounded by `k_max_chat_text_bytes`), `remaining_ms` as little-endian u32. Wire: no protocol version; peers of different builds do not interoperate, as with every wire change.
- `server/game_host.cpp` `pollStateFor`: when `pendingMapSwitch()` is set, `map_switch = {map_stem, std::string(modeName(mode)), remaining_ns / 1'000'000}`. The existing send-on-change loop then sends it when the switch appears and when it ends; `remaining_ms` alone never triggers a send.
- `ui/poll_panel.cpp`: a map switch wins over a vote and over ready.
- Dependency direction unchanged: game is a leaf; net, server and ui already depend on `game:poll_state`.

### Public API sketch

```cpp
// unbound/game/poll_state.hpp

/// \brief A map change the host has announced and is holding, as every viewer sees it.
struct MapSwitchPoll {
    std::string map;   ///< the map's catalogue stem
    std::string mode;  ///< the mode's name after the change (modeName)
    /// ms until the host changes the map, at the moment the state was made, in whole ms.
    std::uint32_t remaining_ms = 0;
    [[nodiscard]] bool operator==(MapSwitchPoll const&) const = default;
};

/// \brief What a client shows of votes, ready and a pending map change; all absent = nothing.
struct PollState {
    std::optional<VotePoll> vote;
    std::optional<ReadyPoll> ready;
    std::optional<MapSwitchPoll> map_switch;  ///< set while the host holds a map change
    [[nodiscard]] bool operator==(PollState const&) const = default;
};

/// \brief Whether two states are the same apart from the two countdowns
///   (vote->idle_remaining_ms and map_switch->remaining_ms): the same presence of vote, ready
///   and map_switch, and every other field equal. Pure.
[[nodiscard]] inline bool samePollStanding(PollState const& a, PollState const& b);
```

```cpp
// net/messages.hpp

/// \brief k_poll_state (server -> client, reliable): the recipient's PollState.
/// \detail Payload: one flags byte (bit 0 vote, bit 1 ready, bit 2 map switch; any other bit
///   set is a decode error), then the vote section, the ready section and the map switch
///   section, each present iff its bit is set, in that order. Map switch section: `map` as a
///   short string, `mode` as a short string (each at most k_max_chat_text_bytes bytes; a longer
///   one is truncated by the encoder as the vote's question is), then `remaining_ms` as 4 bytes
///   little-endian.
[[nodiscard]] std::vector<std::byte> encodePollState(PollState const& state);
/// \brief Decodes k_poll_state; decodePollState(encodePollState(s)) == s for every s whose
///   strings fit k_max_chat_text_bytes. Throws std::runtime_error on a wrong type byte, an
///   unknown flag bit, a truncated section or trailing bytes.
[[nodiscard]] PollState decodePollState(std::vector<std::byte> const& datagram);
```

The coder keeps the existing sentences of both comments that describe the vote and ready sections, and states the unknown-flag and trailing-byte rule only as the decoder really behaves after reading it (if today it tolerates either, keep that and say so).

```cpp
// ui/poll_panel.hpp

/// \brief The panel for `state` aged `age_ns`, or nullopt when it holds neither a map switch,
///   a vote nor a ready standing.
/// \pre age_ns >= 0.
/// \detail A map switch wins over a vote, a vote over ready.
///   Map switch: title "MAP CHANGE"; question "switching map to <map> (<mode>)"; no bars;
///   counts, own and hint empty; time = ceil(max(0, remaining_ms - age_ns / 1e6) / 1000) then
///   " s".
///   (Vote and ready paragraphs unchanged.)
[[nodiscard]] std::optional<PollPanelView> pollPanelView(PollState const& state,
                                                         std::int64_t age_ns, bool menu_reachable,
                                                         std::string_view menu_key_name);
```

```cpp
// server/game_host.hpp, pollStateFor's Doxygen gains:
///   `map_switch` is set exactly while pendingMapSwitch() is: its map_stem, modeName(its mode)
///   and its remaining_ns in whole ms (rounded down). The same for every agent.
```

### Blast radius

- `//unbound/game:poll_state`: 209 dependents. The edit is additive (one struct, one optional member, one comparison); it goes in step 1 alone.
- `//src/unbound/net:messages`: 139 dependents; only the `.cpp` and two Doxygen blocks change.
- `//src/unbound/server:game_host`: 42. `//src/unbound/ui:poll_panel`: 18.
- 7 changed files, 4 packages, about 70 coder turns.

### Derived data

No snapshot, replay or kernel change (`k_poll_state` is not in snapshots or replays; the record feed never gets it). `tools/scene_viewer`'s `--poll` staging (`scene_script.hpp` includes `poll_state.hpp`) keeps building because the member is optional; staging the new state there is a follow-up.

## Acceptance criteria

1. `encodePollState`/`decodePollState` round-trip a state with any subset of {vote, ready, map_switch} set.
2. With a held switch on the host, `pollStateFor(id)` has `map_switch` with the stem, the mode name and `remaining_ms == pendingMapSwitch()->remaining_ns / 1'000'000`, for every agent id; without one it is nullopt.
3. A joiner receives one `k_poll_state` when the switch is scheduled and one when it ends, and none for the countdown in between (unless a vote or ready change falls into it).
4. `pollPanelView` for a state with `map_switch` gives title "MAP CHANGE", question "switching map to <map> (<mode>)", the time rule above, no bars, empty counts, own and hint, whatever `vote` and `ready` hold.
5. At 1280x720 and 1920x1080 the panel's two lines fit the voice-menu element for the longest listed map stem of the map catalogue with the longest mode name; the reviewer checks this in a scene-viewer or playtest shot named in the hand-off commit message, or in P-HUD-43.

## Test contract

- `samePollStanding`: equal states; states differing only in `map_switch->remaining_ms` (same standing); differing in `map_switch` presence, `map` or `mode` (different standing); the existing vote and ready classes unchanged.
- Codec: round trip for the eight presence combinations; boundaries for strings: empty, exactly `k_max_chat_text_bytes`, one byte more (documented truncation); `remaining_ms` 0 and `UINT32_MAX`; hostile input: a section cut one byte short, a string length running past the datagram.
- `pollPanelView` map switch: `age_ns` 0, just below and just above a whole second of `remaining_ms`, and beyond it (time "0 s"); precedence over vote and ready.
- `pollStateFor` through `GameHost` with a held switch (uses part 1's API).
- Smoke: host plus joined client over `LoopbackLink`; `/force map`; the client's published `SessionView::poll` has `map_switch` during the hold and none after the map-change Welcome.

Do not test: pixel positions, colours, the flag bit's numeric value, the hold length.

## Playtest steps

- P-HUD-43 Listen host plus one joiner at 1280x720 and 1920x1080, voice menu closed. `/force map <the longest listed map name>` on the host. Correct: both HUDs show the panel "MAP CHANGE / switching map to <map> (<mode>) / 3 s" counting to 1 s, fully inside the voice-menu element, then the new map's spawn screen without the panel. Then a passed `/vote <map>`: the vote panel is replaced by the map change panel in the same place. Wrong: text cut off, the panel staying after the switch, a countdown that jumps or stays at 3.

## Sequencing

1. `unbound/game/poll_state.hpp`: `MapSwitchPoll`, the member, `samePollStanding`. Builds alone (nothing sets or reads the member).
2. `net/messages.{hpp,cpp}`: codec and Doxygen.
3. `ui/poll_panel.{hpp,cpp}`: the view.
4. `server/game_host.{hpp,cpp}`: `pollStateFor`.

Steps 2 and 3 are independent of each other; each step builds. Cannot run in parallel with `PLAN-map-switch-hold` (same `game_host` files).

## Out of scope / follow-ups

- `--poll map-switch` staging in the scene viewer, so the panel can be photographed without a host (belongs with ISSUE 26-11-11-03).
- A sound cue at the start of the hold.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Numbers: flag bit 2 follows bits 0 and 1 in `messages.cpp`; the time rule equals the vote's.
- [x] "Current state" cited from code read for this plan.
- [x] No geometric premise; derived data listed.
- [x] P-HUD-43 is free; issue 26-11-11-03 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared header is step 1 alone; the four-package spread is justified above.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
