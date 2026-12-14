# PLAN-blast-t2-only: the Tribes 2 agent blast push is the only rule

Status: ready
Pair: normal
Backlog source: none (developer decision in the planning session: "enable the t2 blast behavior by default and remove the switch and all of its remnants … t2 behavior it is"). Part 2 of 3; part 1 `PLAN-blast-toggle-key-out.md` must have merged; part 3 is `PLAN-disc-jump-execution.md`.
Concept sources: guidance/unbound - numbers - weapons.csv row 6 "... Explosive damage falloff linear or invers quadratic in radius." The falloff shape is unchanged; only the point it is measured at changes, from the feet to the capsule surface. guidance/deviation-armor-damage-reduction.md counts full splashes (falloff 1); a burst on or inside the capsule keeps falloff 1.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Agents are pushed and hurt by blasts the way Tribes 2 does it: falloff at the nearest point of the capsule, push toward the capsule centre.
The developer playtested it behind the toggle (P-WPN-100/101) and chose it.
The process-wide rule goes away, so `stepWorld` is again a pure function of (prev, input, map), as the GUIDELINES simulation invariants require (closes issue 26-12-14-05).
The tests and data the new rule invalidates are re-derived in the same change, so `main` stays green.

## Scope

- In:
  - `applyExplosionForce`'s agent pass always uses the Tribes 2 rule. The feet branch, `BlastPushRule`, `setBlastPushRule`, `blastPushRule` and the target `//src/unbound/physics:blast_push_rule` are deleted.
  - Docs in code: `explosion.hpp` describes the one rule; `world_state.hpp` loses the "one exception" sentence.
  - Close issues 26-12-08-13 (the coder deletes the `\todo` line in `explosion.hpp`) and 26-12-14-05 (the `// ISSUE` comment in `explosion.cpp` and the `\todo` in the deleted header). The orchestrator deletes both issue files at merge.
  - Re-derive the tests that the rule invalidates (list in "Derived data").
  - The kernel identity scenario: move the grapple ball so every coverage check holds again, then re-pin `k_kernel_identity_hash`.
  - Tutorial pillar B (developer decision): stopper 41 m and catch tube 88 m over the pillar top, as stated design sizes in `gen_tutorial.py`, no longer derived from a measured apex. The two apex-derived map tests go.
  - Re-search `routes/raindance_t1.json`.
- Out:
  - The disc-jump execution in `tools/course_dims` and in the tutorial's disc-jump tests (fire at tick 0 while standing): part 3. This part leaves those searches unchanged. Probe 3 below shows they pass on the resized map.
  - Projectiles, flags, deployables: their blast rules are unchanged (`explosionVelocityDelta` stays for free rounds).
  - Bot or route-follower disc-jump technique (`route` `disc_45_behind`): unchanged.
  - Advent capture scripts that pin trace lines from disc jumps (`tools/capture/advent/06/dir.sh`, `rest.sh`) and the videos already rendered: stale, not run by `tools/run_tests.sh`; follow-up.
  - Issue 26-12-06-32 (B letter hidden by the tube from the closed side) stays open; the letter moves up with the tube.

## Current state

- `src/unbound/physics/explosion.cpp` (HEAD 2af555a):
  - includes `blast_push_rule.hpp` (:11);
  - `explosionVelocityDelta` (:60-75) serves the feet branch (:119) and free rounds (:173);
  - `agentTribes2VelocityDelta` (:77-90) is the Tribes 2 push along `unit(bucklerCentreMm(agent) − coverCentre(explosion))`, `+z` within 1e-6 mm.
  - The agent loop (:104-121) has `// ISSUE 26-12-14-05 …` and `bool const tribes2 = blastPushRule() == BlastPushRule::k_tribes2;`, then two ternaries choosing the falloff and the delta.
  - `agent_position` is still needed below for the damage yaw (:152 `toward_blast`).
