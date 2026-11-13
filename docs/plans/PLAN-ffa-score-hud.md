# PLAN-ffa-score-hud: score element in free-for-all (top and own score, flag column)

Status: ready
Pair: low
Backlog source: none; playtest report given by the developer in the planning session (11-11 series, `rabbit` preset): "during FFA with rabbit preset, there was no score HUD element [...] In FFA a central HUD score element shall be shown, showing the top score and the own score (top score and second after if one is top scorer). If there is a flag holder, it shall also be shown."
Concept sources: guidance/unbound - gametypes.csv row "tdm, general: [...] there is a flag, who holds it scores double" (the flag-in-a-kill-mode idea the `rabbit` preset is built on); no deviation or under-playtest file touches it. The HUD CSV has no row for the score element.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

In free-for-all the `score` HUD element is hidden today, so a player cannot see how far the leader is or who has the flag. Show it: the top score and the own score, the phase clock as in every mode, and the one flag's state in the box's left side column, drawn like CTF's.

## Scope

- In:
  - `matchHudViewFrom` shows the match HUD in teamless ffa and fills a two-number score row and one flag status.
  - `drawScoreElement` draws that row and the flag in the left side column.
  - `main.cpp` passes the score rows it already has.
- Out:
  - The end-of-match screen (PLAN-ffa-summary-score, disjoint files, can run in parallel).
  - Any scoring rule. Probe `generated/probe/ffa-score-1/` (BASE f57c1a1) read the 11-11 rabbit_hole replay: both players' `k_stats` score matched their carry time (301 points for 261.2 s carried plus carrier kills; 101 for 101.5 s). Scoring works.
  - HUD layout grammar, `configs/*.hud.cfg`, the HUD fit, the CTF side columns, the match strip, the Tab board.
  - The scene viewer: it compiles unchanged (the new context member is defaulted) and shows "0" for `--match --match-mode ffa`. Staged ffa scores and a team-0 flag are a follow-up.
  - The teamless panel colours (ISSUE 26-10-30-00): the score box has `team_bg=1`, so a team-0 ego gets the light fill that issue describes. Do not fix it here.

## Current state

- `src/unbound/app/match_hud_view.cpp` `matchHudViewFrom`: `view.show = (match.round_based || match.team_count > 0) && context.allowed`. ffa (`rulesFor(k_ffa)`: `team_count` 0, continuous, `unbound/game/game_mode.hpp`) is therefore never shown. `team_scores` is filled for teams 1..`team_count` only.
- `src/unbound/render/hud.cpp` `drawScoreElement` (reads `HudState::match`; gate at the `k_score` case of the element-visible switch: `match != nullptr && match->show`): centre row 1 the team scores at 28 px joined by white ":" ("0" when `team_scores` is empty), centre row 2 `scorePhaseText` at 14 px, side columns from `match.flags`: team 1's flag left-aligned at `rect.x + 8`, team 2's right-aligned at `rect.x + rect.w - 8`, two 14 px rows ("<carrier>" over "has the flag", or "dropped" over "back in N s"); a flag of any other team is skipped. The centre column is `rect.x + 160 * scale` to `rect.x + 280 * scale`, `scale = rect.w / 440`.
- `MatchHudView`, `FlagStatusView`: `src/unbound/render/renderer_api.hpp`. `MatchViewState`, `PlayerScore` (`score` = `GameServer::scoreboardScore`, in teamless kill scoring the banked points the limit is checked against): `src/unbound/render/session_types.hpp`.
- `src/unbound/app/main.cpp` builds the view once per frame with `matchHudViewFrom(view->match, {...}, name_for)`; the score rows are `*view->stats` (`std::vector<PlayerScore>`, `shell/session_datums.hpp`).
- `tools/scene_viewer/scene_viewer.cpp` is the second caller (designated initialisers, so a new defaulted member needs no edit).
- Rabbit Hole has one flag, team 0 (`initialFlags`, one per flag stand). A CTF map played as ffa has two.
- Issues touched, none closed: 26-11-10-01 (b) (long carrier name over the centre score in the right column; unchanged), 26-10-30-00 (see Out).

## Design

Modules: `render:api` (data), `app:match_hud_view` (derivation), `render:hud` (drawing), `app:main` (one argument). No new target, no new dependency edge (`app:match_hud_view` already depends on `render:api`, which holds `PlayerScore`). No thread, config, key, wire or map change.

"Solo layout" below means `match.mode == ModeKind::k_ffa && match.team_count == 0`.

