# PLAN-spectating-hud-grammar: HUD keys for a followed player (`when=follow`, `mirror=follow`, `team=follow`)

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md:
- "spectating in pov shall NOT lose all spectator hud information: in addition to default, it shall have: the own team overlay left of the right speed bar; shortened timeline, transport and speed between right speed bar and weapon box"
- "O and D timers PER TEAM below their team overlays"
- "health and weapon box in half size (smaller font), stacked below the O/D timer; this overlay switches sides dependent on which team the current followed player is part of."
- "the chat window moves to the opposite side"
Concept sources: guidance/unbound - menus.csv row "options: ... same applies for hud (position everything where you want it, ...)"; runway `PLAN-RUNWAY-spectating.md` decisions D9, D10.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The spectator HUD of the draft has to change with the player a spectator follows: elements that show only while someone is followed, elements that swap sides with the followed player's team, and lists and timers of "the followed player's team".
The HUD is data (`render/hud_layout.hpp`, TARGET "Parameterizable HUD"), so this becomes three grammar keys plus one pure resolve function.
This plan touches only the grammar, because `hud_layout.hpp` has 328 dependents. Drawing with the keys is H1b (`PLAN-spectating-hud-follow-draw.md`), and the shipped layouts are H2.

## Scope

- In:
  - `HudShowWhen` and three `HudElement` members, `when`, `mirror_follow` and `team_follow`.
  - Parsing and serializing of the keys `when=always|follow` and `mirror=none|follow` on every type.
  - `team=follow` on `player_list`, and `team=<0..4>|follow` as a new optional key on `voice_timers`.
  - `resolveFollowElement`.
  - The configure page's HUD dictionary rows for the new keys.
- Out:
  - Any drawing: `drawHudLayout` and `HudState` are unchanged; H1b applies `resolveFollowElement`.
  - Per-team voice timer data (H1b).
  - Shipped layout lines (H2).
  - The fit (`fitHudLines`) and the spectator HUD hit-tests (`spectator_hud_geometry`), which keep reading the authored element (H1b decides).

## Current state

- `src/unbound/render/hud_layout.hpp` (`//src/unbound/render:hud_layout`, 328 dependents):
  - `HudAnchor` (nine references), `HudElement`.
  - `team` (`player_list` only, 0..`k_hud_max_team` = 4, 0 = every player): required on `player_list` ("missing required key: team"), errors "team must be 0..4", "unknown key: team" elsewhere.
  - `timers` (`voice_timers` only, required).
  - `parseHudElement` (line 268) and `serializeHudElement` (line 290) document the token order and the round-trip identity `parseHudElement(serializeHudElement(e)) == e`.
  - `resolveHudRect` places a rect from anchor, pivot and offset.
- `src/unbound/render/hud_layout.cpp`: anchor words at line 142 (`top-left` ...); `timers` value check at line 646; unknown-key error at line 650.
- `src/unbound/render/hud_layout_test.cc:1580,1590`: pins "team must be 0..4".
- `src/unbound/serve/config_page/config_page.html`, `#hud-dictionary`:
  - its markup contract (line 223): one `tr id="hud-key-KEY"` per key `parseHudElement` accepts, and every `pre.hud-example` parses;
  - rows `hud-key-team` (line 279) and `hud-key-timers` (line 280);
  - checked by `//src/unbound/serve:hud_dictionary_test`.
- The browser preview (`hudElementsFromValues`, `parseHudLineTokens`) only tokenizes lines and places them as authored, so new keys do not break it.
- `docs/status/presentation.md`: a spectator following a player in first or third person draws the player layout; free look, free fly and top view draw the spectator layout.

## Design

- **"Followed team".** H1b passes `resolveFollowElement` the team of the agent the HUD shows in place of the local player (a spectator's or replay's followed agent), or nullopt when the HUD shows the local player or no agent (free fly, top view).
- **`when=follow`**: the element draws only while there is a followed team. `when=always` is the default and is never serialized.
- **`mirror=follow`**: while the followed team is 2, the element is mirrored left to right:
  - anchor and pivot swap `top-left`/`top-right`, `left`/`right` and `bottom-left`/`bottom-right` (`top`, `center` and `bottom` stay);
  - `offset_x`, `from_x` and `to_x` are negated.
  Team 1, any other team and no followed team draw as authored. Layouts are authored for a team-1 follow; the draft's sides are "team 1 left, team 2 right". `mirror=none` is the default and is never serialized.
