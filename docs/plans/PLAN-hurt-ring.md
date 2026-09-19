# PLAN-hurt-ring: a peripheral ring when you take damage, brightest toward the source, yellow while overcharged

Status: ready
High pair: no
Sequence: 11 of 12 from `polishing-and-overcharge.md` (after PLAN-overcharge-visuals, which defines `k_overcharge_color`; PLAN-overcharge-state defines `isOvercharged`).
Backlog source: docs/backlog/polishing-and-overcharge.md ("there is no 'you got hit' marker/sound, add large semi-transparent red ring around crosshair (leaving central third of the screen untouched to not distract but be visible in peripheral vision)") + developer 2026-09-19 in the planning session: "also have a direction indicator (where did the damage come from) and also have it as shock-color (yellow atm) indicator, when in shocked state".
Concept sources: csvs/unbound - hud.csv (no "got hit" row; the draft is the source); csvs/unbound - weapons - public summary.csv "shock~ ... overcharges enemy" (the state the yellow variant shows).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Nothing tells you today that you are being hit, let alone from where. A big soft ring flashes around the aim point outside the central third of the screen on every damage tick; the arc facing the damage source is bright and thick, the rest faint, so one glance says "from behind-left". While you are overcharged the ring is the overcharge yellow instead of red, so a shock hit reads differently from plain damage.

## Scope

- In: a new authoritative `PlayerState::last_damage_yaw` (world yaw from the victim toward the damage origin) written wherever agent damage lands; wire format bump; pure helpers for alpha, radii, the arc's screen angle and colour choice; the draw in `render:hud` for the ego in every view mode that shows the crosshair.
- Out: a hit sound (follow-up, ISSUES cluster `improve-sound-system`), vertical direction (above/below), several simultaneous sources (last hit wins), intensity by damage amount, a HUD layout element for it, spectator/followed-agent rings, the 2D slice view's arc (it draws the plain ring: a side view has no meaningful yaw-relative bearing).

## Current state