Numbers (engineering choices, private to `drawScoreElement`):
- Own score white `IM_COL32(255, 255, 255, 255)`, the other score grey `IM_COL32(170, 170, 170, 255)`, separator " : " white; font and position of today's row 1.
- Flag column: today's left column (x `rect.x + 8`, rows at `rect.y + 8` and 16 px below, 14 px font), clipped to `[rect.x + 8, rect.x + 160 * scale - 4]` with `PushClipRect`, so a long name cannot run over the score.

Drawing rule in `drawScoreElement`:
- `match.solo` false: exactly today's code path.
- `match.solo` true: row 1 from `match.solo_scores` (empty: "0" as today); row 2 unchanged; the team side-column loop is skipped; if `match.solo_flag` is set, it is drawn in the left column with today's texts: k_carried row 1 `carrier_name` (white, or the carrier's team effect colour when `isNumberedTeam(carrier_team)`), row 2 `scoreFlagCarriedSegments(palette, team_id)`; k_flying or k_dropped row 1 "dropped", row 2 "back in <ceil(return_remaining_s)> s". Factor the existing per-flag text block into one local function used by both paths; do not duplicate it.

### Public API sketch

`src/unbound/render/renderer_api.hpp`:

```cpp
/// \brief One number of the score element's row in a teamless match.
struct SoloScoreView {
    std::int64_t score = 0;
    /// The local player's own score (drawn white; the other number grey).
    bool own = false;
};

struct MatchHudView {
    // ... existing members unchanged ...

    /// \brief The match is a teamless free-for-all: the score element draws `solo_scores` and
    ///   `solo_flag` instead of `team_scores` and the per-team flag columns.
    bool solo = false;
    /// \brief Solo only: the numbers of the score row, left to right; 0, 1 or 2 entries, at most
    ///   one with `own`. Empty draws "0".
    std::vector<SoloScoreView> solo_scores;
    /// \brief Solo only: the flag shown in the left side column; unset draws none.
    std::optional<FlagStatusView> solo_flag;
};
```

`src/unbound/app/match_hud_view.hpp`:

```cpp
struct MatchHudContext {
    // ... existing members unchanged ...
    /// The scoreboard rows in view (any order); only `agent_id`, `score` and `present` are read.
    std::span<PlayerScore const> scores;
};

/// (added to the existing \detail of matchHudViewFrom; the `show` bullet is replaced)
///   - `solo`: `match.mode == ModeKind::k_ffa && match.team_count == 0`.
///   - `show`: (`match.round_based` or `match.team_count > 0` or `solo`) and `context.allowed`.
///   - `solo_scores`: empty unless `solo`. Over the rows of `context.scores` with `present`:
///     the own row is the first with `agent_id == match.local_agent_id`, and only when
///     `context.spectating` is false; rows are ranked by `score` descending, ties by `agent_id`
///     ascending. With an own row whose score is >= every other present row's: {own, best other
///     row}. With an own row below some other row: {best other row, own}. Without an own row:
///     {best row, second best row}. A missing row leaves its entry out (one present row gives
///     one entry, none gives an empty vector). `own` is true for the own row's entry only.
///     Absent rows (`present == false`) are never read, not even an absent own row.
///   - `solo_flag`: unset unless `solo`. Else the `flags` entry (as built below) of the first
///     `context.flags` flag whose phase is not k_home, whatever its team; unset when every flag
///     is at home or there is none.
///   `team_scores` and `flags` are filled as before in every mode, solo included.
[[nodiscard]] MatchHudView matchHudViewFrom(MatchViewState const& match,
                                            MatchHudContext const& context,
                                            AgentNameFn const& name_for);
```

### Blast radius

- `src/unbound/render/renderer_api.hpp` (`//src/unbound/render:api`): 192 dependents of 1355 targets. It is the one shared header; its edit (two members and one struct, additive, defaulted) is step 1 on its own.
- `src/unbound/app/match_hud_view.hpp` (`//src/unbound/app:match_hud_view`): 10 dependents.
- `src/unbound/render/hud.cpp` (`//src/unbound/render:hud`): 16 dependents, no header change.
- Size: 5 files (`renderer_api.hpp`, `match_hud_view.hpp`, `match_hud_view.cpp`, `hud.cpp`, `main.cpp`), 2 modules, about 40 coder turns.

### Derived data

