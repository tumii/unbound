# PLAN-hud-followed-team-colors: a followed agent's HUD wears that agent's team colours

Status: ready
Pair: low
Backlog source: developer request in the video-19 planning session (2026-12-20): "Why is the hud always with white background (merc) rather than the correct team coloring? Can we fix that before the render?" Runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 6c.
Concept sources: none (HUD presentation)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When the HUD shows a followed agent, its `team_border=1` and `team_bg=1` elements take that agent's team colours. Today they take the MERC/white colour of the viewer, who is on no team:
- in replay playback and offline captures with a `pov`/`follow` camera;
- for a live spectator following a player.

The HUD already shows the followed agent's vitals, weapons and facing (`buildHudState`'s follow rule); its frame colours now follow the same rule.
Video 19's first-person captures are re-captured with the fix (piece 7).

## Scope

- In:
  - `buildHudState` (`src/unbound/shell/hud_state.cpp`): `HudState::local_team` = the followed agent's `spawn.team_id` when `input.followed` is set, else `input.local_team`.
  - Doc comments in:
    - `src/unbound/shell/hud_state.hpp`: `HudStateInput::local_team` and `buildHudState`'s copy list;
    - `src/unbound/render/view_state.hpp`: `HudState::local_team`, comment only.
- Out:
  - Every other use of the viewer's team: event log, announcements, spot pings, voice-timer filtering, the scoreboard. None of them reads `HudState::local_team`.
  - Renaming the field.

## Current state

- `HudState::local_team` (`render/view_state.hpp:464-467`): "The local viewer's own team (0 = MERC, `k_spectator_team` = spectating), read by a `team_border=1` outline and a `team_bg=1` background".
- Its only readers are `hud.cpp:361` (`borderColorU32(palette, e, hud_state.local_team)`) and `hud.cpp:373` (`bgColorU32(...)`). Every other `local_team` hit in `src/unbound/render` is a doc comment (`hud.hpp:200-202`, `hud_layout.hpp:183, 190`) or a different struct (`session_types.hpp:131`).
- `hudStateInputFrom` (`shell/hud_state.cpp:211`) sets `input.local_team = view.local.server_team`. In replay playback the viewer has no team, so it is 0 and the palette's MERC colours (white) fill every `team_bg` panel.
- Evidence: stills under `generated/advent/19/stills/`:
  - `c_vr4_x3_700`, in the team-2 capper's view: light grey panels with red borders;
  - `r_defense_2250`, in the team-1 defender's view: the same colours.
- `buildHudState` (`shell/hud_state.cpp`, about line 126) already follows: `has_player_state = !input.spectating || input.followed != nullptr` and `snapshot = input.followed != nullptr ? *input.followed : input.snapshot`. It copies `local_team` through (line 159).
- `PlayerState::spawn.team_id` (`unbound/state/agent.hpp` `AgentSpawn`): 0 = MERC, 1..k_max_teams, or `k_spectator_team`.
- Tests: `src/unbound/shell/hud_state_test.cc`, section "buildHudState: the spectate/follow rule".

## Design

In `buildHudState`:

```cpp
hud_state.local_team = input.followed != nullptr ? input.followed->spawn.team_id : input.local_team;
```

This uses the same condition as the `snapshot` choice above it. The HUD's team colours and its vitals always describe the same agent.

### Public API sketch

`src/unbound/render/view_state.hpp`, `HudState`:

```cpp
    /// \brief The team whose colours the HUD's frames wear: the followed agent's
    ///   `spawn.team_id` while the HUD follows one (`buildHudState`), else the local viewer's
    ///   own team (0 = MERC, `k_spectator_team` = spectating). Read by a `team_border=1` outline
    ///   and a `team_bg=1` background (looked up in the palette `drawHudLayout` is given).
    std::uint8_t local_team = 0;
```

`src/unbound/shell/hud_state.hpp`:
- `HudStateInput::local_team`: "The local viewer's own team; `buildHudState` uses it unless the HUD follows an agent (see `HudState::local_team`)."
- `buildHudState`'s `\detail`:
  - "`local_team`" leaves the list of copied-through fields;
  - a sentence is added: "`local_team = followed != nullptr ? followed->spawn.team_id : input.local_team`, the same follow rule as `snapshot`".

`hudStateInputFrom` is unchanged: it still passes `view.local.server_team`.

### Blast radius

- `//src/unbound/shell:hud_state`: 31 dependents (`bazel query 'rdeps(//..., //src/unbound/shell:hud_state)' | wc -l`, 2026-12-20).
- `render/view_state.hpp` belongs to `//src/unbound/render:api`, which has 304 dependents. The edit there is a comment only, with no API change, but it rebuilds them once.
- Files: `hud_state.cpp`, `hud_state.hpp`, `view_state.hpp`. Under 15 coder turns.

### Derived data

None in the game.
Every capture made with a following camera before this change shows MERC frames. Video 19's are re-captured in piece 7 (`PLAN-advent-19.md`, step 1). Earlier videos are not re-rendered.

## Acceptance criteria

- `buildHudState` gives `local_team` = the followed agent's `spawn.team_id` whenever `followed` is set, and `input.local_team` otherwise (`hud_state_test.cc`).
- After piece 7's re-capture:
  - a still of a team-2 first-person capture (`c_vr4_x3`) shows `team_bg` panels in team 2's colour;
  - a still of a team-1 capture (`r_defense`) shows them in team 1's colour.

  The art critic judges this in piece 7.

## Test contract

`buildHudState`, `local_team` classes:
- followed set, team 1; followed set, team 2 → the followed agent's `spawn.team_id`, whatever `input.local_team` is (0 and 1 both tried);
- followed set, team 0 (MERC) → 0, even with `input.local_team` 1;
- followed null, spectating or not → `input.local_team` (0, 1, `k_spectator_team`).

Smoke: none beyond the existing suite.
Do not test palette colours or the drawn pixels.

## Playtest steps

None. The rule is covered by the test contract; the capture look is judged in piece 7.

## Sequencing

1. `buildHudState` line and the three doc comments, in one commit (the comment-only header edit rebuilds `render:api`'s dependents once). Commit "HUD: a followed agent's frames wear its team colours".

## Open questions

None.

## Out of scope / follow-ups

- Renaming `HudState::local_team` to something like `frame_team`, which now describes it better, would touch the same 304-dependent header again. Leave it for a time the header changes anyway.
