# PLAN-mine-behaviour: no friend-or-foe, timed arming, alert blink and beeps, a hover mine that hovers

Status: ready
High pair: no
Sequence: 6 of 8 from `misc-loadouts-weapons.md` (after PLAN-shock-payload-flag-drop; independent of it in files except `world_step.cpp`).
Backlog source: docs/backlog/misc-loadouts-weapons.md ("fix the standing mine findings: no friend or foe detection; arm after 3s (blink red once, beep once); after being armed: once somebody comes into capture radius: blink red repeatedly, double beep once; the hover variant shall really hover in mid air => throw as usual but grenade has no gravity affecting it (like disc) and slows down rapidly (huge air drag); stays mid air in its position (may have bounced of a surface/wall) and activates as described for 'normal' mine; mine color is dark brown")
Concept sources: csvs/unbound - weapons - public summary.csv chassis row "(mine): stays where it is (does hover), no friend or foe detection, explodes on contact or damage"; csvs/unbound - numbers - weapons.csv chassis row "mine: hovers where you place it (also mid-air), explodes on proximity (friend and foe)".
Developer decision (2026-09-15): an armed mine detonates on contact, on damage, AND when somebody who entered the capture radius moves away again (today's retreat rule stays, gated on the alert).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Mines behave like the concept says and read like mines: they arm on a timer (not on approach), they do not care whose foot it is, they warn (red blink, beeps) and they go off on contact, damage or when a victim tries to leave. The thrown hover mine actually hovers where it stops instead of settling after one second of ballistic flight. This closes the "implicit decision" the debt critic keeps re-listing (ISSUES "Debt critic": mines team-owned vs the CSV).

## Scope

- In: `stepMine` rewrite (timer arming, no friend-or-foe, alert, retreat-after-alert); `DeployableState::mine_arm_remaining_ns`, `mine_armed_at`, `mine_alert`; the hover chassis flight rule in `stepProjectile` (no gravity, quadratic drag with a chassis-specific coefficient, settle below a speed threshold or after a cap); mine colours and blink in both renderers; two sound kinds and an app-side edge detector that derives them from snapshots (works on host, local and joined client); wire bump; tests; scenes.
- Out: turret friend-or-foe (unchanged); a mine kill-feed line; deployable team colours (ISSUES "Deployables leftovers" (b)); the HUD pip crossing (unchanged, owner-based); an arming-progress indicator on the mine.

## Current state

- `physics/deployable_step.hpp/.cpp` `stepMine(mine, agents) -> MineTick{next, detonate}`: counts only `hostileToDeployable` agents; arms on approach within 80 % of the blast radius (`k_mine_arm_fraction_percent`), detonates on contact (`d <= suitRadiusMm + k_mine_radius_mm`) or when `mine_armed && d > mine_nearest_mm`; "no hostile agent disarms". Fields `mine_armed`, `mine_nearest_mm`, `payload`, `damage_percent` on `DeployableState` (`physics/deployable.hpp`). `world_step.cpp` L414-423 runs it per live mine; damage -> hitpoints 0 -> the chain sub-pass blasts it (L483+).
- `physics/projectile.hpp` `chassisProperties(k_mine) = {settle 1 s, lifetime 60 s}`; `stepProjectile` transitions a `k_mine` grenade to `k_hover` on contact or after `settle`; `world_step.cpp` L369-387 converts `k_hover` projectiles via `mineFromProjectile`. Grenade physics row: 70 mm, 1.2 kg, restitution 0.5, drag 1e-6/mm, gravity true.
- Render: 3D `renderer3d_impl.cpp` L924-928 draws a mine as an oriented cylinder in `colorForProjectileKind(k_grenade)` (orange); 2D `renderer.cpp` `drawDeployableSlices` uses `deployableColor(hitpoint fraction)`. `render/visuals.hpp` deployable colour constants.
- Audio: `SoundKind {k_fire, k_explosion, k_melee_swing}`; `synthesize(event)`; producers in `app/session.cpp` (`pushEventSounds` from `WorldStepEvents`; the client path's `SoundDiffer` diffs snapshots).
- Snapshot format 29 after PLAN-shock-payload-flag-drop.
- STATUS "Deployables: ground mines and the protector turret", "Findings pass 2026-09-07/08"; ISSUES "Deployables leftovers" (g) "armed vs unarmed is invisible and it is exactly the colour of an in-flight grenade", "Debt critic" implicit decision (b).

## Design

Modules: `physics` (`deployable.hpp`, `deployable_step.hpp/.cpp`, `projectile.hpp/.cpp`, `world_step.cpp`), `sync`, `render` (`visuals.hpp`, both backends), `audio` (`sound.hpp/.cpp`), `app/session.cpp` (+ a pure leaf `app/mine_sound_edges.hpp`), tools scenes. No new dependency edge (`app` already depends on everything; `audio` on `physics:types`).

Numbers:
- `k_mine_arm_delay_ns = 3'000'000'000` (draft "arm after 3s").
- Capture radius = `R * k_mine_arm_fraction_percent / 100` with R = the grenade blast radius 6000 mm (unchanged constant, renamed in doc to "capture radius"): 4800 mm.
- `k_mine_air_drag_coeff = 1e-3 / mm` (engineering: with the sim's quadratic drag `a = -c * |v| * v`, a 41.7 m/s throw (arm launch speed) decays to 1 m/s within ~1 s and travels ~3.7 m -- "slows down rapidly"; the coder verifies the model in `stepProjectile` and adjusts `c` so a level throw travels 3-5 m before settling, stating the measured value in the constant's comment).
- `k_mine_settle_speed_mm_s = 1000` (settles once slower than 1 m/s), `k_mine_settle_max_ns = 3'000'000'000` (backstop: hover after 3 s regardless).
- Blink: `k_mine_arm_flash_ns = 200'000'000` (one red flash after arming), `k_mine_alert_blink_period_ns = 250'000'000` (red for the first half of each period while alert).
- Colours (`render/visuals.hpp`): `k_mine_color {0.36f, 0.22f, 0.10f, 1}` (draft "dark brown"), `k_mine_alert_color {1.0f, 0.12f, 0.12f, 1}`.
- Sounds: `k_mine_armed` one beep (880 Hz, 60 ms, amplitude 0.25 -- engineering), `k_mine_alert` = two `k_mine_armed`-like beeps 120 ms apart (the producer pushes two events with `play_at_ns` offset by 120 ms; `synthesize(k_mine_alert)` is the same tone one fifth higher, 1320 Hz).

### Mine tick (replaces today's rules)

Inputs: every agent with `armor > 0` and `spawn_hold_remaining_ns == 0` -- placer, teammates and enemies alike. `d` = nearest such agent's capsule-axis distance (int mm), or none.
1. `mine_arm_remaining_ns` decays by `dt` (new parameter) to 0; when it reaches 0 this tick: `mine_armed = true`, `mine_armed_at = now`. Before that: `mine_alert = false`, `mine_nearest_mm = 0`, no detonation (an unarmed mine is inert even on contact -- CSV "explodes on contact" applies to a mine, and a mine is what it becomes when armed; damage still destroys it through the ordinary damage path).
2. Armed, no agent: `mine_alert = false`, `mine_nearest_mm = 0`.
3. Armed, contact (`d <= suitRadiusMm(agent) + k_mine_radius_mm`): detonate.
4. Armed, `prev.mine_alert && d > prev.mine_nearest_mm`: detonate (retreat after alert).
5. Armed: `mine_alert = d <= capture radius`; `mine_nearest_mm = d` (when alert; 0 otherwise). The tick alert turns on never detonates.

`stepMine` gains `now` and `dt`. `placedDeployable`/`mineFromProjectile` set `mine_arm_remaining_ns = k_mine_arm_delay_ns`, `mine_armed = false`.

### Hover flight (`stepProjectile`, `chassis == k_mine`)

Gravity off, drag coefficient `k_mine_air_drag_coeff` (instead of the grenade row's), restitution 0.5 as today (it may bounce off a wall); transition to `k_hover` when `|velocity| < k_mine_settle_speed_mm_s` after the first tick, or when `now - spawn_timestamp >= k_mine_settle_max_ns`; contact with an agent no longer settles it (it bounces or passes -- keep today's non-agent behaviour: a grenade bounces off agents per `resolveProjectileCollisions`? it despawns/bounces per kind; keep whatever a bouncy grenade does on agent contact and document it). `chassisProperties(k_mine)`: `settle` removed (0), `lifetime` stays unused (mines have no lifetime, kept 0). `ChassisProperties` gains `bool hovers` (true for `k_mine`) read by `stepProjectile`.

### Sounds

`app/mine_sound_edges.hpp` (pure leaf): `MineSoundEdges` keeps a map `id -> {armed, alert}` from the last snapshot; `std::vector<MineSoundCue> update(std::vector<DeployableState> const& deployables)` returns `{id, position, cue: k_armed | k_alert}` for every mine whose `mine_armed` rose or whose `mine_alert` rose since the last call, and forgets ids no longer present. `session.cpp` runs one instance per sound-producing path (host/local: after each tick; client: after each applied snapshot) and pushes `SoundEvent{k_mine_armed, origin, k_grenade, pos, now}` or the two-event double beep.

### Render

3D: the mine cylinder's colour = `k_mine_alert_color` when (`mine_armed && sim_now - mine_armed_at < k_mine_arm_flash_ns`) or (`mine_alert && ((sim_now - mine_armed_at) / k_mine_alert_blink_period_ns) % 2 == 0`), else `k_mine_color`; expressed by a pure `render::mineDisplayColor(DeployableState const&, std::int64_t sim_now_ns)` in `visuals.hpp` used by both backends (2D `drawDeployableSlices` special-cases `k_mine` to it).

### Public API sketch

```cpp
// physics/deployable.hpp
/// \brief Time from creation (placement or settling) until a mine arms.
inline constexpr NanosecondI64 k_mine_arm_delay_ns = 3'000'000'000 * ns;
// DeployableState gains (k_mine only):
//   NanosecondI64 mine_arm_remaining_ns = 0 * ns;   // > 0 while arming
//   TickPoint mine_armed_at = tickFromNanos(0);      // valid while mine_armed
//   bool mine_alert = false;                         // an agent is inside the capture radius
// `mine_nearest_mm` doc: "nearest agent (ANY agent) distance while mine_alert, else 0".

// physics/deployable_step.hpp
/// \brief One mine tick (see PLAN-mine-behaviour "Mine tick"): arming timer, then contact /
///   retreat-after-alert detonation, alert flag and nearest distance over EVERY live, non-spawn-
///   held agent regardless of team or owner. `dt` decays the arming timer; `now` stamps
///   `mine_armed_at`. The arming tick and the alert-on tick never detonate. Pure.
/// \pre `mine.kind == k_mine`; `dt > 0`.
[[nodiscard]] MineTick stepMine(DeployableState const& mine, std::vector<PlayerState> const& agents,
                                TickPoint now, NanosecondI64 dt);

// physics/projectile.hpp
// ChassisProperties gains `bool hovers = false;` (k_mine: true; doc: "no gravity, drag
//   k_mine_air_drag_coeff, hover below k_mine_settle_speed_mm_s or after k_mine_settle_max_ns").
inline constexpr PerMilliMeterF64 k_mine_air_drag_coeff = 1e-3 / mm;
inline constexpr std::int64_t k_mine_settle_speed_mm_s = 1000;
inline constexpr NanosecondI64 k_mine_settle_max_ns = 3'000'000'000 * ns;

// render/visuals.hpp
inline constexpr SDL_FColor k_mine_color{0.36f, 0.22f, 0.10f, 1.0f};
inline constexpr SDL_FColor k_mine_alert_color{1.0f, 0.12f, 0.12f, 1.0f};
inline constexpr std::int64_t k_mine_arm_flash_ns = 200'000'000;
inline constexpr std::int64_t k_mine_alert_blink_period_ns = 250'000'000;
/// \brief The colour a mine draws at `sim_now_ns`: `k_mine_alert_color` during the arm flash
///   (`mine_armed` and `sim_now - mine_armed_at < k_mine_arm_flash_ns`) and during the red half
///   of every blink period while `mine_alert`; `k_mine_color` otherwise (including while arming).
/// \pre `d.kind == k_mine`.
[[nodiscard]] constexpr SDL_FColor mineDisplayColor(DeployableState const& d, std::int64_t sim_now_ns);

// audio/sound.hpp
enum class SoundKind : std::uint8_t { k_fire, k_explosion, k_melee_swing, k_mine_armed, k_mine_alert };
// synthesize doc: the two beeps (projectile_kind ignored, filler k_grenade).

// app/mine_sound_edges.hpp (new, pure)
enum class MineSoundCue : std::uint8_t { k_armed, k_alert };
struct MineSoundCueOut { std::uint64_t id; Vec3Point<ExactLength> position; MineSoundCue cue; };
/// \brief Rising-edge detector over mine deployables: `update` returns one `k_armed` cue per mine
///   whose `mine_armed` went false->true (or that is first seen already armed with
///   `mine_armed_at == the current tick` -- so a joined client that first sees a mine already
///   armed long ago plays nothing) and one `k_alert` cue per mine whose `mine_alert` went
///   false->true since the previous call; a mine first seen with `mine_alert` true yields one
///   `k_alert`. Ids absent from `deployables` are forgotten. Non-mine deployables are ignored.
class MineSoundEdges {
   public:
    [[nodiscard]] std::vector<MineSoundCueOut> update(std::vector<DeployableState> const& deployables,
                                                      TickPoint now);
    void reset();
};
```

Wire: `k_snapshot_format_version = 30` (three new deployable fields; `mine_alert` bool range-checked like `mine_armed`).

## Acceptance criteria

- A placed ground mine is inert for 3.0 s (no detonation on contact by anyone), then `mine_armed` with `mine_armed_at` = that tick.
- Armed: the placer's own contact detonates it; a teammate inside the capture radius sets `mine_alert`; an enemy walking in then out detonates it on the first tick their distance rises; contact detonates; damage still destroys/chains as today.
- No agent nearby: armed stays armed, alert false.
- A thrown hover mine: z does not change under gravity (flat throw at zero pitch keeps z within ±10 mm until hover); speed falls below 1 m/s within 2 s of a 41.7 m/s throw; it becomes a `k_mine` deployable at that mid-air position (z above ground); the 3 s backstop settles a mine still faster than the threshold.
- Both renderers draw mines dark brown, red for 200 ms after arming, and blinking red at 4 Hz while alert (`mineDisplayColor`).
- Host/local: one beep the tick a mine arms, a double beep the tick alert rises; joined client: the same from snapshots; nothing on later snapshots while the state holds; no beep for mines that were armed before the client joined.
- Wire 30 round-trips the fields; `replay_test` scenarios involving mines updated (state which).
- Scenes: `deployables.sh` re-shot (mine now brown); `trace_f_mine_alert.sh`: agent 0 heavy `grenade=ground_mine:explosive` throws at tick 0 (place), agent 1 (team 1 -- SAME team) at x=6000 `move:l:...` walks to 3 m at tick 350 then back out: the trace shows the mine's `mine_armed` 0 through tick ~300, 1 after; then an `event explosion` at the retreat tick even though the walker is a teammate; `--verify-determinism` clean.

## Test contract

- `stepMine` classes: arming (t < 3 s: contact by anyone -> no detonate; alert false); the arming tick (armed, `mine_armed_at == now`, no detonate); armed + no agents; armed + spawn-held agent only (ignored); armed + placer contact -> detonate; armed + teammate inside radius -> alert true, no detonate; alert then distance rises by 1 mm -> detonate; alert then distance falls -> no detonate, nearest updated; armed, agent outside radius, moving away -> no detonate (retreat only after alert); precondition `kind != k_mine`: undefined (not tested).
- `placedDeployable`/`mineFromProjectile`: `mine_arm_remaining_ns == k_mine_arm_delay_ns`, `mine_armed == false`.
- `stepProjectile` (`k_mine` chassis): no gravity; decelerates monotonically; `k_hover` below the threshold; `k_hover` at the backstop; a bouncy grenade (other chassis) unchanged (existing tests).
- `mineDisplayColor`: arming -> brown; 100 ms after arming -> red; 300 ms after -> brown (no alert); alert at 0/125/250/375 ms into a period -> red/brown/red/brown.
- `synthesize`: `k_mine_armed` and `k_mine_alert` distinct from each other and from every other kind (frequency inequality, no literals).
- `MineSoundEdges`: first sight unarmed -> nothing; armed rise -> one `k_armed`; alert rise -> one `k_alert`; held state -> nothing; first sight armed with old `mine_armed_at` -> nothing; first sight alert -> one `k_alert`; disappearance then reappearance -> treated as first sight; non-mine ignored.
- `serialization_test`: round trip; `mine_alert` byte 2 rejected.
- Smoke: the trace scene in `scene_trace_test` (assert the `mine_armed` column flips after ≥ 300 ticks and an explosion event follows the walker's turn-around).
- Must NOT be tested: colour floats, beep frequencies/durations, the drag coefficient's value (only the "slows below threshold within 2 s" relation).

## Playtest steps

PLAYTEST "Mines": `./play` local, `roam`, `rolling_hills`, heavy loadout with `ground_mine:explosive`, then `mine:explosive`. (1) Place a ground mine, walk onto it within 3 s: nothing; wait: a red flash and a beep at 3 s; (2) walk to ~4 m: it blinks red and double-beeps once; step back: it explodes (and hurts you -- no friend-or-foe); (3) throw a hover mine level: it flies 3-5 m, stops in the air and hangs there; throw one at a wall: it bounces and hangs where it stopped; (4) the mines are dark brown and clearly not orange grenades. Wrong: a mine settling on the ground after one second, or ignoring the placer; over-corrected: a hover mine stopping within a metre of the hand.

## Sequencing

1. `deployable.hpp` fields/constants + `stepMine(now, dt)` + `world_step.cpp` call + `placedDeployable`/`mineFromProjectile` + serialization (format 30) + `deployable_step_test`/`serialization_test`. Green.
2. Hover flight: `ChassisProperties::hovers`, constants, `stepProjectile` branch + `projectile_test`; `replay_test` updates.
3. `visuals.hpp` colours + `mineDisplayColor` + both backends + test.
4. `sound.hpp/.cpp` kinds + `mine_sound_edges.hpp` + `session.cpp` producers + tests.
5. Scenes, `scene_trace_test`, ISSUES (close "Deployables leftovers" (g), debt-critic (b)), STATUS note by the orchestrator.

## Open questions

None.

## Ready checklist (planner)

- [x] `\brief`/`\pre` on every new declaration.
- [x] Numbers sourced (draft; CSV; developer decision; engineering values named as such with the relation the test pins).
- [x] No new dependency edge.
- [x] `stepWorld` pure; blink/beep derive from authoritative fields (`mine_armed_at`), never from wall-clock.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