None: no snapshot, kernel, replay, map, layout or config change. `configs/default.hud.cfg` and the HUD fit are untouched (the element's rectangle is unchanged).

## Acceptance criteria

- `matchHudViewFrom` on an ffa state with `team_count == 0` and `allowed` returns `show == true` and `solo == true`; with `allowed == false`, `show == false`.
- roam still gives `show == false`; tdm, ctf, duel, shootout and slice wars give `solo == false`, empty `solo_scores`, unset `solo_flag`, and every other field as before this plan.
- ffa with `team_count > 0` (the `team_count` server key) gives `solo == false`.
- `solo_scores` follows the Doxygen rule for: own on top, own tied on top, own below, no own row, spectating with a row of the local id, one row, no rows, absent rows.
- `solo_flag` is the first non-home flag for a team-0 flag and for team-1/2 flags alike.
- `drawScoreElement` with `solo == false` takes the unchanged path (diff shows the team path's drawing calls untouched apart from the factored text block).
- `main.cpp` passes `*view->stats` as `scores`; `tools/scene_viewer` is not edited and builds.
- `bazel build //...` and `tools/run_tests.sh` pass.

## Test contract

`matchHudViewFrom` (tests beside `src/unbound/app/match_hud_view_test.cc`):
- Mode classes: k_ffa with `team_count` 0 (solo), k_ffa with `team_count` 2 (not solo), k_roam, one team mode, one round-based mode. Assert `show`, `solo`, and that non-solo leaves `solo_scores` empty and `solo_flag` unset even when `scores` and carried flags are supplied.
- `allowed` false with ffa: `show` false, `solo` and `solo_scores` still filled ("every other field is filled whatever `show` is").
- `solo_scores` classes: own strictly top with one and with several others; own tied with the best other (own first); own below (other first, own second, `own` flags accordingly); no row with the local id; `spectating` true with a row of the local id (no entry has `own`); exactly one present row (own, and not own); no rows; the best row absent (skipped); the own row absent (treated as no own row); ties among others broken by lower `agent_id`; local agent id 0 is a valid own row.
- `solo_flag` classes: no flags; all home; one carried team-0 flag (carrier name through `name_for`, `carrier_team` from `ego` / `others` / neither); a dropped flag (`return_remaining_s` from the flag); home flag first and carried flag second (the second is chosen); two non-home flags (the first is chosen).
- No precondition beyond the existing "`name_for` is callable".
- Smoke: an ffa `MatchViewState` with three rows and a flag carried by the local agent gives `show`, two `solo_scores` entries and a `solo_flag` naming the local agent.
- Must not test: colours, pixel positions, font sizes, the clip rectangle, the texts drawn by `drawScoreElement` (ImGui drawing has no test seam), concrete score values beyond their order relations.

## Playtest steps

- P-HUD-44 FFA score element (`server = rabbit` in `configs/active.cfg`, `./play --host`, `/force bot spawn 0 3`, ready up; 1280x720 and 1920x1080):
  - Correct: the score box is at the top centre from warmup on. Two numbers "A : B": while you lead, yours (white) first and the best other (grey) second; while you trail, the leader (grey) first and yours (white) second. The clock row is under them. Pick the flag up: the box's left side reads your name over "has the flag", and your number rises each second. Die: it reads "dropped" over "back in N s" counting down; at home the column is empty.
  - Wrong: no box in ffa; one number only with four players; the flag column missing or on the right; a long name running over the numbers.
  - Over-corrected: `/force mode ctf` on `skatepark` or `/force mode tdm` shows anything but the two team scores and the per-team flag columns as before; `/force mode roam` shows a score box.
  - Also judge: whether the box's team-0 background lets you read the numbers (ISSUE 26-10-30-00).

## Sequencing

1. `renderer_api.hpp`: add `SoloScoreView` and the three `MatchHudView` members (`<optional>` include if missing). Builds alone; nothing reads them yet.
2. `match_hud_view.hpp` / `.cpp`: add `MatchHudContext::scores`, the Doxygen above, and fill `solo`, `show`, `solo_scores`, `solo_flag`. No BUILD change (`render:api` is already a dep).
3. `hud.cpp`: factor the per-flag text block, add the solo path.
4. `main.cpp`: `.scores = *view->stats` in the `matchHudViewFrom` call.

Each step builds on its own. Can run in parallel with PLAN-ffa-summary-score (no shared file).

## Open questions

None.

## Out of scope / follow-ups

- Scene viewer: stage ffa score rows and a team-0 flag so the solo layout can be shot (extends ISSUE 26-09-15-12).
- ISSUE 26-10-30-00 now affects a box every ffa player sees; worth raising its priority.
- The probed replay's summary counted 8 kills for a player the Tab stats gave 10 (the stats table also counts warmup); not a defect of this plan, noted for the developer.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none geometric; the premise "scoring works" is probe `generated/probe/ffa-score-1/`, BASE f57c1a1, sanity line passed, no fixes.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line (the drawing by playtest only).
- [x] Open questions empty.
