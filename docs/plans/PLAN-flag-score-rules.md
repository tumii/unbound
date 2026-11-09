# PLAN-flag-score-rules: flag kill multipliers and a flag hold score in the match rules

Status: ready
Pair: normal
Backlog source: docs/backlog/MINOR1-enable-rabbit.md (part 2 of 4)
Concept sources: guidance/unbound - gametypes.csv row "tdm / general": "each team as n lifes + every player has 2 spare ones (after team lifes are used up); there is a flag, who holds it scores double". No `guidance/deviation-*.md` or `under-playtest-*.md` touches modes or scoring.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The draft asks for two server options for ffa and tdm: "kill modifier is a two-tuple: multiplier for the player that holds the flag and all that do not for any kill (for instance, with 1:0, only the person holding the flag can score, with 2:1, the holder's kill count double)" and "hold score is points per second held".
This plan puts both into `ModeRules` and `stepMatch`, with defaults that keep every mode as it is today, so the config plan after it only has to set three numbers. It also delivers the gametypes row's "who holds it scores double" for tdm.

## Scope

- In: `ModeRules::flag_kill_holder`, `flag_kill_others`, `flag_hold_score` (defaults 1, 1, 0).
- In: kill scoring (`ScoringKind::k_kills`, teamless and team) banks the killer's multiplier instead of 1.
- In: lives scoring (`k_lives`, tdm) takes the killer's multiplier in lives from the victim's team for a kill by another team; suicides, environment deaths and team kills cost 1 as today. Decided with the developer: tdm keeps lives.
- In: teamless kill scoring (ffa) banks `flag_hold_score` points to a flag's holder per full second held. Decided with the developer: the hold score does nothing in a team mode.
- Out: config keys, `/force mode` carrying the values, shipped presets (PLAN-flag-score-config). Until that lands no server sets a non-default value.
- Out: showing the points to players (PLAN-ffa-score-column), the ffa tie rule (ISSUE 26-11-03-20), renaming `MatchState::agent_kills`, the wire (`MatchStateData` is unchanged).

## Current state

- `unbound/game/game_mode.hpp`: `ModeRules` (flat option struct, `rulesFor` presets with designated initialisers ending in `.suit_cap_thirds`). ffa is `team_count 0`, `k_kills`, limit 30; tdm is `team_count 2`, `k_lives`, limit 50, `overtime_min -1`.
- `unbound/state/match.hpp`: `MatchState::team_scores` and `agent_kills` ("teamless k_kills only: agent id -> non-self kills banked this phase").
- `src/unbound/rules/match.cpp` `MatchCall::step`: after `announceStep`, roam returns; `k_kills` adds 1 per non-self kill to `team_scores[teamOf(killer)]` and, teamless, to `agent_kills[killer]`, in every phase; `k_lives` in live lowers `team_scores[teamOf(victim)]` by 1 per death for a team in `[1, team_count]`, floored at 0; then ladder, shootout, `advanceClock`.
- The teamless limit check (`advanceClock`) ends the match when any `agent_kills` value `>= score_limit > 0`; `killLimitWinner` names the sole holder of the top tally. Both already read `>=`, so steps larger than 1 need no change.
- `agent_kills` is emptied in `setModeRules` and at the two phase resets (`m.agent_kills.clear()` at three places in `match.cpp`).
- `k_ticks_per_second` (`match.cpp`, `1e9 / k_physics_tick_ns` = 100) converts `ModeRules` seconds.
- `DeathEvent` (`unbound/state/events.hpp`): `killer == victim` for a surface-impact or self death.
- `unbound/kinematics/flag.hpp` `flagIndexHeldBy(flags, agent_id)`; `MatchContext::world` is the world after the step. A carrier whose armor reached 0 has already dropped the flag in that step (`advanceFlags`).
- `ModeRules` is not serialized: no file under `src/unbound/net`, `replay`, `sync` or `serve` names `flag_return_s` or `overtime_min` outside one test; clients get the `MatchStateData` projection.
- STATUS.md "Game modes, match flow" describes the scoring kinds.

## Design

