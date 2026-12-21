# PLAN-spectating-hud-follow-draw: the HUD draws, hits and places chat from the layout resolved for the followed team

Status: ready
Branch: feature/spectating
Pair: normal
Backlog source: docs/backlog/improve-spectating.md:
- "spectating in pov shall NOT lose all spectator hud information: in addition to default, it shall have: the own team overlay left of the right speed bar; shortened timeline, transport and speed between right speed bar and weapon box"
- "health and weapon box in half size (smaller font), stacked below the O/D timer; this overlay switches sides dependent on which team the current followed player is part of."
- "the chat window moves to the opposite side"
Concept sources: guidance/unbound - spectating.csv row "in-game: connect with usual client, get server data like usual client, just fly around as \"ghost\"; e.g. for admins"; guidance/unbound - menus.csv row "options: ... same applies for hud (position everything where you want it, ...)"; runway `PLAN-RUNWAY-spectating.md` decisions D9, D10.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

H1 gave the HUD grammar three keys for a followed player: `when=follow`, `mirror=follow` and `team=follow`. It also gave a pure `render::resolveFollowElement`. This plan makes the client use them.

Each frame, the shell resolves the active layout for the followed agent's team. One resolved layout then serves every reader:
- drawing;
- the spectator HUD's hit-tests;
- the chat window and voice menu rects.

So a `mirror=follow` chat or status stack swaps sides with the followed team, and `when=follow` lines appear only while someone is followed. The spectator player lists also exist in the two follow views (POV), which draw the player layout, so a `player_list` line in the player layout draws there and can be clicked.

## Scope

- In:
  - `shell::resolveFollowLayout`, a pure function in a new leaf target;
  - `AssemblyState`'s drawn layout, cached by source, layout generation and followed team;
  - `HotReloadState::layouts_generation`;
  - every reader of `activeHudLayout` that draws or hits switches to the drawn layout: the `hud.layout` output, `updateHudPointer`, the chat window and voice menu rects in `app/main.cpp`, and the `over_hud_action` hit in `shell/shell.cpp`;
  - spectator rows are built, and HUD presses hit-tested, in the follow views too.
- Out:
  - Per-team voice timer rows (H1c, `PLAN-spectating-hud-team-timers.md`).
  - The shipped layout lines (H2).
  - Hiding the enemy list for a team watcher (K2).
  - `render::fitHudLines` and the HUD editor, which keep working on authored lines.
  - `activeHudLayout` itself keeps its contract (it picks the authored layout) and its tests.

## Current state (read at a74a940bb on `feature/spectating`)

H1 (`PLAN-spectating-hud-grammar.md`) must be merged first. It adds to `src/unbound/render/hud_layout.hpp`:
- `HudShowWhen`;
- the `HudElement` members `when`, `mirror_follow` and `team_follow`;
- `std::optional<HudElement> resolveFollowElement(HudElement const&, std::optional<std::uint8_t> followed_team)`, which returns nullopt when the element does not draw and otherwise a resolved copy. Read its Doxygen in the merged header.

`src/unbound/shell/frame_assembly.hpp/.cpp` (`//src/unbound/shell:frame_assembly`, 16 dependents):
- **`AssemblyState`** (line 63) holds `spectator_rows`, `scrub_timeline_index` and `scrub_speed_index` (element indices into the layout), `spectator_hud_active`, `teamless`, `follow_hud_active` and `hud_hidden`.
- **`spectatorHudLayout(state, reload)`** (line 264) returns the teamless or the normal spectator layout.
- **`activeHudLayout(state, reload)`** (line 272) returns:
  - a static empty layout while `hud_hidden && spectator_hud_active`;
  - else the spectator layout while `spectator_hud_active && !follow_hud_active`;
  - else `reload.hud_layout`.

  `frame_assembly_test.cc` pins the returned addresses (lines 282 to 343, 1399, 1407, 1461 and 1652).