- `src/unbound/physics/explosion.hpp:24-42`: the Agents paragraph documents both rules. :103-108 is the cover bullet ("f (the rule's falloff)"), and :114 is `/// \todo ISSUE 26-12-08-13 …`.
- `src/unbound/physics/explosion_cover.hpp`: `agentBlastDistanceMm(agent, centre_mm)`, the capsule-surface distance, already documented and implemented; it stays as is.
- `src/unbound/physics/world_state.hpp:68-69`: "The one exception is the process-wide blast push rule (`blastPushRule()`, …), which `applyExplosionForce` reads outside these inputs."
- `src/unbound/physics/blast_push_rule.{hpp,cpp}`, `blast_push_rule_test.cc`, `blast_push_t2_smoke_test.cc`; `BUILD.bazel` blocks at :136-141 (library), :269 (`:sim` dep), :3020-3066 (the two tests); `scripts/unused_deps_allow.txt` lines for `:blast_push_rule_test` and `:blast_push_t2_smoke_test` (the last two lines).
- After part 1, nothing outside physics calls `setBlastPushRule`.
- `src/unbound/physics/kernel_identity_test.cc`:
  - `k_hook_ball_x_mm = -3000`, `k_hook_ball_z_mm = 5000` (:225-226), `k_grapple_cast_tick = 408` (:230);
  - 26 coverage `EXPECT_TRUE`s (:553-578), then the hash at :579.
- `maps/ubd_tutorial_source/gen_tutorial.py`:
  - :267-271 `LIGHT_DISC_APEX = 13.036` (with the comment naming course_dims) and `LIGHT_H = 1.8`;
  - :276 pillar B `"stopper_h": float(math.ceil(LIGHT_DISC_APEX))`;
  - :315-319 `TUBE_MARGIN = 1.0`, the comment, `TUBE_H = 2 * (ceil(LIGHT_DISC_APEX) + ceil(LIGHT_H) + TUBE_MARGIN)` and `TUBE_TOP`.
  - The module docstring (:11-13) says the stopper is "as tall as a light disc jump's apex (rounded up)" and the tube "twice as tall … as that apex plus a light suit and a margin".
  - Outputs `ubd_tutorial.json` and the layer PNGs, written by `python3 maps/ubd_tutorial_source/gen_tutorial.py` and checked byte for byte by `//maps:tutorial_gen_contract_test`.
- `src/unbound/tutorial/map_test.cc`:
  - `rimTopAt` (:791-794) searches down from `k_top_z + 60.0`;
  - `PillarBsStopperIsAtLeastALightDiscJumpApexTall` (:870-878) and `PillarBsTubeIsTwiceALightDiscJumpApexPlusTheSuit` (:903-913) compare with `course_dims::measureSuit(...).disc_jump.apex_gain_mm`.
- `tools/route_search/route_search_test.cc:1061-1063`: the fixture line "On this course the second base's deepen wins …" plus `EXPECT_EQ(r.depth_base, 2)` and `EXPECT_EQ(r.family, bases[1]->family)`. The general expectation above it (:1025-1048) computes the winning base from the rule.
- `routes/raindance_t1.json` is the only route with a `disc_45_behind` jump (2 legs); last re-searched in a physics change the same way (commit "physics: a flag touch needs a clear line through the map; raindance_t1 route re-searched").

### Probes (all with the rule hard-wired to Tribes 2: `bool const tribes2 = true;`)