- Modules: `//unbound/game` (data: three fields), `//unbound/state` (data: one counter map), `//src/unbound/rules` (algorithm). `//src/unbound/rules:match` gains the dep `//unbound/kinematics:flag` (`rules -> kinematics` is in `scripts/dependency_rules.txt`).
- No thread, wire, map or config change. `stepMatch` stays a pure function of `(prev, events, ctx)`.
- One multiplier function, `flagKillMultiplier`, read by both scoring kinds.
- "Holds the flag" is decided on the world after the step: a killer that died in the same tick, or lost the flag before its round landed, scores as a non-holder.
- Hold time is counted per agent in physics ticks and kept across drops, so two holds of half a second make one point; it is cleared wherever `agent_kills` is cleared.
- Numbers: defaults 1, 1, 0 (engineering: today's behaviour). The draft's presets (10:0 with hold 1 and limit 300; 2:1 with 50 lives) are set by the config plan.
- Checked against the presets: 10:0, hold 1, limit 300 ends after 30 holder kills, or 300 s of holding, or any mix with `10 * kills + seconds >= 300`; a non-holder never scores. 2:1 with 50 lives: a holder's kill costs the other team 2 lives, any other enemy kill 1.

### Public API sketch

`unbound/game/game_mode.hpp`, appended to `ModeRules` after `suit_cap_thirds`:

```cpp
    /// What one kill by an agent that carries a flag is worth: points banked under
    /// ScoringKind::k_kills, lives taken from the victim's team under k_lives
    /// (rules/match.hpp stepMatch). 1 in every preset.
    std::uint32_t flag_kill_holder = 1;
    /// What one kill by an agent that carries no flag is worth, read like flag_kill_holder; 0
    /// means only a flag carrier scores. 1 in every preset.
    std::uint32_t flag_kill_others = 1;
    /// Teamless k_kills only: points banked to a flag's carrier per full second carried
    /// (rules/match.hpp stepMatch); 0 = none. Ignored in every other mode. 0 in every preset.
    std::uint32_t flag_hold_score = 0;
```

`unbound/state/match.hpp`, `MatchState`:

```cpp
    std::map<std::uint64_t, std::int64_t>
        agent_kills;  ///< teamless k_kills only: agent id -> points banked this phase (kills times
                      ///< their flag multiplier plus flag hold points, stepMatch); empty in every
                      ///< other mode
    /// Teamless k_kills with flag_hold_score > 0 only: agent id -> physics ticks it carried a
    /// flag since its last hold point, always below one second's ticks. Cleared with agent_kills.
    std::map<std::uint64_t, std::uint32_t> flag_hold_ticks;
```

`src/unbound/rules/match.hpp`:

```cpp
/// \brief What a kill by `killer` is worth under `rules`: `rules.flag_kill_holder` when `killer`
///   carries a flag in `world` (`flagIndexHeldBy(world.flags, killer)` has a value), else
///   `rules.flag_kill_others`.
/// \detail Reads only `world.flags`: a killer with no body, or one whose flag left it earlier in
///   the same step (death, forced drop, throw), is a non-holder. Agent 0 is a valid killer. Pure.
[[nodiscard]] std::uint32_t flagKillMultiplier(ModeRules const& rules, WorldState const& world,
                                               std::uint64_t killer);
```

`stepMatch`, step 5 of its Doxygen becomes (the other steps are unchanged):

```cpp
///   5. Scoring, with m(killer) = flagKillMultiplier(rules, ctx.world, killer).
///      ScoringKind::k_kills banks m(killer) for every non-self kill into teamOf(killer) (team 0
///      for a teamless mode); in a teamless mode (team_count == 0) the same kill also adds
///      m(killer) to agent_kills[killer]; a kill with m(killer) == 0 banks nothing and creates no
///      agent_kills entry. Then, teamless k_kills with flag_hold_score > 0 only: for each flag of
///      ctx.world.flags in vector order that is k_carried, flag_hold_ticks[holder] grows by 1;
///      when it reaches one second's ticks (1e9 / k_physics_tick_ns) it returns to 0 and
///      flag_hold_score is added to agent_kills[holder] and to team_scores[0]. A carrier's count
///      is kept while it carries nothing. k_captures banks every k_captured into the event's
///      agent_team. All of these bank in every phase (warmup and intermission included); the
///      warmup -> live transition resets team_scores to startingScores and empties agent_kills
///      and flag_hold_ticks, as every other reset of agent_kills does. k_lives: in live only
///      (prev.phase), each DeathEvent whose victim's team v (teamOf) is in [1, team_count] lowers
///      team_scores[v] by the death's cost, never below 0: the cost is m(killer) when
///      killer != victim and teamOf(killer) != v, else 1. No other scoring kind banks anything.
```

`killLimitWinner`'s Doxygen says "points" where it says "kills"; its behaviour is unchanged.

### Blast radius

- `unbound/game/game_mode.hpp`, `//unbound/game:game_mode`: 689 dependents of 1275 targets, the widest header in the tree. Step 1 is this header alone: three appended fields with defaults, nothing else, so it is API-stable and every existing initialiser still compiles (designated initialisers stay in declaration order because the fields come last).
- `unbound/state/match.hpp`, `//unbound/state:match`: 81 dependents; step 2 alone.
- `src/unbound/rules/match.hpp`, `//src/unbound/rules:match`: 78 dependents; step 3.
- Size: 5 files (`game_mode.hpp`, `state/match.hpp`, `rules/match.hpp`, `rules/match.cpp`, `rules/BUILD.bazel`), 3 small modules of which two get data only, about 50 coder turns.

### Derived data

- Kernel hash, snapshot version, replay version: untouched (`MatchState` and `ModeRules` are neither in `WorldState` nor serialized).
- `MatchStateData` and the STATUS version block: untouched.
- Existing tests that compare whole `ModeRules` or `MatchState` values keep passing through the defaulted `operator==`; tests that pin "1 per kill" stay true at the default multipliers.

## Acceptance criteria

- `ModeRules` has the three fields with the defaults 1, 1, 0 and the Doxygen above, and `rulesFor(kind)` returns those defaults for every `ModeKind` in `k_all_mode_kinds`.
- With default rules, `stepMatch` gives the same `MatchStep` as before for every scoring kind (the existing `match_test` cases pass unedited).
- `flagKillMultiplier` is declared in `rules/match.hpp` and is the only place `match.cpp` chooses between the two multipliers.
- ffa with rules `10 : 0`: a kill by the flag carrier adds `flag_kill_holder` to its `agent_kills` and to `team_scores[0]`; a kill by anyone else changes neither and creates no `agent_kills` entry.
- ffa with `flag_hold_score` h > 0: after an agent carried a flag for n whole seconds of steps its `agent_kills` grew by `n * h`; with h = 0 `flag_hold_ticks` stays empty.
- tdm with rules `2 : 1`, live: an enemy carrier's kill lowers the victim team's lives by `flag_kill_holder`, an enemy non-carrier's by `flag_kill_others`, a suicide, environment death or team kill by 1, and lives never go below 0.
- tdm with a non-zero `flag_hold_score`: carrying a flag changes no score.
- `flag_hold_ticks` is empty after `SetModeRules` and after the warmup to live transition.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

`flagKillMultiplier(rules, world, killer)`:
- Classes: killer carries a flag; killer has a body and no flag; killer has no body; a flag is carried by someone else; a world without flags; killer id 0 carrying.
- A flag that is home, dropped or flying with `holder` still naming the killer does not count (only `k_carried`).

`stepMatch`, kill scoring:
- Teamless: holder kill, non-holder kill, self-kill (never banks), a multiplier of 0 (no entry created), two kills in one step by the same carrier (both banked), a kill in warmup and in intermission (banked, as today).
- Team `k_kills` (build the rules by hand: `team_count 2`, `k_kills`): the team score grows by the multiplier and `agent_kills` stays empty.
- Limit: a carrier's kill that takes its tally from below to above `score_limit` without ever equalling it ends the match and names that agent (`killLimitWinner`, `k_match_end` subject).

`stepMatch`, hold score (ticks per second taken from `k_physics_tick_ns`, never a literal):
- One tick short of a second: no point. Exactly a second: one point. Carrying, then nothing for a while, then carrying again: the ticks add up across the gap.
- Two flags carried by two agents: each banks on its own. A hold point that reaches `score_limit` ends the match.
- Not teamless, or `flag_hold_score == 0`: no points and an empty `flag_hold_ticks`.

`stepMatch`, lives:
- Cost classes: enemy carrier, enemy non-carrier, self, teammate (with and without a flag), a victim on team 0 or above `team_count` (no change).
- Floor: a cost above the lives left leaves 0. A multiplier of 0 leaves the lives unchanged.
- Not in warmup or intermission (as today).

Resets: `agent_kills` and `flag_hold_ticks` are empty after `applyMatchAction(SetModeRules)` and after go-live.

Smoke: `stepMatch` driven step by step in ffa with rules `10 : 0`, hold 1 and a small `score_limit`, on a world the test edits between steps: A carries the flag for some seconds (points by hold), B kills (no points), A kills (points by kill), the limit is reached, `k_match_end` names A.

Do not test: preset numbers other than the three new defaults, `k_ticks_per_second` as a literal, the order of entries inside the maps, private members of `MatchCall`.

## Playtest steps

None in this plan: no server can set a non-default value until PLAN-flag-score-config lands, and its steps P-MOD-67 and P-MOD-68 cover these rules.

## Sequencing

1. `unbound/game/game_mode.hpp`: the three `ModeRules` fields. Nothing else in this commit.
2. `unbound/state/match.hpp`: `flag_hold_ticks` and the `agent_kills` comment.
3. `src/unbound/rules/BUILD.bazel`: `//unbound/kinematics:flag` on `:match`. `rules/match.hpp`: `flagKillMultiplier` and the step 5 Doxygen. `rules/match.cpp`: `flagKillMultiplier`, the two scoring branches, the hold pass after the kill banking and before the ladder block, and `flag_hold_ticks.clear()` beside every `agent_kills.clear()`.

Runs in parallel with PLAN-merc-flag-grab (disjoint files). PLAN-flag-score-config and PLAN-ffa-score-column come after this one.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: every input class has a defined result).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data listed.
- [x] No playtest step of its own; ISSUE 26-11-03-20 exists; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the `game_mode.hpp` edit is a step of its own; the plan fits the size limit.
- [x] Simulation invariants hold (`stepWorld` untouched; `stepMatch` pure).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