- **`updateHudPointer`** (`frame_assembly.cpp:150`) hit-tests a press against `activeHudLayout` only while `spectator_hud_active && !follow_hud_active`, with `hit_state.spectator_rows` set under the same condition.
- **`assembleFrame`** (`frame_assembly.cpp:290-330`):
  - finds `followed` (`ui::followedAgent` while `spectatorCamerasOn(cameras)`, else nullptr);
  - sets `follow_hud_active` (Doxygen at `frame_assembly.hpp:328-353`);
  - sets `hud.layout = &activeHudLayout(state, reload)`;
  - builds `state.spectator_rows` and sets `hud.spectator_rows` only while `spectator_layout_active` (`spectator_hud_active && !follow_hud_active && !hud_hidden`), else clears the rows.

Other readers of the authored layouts:
- `src/unbound/shell/hot_reload.hpp:20` `HotReloadState` holds `hud_layout`, `spectator_hud_layout` and `teamless_spectator_hud_layout`, parsed in `makeHotReloadState` and re-parsed in `reparseLayouts` (`hot_reload.cpp:97-121`) when their lines change.
- `src/unbound/shell/shell.cpp:337-345`: `context.over_hud_action` hit-tests every left press against `spectatorHudLayout(...)`, with `hit_state.spectator_rows = &m_s.assembly.spectator_rows` whatever the HUD shows.
- `src/unbound/app/main.cpp:2131-2139` picks the chat window's rect from the first enabled `chat` element of `activeHudLayout(shell.assembly, shell.reload)`. `main.cpp:2245-2246` builds the voice menu from `render::voiceMenuElement(activeHudLayout(...))`.

The renderers' gates:
- `render/hud.cpp:2662` `hudElementSceneGateOk` gates `player_list` on `world_hud && spectator_rows != nullptr`, and `timeline`, `transport` and `speed_dial` on `world_hud && playback active`.
- In a follow view, `world_hud` is true (`renderer3d_impl.cpp:667`: `!overlays_hidden && playing`).

How presses arrive: `src/unbound/shell/routing.cpp:678-681` emits `HudPress` for a left press while spectating or in a replay, without relative mouse.

## Design

