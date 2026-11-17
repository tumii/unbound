# PLAN-buckler-emitter: the buckler's projector becomes a glowing emitter on the fist

Status: ready
Pair: art-ultra (recommended: judged by how the raised buckler looks; `normal` fits the code size)
Backlog source: docs/backlog/ZZZ-housekeeping.md ("Buckler decision (issue 26-11-14-10): with the light suit, the fist, projector and pistol sit outside the new shell. At +60° look-up the projector shows as a second floating dome. Options: accept it as is; make the projector read as the shell's source; soften the cut seam.")
Concept sources: guidance/unbound - numbers - weapons.csv row "buckler, no dmg, but absorbs frontal dmg at cost of energy". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A raised buckler draws two things in 3D: the shell (the guarded front half of the grown hit capsule) and the projector, a translucent half-orb in the same colour that swallows the left fist. Outside the shell, and above it at +60 degrees of look pitch, the projector reads as a second, detached dome (`generated/sv/buckler-capsule-shell/medium/look60/front/400.png`, `light/side/400.png`). Developer decision: the projector becomes the shell's source, a small glowing emitter lens in the shell colour on the fist's knuckles, so the eye reads "this fist projects that shield". The fist and the weapon outside the shell stay as they are (the geometry is honest: the weapon was never in the hit capsule), and the cut seam is not changed.

## Scope

- In:
  - `animation/buckler_pose.hpp`: a pure `bucklerEmitter` (centre, radius, open share) and its constant.
  - `render/entity_effects`: `addBucklerProjector` draws the emitter (an opaque, glowing sphere) and no longer the translucent half-orb; `bucklerProjectorPalette` and `k_buckler_projector_alpha` are deleted (no other user).
  - `render/glow_tuning.hpp`: the emitter's glow level.
  - `tools/scene_viewer/scenes/buckler_b_dome.sh`: header text says emitter, not projector half-orb.
  - Close issue 26-11-14-10.
- Out:
  - The 2D view's projector half-disc (`renderer.cpp` `drawBucklerShell`, `bucklerProjectorShell`, `k_buckler_projector_2d_alpha`): unchanged.
  - The shell, the view dome, the flashes, the cut seam, the shell's size; buckler issues 26-11-14-11 and 26-11-07-03.
  - Any sim, hit-capsule or pose change.

## Current state

- `src/unbound/animation/buckler_pose.hpp` (`//src/unbound/animation:buckler_pose`, header-only): `BucklerShell {center, pole, radius, open}`, `bucklerOpenShare(state, now)` (0 unless up; 1 exactly while blocking), `bucklerProjectorRadius(suit) = 3 * palm_half.forward + (wrist_to_palm - palm_half.forward)` from `suitHand(suit)` (`unbound/modelling/suit/suit_geometry.hpp:1021`), `bucklerProjectorShell(state, left_arm, now)`: centre `left_arm.wrist`, pole `left_arm.hand_forward`, radius `bucklerProjectorRadius * s`; at `s == 1` it contains every corner of the closed fist's boxes and the buckler grip's box for every suit.
- `HumanArmPose` (`animation/human_arm_types.hpp:51`): `wrist`, `hand_forward`, `hand_up` (unit, orthogonal).
- `HandGeometry` (`unbound/modelling/suit/hand.hpp:35-51`): `wrist_to_palm` (wrist joint to palm centre along forward, `b + forearm_radius.end`), `palm_half = (a, b, c)` with `b = Lh / 4` (right, forward, up).
- `src/unbound/render/entity_effects.cpp:809` `addBucklerProjector`: `addBucklerShell(..., bucklerProjectorShell(...), bucklerProjectorPalette(effect), 0, 0)`, a translucent hemisphere at alpha `k_buckler_projector_alpha` (0.3, `entity_visual_tuning.hpp:54`), no glow. Called for every 3D agent (`renderer3d_impl.cpp:1730`) and the ego (`:1865`).
- `entity_effects.hpp:649` carries `// ISSUE 26-11-14-10` above `addBucklerDome`.
- `EntityRenderer::addSphere(center_mm, radius_mm, color, glow)` (`entity_renderer.hpp:245`): opaque sphere, alpha ignored, unit mesh by on-screen size.
- `render::glowForAlpha(GlowLevel, alpha)` (`render/glow.hpp:30`); `GlowLevel::k_bright` peak 2.0, `k_faint` 1.25 (`glow_tuning.hpp:19-24`).
- Users of the projector's 3D colour: `bucklerProjectorPalette` only in `entity_effects.cpp:739,818` and `entity_effects_test.cc:2181`; `k_buckler_projector_alpha` only in `entity_effects.cpp:740`.
- Scene script `tools/scene_viewer/scenes/buckler_b_dome.sh`: every suit, views first, first_none, third, front, side, 2d at 50/200/400/800 ms, and look ±60 at 400 ms.

## Design

Modules: `animation` (one header), `render` (entity effects, glow tuning), `tools/scene_viewer` (script text). No new dependency edge: `buckler_pose.hpp` already reads `suitHand`.