- `physics/state.hpp` L79-81 `std::optional<TickPoint> last_damage`; set only by `applyDamage`/`applyArmorDamage` (`physics/physics_world.cpp` L320/L329, declared `physics_world.hpp` L246-251); carried forward at L1554; serialised `sync/serialization.cpp` L408/L467. Self-damage counts.
- Damage emit sites (each builds a `DamageEvent`, `physics/events.hpp` L20-40, with `position` and `velocity`): `resolveProjectileCollisions` (`projectile.cpp`, direct hit: `position` = impact point, `velocity` = the round's), `applyExplosionForce` (`explosion.cpp`, `position` = blast centre), `resolveMeleeHits` (attacker known).
- `core/angle.hpp`: quantized uint16 turns and its radians conversions (use its existing type/aliases and helpers; `PlayerState::view_yaw` is the precedent).
- HUD: attacker-side hit marker `render/hud_overlay_tuning.hpp` L21-26 (`k_hitmarker_*`, red `(235, 60, 40)`, 500 ms), drawn in `render/hud.cpp`; the ego `PlayerState` reaches the HUD as `snap`; the view yaw the camera uses is in `HudState` (the compass element reads it — use the same field).
- `render/overcharge_visual.hpp` `k_overcharge_color` (previous plan); `isOvercharged` (`physics/state.hpp`).
- `k_snapshot_format_version` in `sync/serialization.hpp` (PLAN-event-feed-polish bumped it last; read the current value).

## Design

Modules: `physics` (`state.hpp`, `physics_world.hpp/.cpp`, `projectile.cpp`, `explosion.cpp`, the melee resolver), `sync` (codec + version), `render` (new pure leaf `render/hurt_ring.hpp`, deps `physics:types` + `core`; constants in `render/hud_overlay_tuning.hpp`; draw in `render/hud.cpp`). No new edge.

- State: `PlayerState::last_damage_yaw` (quantized angle, default 0), meaningful only while `last_damage` is set. World yaw of the HORIZONTAL direction from the victim's capsule centre toward the damage origin, `core/angle.hpp` convention (0 = +x, increasing toward +y).
- Origin per source: direct projectile hit -> `victim centre - round velocity` direction (i.e. the yaw of `-velocity`; where it flew in from, not where it struck the capsule); explosion -> blast centre; melee -> attacker's position. If the horizontal offset is shorter than 1 mm (blast directly above/below, self-hit at the feet) the yaw keeps its previous value.
- One writer: `recordDamageDirection(PlayerState&, Vec3<double> const& horizontal_toward_origin)` in `physics_world.hpp`, called at the three sites right after an `applyDamage`/`applyArmorDamage` that returned `> 0`. `applyDamage`'s signature is unchanged. `step()` carries the field forward like `last_damage`.
- Wire: field appended next to `last_damage` in both encode/decode paths (full and lean if the lean snapshot carries `last_damage`); version + 1; no back-compat reader.
- Ring geometry: `h` = viewport height; inner radius `h / 6` (the untouched circle is one third of the height across), outer `h / 4`; centred on the crosshair centre. Base ring: `k_hurt_ring_bands = 6` concentric strokes, band `i` alpha factor `sin(pi * (i + 0.5) / bands)` (soft edges without a shader), at `k_hurt_ring_base_alpha_scale = 0.35` of the ring alpha. Direction arc: the same bands over an angular span of `k_hurt_arc_half_width_rad = pi / 6` each side of the bearing at full ring alpha, alpha feathered linearly to the base over a further `pi / 12` each side.
- Bearing: `relative = last_damage_yaw - view_yaw` (wrapped to (-pi, pi]); screen angle measured clockwise from screen-up = `-relative` (yaw grows counter-clockwise seen from above, so a source to the LEFT has positive relative yaw and must draw on the left). Source ahead -> top, behind -> bottom.
- Time: `k_hurt_ring_duration_ns = 400 ms` (engineering; shorter than the 500 ms hit marker so sustained fire pulses); ring alpha = `k_hurt_ring_peak_alpha (0.45) * (1 - age / duration)`, `age = snap.timestamp - *last_damage`.
- Colour: `k_overcharge_color` while `isOvercharged(snap)`, else the hit marker's red. The ring is NOT shown for overcharge alone (a dash with no damage shows nothing here; PLAN-overcharge-visuals covers that).
- Not drawn when the ego has no body, `armor <= 0`, or `last_damage` is unset.

### Public API sketch

```cpp
// physics/physics_world.hpp
/// \brief Records where the damage that just landed on `state` came from: `last_damage_yaw`
///   becomes the world yaw (core/angle.hpp convention) of `toward_origin`'s x/y. A vector whose
///   horizontal length is below 1 mm leaves `last_damage_yaw` unchanged. z is ignored.
/// \detail Call only after an `applyDamage`/`applyArmorDamage` on `state` that returned > 0.
void recordDamageDirection(PlayerState& state, Vec3<double> const& toward_origin_mm);

// render/hurt_ring.hpp
/// \brief The hurt ring's overall alpha for `state` at its own `timestamp`: 0 when `last_damage`
///   is unset, when `armor <= 0`, or when `timestamp - *last_damage >= k_hurt_ring_duration_ns`;
///   otherwise `k_hurt_ring_peak_alpha * (1 - age / k_hurt_ring_duration_ns)` (peak at age 0). A
///   `last_damage` later than `timestamp` counts as age 0.
[[nodiscard]] float hurtRingAlpha(unbound::PlayerState const& state);

/// \brief Inner and outer radius in px for a viewport `height_px` tall: `height_px / 6` and
///   `height_px / 4`.
/// \pre `height_px > 0`.
struct HurtRingRadii { float inner_px; float outer_px; };
[[nodiscard]] constexpr HurtRingRadii hurtRingRadii(float height_px);

/// \brief Where on the ring the direction arc is centred, as a screen angle in radians measured
///   CLOCKWISE from screen-up, in (-pi, pi]: `-(damage_yaw - view_yaw)` wrapped. Source straight
///   ahead -> 0 (top); to the viewer's left -> negative (left half); to the right -> positive;
///   directly behind -> pi (bottom).
[[nodiscard]] double hurtArcScreenAngle(double damage_yaw_rad, double view_yaw_rad);

/// \brief Alpha multiplier in [k_hurt_ring_base_alpha_scale, 1] for the ring at screen angle
///   `angle_rad` when the arc is centred on `arc_center_rad`: 1 within `k_hurt_arc_half_width_rad`
///   of the centre (shortest angular distance), falling linearly to the base scale over the next
///   `k_hurt_arc_feather_rad`, the base scale beyond.
[[nodiscard]] float hurtArcWeight(double angle_rad, double arc_center_rad);

/// \brief Which indicator colour applies: overcharge (true) while `isOvercharged(state)`, the
///   plain damage red (false) otherwise.
[[nodiscard]] bool hurtRingUsesOverchargeColor(unbound::PlayerState const& state);
```

## Acceptance criteria

- Any damage to the ego lights the ring that tick; gone 400 ms after the last damage tick; sustained fire keeps it pulsing.
- Shot from the viewer's left/right/front/behind: the bright arc is on the left/right/top/bottom of the ring; turning the view while the ring is lit moves the arc accordingly.
- Explosion: arc toward the blast centre; melee: toward the attacker; a blast exactly overhead keeps the previous bearing and still lights the ring.
- Damaged while overcharged (e.g. a shock grenade, or hit within a second of dashing): the ring is yellow; a dash without damage shows no ring.
- No coloured pixel inside `h/6` of the crosshair centre.
- Snapshot round-trips `last_damage_yaw`; format version bumped; a joined client shows the same arc as the host would.
- `replay_test` re-recorded only if its state signature covers the new field; say so in the commit.

## Test contract

- `recordDamageDirection`: the four axis directions and one diagonal give the matching yaw (compare via `core/angle.hpp` conversions, tolerance one quantum); z-only vector and zero vector leave the field unchanged; z component ignored.
- Emit sites through `stepWorld`: direct hit from +x flying toward -x -> yaw toward +x; explosion west of the victim -> yaw toward -x; melee attacker north -> +y; self splash at the feet -> unchanged yaw, `last_damage` set.
- `hurtRingAlpha`: unset; age 0 (peak); mid (strictly between, decreasing over two samples); exactly duration (0); beyond; dead agent (0); `last_damage > timestamp` (peak).
- `hurtRingRadii`: `0 < inner < outer`, `inner == height/6`, linear in height.
- `hurtArcScreenAngle`: ahead, left, right, behind; wrap cases (yaws near ±pi, difference crossing the seam); result always in (-pi, pi].
- `hurtArcWeight`: centre (1), exactly at the half width (1), mid-feather (strictly between), beyond feather (base), wrap across ±pi, symmetry left/right.
- `hurtRingUsesOverchargeColor`: overcharged / not.
- Codec: round-trip with a non-zero yaw; `last_damage` unset with yaw 0.
- Smoke: scene viewer — agent 2 stands to the ego's left and fires at t=500 ms; ego first-person HUD frames at 510/700/1000 ms: arc on the left, fainter, none. Second scene: shock grenade from behind -> yellow arc at the bottom.
- Do not test: 0.45, 0.35, 400 ms, pi/6, band count, RGB values.

## Playtest steps

1. Second client chainguns you from your left in first person at 1080p: a soft red halo well outside the crosshair with a clearly brighter, thicker arc on the left; turn toward the shooter and the arc slides to the top. Wrong: uniform ring, or mirrored (arc on the right). Over-corrected: you cannot see flanking enemies through the arc (lower `k_hurt_ring_peak_alpha`).
2. Disc-jump: one short flash, arc at the bottom (blast behind/below you) or wherever it last was if the blast is dead centre under you.
3. Get shock-grenaded: the ring is yellow for that second; ordinary hits afterwards are red again.
4. Third person: same behaviour, centred on the crosshair.

## Sequencing

1. `last_damage_yaw` field + `recordDamageDirection` + carry-forward + tests.
2. Three emit sites + `stepWorld` tests.
3. Codec + version bump + codec test; replay check.
4. `render/hurt_ring.hpp` + constants + tests.
5. Draw in `hud.cpp`; two scenes; re-shoot.

## Open questions

(none)

## Ready checklist (planner)

- [x] API sketch has `\brief`, `\pre` where real.
- [x] Numbers sourced (one-third rule: draft; timing/alpha/arc widths: engineering, stated).
- [x] No new dependency edge.
- [x] `stepWorld` stays pure; the new state is a quantized integer angle written from sim data only; keyed on sim time.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
- Not checked: the exact quantized-angle type name in `core/angle.hpp`; whether the lean snapshot carries `last_damage` (mirror whatever it does); which `HudState` field holds the camera view yaw (the compass reads it); on a joined client the ego's field arrives with 20 Hz snapshots, so the ring may start up to 50 ms late — accepted.