1. **`shell/follow_layout.hpp/.cpp`**, new target `//src/unbound/shell:follow_layout` with deps `//src/unbound/render:hud_layout` only. It holds `resolveFollowLayout`, sketched below. An element that does not draw is kept, disabled, so element indices (the scrub drags', `SpectatorHudAction::element_index`) are the same in the authored and the drawn layout.
2. **`HotReloadState::layouts_generation`** (`std::uint64_t`, starts at 0) goes up by one in `makeHotReloadState` and in every `reparseLayouts` call that re-parses either layout.
3. **The drawn layout in `AssemblyState`:**
   - Members:
     - `render::HudLayout drawn_layout`;
     - `std::optional<std::uint8_t> followed_team`;
     - the cache key `render::HudLayout const* drawn_source = nullptr`, `std::uint64_t drawn_generation = 0`, `std::optional<std::uint8_t> drawn_team` and `bool drawn_built = false`.
   - `assembleFrame` sets `state.followed_team`, right after `follow_hud_active`, to the team of the followed agent it found (`followed->spawn.team_id`), or nullopt without one.
   - It then rebuilds `drawn_layout = resolveFollowLayout(activeHudLayout(state, reload), state.followed_team)` unless all of these hold:
     - `drawn_built`;
     - the address of `activeHudLayout(...)` equals `drawn_source`;
     - `reload.layouts_generation == drawn_generation`;
     - `followed_team == drawn_team`.

     After a rebuild it stores the key.
   - New accessor `drawnHudLayout(state)`. `hud.layout = &state.drawn_layout`.
4. **Readers switch to the drawn layout:**
   - `updateHudPointer` hit-tests and drags against `drawnHudLayout(state)`, which is last frame's, the one that was drawn.
   - `main.cpp:2131` and `main.cpp:2246` use `unbound::shell::drawnHudLayout(shell.assembly)`.
   - `shell.cpp:341` hit-tests `drawnHudLayout(m_s.assembly)`, and only while `m_s.assembly.spectator_hud_active`; otherwise `over_hud_action` is false.
5. **Rows and presses in the follow views.**
   - `assembleFrame` builds `state.spectator_rows` and sets `hud.spectator_rows` whenever `spectator_hud_active && !hud_hidden`, follow views included. `hud.spectator_layout` keeps its meaning (true only for the spectator layout).
   - `updateHudPointer` hit-tests a press, keeps a drag going, and gives `hit_state.spectator_rows` whenever `spectator_hud_active`. With `hud_hidden` the drawn layout is empty, so nothing hits.
   - In the shipped player layout no line is a `player_list`, `timeline`, `transport` or `speed_dial` until H2, so today's follow views draw and hit nothing new.
6. **Numbers:** none. The cache costs one `HudLayout` copy per change of source, generation or followed team, not per frame.

Threads: all of this runs on the render-loop thread that runs `stepShell` and `drawFrame`. `hud.layout` points into `AssemblyState`, which the next `assembleFrame` may rebuild; that happens after this frame's `drawFrame` (the existing lifetime rule in `view_state.hpp:301-302`).

### Public API sketch

`src/unbound/shell/follow_layout.hpp` (new):

```cpp
/// \brief `layout` as this frame draws it for `followed_team`.
/// \detail One element per element of `layout`, in the same order: `*render::resolveFollowElement
///   (e, followed_team)` when that is set, else `e` with `enabled = false`. `errors` are copied
///   unchanged. So element i of the result is element i of `layout`, resolved or disabled, and an
///   element already disabled in `layout` stays disabled. `followed_team` has resolveFollowElement's
///   meaning (nullopt: the HUD shows the local player or no agent). Pure.
[[nodiscard]] render::HudLayout resolveFollowLayout(render::HudLayout const& layout,
                                                    std::optional<std::uint8_t> followed_team);
```

`src/unbound/shell/hot_reload.hpp`, `HotReloadState`:

```cpp
    /// Goes up by one each time makeHotReloadState or updateHotReload parses a layout (the
    /// player, the spectator or both); a reader caching something built from the layouts
    /// compares it.
    std::uint64_t layouts_generation = 0;
```

`src/unbound/shell/frame_assembly.hpp`, `AssemblyState` gains:

```cpp
    /// This frame: the team of the followed agent (set by assembleFrame right after
    /// follow_hud_active), or nullopt when there is none.
    std::optional<std::uint8_t> followed_team;
    /// resolveFollowLayout(activeHudLayout(...), followed_team) as last built by assembleFrame;
    /// what the HUD draws, hits and takes its chat and voice menu rects from. Empty before the
    /// first assembleFrame.
    render::HudLayout drawn_layout;
    /// The key drawn_layout was built for: the activeHudLayout address, the reload's
    /// layouts_generation and followed_team; drawn_built is false until the first build.
    render::HudLayout const* drawn_source = nullptr;
    std::uint64_t drawn_generation = 0;
    std::optional<std::uint8_t> drawn_team;
    bool drawn_built = false;
```

and the accessor:

```cpp
/// \brief The layout the HUD draws this frame: `state.drawn_layout` (see assembleFrame); before
///   the first assembleFrame, an empty layout.
[[nodiscard]] render::HudLayout const& drawnHudLayout(AssemblyState const& state);
```

`updateHudPointer`'s Doxygen changes in two places:
- "Nothing happens to a press while the spectator layout is not the active one (spectator_hud_active false, or follow_hud_active true)" becomes "Nothing happens to a press while spectator_hud_active is false".
- The press is hit-tested against `drawnHudLayout(state)` (last frame's drawn layout), not `activeHudLayout`.

A drag ends when spectator_hud_active turns false or its element index is outside the drawn layout.

`assembleFrame`'s Doxygen changes in four places:
- After follow_hud_active: "followed_team is set to the followed agent's spawn.team_id, or nullopt without a followed agent. drawn_layout is rebuilt as resolveFollowLayout(activeHudLayout(state, reload), followed_team) when the key (activeHudLayout's address, reload.layouts_generation, followed_team) differs from the stored one or none is stored, and hud.layout = &state.drawn_layout."
- "While it is true [follow_hud_active], hud.layout is the player layout, hud.spectator_layout is false, spectator_rows are cleared and hud.spectator_rows is null" becomes "While it is true, drawn_layout is resolved from the player layout and hud.spectator_layout is false".
- "While the spectator layout is drawn (spectator_hud_active and not follow_hud_active), spectator_rows are rebuilt" becomes "While spectator_hud_active and the HUD is not hidden (the follow views included), spectator_rows are rebuilt ... and hud.spectator_rows points at them".
- The hud_hidden sentence is unchanged.

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` on `feature/spectating` at a74a940bb:

| Changed header | Target | Dependents |
|---|---|---|
| `shell/follow_layout.hpp` (new) | `//src/unbound/shell:follow_layout` | 0 before this plan |
| `shell/hot_reload.hpp` | `//src/unbound/shell:hot_reload` | 25 |
| `shell/frame_assembly.hpp` | `//src/unbound/shell:frame_assembly` | 16 |

`render/hud_layout.hpp` (328) is not touched: H1 paid that cost.
Files:
- `shell/follow_layout.hpp` and `.cpp` (new);
- `shell/BUILD.bazel`;
- `shell/hot_reload.hpp` and `.cpp`;
- `shell/frame_assembly.hpp` and `.cpp`;
- `shell/shell.cpp`;
- `app/main.cpp`.

That is 9 files in two modules (shell, app), about 60 to 80 coder turns.

### Derived data

- No layout file, kernel hash, snapshot or wire change.
- `frame_assembly_test.cc` assertions on `activeHudLayout` stay valid (its contract is unchanged).
- Tests that assert `hud.spectator_rows` is null or `spectator_rows` is cleared in a follow view, per the old Doxygen, change with the new contract. The coder lists them under "Tests I rewrote or deleted".

## Acceptance criteria

1. `resolveFollowLayout` exists as sketched, in `//src/unbound/shell:follow_layout`, whose only first-party dep is `//src/unbound/render:hud_layout`.
2. `HotReloadState::layouts_generation` goes up by one:
   - in `makeHotReloadState`;
   - on an `updateHotReload` that re-parses a layout.

   It does not go up on one that re-parses none.
3. After `assembleFrame`:
   - `hud.layout == &state.drawn_layout`;
   - `state.drawn_layout == resolveFollowLayout(activeHudLayout(state, reload), state.followed_team)` (element-wise `==`).

   This holds:
   - while playing with a body;
   - in free fly;
   - in free look and in a first- or third-person follow of a team-1 and of a team-2 agent;
   - with the spectator HUD hidden.
4. A `mirror=follow` element of the active layout appears mirrored in `drawn_layout` exactly while the followed agent is on team 2. A `when=follow` element is disabled exactly while there is no followed agent.
5. In a first- or third-person follow (`follow_hud_active`), `hud.spectator_rows` is non-null and holds the rows of every listed player, the followed one marked.
6. In a follow view, a press on a `player_list` row of the drawn player layout gives `follow_agent` (updateHudPointer).
7. `main.cpp`'s chat window and voice menu rects and `shell.cpp`'s `over_hud_action` read `drawnHudLayout` (reviewer reads the diff). `over_hud_action` is false while `spectator_hud_active` is false.
8. `bazel test //...` is green.

## Test contract

- **`resolveFollowLayout`:**
  - Classes:
    - an empty layout;
    - a layout without follow keys (followed team nullopt, 1 and 2: equal to the input);
    - a layout with each of `when=follow`, `mirror=follow`, `team=follow` on `player_list` and `team=follow` on `voice_timers`, for followed team nullopt, 1, 2 and 5 (above `k_hud_max_team`: as nullopt);
    - an element already disabled.
  - Assert per element against `render::resolveFollowElement` (resolved copy, or the original with `enabled == false`).
  - Assert the same element count and order, and that `errors` are equal to the input's.
- **`HotReloadState::layouts_generation`** (through `makeHotReloadState` and `updateHotReload` with a config dir, as the existing hot reload tests do):
  - after make: 1;
  - an update that changes the spectator lines: +1;
  - one that changes the player lines: +1;
  - one that changes nothing: unchanged.
- **`assembleFrame`** (the existing `frame_assembly_test.cc` fixture):
  - Acceptance 3 to 5, one case each.
  - The cache: two calls with the same inputs leave `drawn_layout` equal and `hud.layout` the same address.
  - A change of only the followed agent's team, or of only `reload.layouts_generation` with new lines, changes `drawn_layout`.
- **`updateHudPointer`:** in a follow view, with a drawn player layout carrying a `player_list team=0` line, a press on its first row sets `follow_agent` to that row's agent. With `spectator_hud_active` false, the same press does nothing.
- **Smoke:**
  - Parse `configs/default.hud.cfg`'s player lines plus `type=player_list name=pov_team anchor=right pivot=right offset=-44,0 size=300,180 team=follow when=follow` (the H1 dictionary example) into `reload.hud_layout`.
  - Run `assembleFrame` with a third-person follow of a team-2 agent. `drawn_layout` holds that list enabled, with team 2, and `hud.spectator_rows` non-null.
  - With the ego playing with a body, the same line is disabled.
- **Must not be tested:** rect coordinates of shipped elements (H2), `activeHudLayout`'s unchanged contract beyond its existing tests, the cache's internal key members by value (assert behaviour: equality and the address of `hud.layout`).

## Playtest steps

None. With the shipped layouts nothing draws differently until H2 adds `when=`, `mirror=` and `team=follow` lines; H2 carries the visual checks.

## Sequencing

1. `shell/follow_layout.hpp/.cpp` and its `cc_library` in `src/unbound/shell/BUILD.bazel`. Build `//src/unbound/shell:follow_layout`.
2. `HotReloadState::layouts_generation`, with its increments in `hot_reload.cpp`. Build `//src/unbound/shell/...`.
3. `AssemblyState` members, `drawnHudLayout`, the rebuild in `assembleFrame`, rows in follow views, `updateHudPointer` on the drawn layout. Add `:follow_layout` to `:frame_assembly`'s deps. Build and test `//src/unbound/shell/...`.
4. `shell.cpp:341` and `main.cpp:2131,2246` switch to `drawnHudLayout`. `bazel build //...`, then `bazel test //...`.

Each step builds on its own.
It is disjoint from L1b's files except `app/main.cpp`: L1b edits `main.cpp:945,1318`, this plan `main.cpp:2131,2246`, and a merge resolves them line by line.
H1c (`PLAN-spectating-hud-team-timers.md`) also edits `main.cpp` (timer rows near line 2470) and `shell.cpp` (the fold at line 838). Run H1b and H1c one after the other, not in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; no real precondition (pure, total).
- [x] No tuning numbers.
- [x] Every "Current state" claim is cited from code read at a74a940bb; H1's API is cited from its ready plan.
- [x] No geometric premise of its own: the mirror is H1's and is pinned there as a relation test.
- [x] No playtest step; no IDs.
- [x] New edge `shell:frame_assembly -> shell:follow_layout -> render:hud_layout`: shell depends on render already (MAP).
- [x] Blast radius filled; no shared header beyond shell's own.
- [x] No sim change.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