Emitter rule (presentation only, pure):
- `k_buckler_emitter_palm_share = 0.5` (engineering value: a lens half the palm's half-length across; art may move it within (0, 0.75]; the tests below hold for any value there, since `4 * 0.75 * b <= 2b + wrist_to_palm` with `wrist_to_palm = b + forearm_radius.end`).
- With `H = suitHand(suit)`, `s = bucklerOpenShare(state, now)`: nothing when `s == 0`; else `center = left_arm.wrist + left_arm.hand_forward * (H.wrist_to_palm + H.palm_half.forward)` (the palm box's front face: the knuckles of the closed fist), `radius = H.palm_half.forward * k_buckler_emitter_palm_share * s`, `open = s`. It grows from nothing over the setup, like the shell.
- Derived relation: the centre's distance from the wrist is `wrist_to_palm + b`, below `bucklerProjectorRadius = wrist_to_palm + 2b`, so the emitter sits inside the old projector's half-ball; its full radius `0.5 b` is under a quarter of `bucklerProjectorRadius` for every suit (`4 * 0.5 b = 2b < 2b + wrist_to_palm`).

Draw:
- `addBucklerProjector` keeps its signature and call sites; it draws `entity_renderer.addSphere(center (mm), radius (mm), opaque effect colour, glowForAlpha(k_glow_buckler_emitter, 1.0f))` and nothing else.
- `k_glow_buckler_emitter = GlowLevel::k_bright` in `glow_tuning.hpp` (it blooms, so it reads as a light source; art may lower it to `k_faint`).
- Delete `bucklerProjectorPalette` (header and source) and `k_buckler_projector_alpha`. `bucklerProjectorShell` and `bucklerProjectorRadius` stay (2D uses them).

### Public API sketch

```cpp
// src/unbound/animation/buckler_pose.hpp

/// \brief The emitter lens's full radius over the palm's half-length (`palm_half.forward`): 0.5.
inline constexpr double k_buckler_emitter_palm_share = 0.5;

/// \brief The raised buckler's emitter: a ball on the left fist's knuckles. `open` is the setup
///   share it was built at.
struct BucklerEmitter {
    Vec3<Length> center;
    Length radius;
    double open = 0.0;  ///< in (0, 1]
};

/// \brief The emitter on the left fist of `left_arm` (the caller's `humanArmPoses(state, aim, now,
///   motion, presentation).left`): `nullopt` when `s = bucklerOpenShare(state, now)` is 0; else,
///   with `H = suitHand(state.spawn.suit_type)`, `center = left_arm.wrist + left_arm.hand_forward *
///   (H.wrist_to_palm + H.palm_half.forward)`, `radius = H.palm_half.forward *
///   k_buckler_emitter_palm_share * s`, `open = s`.
/// \pre `left_arm.hand_forward` unit; `state.spawn.suit_type` valid.
/// \detail The centre does not depend on `s`; the radius is linear in `s` (half the full radius at
///   `s == 1/2`). At `s == 1` the radius is below a quarter of `bucklerProjectorRadius(suit)`, and
///   the centre lies in the closed half-ball of `bucklerProjectorShell(state, left_arm, now)`, for
///   every suit. Full radius grows with the suit (light < medium < heavy). Reads only `left_arm`'s
///   wrist and hand forward, so translating `left_arm` translates `center` by the same vector.
///   Pure.
[[nodiscard]] inline std::optional<BucklerEmitter> bucklerEmitter(PlayerState const& state,
                                                                  HumanArmPose const& left_arm,
                                                                  TickPoint now);

// src/unbound/render/glow_tuning.hpp
/// \brief The buckler emitter's glow: it blooms, so the lens reads as the shell's light source.
inline constexpr GlowLevel k_glow_buckler_emitter = GlowLevel::k_bright;

// src/unbound/render/entity_effects.hpp
/// \brief `state`'s buckler emitter on its raised left fist: with `E = bucklerEmitter(state,
///   humanArmPoses(state, aim, now, motion, presentation).left, now)` (animation/buckler_pose.hpp),
///   nothing when it is `nullopt`, else one `addSphere(E.center (mm), E.radius (mm), effect_color
///   with alpha 1, glowForAlpha(k_glow_buckler_emitter, 1))`: an opaque lens in the shell's colour
///   that grows over the setup and blooms. From state alone, so a joined client draws a remote
///   buckler identically.
void addBucklerProjector(unbound::render3d::EntityRenderer& entity_renderer,
                         unbound::PlayerState const& state,
                         unbound::AgentPresentation const& presentation, unbound::TickPoint now,
                         unbound::WeaponAim const& aim, SDL_FColor effect_color,
                         unbound::BodyMotion const& motion);
// bucklerProjectorPalette: deleted.
```

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `animation/buckler_pose.hpp` | `//src/unbound/animation:buckler_pose` | 29 |
| `render/glow_tuning.hpp` | `//src/unbound/render:glow_tuning` | 72 |
| `render/entity_visual_tuning.hpp` (one constant deleted) | `//src/unbound/render:entity_visual_tuning` | 69 |
| `render/entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |

Expected size: 7 files (the four headers, `entity_effects.cpp`, `buckler_b_dome.sh`, the issue file deleted), two code modules (animation, render) plus the scene script, about 30 to 50 coder turns plus art rounds.

### Derived data

None: presentation only. The kernel hash, snapshot, hold tables and arm layouts are untouched (the hand geometry is read, not changed). Relation tests on the fist and the projector shell (`buckler_pose_test.cc` "projector covers the fist") stay valid, since `bucklerProjectorShell` is unchanged.

## Acceptance criteria

- `bucklerEmitter` and `k_buckler_emitter_palm_share` exist in `animation/buckler_pose.hpp` with the Doxygen above; `k_glow_buckler_emitter` in `glow_tuning.hpp`.
- `addBucklerProjector` submits one opaque sphere and no translucent hemisphere; `git grep -n 'bucklerProjectorPalette\|k_buckler_projector_alpha'` returns nothing.
- `git grep -n '26-11-14-10'` returns nothing and `docs/issues/low-26-11-14-10-decide-buckler-projector-outside-shell.md` is deleted.
- `buckler_b_dome.sh`'s header describes the emitter at 200 ms (half grown) and 400 ms (full, glowing on the knuckles) and drops the "projector covering the fist" wording.
- Shots of `buckler_b_dome.sh` (all three suits, 1280x720): at 400 ms in front, side and third views one small glowing lens in the shell colour on the left fist's knuckles and no second dome; at `look60/front` no half-orb above the shell; first person shows the lens at the fist, not a tinted bubble. The art critic judges them.

## Test contract

- `bucklerEmitter` (pure; `animation/buckler_pose_test.cc`), per suit (light, medium, heavy), with the buckler raised (`humanArmPoses` left arm while `bucklerUp`) and with a hand-built `HumanArmPose`:
  - share 0 (not up, `deployed_at` unset, at the deploy commit): `nullopt`;
  - share in (0, 1): radius equals the full radius times the share (within 1e-9 mm); centre equals the full-setup centre;
  - share 1: radius > 0 and < `bucklerProjectorRadius(suit) / 4`; the centre lies in `bucklerProjectorShell(...)`'s closed half-ball; full radius light < medium < heavy;
  - the centre lies on the line through `left_arm.wrist` along `hand_forward`, at distance `suitHand(suit).wrist_to_palm + suitHand(suit).palm_half.forward` (within 1e-6 mm);
  - translating `left_arm` by a vector translates the centre by the same vector.
  - Do not assert `k_buckler_emitter_palm_share`'s value.
- `addBucklerProjector`: if `entity_effects_test.cc` has a recording seam for `EntityRenderer` submissions, assert one opaque sphere with the effect's RGB and a positive glow at share 1, none at share 0; otherwise covered by the scene shots. Delete the test `BucklerPaletteTest.TheProjectorPaletteIsTheEffectRgbAtOnePositiveAlpha` with the function it tests.
- Smoke: `buckler_b_dome.sh` shots as above (art critic).

## Playtest steps

- P-REN-100 Buckler emitter (`./play --host`, `bots 0`, 3D, 1280x720; a loadout with the buckler in the melee slot, light then heavy; a second client or the F5 debug spectator to see yourself from outside):
  - Raise the buckler (hold melee), look level, then up to the steepest pitch.
  - Correct: a small glowing lens in the shell colour sits on the left fist and lights up as the shell rises; it reads as where the shield comes from; looking up, no second dome floats above the shell.
  - Wrong: a tinted bubble around the fist, or a second dome above the shell.
  - Over-corrected: the lens is so bright in first person that it hides the left of the view, or it flickers or blooms over the shell.

## Sequencing

1. `animation/buckler_pose.hpp`: `k_buckler_emitter_palm_share`, `BucklerEmitter`, `bucklerEmitter`. Builds alone.
2. `render/glow_tuning.hpp`: `k_glow_buckler_emitter`. Builds alone.
3. `render/entity_effects.hpp/.cpp`, `render/entity_visual_tuning.hpp`: `addBucklerProjector` draws the emitter; delete `bucklerProjectorPalette`, `k_buckler_projector_alpha` and the palette test that names it (`entity_effects_test.cc`, so the tree builds); remove the `ISSUE 26-11-14-10` link and delete the issue file.
4. `tools/scene_viewer/scenes/buckler_b_dome.sh` header text; shoot it (outside the sandbox) for the art critic.

Disjoint from PLAN-blast-yield-rename, PLAN-conc-flag-drop, PLAN-settings-menu-tabs and PLAN-spawn-zone-tint (no shared file); may run in parallel.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises: the emitter's placement follows from `HandGeometry` relations (`wrist_to_palm + b < wrist_to_palm + 2b`), no measurement needed; the look is judged by the art critic.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