- **`team=follow`**: on `player_list` (in place of a number), the followed team's list. On `voice_timers` it is a new optional key: `team=0` or absent means the viewer's own side (today's behaviour, unchanged), `team=<1..4>` that team's timers, `team=follow` the followed team's. An element with `team=follow` and no followed team does not draw. A followed team above `k_hud_max_team` counts as no followed team.
- **Serialization slots** (keeping every existing line's canonical form unchanged):
  - `when=follow`, then `mirror=follow`, go right after the `enabled=0` slot and before `anchor`;
  - `player_list` writes `team=follow` in the `team=<n>` slot;
  - `voice_timers` writes `team=<n>` or `team=follow` right after `timers=<side>`, only when `team != 0` or `team_follow`.
- **Errors:**
  - "when must be always or follow" and "mirror must be none or follow" for other values, on any type;
  - `team=` on `voice_timers` takes the `player_list` value rule plus `follow`, with the existing message "team must be 0..4" for anything else;
  - `team=` on any other type stays "unknown key: team".
- **Dictionary.** `config_page.html`:
  - new rows `hud-key-when` and `hud-key-mirror` (values, default `always`/`none`, applies to "all", one-line meaning);
  - `hud-key-team` gains `follow` and the `voice_timers` type;
  - one `pre.hud-example` line `type=player_list name=pov_team anchor=right pivot=right offset=-44,0 size=300,180 team=follow when=follow`.

### Public API sketch

`src/unbound/render/hud_layout.hpp`:

```cpp
/// \brief When an element draws besides its own gates; the grammar's `when=` words are `always`
///   | `follow`, in this order.
/// \detail k_follow: only while the HUD shows a followed agent (resolveFollowElement).
enum class HudShowWhen : std::uint8_t { k_always, k_follow };

struct HudElement {
    // ... existing members unchanged ...
    /// \brief `when=` (any type): k_follow draws only while the HUD shows a followed agent.
    ///   Default k_always; serialized only as `when=follow`.
    HudShowWhen when = HudShowWhen::k_always;
    /// \brief `mirror=follow` (any type): mirrored left to right while the followed agent is on
    ///   team 2 (resolveFollowElement). Default false; serialized only when true.
    bool mirror_follow = false;
    /// \brief `team=follow` (`player_list` and `voice_timers` only): the followed agent's team
    ///   replaces `team` (which stays 0). Default false.
    bool team_follow = false;
};

/// \brief `e` as it draws for this frame's followed team, or nullopt when it does not draw.
/// \detail `followed_team`: the team of the agent the HUD shows in place of the local player, or
///   nullopt when it shows the local player or no agent; a value above k_hud_max_team is read as
///   nullopt. nullopt result when `e.when == k_follow` or `e.team_follow` and there is no followed
///   team. Otherwise a copy of `e` in which:
///   - with `e.team_follow`: `team = *followed_team`, `team_follow = false`;
///   - with `e.mirror_follow` and `*followed_team == 2`: `anchor` and `pivot` mirrored (k_top_left
///     <-> k_top_right, k_left <-> k_right, k_bottom_left <-> k_bottom_right; k_top, k_center,
///     k_bottom unchanged) and `offset_x`, `from_x`, `to_x` negated.
///   Every other member is copied unchanged (`when` and `mirror_follow` included). Pure.
[[nodiscard]] std::optional<HudElement> resolveFollowElement(
    HudElement const& e, std::optional<std::uint8_t> followed_team);
```

`parseHudElement`'s `\detail` gains:

```text
/// \detail `when=always|follow` and `mirror=none|follow` are accepted on every type (any other
///   value: "when must be always or follow" / "mirror must be none or follow"). `player_list`'s
///   `team=` also accepts `follow` (sets `team_follow`, `team` stays 0). `voice_timers` accepts an
///   optional `team=` with the player_list value rule (`0..4` or `follow`, else "team must be
///   0..4"); absent is 0, the viewer's own side.
```

`serializeHudElement`'s `\detail` gains:

```text
///   `when=follow` and then `mirror=follow` follow the `enabled=0` slot (each only when set) and
///   precede `anchor`. A `player_list` with `team_follow` writes `team=follow` in its `team=<n>`
///   slot. A `voice_timers` line writes `team=<n>` or `team=follow` right after `timers=<side>`,
///   only when `team != 0` or `team_follow`.
```

### Blast radius

- `hud_layout.hpp` (`//src/unbound/render:hud_layout`): 328 dependents. Every change is additive (an enum, three defaulted members, one function), so no dependent's source changes. Recompiling them is the cost, and this plan is the one step that pays it.
- `config_page.html` is data of `//src/unbound/serve` (no C++ dependents).
- Size: 3 files (`hud_layout.hpp`, `hud_layout.cpp`, `config_page.html`), modules `render` and `serve` (data only), about 30 to 45 coder turns.

### Derived data

None:
- shipped hud files keep their canonical form (no new token appears at a default);
- `configs:shipped_hud_test`'s fixed point is untouched;
- no sim, wire or format change.

## Acceptance criteria

- The new enum, members and `resolveFollowElement` exist as sketched.
- Every line of `configs/*.hud.cfg` serializes to itself after parsing (`//configs:shipped_hud_test` and `//src/unbound/render:hud_layout_test` pass; the tester extends the latter).
- `//src/unbound/serve:hud_dictionary_test` passes with the new rows and example.
- `git diff --stat` touches only `src/unbound/render/hud_layout.hpp`, `hud_layout.cpp` and `src/unbound/serve/config_page/config_page.html` (plus the tester's tests).

## Test contract

- `parseHudElement`:
  - `when=follow`, `when=always`, `mirror=follow`, `mirror=none` on several types (`panel`, `weapons`, `chat`, `text`, `crosshair`-free lines) → the members set;
  - `when=yes` → "when must be always or follow"; `mirror=team2` → "mirror must be none or follow";
  - `player_list team=follow` → `team_follow` true, `team` 0;
  - `voice_timers` without `team=` → 0, false; with `team=2` → 2; with `team=follow` → follow; `team=5`, `team=x`, `team=0004` → "team must be 0..4";
  - `team=follow` on `panel` → "unknown key: team".
- `serializeHudElement`:
  - round-trip identity for elements combining the new members with each existing type;
  - the slots: `when=follow mirror=follow` directly before `anchor=`; `voice_timers` with team 0 has no `team=` token;
  - every existing shipped line is unchanged (parse then serialize equals the input for `configs/default.hud.cfg`, `video.hud.cfg`, `tester.hud.cfg`).
- `resolveFollowElement`, one class per bullet:
  - `when=always`, no mirror, no team_follow → equal to `e` for nullopt, 1, 2;
  - `when=follow` → nullopt for nullopt, the copy for 1 and 2;
  - `team_follow` with nullopt → nullopt; with 1 → team 1 and `team_follow` false; followed team 5 → nullopt; followed team 0 → team 0;
  - `mirror_follow` with 2: each of the nine anchors maps as documented (and pivot independently), `offset_x` negated, `offset_y` unchanged, a `line`'s `from_x`/`to_x` negated and `from_y`/`to_y` unchanged; with 1, 3, 4 and nullopt → unchanged;
  - mirroring twice restores the element's geometry.
- Relation to `resolveHudRect`: for an element with `mirror_follow` and followed team 2, the resolved rect is the authored rect mirrored about the viewport's vertical centre line (`x' = viewport_w - x - w`), at 1280x720 and 1920x1080, for each anchor and pivot pair.
- Smoke: parse the 64 lines of `configs/default.hud.cfg` plus three lines using every new key; `resolveFollowElement` over the layout for followed team nullopt, 1 and 2 drops exactly the `when=follow` and `team=follow` lines for nullopt, and mirrors exactly the `mirror=follow` lines for 2.
- Not to be tested: drawing (H1b), shipped layout values (H2).

## Playtest steps

None: nothing draws differently until H1b.

## Sequencing

1. `hud_layout.hpp/.cpp`: enum, members, parse and serialize rules, `resolveFollowElement`.
2. `config_page.html` dictionary rows and the example line.

Disjoint from L1 and K2; H1b needs this merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none).
- [x] Every number has a source; no tuning numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premise: the mirror relation is exact by `resolveHudRect`'s definition (anchor point plus offset, pivot fraction); pinned as a relation test, no probe needed.
- [x] Playtest and issue IDs: none taken.
- [x] No new dependency edge.
- [x] Blast radius: the shared header's change is additive and is this plan's only step of cost.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