- `probes/blast-t2-only-1/` (BASE a4ef726). `bazel test //...` plus `//:smoke` failed in 9 targets:
  - `explosion_test`: `PushesRadiallyOutwardFromSeveralDirections`, `DamageFalloffIsPlateauThenLinearTaper`, `ShockDamageMatchesShockHitpointsAtEachFalloffBand`, `EverySuitGetsFalloffTimesPushOverMassAndCentreHitpoints`, `ShockBlastDemandsItsPushTermPlusShockHitpointsAndOvercharges`, `EveryNonShockRowDealsPushPartPlusYieldInsideHalfTheRadiusNothingAtIt`;
  - `physics_world_test`: `SmokeTest.ImpulseGrenadeBesideAStandingLightDealsItsPushPartAndPushesJOverMass` and `…HeavyDealsTheSameAndPushesJOverHeavyMass`; the push direction is no longer "away from the feet" (light: dv.z 12773 mm/s against −1397 expected);
  - `buckler_block_smoke_test`: `AFacingBucklerPaysTwiceTheHitpointsTheSwordRunLosesInEnergy`, setup line "the shield must survive the disc" (shield 0);
  - `kernel_identity_test`: `ScenarioHashMatchesCommittedHash`;
  - `route_search_test`: `TwoFamiliesDeepenTwoBasesInScoreOrder`, depth_base 1 instead of 2;
  - `tutorial_map_test`: `LightAndMediumDiscJumpsReachB`, and the two pillar-B apex tests (light apex 145021 mm against a 14000 mm stopper);
  - `director_test`: `ARealDiscJumpFromAToBCompletesLegB`;
  - `scene_replay_route_smoke_test` (smoke): `RaindanceRouteGrabsAndCaptures`, "no grab in the digest";
  - `blast_push_rule_test`: its one `…HarderThanFeet` case (deleted here anyway).
  - Everything else passed: 1038 of 1046 unit targets, 21 of 22 smoke.
- `probes/blast-t2-kernel-1/` (BASE 2af555a): under Tribes 2 the grapple agent never casts at the old ball position (grapple_cast, attached and wrapped all false), and no cast tick in 400..470 changes that. Ball sweep at cast 408, x ∈ {−3500, −3000, −2500, −2000}, z ∈ {4500, 5000, 5500, 6000}: all 26 checks hold at (−3500, 5000), (−3000, 6000), (−2500, 5000), (−2500, 6000) and (−2000, 5500). Chosen: (−2500, 5000), 500 mm from today's position, whose neighbours (−2500, 4500/5500) lose only the wrap check. Hash there: `0x07367da82f17d70a`.
  - Sanity: today's position reproduced round 1's hash `0x5d67a15b00713d2c` exactly.
  - The ski-lock hash did not move.
