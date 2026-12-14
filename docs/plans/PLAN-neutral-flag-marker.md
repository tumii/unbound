# PLAN-neutral-flag-marker: the neutral flag always carries its CAPTURE marker

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-02.md, "flag not shown after reset in rabbit (neutral flag not carried in ftdm/rabbit shall be marked always as "capture")"
Concept sources: none (HUD marker rule; no CSV row covers the 3D flag markers).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

In the flag-scoring presets (rabbit, ftdm) the one neutral (MERC, team 0) flag is what every player hunts, so its CAPTURE marker must show wherever the flag is, also on its stand.
Today the marker shows only while the flag is off its stand, so after a reset (going live, a timed return) the flag has no marker and players lose it.

## Scope

- In: a flag of a team that is not numbered (team 0) gets a CAPTURE marker on the flag for every viewer while it is home, dropped or flying; while carried, a CAPTURE marker on its carrier, except for the viewer who carries it, who gets none.
- In: numbered-team flags keep today's rules (a), (b), (c) unchanged.
- Out: the minimap and map-screen flag glyphs, the 2D backend (it draws no flag markers), the marker's look, the "flag" word colour for team 0 (ISSUE 26-12-08-21).

## Current state

- `ui::flagHighlights(flags, viewer_agent_id, viewer_team)` (`src/unbound/ui/flag_highlight.hpp:44`, header-only, target `//src/unbound/ui:flag_highlight`) decides the markers. Every flag with `live.phase == FlagPhase::k_home` is skipped by rules (a) and (b), so the team-0 flag at home never gets one. A viewer on no numbered team (0, or `k_spectator_team`) gets CAPTURE for every off-stand flag, including a flag the viewer itself carries (a rabbit carrier sees CAPTURE over its own flag in third person).
- The only caller, `src/unbound/render/renderer3d_impl.cpp:658-695`, passes the ego's agent id and team when it has a body, else agent 0 on `k_spectator_team`. It places an `at_stand == false` marker at `flag.live.position` for every phase but `k_carried` (the holder's carried pose). A home flag's `live.position` is `spawn.stand` (`src/unbound/physics/flag_step.cpp:100-101`, `:293`, `:360-361`), so a home marker needs no renderer change.
- The neutral flag exists under flag scoring only: `server/flag_presence.hpp` seeds the MERC (team 0) flag for the rabbit and ftdm presets (`docs/status/modes.md`, "Flag presence"). In rabbit every viewer is team 0 (`configs/rabbit.server.cfg`: ffa, `team_count = 0`); in ftdm (`configs/ftdm.server.cfg`: tdm, `team_count = 0` keeps tdm's teams, `config/game_config.cpp:31`) viewers are on teams 1 and 2.
- Agent 0 is a real agent (the listen host), so "held by the viewer" must not fire for a bodiless spectator passed as agent 0.
- Tests: `src/unbound/ui/flag_highlight_test.cc` covers rules (a)-(c) and the teamless/spectator fallback with numbered flags only; none of its cases changes outcome.

## Design

- One header, `src/unbound/ui/flag_highlight.hpp`: a neutral-flag branch ahead of the numbered rules; the file-top comment and the function's Doxygen describe the new rule. The renderer's comment at `renderer3d_impl.cpp:658-660` ("every off-stand flag gets a marker") is updated to name the neutral-flag rule; no renderer logic changes.
- "Neutral" is `!isNumberedTeam(flag.spawn.team_id)` (`world/team_palette.hpp:62`, already included).
- "Held by the viewer" for a neutral flag: `phase == k_carried && holder == viewer_agent_id && viewer_team != k_spectator_team`.
- No numbers, config keys, wire or map changes.

### Public API sketch

`src/unbound/ui/flag_highlight.hpp` (signature unchanged, Doxygen replaced):

```cpp
/// \brief Which flags a viewer (`viewer_agent_id` on `viewer_team`) gets a marker for. Neutral
///   flags (`spawn.team_id` not a numbered team, i.e. team 0): (n) a k_capture marker on the flag
///   in every phase (k_home, k_dropped, k_flying, k_carried), for every viewer, except a k_carried
///   flag whose `holder == viewer_agent_id` while `viewer_team != k_spectator_team` (the viewer
///   carries it: no marker). Numbered flags: (a) every flag of ANOTHER team that is not k_home and
///   is not held by the viewer -> k_capture on the flag; (b) every flag of the viewer's OWN team
///   that is not k_home -> k_return on the flag; (c) while the viewer holds a flag
///   (`flagIndexHeldBy(flags, viewer_agent_id)`), the viewer's own team's flag that IS k_home ->
///   k_capture at its stand. A viewer on no numbered team (0 / spectator) gets (a) for every
///   off-stand numbered flag and never (b)/(c). Every (n) and (a)/(b) marker has `at_stand ==
///   false`. Output in `flags` index order, (c) last.
/// \detail Pure. A bodiless spectator is passed as agent 0 on `k_spectator_team`; agent 0 is
///   also the listen host, so the spectator test keeps (n) from hiding the host's carried flag.
[[nodiscard]] inline std::vector<FlagHighlight> flagHighlights(std::vector<FlagState> const& flags,
                                                               std::uint64_t viewer_agent_id,
                                                               std::uint8_t viewer_team);
```

The `FlagHighlightWord` Doxygen adds "or a neutral (team 0) flag anywhere but in the viewer's own hands" to k_capture's description.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `ui/flag_highlight.hpp` | `//src/unbound/ui:flag_highlight` | 19 |

Size: 2 changed files (`flag_highlight.hpp`, a comment in `renderer3d_impl.cpp`), 2 modules (the render edit is a comment), about 10 coder turns.

### Derived data

None.

## Acceptance criteria

- `flagHighlights` with a team-0 flag at `k_home` returns one `{index, at_stand = false, k_capture}` entry for a viewer on team 0, on team 1 and on `k_spectator_team`.
- Same for `k_dropped` and `k_flying`.
- A team-0 flag carried by another agent gives that entry for team-0, team-1 and spectator viewers; carried by the viewer (team 0 or team 1) gives no entry for it; carried by agent 0 and viewed as agent 0 on `k_spectator_team` gives the entry.
- Every existing case in `flag_highlight_test.cc` (numbered flags only) passes unchanged.
- The comment at `renderer3d_impl.cpp:658-660` describes the neutral rule; `tools/run_tests.sh` passes.

## Test contract

- `flagHighlights`, neutral flag (`spawn.team_id = 0`), each of the viewer classes team 0, team 1 (numbered), `k_spectator_team`:
  - phase k_home, k_dropped, k_flying: exactly one entry for the flag, `at_stand == false`, `k_capture`.
  - k_carried, holder another agent: one k_capture entry, `at_stand == false`.
  - k_carried, holder == viewer: no entry for that flag (team 0 and team 1 viewers); for `k_spectator_team` with the same id, one entry.
- Mixed list (team 1, team 2, team 0 flags all home) for a team-1 viewer: only the team-0 flag's entry; with the viewer carrying the team-2 flag, also rule (c)'s stand entry for team 1, last, and the team-0 flag's entry still in index order before it.
- Index order: two neutral flags at home give entries 0 and 1 in order.
- Unchanged: all existing numbered cases.
- Smoke: none beyond the unit tests (the function is the whole rule; the renderer only places what it returns).
- Not tested: marker pixels, label text placement.

## Playtest steps

- P-HUD-67 Neutral flag marker (`./play --host`, 1280x720, default settings, `render_mode = 3d`). (1) Chat `/force map ubd_rabbit_hole rabbit`: from spawn, look toward the cavern. Correct: a CAPTURE marker on the flag on its stand. (2) Grab the flag and press C (third person). Correct: no marker over your own flag. (3) Throw or drop it (or die with it): CAPTURE on the flag where it lies. (4) Wait for the return (60 s with `flag_return_s = 60`): CAPTURE on the flag back on its stand. (5) `/bot spawn 0 2`, let a bot take it: CAPTURE above the bot carrying it. (6) `/spec`: the marker shows on the flag wherever it is. (7) `/force map ubd_drop ftdm`, `/bot spawn 2 1`: the MERC flag on the sphere top shows CAPTURE. Wrong: a flag at home or on the ground with no marker, or CAPTURE over your own carried flag.
- Supersedes: none.

## Sequencing

1. `src/unbound/ui/flag_highlight.hpp`: the neutral branch and the Doxygen; `renderer3d_impl.cpp`: the comment. One commit; builds on its own.

Disjoint from PLAN-teamless-spectator-list; the two can run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (none here); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
