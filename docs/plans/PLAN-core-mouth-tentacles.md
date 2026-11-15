# PLAN-core-mouth-tentacles: the CORE chin beard at rest

Status: ready
Requires: nothing unmerged (`PLAN-core-head-mesh-quality` is in `main`). It does not edit the CORE helmet files, so it can run beside `PLAN-helmet-style-split`, `PLAN-round-suit-parts` and `PLAN-merc-head-brow`.
Pair: art-ultra
Backlog source: docs/backlog/improve-visual-fidelity.md "core heads: add mouth tentacles (c'thulu like, light has more of a 4 small tentacle chin beard, medium more beard and heavy a full beard of tentacles that hang down); these shall have the typical glow lines (with lower glow or not as lines but as dots in a line)" (runway piece VF-05 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: `docs/background/core.md` "Helmet. Two orb-like visor domes and a ring of small tentacle-like sensors around the chin." No `guidance/` row is touched.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

CORE heads carry a beard of mouth tentacles that grows with the suit: 4 short ones on the light, 8 on the medium, 14 long ones on the heavy that lie on the upper chest.
They are drawn with the striped tube skin the CORE arms use, at a dimmer glow, and their shape follows the head's pitch without entering the chest while the chin itself is outside it.
This plan is the beard at rest (its shape as a function of suit and head pitch); the swing with the head's motion is the plan after it.

## Decided with the developer

- Size: light 4 tentacles of about 60 mm, medium 8 of about 120 mm, heavy 14 of about 200 mm, the heavy's lying on the upper chest.
- Glow: dim continuous stripes on the existing tube skin, below `k_glow_peak_tentacle_stripe`. No dotted skin.
- Two plans: this rest beard, then the inertia follower.
- Looking down: the beard follows the chin and may sink into the chest with it. The chin entering the chest is a general animation issue with its own backlog request (`PLAN-RUNWAY-visual-fidelity.md`, "Handover"), not this plan's to solve.

Decided by the planner in the developer's absence (conventional defaults; say so if you want them changed):
- The beard is drawn wherever `addSuitBody` draws a CORE suit in the mesh model (third person, spectator, model shots, info page). It is not part of the head's debris piece and not drawn in the first-person body.
- It is skipped when a root's radius covers less than half a pixel (beyond about 5 m at 720p): 42 small draws per heavy that would show as one dark pixel.

## Scope

- In:
  - A new leaf `render/core_beard.hpp` / `.cpp`: the roots per suit, the drape rule, a table over the head pitch built once per suit, the strands at a pitch, their tube paths on a posed skeleton.
  - `addSuitBody` draws them for the mesh model of a `k_twin_domes` faction.
  - The table is built at renderer start-up, not on the first CORE agent's frame.
- Out:
  - Any swing, lag or reaction to motion (next plan).
  - Changing the head's pitch, the neck or the chin (the backlog request above).
  - A dotted glow skin; new shaders; changes to `addStripedTube` or `tube_skin`.
  - The beard on debris, in the first-person body, or on the capsule and mannequin models.
  - Collision of tentacles with each other, the arms, a held gun or the flag.

## Current state

Read at `7b2514c`.

- The head only pitches against the chest: `BodyMotion::head_pitch` in `[-k_look_neck_down_limit, k_look_neck_up_limit]`, 49 degrees down to 63 up (`unbound/kinematics/look_rig.hpp`); `animation/body_motion.hpp`: the `k_head` bone frame has the head joint as origin and the chest's axes pitched by `-head_pitch` about the chest's `right`; the `k_neck` bone keeps the chest's axes. So neck, yoke and chest are rigid in the chest's frame and the beard is a function of suit and head pitch alone.
- `SkeletonPose`, `BoneFrame {origin, right, forward, up}` (`animation/skeleton_frame.hpp`); `posedSkeleton(state, aim, now, motion, presentation)` is already called in `addSuitBody` (`render/entity_effects.cpp`).
- `addSuitBody` draws the helmet optics from `helmetOpticsDraw` for `SuitModel::k_mesh`. The first-person body is `addFirstPersonBody` (`SuitMeshScope::k_first_person_body`, no head), a different function.
- `sampleTube`, `knotSpline`, `TubeSample` (`render/tube_path.hpp`); `addStripedTube(entity_renderer, path, body_color, stripe_color, stripe_glow)` (`render/entity_effects.hpp`): one skinned tube and two end spheres, thinned by projected size, stripes off at `k_far`. The CORE thruster stalks call it with `armor_color`, `eyeOrbColor(effect_color)`, `k_glow_peak_tentacle_stripe` (0.75, `render/glow_tuning.hpp`).
- `EntityRenderer::projectedSizePx(at_mm, size_mm)` (`render/entity_renderer.hpp`).
- The drawn CORE torso: `render3d::coreSkinOutsideMm(suit, part_index, right, forward, up)` for parts with `hasAnatomy(kind)`, else `bodyPartOutsideMm(suitBody(suit)[i], ·)` (`render/core_muscle.hpp`, `unbound/modelling/suit/body_solid.hpp`); part kinds from `suitCoreBody(suit)`. The chin: `render3d::helmetStyleOutsideMm(suit, k_twin_domes, ·)`; `render3d::surfaceHit` (`render/surface_hit.hpp`).
- Renderer start-up: `buildSuitMeshUpload` in `render/renderer3d_impl.cpp` (target `//src/unbound/render:backend_3d`) builds the helmets per faction and suit.
- A CORE light already makes 655 draws per agent in the mesh model (probe `generated/probe/agent-draws-2/`); the beard adds 12 / 24 / 42 (one tube and two spheres per tentacle).
- No issue file is touched.

## Design

One module (`render`). New leaf target `//src/unbound/render:core_beard`; `entity_effects` and `backend_3d` gain one dependency each. No sim, wire, config or threading change (render thread only; the table is a function-local static, built once).

### The drape rule

All in the rest body frame `(right, forward, up)`, mm. `J` is the head joint, `down` a pitch in degrees, positive looking down (`down = -head_pitch`).

- **Torso.** `T(q)` = the smallest of the drawn skins of the `k_neck`, `k_yoke` and `k_chest` parts (the expression in "Current state"). The abdomen is never nearer than 78 mm to a tentacle (probe) and is left out.
- **Roots.** For a root `(rs, fs, ls)` of the table below: cast `surfaceHit` on the chin from `(rs helmet_half.right, head_center.forward + fs helmet_half.forward, eye_up - 600)` along `+up`, 600 mm. At a pitch the root is that point turned about `J`'s right axis with the head.
- **Direction field.** For a tube of radius `r` at `q` with preferred direction `g = unit(0.5 rs, 0.45, -1)` (down, a little forward, splayed outward): `c = T(q) - (r + 1)`; for `c >= 18` the direction is `g`; else with `n` the unit central-difference gradient of `T` (half step 0.5 mm), `w = clamp(1 - c / 18, 0, 1)`: `v = g - w min(0, g · n) n`, plus `min(2, -c / 4) n` when `c < 0`; the direction is `unit(v)` (`n` if `v` vanishes). So near the skin the tentacle turns tangent to it, and a root inside the body is led out.
- **Path.** From the root, steps of `h = L / steps` (`L = ls` times the suit's length, `steps` the smallest multiple of 8 with `h <= 2 mm`) along the field, the radius at step `s` being `r0 (1 + (k_core_beard_tip_share - 1) (s - 0.5) / steps)`; a knot after every eighth of the steps: 9 knots.
- **Table and freeze.** Per suit and root, the knots at `down = -63, -61, ..., 49` (57 entries). Walking from -63 upward, an entry is replaced by the previous entry turned rigidly with the head (2 degrees about `J`), and so is every later one, as soon as the draped knots would move more than 15 mm from the previous entry, bend more than 60 degrees between consecutive knot chords, or have a chord sum under `0.9 L`. So the beard never jumps: where the chin is deep in the chest and the field has no steady way out, the tentacle keeps its last shape and sinks with the head.
- **At a pitch.** Knots linear between the two neighbouring entries, the pitch clamped to the table's range. The left side is the right side mirrored in `right`.

Roots and sizes (engineering, in `core_beard.cpp` behind the accessors; the art coder may tune them while the API sketch's relations hold):

| Suit | Length | Root radius | Roots `(rs, fs, ls)`, right side |
|---|---|---|---|
| Light | 60 mm | 5.0 mm | (0.15, 0.85, 1.0), (0.42, 0.80, 0.85) |
| Medium | 120 mm | 5.5 mm | (0.10, 0.85, 1.0), (0.28, 0.85, 0.95), (0.44, 0.85, 0.85), (0.56, 0.76, 0.75) |
| Heavy | 200 mm | 5.5 mm | (0.08, 0.85, 1.0), (0.20, 0.85, 0.97), (0.32, 0.85, 0.94), (0.44, 0.85, 0.9), (0.54, 0.80, 0.85), (0.60, 0.72, 0.78), (0.64, 0.62, 0.7) |

`k_core_beard_tip_share` 0.4; `k_core_beard_stripe_glow` 0.45 (below `k_glow_peak_tentacle_stripe` 0.75); `k_core_beard_min_radius_px` 0.5; 3 tube samples per knot span (25 rings per tentacle).

### Drawing

In `addSuitBody`, after the helmet optics, when `model == SuitModel::k_mesh` and `factionStyle(meshes.faction).mesh.helmet == k_twin_domes`: `tubes = coreBeardTubes(skeleton, suit)`; if `coreBeardDrawn(entity_renderer.projectedSizePx(first tube's first centre, its first radius))`, one `addStripedTube(tube, armor_color, eyeOrbColor(effect_color), k_core_beard_stripe_glow)` per tube. The colours are the CORE thruster stalks'.

`buildSuitMeshUpload` calls `coreBeardStrands(suit, 0.0)` for each suit of a faction whose helmet is `k_twin_domes`, so the table is built at start-up.

### Probe results

`generated/probe/core-beard-5/` and `core-beard-6/` (BASE `7b2514c`, sanity passed, no fixes; `-6` differs from `-5` only in measuring the emerged part's clearance before the freeze). The rule and roots above, every root, every 2 degrees:

| | Light | Medium | Heavy |
|---|---|---|---|
| Root outside the chest by its radius up to (per root) | 23 to 29 degrees down | 13 to 21 | 1 to 7 |
| Within that range: least clearance of a tube sample | 2.8 mm | 2.0 | 1.6 |
| Within that range: largest knot move per 2 degrees | 4.0 mm | 4.7 | 5.4 |
| Within that range: largest bend | 21 degrees | 29 | 35 |
| Whole range: largest knot move per 2 degrees | 6.3 mm | 11.1 | 14.6 |
| Whole range: largest bend | 44 degrees | 59 | 57 |
| While draping, the part that has left the body: least clearance | 0.7 mm | 0.3 | -0.2 |
| Freeze starts at (per root; "none" = drapes to 49) | 41, none | 33, 39, none, none | 27 to 43 |
| Share of tube samples outside the body at 9 / 25 / 49 degrees down | 1.0 / 0.92 to 1.0 / 0 to 0.6 | 1.0 / 0.80 to 0.92 / 0 to 0.56 | 0.88 to 0.96 / 0.64 to 0.80 / 0 |
| Table build time (optimised build) | 9 ms | 37 ms | 95 ms |

- Linear interpolation between entries is within 0.16 mm of the rule inside the root-outside range and within 3.0 mm before the freeze.
- Two tentacles of one suit come as near as 15.7 mm (light), 0.4 mm (medium) and overlap by up to 5.1 mm (heavy, at 33 degrees down; touching at rest). Accepted: strands of a beard; the art-critic judges the look.
- Looking up 63 degrees, the light's tentacles graze 4 mm into the chin just below their roots. Accepted (hidden by the tube's own root).
- Earlier rounds, for the record: a beard rigid in the head frame is impossible at these lengths (`core-beard-2`: the heavy's chin is 5 to 26 mm above the chest at rest); a per-segment push-out fails everywhere (`core-beard-3`); the field without the freeze jumps by up to 109 mm per step at 35 to 47 degrees down (`core-beard-4`).

What this means in game: the heavy's beard is clear of the chest only while it looks level or up; from a few degrees down its roots sink with the chin, at 25 degrees about two thirds of it still shows, at 49 none. That is the developer's decision above, and it ends when the chin stops entering the chest.

### Public API sketch

`src/unbound/render/core_beard.hpp`, namespace `unbound::render`.

```cpp
/// \brief Knots per beard strand.
inline constexpr std::size_t k_core_beard_knots = 9;
/// \brief A strand's tip radius as a share of its root radius (engineering).
inline constexpr double k_core_beard_tip_share = 0.4;
/// \brief The emissive peak of a beard strand's stripes: dimmer than a tentacle arm's
///   (static_asserted below `k_glow_peak_tentacle_stripe`, render/glow_tuning.hpp).
inline constexpr float k_core_beard_stripe_glow = 0.45f;
/// \brief The beard is drawn when a root's radius covers at least this many pixels (engineering).
inline constexpr double k_core_beard_min_radius_px = 0.5;
/// \brief The table's pitch entries: `down = k_core_beard_first_down_deg + k_core_beard_step_deg
///   i` degrees for `i = 0 .. k_core_beard_entries - 1` (63 up to 49 down, the head's range).
inline constexpr int k_core_beard_first_down_deg = -63;
inline constexpr int k_core_beard_step_deg = 2;
inline constexpr int k_core_beard_entries = 57;

/// \brief One strand's root on the right half of the chin: `right_share` of `helmet_half.right`,
///   `forward_share` of `helmet_half.forward` before `head_center.forward`, and its length as a
///   share of `coreBeardLengthMm`.
struct CoreBeardRoot {
    double right_share = 0.0;
    double forward_share = 0.0;
    double length_share = 0.0;
};

/// \brief The right-side roots of `suit`'s beard, innermost first: 2 on the light, 4 on the
///   medium, 7 on the heavy; every `right_share` in (0, 1), strictly increasing; every
///   `length_share` in (0, 1], the first 1. Pure.
/// \pre `suit` valid.
[[nodiscard]] std::span<CoreBeardRoot const> coreBeardRoots(suit::SuitType suit);

/// \brief The longest strand's length (mm): strictly increasing from the light to the heavy.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardLengthMm(suit::SuitType suit);

/// \brief A strand's root radius (mm); positive, not decreasing from the light to the heavy.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardRootRadiusMm(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` (mm, rest pose) lies outside the torso
///   the beard drapes over: the smallest of the drawn skins of `suit`'s `k_neck`, `k_yoke` and
///   `k_chest` parts (`render3d::coreSkinOutsideMm` for a part with anatomy, else
///   `bodyPartOutsideMm` of the `suitBody` part). Negative inside. Pure.
/// \pre `suit` valid.
[[nodiscard]] double coreBeardTorsoOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

/// \brief One strand: its knots root first (rest body frame `(right, forward, up)`, mm, with the
///   head pitched about the head joint and neck, yoke and chest at rest) and its radii.
struct CoreBeardStrand {
    std::array<Vec3<double>, k_core_beard_knots> knots_mm{};
    double root_radius_mm = 0.0;
    double tip_radius_mm = 0.0;
};

/// \brief `suit`'s beard at `head_pitch_rad` (positive looking up, as `BodyMotion::head_pitch`),
///   clamped to `[-49, 63]` degrees: the right-side strands in `coreBeardRoots` order, then
///   their mirror images in `right` in the same order. Deterministic; the per-suit table is built
///   on the first call for that suit (about 0.1 s for the heavy) and kept.
/// \pre `suit` valid; `head_pitch_rad` finite.
/// \detail Built by the drape rule: a table entry per pitch of `k_core_beard_*`, each strand
///   integrated from its root through a direction field that turns tangent to
///   `coreBeardTorsoOutsideMm` within 18 mm of it, frozen (carried rigidly with the head from the
///   previous entry) from the first entry, walking from looking up to looking down, where it
///   would move a knot more than 15 mm, bend more than 60 degrees or fold; between entries the
///   knots are linear in the pitch. Held for every suit, strand and pitch in range:
///   - Root: `knots_mm[0]` is the strand's chin point (`surfaceHit` of
///     `render3d::helmetStyleOutsideMm(suit, k_twin_domes, ·)` from below at the root's shares)
///     turned about the head joint's right axis by the pitch; so it moves rigidly with the head.
///   - Radii: `root_radius_mm == coreBeardRootRadiusMm(suit)`, `tip_radius_mm ==
///     k_core_beard_tip_share * root_radius_mm`.
///   - Length: the sum of the knot chords lies in `[0.9 L - 1, L + 1e-6]`, `L = length_share *
///     coreBeardLengthMm(suit)`.
///   - Mirror: strand `n + k` is strand `k` with every `right` negated (`n` the root count).
///   - Smooth: at a table pitch, consecutive knot chords turn at most 60 degrees.
///   - Continuous: between two pitches 1 degree apart no knot moves more than 8 mm.
///   - Clear: at a pitch where `coreBeardTorsoOutsideMm` at `knots_mm[0]` is at least
///     `root_radius_mm`, every sample of `coreBeardTube` from the third on lies outside the torso
///     by its radius (`coreBeardTorsoOutsideMm(center) >= radius_mm`). This holds at `head_pitch
///     >= 0` (level and looking up) on every suit. At deeper down pitches the root is inside the
///     chest and nothing is promised about clearance.
[[nodiscard]] std::vector<CoreBeardStrand> coreBeardStrands(suit::SuitType suit,
                                                            double head_pitch_rad);

/// \brief `strand` as a tube path: `sampleTube(knotSpline(knots_mm), 3, root_radius_mm,
///   tip_radius_mm)`, 25 samples, in the frame of the knots. Pure.
[[nodiscard]] std::vector<TubeSample> coreBeardTube(CoreBeardStrand const& strand);

/// \brief `suit`'s beard on `pose`, world mm: with `C = pose.bones[k_chest]`, `H =
///   pose.bones[k_head]`, the head pitch `p = atan2(H.forward · C.up, H.forward · C.forward)` and
///   `j` the head joint of `suitSkeleton(suit)`: each strand of `coreBeardStrands(suit, p)` with
///   every knot `k` mapped to `H.origin + C.right (k.right - j.right) + C.forward (k.forward -
///   j.forward) + C.up (k.up - j.up)`, then `coreBeardTube` of it. One path per strand, in strand
///   order. For the rest pose (`C` and `H` at their rest frames) the paths equal
///   `coreBeardTube(coreBeardStrands(suit, 0)[i])`. A rigid motion of `pose` moves every sample by
///   that motion.
/// \pre `suit` valid; `pose`'s chest and head frames orthonormal.
[[nodiscard]] std::vector<std::vector<TubeSample>> coreBeardTubes(SkeletonPose const& pose,
                                                                  suit::SuitType suit);

/// \brief Whether the beard is drawn at a projected root radius of `root_radius_px`:
///   `root_radius_px >= k_core_beard_min_radius_px`; true for infinity (an unset detail scale).
[[nodiscard]] constexpr bool coreBeardDrawn(double root_radius_px) {
    return !(root_radius_px < k_core_beard_min_radius_px);
}
```

`addSuitBody`'s Doxygen (`render/entity_effects.hpp`) gains: "`k_mesh` on a faction whose helmet is `k_twin_domes` then draws the beard: when `coreBeardDrawn(projectedSizePx(c, r))` for the first sample (`c`, `r`) of the first path of `coreBeardTubes(posedSkeleton(...), suit)`, one `addStripedTube(path, armor_color, eyeOrbColor(effect_color), k_core_beard_stripe_glow)` per path. No other model and no other helmet style draws a beard."

### Blast radius

| Header | Target | Dependents | Change |
|---|---|---|---|
| `core_beard.hpp` | `//src/unbound/render:core_beard` (new) | 2 (`entity_effects`, `backend_3d`) | new leaf |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 22 | one Doxygen paragraph, no signature |
| `glow_tuning.hpp` | `//src/unbound/render:glow_tuning` | 68 | not edited (the beard's glow lives in the leaf) |

BUILD: `cc_library core_beard` (`srcs` `core_beard.cpp`, `hdrs` `core_beard.hpp`; deps `:core_muscle`, `:faction_style`, `:glow_tuning`, `:helmet_style_mesh`, `:surface_hit`, `:tube_path`, `//src/unbound/animation:skeleton_frame`, `//unbound/common:suit`, `//unbound/common:vec3`, `//unbound/kinematics:look_rig`, `//unbound/modelling:anatomy`, `//unbound/modelling:body_solid`, `//unbound/modelling:suit`; trim to what the code includes).
`scripts/dependency_rules.txt` gains: `render:core_beard -> common`, `-> modelling`, `-> kinematics`, `-> animation`, `-> render:core_muscle`, `-> render:faction_style`, `-> render:glow_tuning`, `-> render:helmet_style_mesh`, `-> render:surface_hit`, `-> render:tube_path`; `render:entity_effects -> render:core_beard`; `render:backend_3d -> render:core_beard` (one line each, in the file's format; only the edges the code has).

Expected size: 2 new files, 5 changed (`entity_effects.hpp`, `entity_effects.cpp`, `renderer3d_impl.cpp`, `render/BUILD.bazel`, `scripts/dependency_rules.txt`), one module, about 70 coder turns including picture rounds.

### Derived data

- None in the sim: no state, layout, hold table, map or wire value changes.
- Start-up time grows by about 0.14 s when a CORE faction's meshes are built (probe, optimised build).
- Draw counts per CORE agent in the mesh model grow by 12 / 24 / 42; tests or probes that pin `addSuitBody`'s draw count for CORE (the tester checks `entity_effects` tests) follow the new rule.

## Acceptance criteria

1. `render/core_beard.hpp` exists with the declarations and Doxygen of the sketch; `core_beard` is a leaf target with the listed dependents only.
2. For the light, the medium and the heavy, `coreBeardStrands` keeps every "Held" relation of its Doxygen over the whole pitch range, with 4, 8 and 14 strands.
3. `addSuitBody` draws the beard only for `SuitModel::k_mesh` on a `k_twin_domes` faction, through `coreBeardTubes` and `addStripedTube` with `k_core_beard_stripe_glow`; `addFirstPersonBody`, the capsule and the mannequin model draw none; MERC and DEEP draw none.
4. `buildSuitMeshUpload` builds the table of each suit for a `k_twin_domes` faction (a call of `coreBeardStrands` there).
5. `scripts/dependency_rules.txt` holds a line for every new edge and no unused one; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
6. Scene pictures of each CORE suit's head looking level, 30 degrees up and 30 degrees down are under `generated/sv/` and the art-critic's verdict on them is in the review: the beard reads as growing from the chin, the heavy's lies on the chest, the stripes are visibly dimmer than the arm tentacles'.
7. `tools/run_tests.sh` passes.

## Test contract

`coreBeardRoots`, `coreBeardLengthMm`, `coreBeardRootRadiusMm`: the documented orderings and counts per suit (counts 2, 4, 7 are the contract: the draft's "4 small tentacles" and its growth).

`coreBeardTorsoOutsideMm`: negative at the chest's centre, positive 500 mm in front of it; equals the smaller of the public part functions at sampled points near the yoke.

`coreBeardStrands(suit, pitch)`, each suit:
- Pitch classes: looking up (10, 40, 63 degrees), level (0), down inside the root-outside range (the tester finds it per strand from `knots_mm[0]`), deep down (30, 49), beyond the range on both sides (clamped: equal to the limit's result), a pitch between two table entries.
- Per class the "Held" relations: root on the pitched chin (`helmetStyleOutsideMm` of the un-pitched root within 0.05 mm of 0), radii, length bounds, mirror, the bend bound at table pitches, the 8 mm per degree bound between neighbouring degrees across the whole range, clearance where the root is outside (and at every `head_pitch >= 0`).
- Determinism: two calls give equal results.
- Precondition: a non-finite pitch is undefined; not tested.

`coreBeardTube`: 25 samples, first on the first knot, last on the last, radii from root to tip, as `sampleTube` documents.

`coreBeardTubes(pose, suit)`: rest pose equals the body-frame tubes at pitch 0; a head frame pitched by a known angle against the chest gives the strands of that pitch mapped by the chest's axes; translating and rotating the whole pose moves every sample by the same motion; strand count per suit.

`coreBeardDrawn`: below, at and above the threshold (0.4999, 0.5, 0.5001), 0, infinity.

Smoke: build the posed skeleton of a standing CORE heavy looking level through `posedSkeleton`, take `coreBeardTubes`, and assert 14 paths whose samples from the third on are outside the torso (after mapping back to the rest frame) and below the chin.

Must not be tested: the root shares, lengths, radii and glow as literals; the field's constants (18 mm, 0.45, the splay); at which pitch a strand freezes; the table's internals; clearance at pitches where the root is inside the chest; distances between strands.

## Playtest steps

- **P-REN-85 CORE beard.** Mesh model, armour on. Spectate a CORE light, medium and heavy from 1.5 m in front and from the side; have each look level, fully up and fully down; then watch one from 10 m.
  - Correct: 4 / 8 / 14 tentacles growing from the chin's front edge; the light's hang free, the heavy's lie on the upper chest; dim stripes in the player colour, clearly dimmer than the arm tentacles; looking up the beard lifts off the chest and hangs; looking down it stays on the chest and sinks with the chin without popping; no beard in the own first-person view; at 10 m it is gone or a dark smudge.
  - Wrong: a tentacle passes through the chest while the chin is clear of it; a tentacle jumps or flips as the head turns slowly; the beard floats off the chin.
  - Over-corrected: the beard reads brighter than the eyes, or hides the chest's muscles on the medium.

## Sequencing

Each step builds on its own.

1. `core_beard.hpp` / `.cpp`, the `core_beard` target, its `scripts/dependency_rules.txt` lines. Nothing uses it yet.
2. `entity_effects.cpp` / `.hpp` and `BUILD.bazel`: the draw in `addSuitBody`, the Doxygen paragraph, the `entity_effects -> core_beard` line.
3. `renderer3d_impl.cpp`: the start-up call, the `backend_3d -> core_beard` line.
4. Picture rounds on the three CORE heads; tune roots, lengths, radii and glow within the relations.

Parallel: disjoint from the helmet plans. `PLAN-mesh-quality-key` also edits `renderer3d_impl.cpp` (`buildSuitMeshUpload` gains a quality parameter); whichever merges second resolves a one-line conflict.

## Out of scope / follow-ups

- The swing plan (runway decision 8): a render-side follower per agent that offsets these rest strands; it must keep the "Clear" relation.
- The backlog request "Head sinks into the chest when looking down" (`PLAN-RUNWAY-visual-fidelity.md`, "Handover"): once the chin stays outside, the root-outside range covers the whole pitch range and the freeze no longer triggers.
- Whether the heavy's beard should show on the own chest in first person.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes `core-beard-5`, `-6`) and the promises were recomputed from them: 8 mm per degree against 14.6 mm per 2 degrees; clearance at `head_pitch >= 0` against root-outside limits of 1 degree down or more on every root; length floor `0.9 L` is the freeze rule's own.
- [x] "Current state" is cited from the headers named, read at `7b2514c`.
- [x] The geometric premise carries probes with passed sanity lines and no fixes. Not established: the look; the build time in a debug build; that linear interpolation keeps the 60 degree bend between table pitches (promised at table pitches only); the "Clear" relation at pitches between table entries (the probe checked table pitches and the interpolation error, 0.16 mm against 1.6 mm of clearance).
- [x] P-REN-85 is free (P-REN-83 and 84 are taken by plans not yet merged); no issue ID is named; no scene script is specified; no "with tests" in coder steps.
- [x] New edges are listed; `core_muscle -> animation` already exists, so a render leaf may read `animation`; no include cycle.
- [x] Blast radius filled in; no widely included header is edited; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (render only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