- `probes/blast-t2-only-3/` (BASE 2af555a), with B resized to stopper 41 m and tube 88 m (the result of `LIGHT_DISC_APEX = 40.26` in today's formulas, the same JSON that the stated sizes below produce):
  - every target in `//src/unbound/tutorial/...` and `//maps/...` passes (`tutorial_gen_contract_test`, `tutorial_gen_test`, `director_test`, `LightAndMediumDiscJumpsReachB` included), except the two apex tests;
  - those two read 41000 mm against 145020 mm, and the tube as 60249 mm, because `rimTopAt` starts its search at 60 m.
  - The regeneration changed only `ubd_tutorial.json` (98 lines), not the PNGs.
- `probes/blast-t2-route-1/` (BASE 2af555a): the default search with the command in step 5 took 428 s. It found a capturing route: tier 5, captured, grab tick 4137, capture tick 6288, armour 500 → 358; won by family modes, grid even, depth base 1. With it, `scene_replay_route_smoke_test` passes 3 of 3.
  - Sanity: before the search, the old route failed `RaindanceRouteGrabsAndCaptures` with "no grab in the digest", and the other two cases passed, as in probe 1.

## Design

Modules: `physics` (rule, docs, tests), `maps` + `tutorial` (pillar B, two tests), `tools/route_search` (one test line) and `routes/` (data).
No new edge.
The edge `:sim -> :blast_push_rule` goes away with the target.

### The rule (code)

In `explosion.cpp`:
- Remove the include of `blast_push_rule.hpp`, the `// ISSUE 26-12-14-05` comment and the `tribes2` flag.
- Rename `agentTribes2VelocityDelta` to `agentBlastVelocityDelta`, body unchanged. Its brief: "Velocity change (mm/s) `explosion` imparts to `agent`: `falloff · peak_impulse / agent_mass` along the unit vector from the centre to bucklerCentreMm(agent) (`+z` within 1e-6 mm); zero where `falloff` is 0."

The agent loop's head becomes exactly this (same calls in the same order as the probed path, so the kernel hash below holds):

```cpp
    for (PlayerState& agent : *agents) {
        KilogramF64 const agent_mass = suit::describe(agent.spawn.suit_type).mass;
        Vec3d const agent_position = toVec3d(agent.live.body.position);
        double const open_falloff =
            explosionFalloffAt(explosionRadius(explosion),
                               agentBlastDistanceMm(agent, coverCentre(explosion)) * mm);
        double const coverage =
            cover_map != nullptr && open_falloff > 0.0
                ? blastCoverage(*cover_map, coverCentre(explosion), agentCoverColumn(agent))
                : 1.0;
        Vec3d const delta = agentBlastVelocityDelta(explosion, peak_impulse, agent, agent_mass,
                                                    open_falloff * coverage);
        agent.live.body.velocity = toExactSpeedVec(toVec3d(agent.live.body.velocity) + delta);
```

The rest of the loop is unchanged; `agent_position` stays for the damage yaw.
`explosionVelocityDelta` stays (free rounds); its brief says "a body of `target_mass`" already.

Delete `blast_push_rule.hpp`, `blast_push_rule.cpp` and their `cc_library`, and the `:blast_push_rule` dep of `:sim`.

### Public API sketch

`src/unbound/physics/explosion.hpp`, signature unchanged. Line 24-25 becomes:

```cpp
/// \brief Applies one blast: an outward push and damage, both scaled by the same falloff f
///   (`explosionFalloff`; for agents, the falloff at the capsule surface below).
```

Lines 31-42 (from `/// \detail Agents` to `"f" below means the rule's f.`) become:

```cpp
/// \detail Agents (`agents`, every dynamic capsule): f = explosionFalloffAt(
///   explosionRadius(explosion), agentBlastDistanceMm(agent, explosion.position))
///   (physics/explosion_cover.hpp), the falloff at the capsule surface: 1 for a centre on or
///   inside the capsule, 0 for one at least explosionRadius from its surface. The push runs along
///   the unit vector from the centre to bucklerCentreMm(agent) (`+z` when they coincide within
///   1e-6 mm): a burst below the capsule centre pushes up, one level with it horizontally, one
///   above it down. The velocity changes by `f·peak_impulse / suit mass`
///   (`suit::describe(suit_type).mass`) along that direction, rounded to mm/s per component. The push always
```

(the sentence continues unchanged: "applies; damage only when `damageLands(…)` …").
In the Cover paragraph, "for each agent with f (the rule's falloff) > 0" becomes "for each agent with f > 0".
Delete `/// \todo ISSUE 26-12-08-13 Agent blast falloff is measured at the feet`.

`src/unbound/physics/world_state.hpp:68-69`: delete the sentence "The one exception is … outside these inputs." Keep the rest of the paragraph and reflow it.

`maps/ubd_tutorial_source/gen_tutorial.py`:
- Delete `LIGHT_DISC_APEX`, its comment, `LIGHT_H` and its comment (no other use).
- Pillar B: `"stopper_h": 41.0`.
- Replace `TUBE_MARGIN` and the `TUBE_H` comment and formula with:

```python
# The catch tube's height over the pillar top (design size): it closes B's west half above the
# stopper so a light's disc jump from A that overshoots is caught.
TUBE_H = 88.0
```

and a comment above pillar B's row: `# B's stopper: 41 m over the pillar top (design size).`
- The module docstring's sentence becomes: "Pillar B's stopper stands 41 m over the pillar top and carries a catch tube from 6 to 12 o'clock above it, 88 m over the pillar top; the rubber pads are plain grey …".
- Then run `python3 maps/ubd_tutorial_source/gen_tutorial.py` and commit the regenerated `ubd_tutorial.json` (and the PNGs if they change; probe 3 saw only the JSON change).

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `physics/explosion.hpp` (doc only) | `//src/unbound/physics:sim` | 408 |
| `physics/world_state.hpp` (doc only) | `//src/unbound/physics:sim` (same) | 408 |
| `physics/blast_push_rule.hpp` (deleted) | `//src/unbound/physics:blast_push_rule` | 409 today, 0 after |

`:sim` is in almost every target, so step 1 changes `explosion.cpp` and those two headers together in one small commit: one rebuild of the tree, after which the tests are fixed per module.
Size: 19 files.
- Physics, 13 files: `explosion.cpp/.hpp`, `world_state.hpp`, `BUILD.bazel`, 4 deleted, plus `explosion_test.cc`, `explosion_cover_test.cc`, `physics_world_test.cc`, `buckler_block_smoke_test.cc` and `kernel_identity_test.cc`.
- One line in `scripts/unused_deps_allow.txt`.
- Maps and tutorial: `gen_tutorial.py`, `ubd_tutorial.json`, `map_test.cc`.
- Routes: `route_search_test.cc`, `routes/raindance_t1.json`.

That is over the dozen-file guide. It is accepted because no smaller unit leaves `main` green: the rule flip invalidates every one of these at once. Four of the files are deletions and two are generated data.
About 80–120 coder turns.

### Derived data

- Kernel hash `k_kernel_identity_hash`: moves (intended sim change; the commit message names it). New value `0x07367da82f17d70a` with the ball at (−2500, 5000), measured at BASE 2af555a.
  - If `main` has moved kernel-relevant code since then, the coder pins the value the test prints, provided all 26 coverage checks pass, and says so in the commit.
  - `k_ski_lock_identity_hash` is unchanged.
  - `k_game_versions`: untouched (the orchestrator's series-end rule).
- Snapshot version, wire, replay layout: unchanged. A replay recorded before this change re-simulates differently, as with any sim change.
- Tutorial map: `ubd_tutorial.json` regenerated (B stopper and tube; the B letter rises with `TUBE_TOP`).
- `routes/raindance_t1.json`: re-searched (step 5).
- Tests re-derived: the list in probe 1 above. The coder rewrites them in steps 2–4 and lists every changed case under "Tests I rewrote or deleted".
- Not updated: the advent capture scripts' pinned trace lines (Out).

## Acceptance criteria

1. `grep -rn "BlastPushRule\|blastPushRule\|blast_push_rule\|k_tribes2\|26-12-14-05\|26-12-08-13" src tools scripts` prints nothing.
2. `explosion.cpp`'s agent loop calls `agentBlastDistanceMm` and `agentBlastVelocityDelta` and contains no feet-distance falloff (`explosionFalloff(explosion, agent_position)` is gone).
3. `kernel_identity_test` passes: all 26 coverage checks, the new `k_kernel_identity_hash`, and the unchanged ski-lock hash; the commit that changes the constant says "intended sim change: Tribes 2 agent blast push".
4. `gen_tutorial.py` states B's stopper as 41.0 and `TUBE_H` as 88.0, has no `LIGHT_DISC_APEX`, and `python3 maps/ubd_tutorial_source/gen_tutorial.py --check` exits 0.
5. `tools/run_tests.sh` passes, including `//:smoke` (`scene_replay_route_smoke_test` with the re-searched raindance route).
6. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Coder (existing tests, to follow the behaviour change, keeping each test's intent):
- `explosion_test` (the 6 cases of probe 1). Each burst that was placed at a feet distance d (a fraction of R) moves to the capsule-centre height, `bucklerCentreMm(agent).z`, with horizontal offset r + d (r the suit's capsule radius). Then `agentBlastDistanceMm` equals the old d, and every falloff band keeps its meaning. Expected push directions become `unit(bucklerCentreMm(agent) − centre)`.
- `physics_world_test` impulse-grenade smokes: `away` becomes the unit vector from the blast to the capsule centre (`before.live.body.position + (0, 0, suit height / 2)`).
- `buckler_block_smoke_test`, `AFacingBuckler…`: steepen `k_disc_pitch_rad` so B's disc bursts farther short of A. Use the least steep of −0.35, −0.40, −0.45, −0.50 at which every `ASSERT` of the test holds, and keep the test's comment true ("the splash alone keeps run 2's shield standing").
- `kernel_identity_test`: `k_hook_ball_x_mm = -2500`, hash as in Derived data. The ball's comment stays true (beyond the wall, out of every round's path before `k_hostile_from_tick`).
- `blast_push_rule_test.cc`:
  - move the suite `AgentBlastDistanceTest` (6 cases) unchanged into `explosion_cover_test.cc`;
  - move the `applyExplosionForce` cases that do not compare with the feet rule into `explosion_cover_test.cc`, without the fixture and without `setBlastPushRule`: `…BurstJustBelowTheFeetGivesTheFullPushStraightUp` (keep only its Tribes 2 half), `…LevelWithTheCapsuleCentrePushesHorizontally`, `…AboveTheCapsuleCentrePushesDown`, `…InsideTheCapsuleDealsTheSameDamageAsOneAtTheFeet`, `…BesideBeyondRadiusPlusCapsuleRadiusDoesNothing` and `…FullyCoveredAgentIsNeitherPushedNorHurt`; drop "Tribes2" from their names;
  - delete `DefaultsToFeetAndReadsBackTheLastValueSet`, `…HeadHeightBurstAtMidRangePushesHarderThanFeet` and `…PushIsNeverWeakerThanFeetOverASweep`;
  - delete the file and its target, and the `unused_deps_allow.txt` line.
- `blast_push_t2_smoke_test.cc`: delete it with its target and allow-list line. The tester replaces it (smoke below).
- `tutorial_map_test`: delete `PillarBsStopperIsAtLeastALightDiscJumpApexTall` and `PillarBsTubeIsTwiceALightDiscJumpApexPlusTheSuit`, and set `rimTopAt`'s search start to `k_top_z + 100.0` (above the 88 m tube; the letter signs are not solid).
- `route_search_test`: delete lines 1061-1063 (the fixture-coverage line); the rule check above them stays.

Tester:
- `applyExplosionForce` agents, per suit (light, medium, heavy), relations only:
  - a burst on the capsule surface or inside it gives f = 1: full `peak_impulse / mass` and the centre damage;
  - a burst beside the body at axis height and horizontal distance r + R or more: no push, no damage, no event;
  - a burst level with the capsule centre: z component of the push 0;
  - a burst below the capsule centre: z > 0; above it: z < 0;
  - the push magnitude at capsule-surface distance d equals `explosionFalloffAt(R, d)·peak_impulse/mass` within 1 mm/s, at d = 0.25R, 0.5R and 0.75R.
- Smoke, through `stepWorld` on `flatFloor()`: a light agent standing still and a small disc driven into the floor 1 m beside it. After the burst tick, the agent moves away from the burst horizontally and rises (v.z > 0).
- Tutorial: B's tube top over the pillar top is at least twice its stopper top over the pillar top. Both are design sizes, so this holds for 41/88.
- Do not test: exact speeds, angles or hitpoints beyond the relations above; the kernel hash value; the route's score; the 41 m and 88 m literals.

## Playtest steps

Supersedes P-WPN-100 and P-WPN-101 (if part 1 has not already removed them).
Next free ID: P-WPN-106.

- P-WPN-106 Blast push feel, Tribes 2 only: `./play` local on `raindance_t1`, disc launcher, once each as light, medium and heavy.
  - A burst at your feet as you stand: straight up, hard.
  - A disc into the ground 1 m beside you as you stand: you leave the ground at a clearly upward angle (a light at about 40° up), not skidding flat.
  - A disc into a wall at head height in front of you: you are pushed back level or slightly down, never driven into the ground.
  - Wrong if a beside-burst only slides you along the floor (the old feet rule), or if a head-height burst launches you upward.
- P-WPN-107 Tutorial leg B catch: `./play`, start the tutorial, reach leg B on pillar A, light suit.
  - Run west, jump, jet forward-up and fire the disc at the ground under you.
  - Correct: you either land on B or hit B's stopper or tube and drop onto B; the stopper and tube read as one solid catch from A.
  - Wrong: you sail over the tube.
  - Over-corrected: the catch blocks the view of B's top from A so the target is unclear.

## Sequencing

1. Rule and docs (one commit; rebuilds `:sim`'s 408 dependents once):
   - `explosion.cpp`: the loop head above, the rename, include and comment removal;
   - the `explosion.hpp` and `world_state.hpp` Doxygen;
   - delete `blast_push_rule.{hpp,cpp}` and their `cc_library`, and the `:sim` dep.
   - Also in this commit, because the tree must build: delete the two test files and their targets and allow-list lines, after moving the cases listed in the test contract into `explosion_cover_test.cc` (BUILD deps of `:explosion_cover_test` as the moved cases need).
2. `explosion_test.cc`, `physics_world_test.cc` and `buckler_block_smoke_test.cc` follow the rule (test contract). Commit.
3. `kernel_identity_test.cc`: ball x −2500, check all 26 coverage lines, pin the hash. Commit; the message names the intended sim change.
4. Tutorial: `gen_tutorial.py` edits, regenerate, `map_test.cc` deletions and the `rimTopAt` start. Commit with the regenerated outputs.
5. Routes: `route_search_test.cc` line deletion. Then re-search: `bazel run //tools/route_search:route_search -- --map raindance_t1 --team 1 --suit light --out "$PWD/routes/raindance_t1.json"` (about 7 min, default search, 16 jobs; probe: 428 s). The route must end `"captured"` with tier 5. If it does not, stop and report rather than editing the search. Commit the route. Then `bazel test //:smoke`.

Each step builds; tests are red between steps 1 and 5 only in the targets that step names next.
Cannot run in parallel with plans that edit `physics/explosion*`, `kernel_identity_test.cc`, `gen_tutorial.py` or `routes/`.
Part 3 starts after this merges.

## Out of scope / follow-ups

- Part 3, `PLAN-disc-jump-execution.md`: course_dims' `measureSuit` disc-jump search, `map_test`'s `someDiscJumpLandsOnB` and `director_test`'s `ARealDiscJumpFromAToBCompletesLegB` fly the disc jump as players do it: run, jump, jet forward-up, fire at the ground under you while airborne.
- Advent video 06 scripts (`tools/capture/advent/06/dir.sh`, `rest.sh`) pin trace lines from disc jumps under the feet rule. Refresh them only if the videos are recaptured.
- The route follower's `disc_45_behind` flick (5 ground ticks) is not the players' execution either; a later route plan may change it.
- Docs for the orchestrator at merge:
  - `docs/status/combat.md`: the "Agent blast push" bullet becomes the one rule (capsule-surface falloff via `agentBlastDistanceMm`, push toward the capsule centre);
  - `docs/status/modes.md`: pillar B's stopper 41 m and tube 88 m;
  - `docs/MAP.md:158`: `explosion_cover.hpp` also names `agentBlastDistanceMm`;
  - delete issue files 26-12-08-13 and 26-12-14-05.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch: Doxygen for the changed contract; no new function.
- [x] Every number has a source (probes 1, kernel-1 and 3 with BASE and passed sanity; 41/88 by developer decision).
- [x] Current state cited from code read at HEAD 2af555a.
- [x] Route premise probed (blast-t2-route-1, sanity passed).
- [x] Playtest steps absolute; P-WPN-100/101 superseded; IDs 106/107 free.
- [x] Issues 26-12-08-13 and 26-12-14-05 exist; no "with tests".
- [x] No new edge.
- [x] Blast radius filled; the shared-header edit is step 1 alone; size over the guide, justified.
- [x] Simulation invariants: restored (pure `stepWorld`).
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
