# PLAN-female-body-meshes: breast, glute and hip forms and the female undersuit

Status: ready
Pair: normal (geometry contracts over a refactor of `buildSuitMeshes`' base pass; nothing is drawn yet, so no art pair)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-3b).
Concept sources: none (`guidance/` has no row on body shape).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` with `PLAN-female-body-data` (FB-3a) merged: this plan reads `genderProportions`, `genderCoreBody`, `genderBody` (`//unbound/modelling:female_body`).

## Goal

Build the female undersuit, the mesh model's skin under the armour: the FB-3a body with breasts on the chest and egg-shaped glutes and a hip flare on the pelvis, in the shapes the developer picked.
FB-3c draws it; this plan delivers the forms, the female anatomy host and the female base meshes of every mesh style, and keeps every male mesh unchanged.

## Scope

- In:
  - New render leaf `src/unbound/render/female_form.hpp/.cpp` (`//src/unbound/render:female_form`): the bust, glute and hip-flare forms, their solids and bounds.
  - `unbound/modelling/suit/anatomy.hpp/.cpp`: `anatomyHost` and `undersuitOutsideMm` for a gender.
  - `src/unbound/render/anatomy_mesh.hpp/.cpp`: `undersuitCellMm` and `buildUndersuitPartMesh` for a gender; the female chest carries the breasts, the female pelvis the glutes and flare.
  - `src/unbound/render/suit_mesh.hpp/.cpp`: `anatomyBaseMeshes(suit, gender, style)`, the base pass of `buildSuitMeshes` for the anatomy parts, which `buildSuitMeshes` now calls with `k_male`.
- Out:
  - The mannequin, the mesh tables, `RenderAgent`, the scene viewer: FB-3c.
  - Armour over the female forms (FB-5 … FB-7). The CORE grown skin stays male for both genders until FB-7.
  - A female support-arm pose (FB-8 in the runway).
  - A female thruster clearance table: the developer accepted the flames through the glute edge.

## Current state

- `unbound/modelling/suit/anatomy.hpp` (`//unbound/modelling:anatomy`, 96 dependents):
  - `hasAnatomy(kind)`: true for neck, yoke, chest, abdomen, pelvis, upper arm, forearm, thigh, shin; 13 parts per suit.
  - `anatomyHost(suit, i)`: the core part, with the neck end radius clamped to `helmet_half.right * 7 / 10` and the pelvis bottom taper clamped to `hip_half_width`.
  - `undersuitOutsideMm(suit, i, r, f, u)`.
- `src/unbound/render/anatomy_mesh.hpp` (`:anatomy_mesh`, 58 dependents):
  - `undersuitCellMm(suit, i) = mannequinCellMm(anatomyHost(suit, i))`.
  - `buildUndersuitPartMesh(suit, i)`: surface nets in the bone's rest frame. The pelvis is `smin(host, seatJoinOutsideMm(suit, ·), k_seat_blend_mm)` over the drawn bounds joined with `seatJoinBounds(suit)`; the yoke is `smin(host, neckFormOutsideMm(suit, ·), k_neck_fillet_blend_mm)`.
  - `k_undersuit_suit_triangle_max = 60000`.
- `src/unbound/render/seat_form.hpp` (`:seat_form`, 61 dependents):
  - The male glute `seatForm(suit)`, `seatJoinOutsideMm` (the fillet toward the hip ball, `k_seat_hip_blend_mm` 24), `SeatBounds`, `k_seat_clear_mm` 15, `k_seat_column_overlap_mm` 13.
  - Rest tests in `seat_form_test.cc` against `suitThrusters`, `armLayoutStowsAt` and (in suit_mesh tests) the exhaust columns.
- `src/unbound/render/suit_mesh.cpp` `buildSuitMeshes(suit, style, quality)`, lines 2838–2966 on `feature/female`, builds each anatomy base in four passes, then mirrors every right part to the left (`mirroredPart`):
  1. Per right or centre part: `grown ? buildCoreSkinPartMesh(suit, i) : buildUndersuitPartMesh(suit, i)`, then, when `skinOnSuit(style.skin, layout.scale_mail) && scaleMailCovers(kind)`, the mail tone `mailTone(k_undersuit, mailAxis(part, joint))`, `bakeSkinRing`, and on the grown forearm `clearSkinPastEnd`.
  2. `join_kinds` (`joinSkinChain`) over neck … pelvis, and over thigh and shin when not grown.
  3. `planeMapSkin` over the torso kinds and the upper arm, with the anvil box on the chest.
  4. The mirroring of the right parts to the left.
- Probe timings (`probes/female-build-1/output.txt`, BASE `5ffefa16c`, `-c opt`): one suit's 13 undersuit meshes take 108–141 ms, and the full `buildSuitMeshes` per style 0.33–7.3 s. A female base pass per style costs about one undersuit set.

## Design

### The forms (`female_form`, namespace `unbound::render3d`, pure, standard library and the suit tables)

All in the body frame `(right, forward, up)` at rest, mm, `double`. The right form is given; the left is its mirror in `right`.
They are built from the FB-3a female proportions `p = genderProportions(suit, k_female)` and the female core body `C = genderCoreBody(suit, k_female)`:
- `t = thigh_radius.start` (equal to the male value).
- `T = round(1.07 t)`, `femaleHipRadiusMm`: light 79, medium 92, heavy 116.
- `H` = the centre `a` of the right `k_hip_joint` part of `C`.
- `P` = the rear face of the `k_backpack` part of `C`: `a.forward - half_extents.forward`.

An **egg** `EggForm {center, radii (right, forward, up), radius_down}` is an ellipsoid whose vertical semi-axis is `radii.up` above the centre and `radius_down` below. Its value is `eggFormOutsideMm(e, r, f, u) = (|q| - 1) * m`, with `q = ((|r| - c.right)/radii.right, (f - c.forward)/radii.forward, (u - c.up)/(u >= c.up ? radii.up : radius_down))` and `m` the smallest of the four semi-axes. It is negative inside, zero on the surface, even in `right`, and never above the Euclidean distance outside.

| form | centre | radii (right, forward, up), down |
|---|---|---|
| glute | `(0.5 (H.right + 0.9 × 0.95 T), P + 5 + T, H.up − 0.1 T)` | `(0.95 T, T, T)`, `1.15 T` |
| hip flare | `(1.05 (hip_half_width + T) − 0.6 T, H.forward − 0.15 T, H.up − 0.3 T)` | `(0.6 T, 0.75 T, 1.4 T)`, `1.4 T` |
| bust | `(0.42 chest.top_half_right, F − 0.2 S, U)` | `(0.8 S, 0.75 S, 0.85 S)`, `0.85 S` |

For the bust:
- `S = share × stature`, the share 0.0475 / 0.055 / 0.0625 for light / medium / heavy: S = 83.6, 105.6, 130.0 mm.
- `U = round(chest_joint_up + 0.35 (shoulder_up − chest_joint_up))`.
- `F = torsoHalfForwardAt(p, U)`.
- The apex `F + 0.55 S` lies 0.55 S in front of the chest's front.

Solids built from the forms:
- **Female seat:** `smin(glute, flare, 30)`. **Female seat join:** the female seat filled out toward the hip ball, exactly as `seatJoinOutsideMm` does with the male glute (`k_seat_hip_blend_mm`, ball radius `min(hip_joint_radius, t)` of `C`).
- **Female pelvis undersuit:** `smin(host, female seat join, k_female_seat_blend_mm = 40)`.
- **Female chest undersuit:** `smin(host, bust, 0.4 S)`.
- The yoke keeps the male neck form (`neckFormOutsideMm(suit, ·)`); the female neck is thinner under it, which the art critic judges in FB-3c.

The probe numbers below come from `probes/female-clear-1/output.txt`, BASE `5ffefa16c`. With these rules the forms equal the probe's `FORM` lines exactly:
- light glute centre (76.3, −55.0, 947.1), radii (75.0, 79, 79), down 90.8;
- light flare centre 124.8;
- light bust centre (67.6, 82.3, 1268), radii (66.9, 62.7, 71.1).
The look the developer approved is `final` in `probes/female-clear-1/female_look4_*.png`.

**Measured contacts, accepted by the developer** (probes `female-clear-1`, `female-clear-2`; contract poses as `weapon_clearance_test`: every suit, carrier, weapon, yaw 0 and 125, every contract pitch):

| pair | light | medium | heavy | status |
|---|---|---|---|---|
| held weapon into bust, glute, flare | 0 | 0 | 0 | none |
| left upper arm into bust (male core arm / drawn arm) | 42 / 52 mm | 42 / 62 mm | 64 / 94 mm | accepted first-pass clipping; female support-arm pose is runway FB-8 |
| rest exhaust column into glute | 25.8 mm | 25.2 mm | 25.0 mm | accepted (developer) |
| rest exhaust column into flare | 23.5 mm | 23.8 mm | 25.1 mm | accepted (developer) |
| glute to nearest orb at rest | 0.1 mm clear | 5.9 mm clear | 10.5 mm clear | no contact |
| glute / flare to nearest stow at rest | 33.5 / 85.8 mm | 42.1 / 107.7 mm | 29.9 / 123.6 mm | clear |

The female arms are 10 % thinner than the male arms the probe posed, so the arm depths are upper bounds.

### Gender overloads (anatomy, anatomy_mesh)

Each existing function gets an overload with `Gender gender` after `suit`. The old signature stays and is `(suit, Gender::k_male, …)` exactly, so no existing caller changes.
- **Female host:** the part of `genderCoreBody(suit, k_female)` with the same two clamps on the female proportions.
- **Female undersuit bounds:** the female drawn part `genderBody(suit, k_female)[i]` joined with `bustBounds(suit)` on the chest and `femaleSeatJoinBounds(suit)` on the pelvis, then grown by two cells as today.
- **Female budget:** a female suit's 13 undersuit meshes together stay within `k_female_undersuit_suit_triangle_max = 90000`. This is an engineering choice: the male budget plus room for two breasts, two glutes and two flares, estimated from their surface area at the undersuit cell. The male undersuit measures 44.6k–47.7k triangles.

### The base pass (`suit_mesh`)

`anatomyBaseMeshes(suit, gender, style)` is passes 1–3 above, applied to the anatomy parts only, followed by the mirroring of those parts.
- **Not grown:** it reads `buildUndersuitPartMesh(suit, gender, i)` and the parts of `genderCoreBody(suit, gender)`, which have the same `a`, `b` and bone as the male parts, so `mailAxis` is unchanged.
- **Grown:** it ignores `gender` and returns the male core skin.

`buildSuitMeshes` replaces its own passes 1–3 for anatomy parts with `anatomyBaseMeshes(suit, k_male, style)`. Its output stays identical, which the test contract checks.

### Dependencies

- New `cc_library` `female_form`:
  - `srcs = ["female_form.cpp"]`, `hdrs = ["female_form.hpp"]`;
  - deps `:seat_form`, `//unbound/modelling:female_body`, `//unbound/modelling:suit`, `//unbound/common:gender`, `//unbound/common:suit`, `//unbound/common:units`;
  - public visibility.
- `:anatomy_mesh` gains `:female_form`, `//unbound/common:gender` and `//unbound/modelling:female_body`.
- `:suit_mesh` gains `//unbound/common:gender` and `//unbound/modelling:female_body`.
- `//unbound/modelling:anatomy` gains `:female_body` and `//unbound/common:gender`.
- `scripts/dependency_rules.txt` gains, in the anatomy block:
  - `render:female_form -> modelling`;
  - `render:female_form -> render:seat_form`;
  - `render:anatomy_mesh -> render:female_form`.

### Public API sketch

```cpp
// src/unbound/render/female_form.hpp
namespace unbound::render3d {

/// \brief One mirrored egg form, the right one, body frame at rest (mm): an ellipsoid with
///   semi-axes `radii` (right, forward, up) whose vertical semi-axis below the centre is
///   `radius_down` instead of `radii[2]`. The left form is its mirror in `right`.
struct EggForm {
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
    double radius_down = 0.0;
};

/// \brief The breast size of a suit as a share of its stature (light, medium, heavy).
inline constexpr std::array<double, 3> k_bust_stature_share = {0.0475, 0.055, 0.0625};
/// \brief The female hip radius as a share of the thigh's start radius: the glutes and the flare
///   size themselves from it.
inline constexpr double k_female_hip_share = 1.07;
/// \brief How far (mm) a glute's rearmost point lies in front of the pack's rear face.
inline constexpr double k_glute_pack_inset_mm = 5.0;
/// \brief How much (share) the hip flare widens the outer hip `hip_half_width + T`.
inline constexpr double k_flare_hip_share = 0.05;
/// \brief The smooth-union width (mm) joining the flare to the glute.
inline constexpr double k_flare_blend_mm = 30.0;
/// \brief The smooth-union width (mm) joining the female seat to the pelvis undersuit.
inline constexpr double k_female_seat_blend_mm = 40.0;
/// \brief The bust's smooth-union width with the chest as a share of the bust size `S`.
inline constexpr double k_bust_blend_share = 0.4;
/// \brief How deep (mm) a glute or flare surface point may lie inside a firable rest exhaust column
///   (`exhaustCarveMm` over `suitExhaustRays`): the accepted overlap, above the deepest measured
///   (25.8 mm, the light glute).
inline constexpr double k_female_seat_column_overlap_mm = 27.0;

/// \brief `T = round(k_female_hip_share * thigh_radius.start)` of `suit`'s female proportions (mm).
/// \pre `suit` valid.
[[nodiscard]] double femaleHipRadiusMm(suit::SuitType suit);

/// \brief How far body-frame point `(right, forward, up)` lies outside both mirrored eggs of
///   `form`: `(|q| - 1) m`, `q = ((|right| - c[0]) / radii[0], (forward - c[1]) / radii[1], (up -
///   c[2]) / (up >= c[2] ? radii[2] : radius_down))`, `m` the smallest of the four semi-axes.
///   Negative inside, zero on the surface, even in `right`, never above the Euclidean distance to
///   the surface from outside. Pure.
/// \pre every semi-axis > 0; `center[0] >= 0`; finite point.
[[nodiscard]] double eggFormOutsideMm(EggForm const& form, double right, double forward, double up);

/// \brief The right breast of `suit`'s female body: with `p = genderProportions(suit, k_female)`,
///   `S = k_bust_stature_share[suit] * stature`, `U = round(chest_joint_up + 0.35 (shoulder_up -
///   chest_joint_up))`, `F = torsoHalfForwardAt(p, U)`: centre `(0.42 chest.top_half_right, F -
///   0.2 S, U)`, radii `(0.8 S, 0.75 S, 0.85 S)`, `radius_down = 0.85 S`. Pure.
/// \pre `suit` valid.
/// \detail Its apex `F + 0.55 S` lies in front of the chest; size and apex grow from light to heavy.
[[nodiscard]] EggForm bustForm(suit::SuitType suit);

/// \brief `k_bust_blend_share * S` of `bustForm(suit)` (mm).
/// \pre `suit` valid.
[[nodiscard]] double bustBlendMm(suit::SuitType suit);

/// \brief The right female glute: with `T = femaleHipRadiusMm(suit)`, `H` the centre of the right
///   `k_hip_joint` of `genderCoreBody(suit, k_female)` and `P` the rear face (`a.forward -
///   half_extents.forward`) of its `k_backpack`: centre `(0.5 (H.right + 0.9 * 0.95 T), P +
///   k_glute_pack_inset_mm + T, H.up - 0.1 T)`, radii `(0.95 T, T, T)`, `radius_down = 1.15 T`.
///   Pure.
/// \pre `suit` valid.
/// \detail Its rearmost point lies exactly `k_glute_pack_inset_mm` in front of the pack's rear
///   face; the two cheeks overlap at `right = 0` (centre right below the half width); round on
///   top, longer below (`radius_down > radii[2]`).
[[nodiscard]] EggForm femaleGluteForm(suit::SuitType suit);

/// \brief The right hip flare: with `T`, `H` as `femaleGluteForm` and `w = hip_half_width`: outer
///   edge `o = (1 + k_flare_hip_share)(w + T)`; centre `(o - 0.6 T, H.forward - 0.15 T, H.up -
///   0.3 T)`, radii `(0.6 T, 0.75 T, 1.4 T)`, `radius_down = 1.4 T`. Pure.
/// \pre `suit` valid.
/// \detail Its outermost point `o` lies `k_flare_hip_share` beyond `w + T`.
[[nodiscard]] EggForm hipFlareForm(suit::SuitType suit);

/// \brief Value (mm, negative inside) of the female seat: `smin(eggFormOutsideMm(glute, ·),
///   eggFormOutsideMm(flare, ·), k_flare_blend_mm)` with `smin(f, g, k) = min(f, g) - max(k -
///   |f - g|, 0)^2 / (4k)`. Even in `right`; never above either egg's value. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double femaleSeatOutsideMm(suit::SuitType suit, double right, double forward,
                                         double up);

/// \brief The female seat filled out toward the hip ball: `seatJoinOutsideMm`'s rule
///   (render/seat_form.hpp) with `S = femaleSeatOutsideMm(suit, ·)` and the hip ball of
///   `genderCoreBody(suit, k_female)` (`b = min(hip_joint_radius, thigh start radius)`). Never above
///   `femaleSeatOutsideMm`; equal to it where `|S - B| >= k_seat_hip_blend_mm`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double femaleSeatJoinOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

/// \brief The axis-aligned box holding every point where `femaleSeatJoinOutsideMm(suit, ·) <= 0`
///   or `smin` of it with any solid by `k_female_seat_blend_mm` can be negative outside that
///   solid: both glutes and both flares (centre plus and minus each semi-axis, `radius_down`
///   below) joined, grown by 30 mm on every side. Symmetric in `right`. Pure.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds femaleSeatJoinBounds(suit::SuitType suit);

/// \brief As `femaleSeatJoinBounds` for both breasts of `bustForm(suit)`, grown by 30 mm. Pure.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds bustBounds(suit::SuitType suit);

}  // namespace unbound::render3d

// unbound/modelling/suit/anatomy.hpp (additions)
/// \brief As `anatomyHost(suit, part_index)` on the body of `gender`: the part of
///   `genderCoreBody(suit, gender)`, the neck's end radius clamped to `min(neck end radius,
///   helmet_half.right * k_neck_end_numerator / k_neck_end_denominator)` and the pelvis's bottom
///   taper to `min(bottom, hip_half_width)`, both on `genderProportions(suit, gender)`.
///   `anatomyHost(suit, k_male, i) == anatomyHost(suit, i)`. Never larger than the gender's core
///   part. Pure.
/// \pre `suit` valid; `gender` declared; `part_index < k_body_part_max`.
[[nodiscard]] BodyPart anatomyHost(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief `bodyPartOutsideMm(anatomyHost(suit, gender, part_index), ·)`. Every point with a
///   negative value lies inside or on `genderBody(suit, gender)[part_index]`. Pure.
/// \pre as `anatomyHost`; `hasAnatomy` of the part's kind.
[[nodiscard]] double undersuitOutsideMm(suit::SuitType suit, Gender gender,
                                        std::size_t part_index, double right, double forward,
                                        double up);

// src/unbound/render/anatomy_mesh.hpp (additions)
/// \brief The female undersuit's triangle budget: a female suit's 13 undersuit meshes
///   (`buildUndersuitPartMesh(suit, k_female, i)` over every `hasAnatomy` part) together have at
///   most this many triangles, on every suit.
inline constexpr std::size_t k_female_undersuit_suit_triangle_max = 90000;

/// \brief `mannequinCellMm(anatomyHost(suit, gender, part_index))`. Pure.
/// \pre `suit` valid; `hasAnatomy(genderCoreBody(suit, gender)[part_index].kind)`.
[[nodiscard]] double undersuitCellMm(suit::SuitType suit, Gender gender, std::size_t part_index);

/// \brief Part `part_index`'s undersuit for `gender`, in the frame and with the guarantees of
///   `buildUndersuitPartMesh(suit, part_index)` (closed, non-empty, deterministic, every vertex
///   within one cell of the meshed solid, every vertex `k_undersuit`), over
///   `undersuitOutsideMm(suit, gender, ·)` and the bounds of `genderBody(suit, gender)[part_index]`.
///   `k_male`: exactly `buildUndersuitPartMesh(suit, part_index)`. `k_female`: the yoke as the
///   male rule (the male neck form); the pelvis `smin(host, femaleSeatJoinOutsideMm(suit, ·),
///   k_female_seat_blend_mm)` over the bounds joined with `femaleSeatJoinBounds(suit)`; the chest
///   `smin(host, eggFormOutsideMm(bustForm(suit), ·), bustBlendMm(suit))` over the bounds joined
///   with `bustBounds(suit)`; every other part the plain host.
/// \pre as `undersuitCellMm(suit, gender, part_index)`.
[[nodiscard]] EntityMeshData buildUndersuitPartMesh(suit::SuitType suit, Gender gender,
                                                    std::size_t part_index);

// src/unbound/render/suit_mesh.hpp (addition)
/// \brief The base layer of every anatomy part of `suit`'s body of `gender` in mesh style `style`,
///   in part order; entry `i` is empty unless `hasAnatomy(suitCoreBody(suit)[i].kind)`. Not grown
///   (`style.armour != k_grown_muscle`): `buildUndersuitPartMesh(suit, gender, i)` per right or
///   centre part, then, when the style's skin is on the suit and the kind is mail covered, the
///   mail tone, the skin ring, the skin chains (neck to pelvis, thigh to shin) and the plane
///   mapping exactly as `buildSuitMeshes` does them, then each left part the mirrored right
///   (`mirroredPart`). Grown: the male core skin as `buildSuitMeshes` builds it, for either
///   gender (the female grown skin is the CORE armour plan's). Deterministic.
/// \pre `suit` valid; `gender` declared; every field of `style` declared.
/// \detail `buildSuitMeshes(suit, style, quality)[i].base` equals `anatomyBaseMeshes(suit,
///   k_male, style)[i]` for every anatomy part `i` and every `quality`.
[[nodiscard]] std::array<EntityMeshData, k_body_part_max> anatomyBaseMeshes(
    suit::SuitType suit, Gender gender, render::SuitMeshStyle const& style);
```

### Blast radius

| changed header | target | dependents |
|---|---|---|
| `unbound/modelling/suit/anatomy.hpp` | `//unbound/modelling:anatomy` | 96 |
| `src/unbound/render/anatomy_mesh.hpp` | `:anatomy_mesh` | 58 |
| `src/unbound/render/suit_mesh.hpp` | `:suit_mesh` | 47 |
| new `female_form.hpp` | `:female_form` | 0 |

Additions only; no existing declaration changes, so no caller edits.
Files changed by the coder (12):
- `female_form.hpp`, `female_form.cpp`;
- `anatomy.hpp`, `anatomy.cpp`, `unbound/modelling/BUILD.bazel`;
- `anatomy_mesh.hpp`, `anatomy_mesh.cpp`;
- `suit_mesh.hpp`, `suit_mesh.cpp`;
- `src/unbound/render/BUILD.bazel`, `scripts/dependency_rules.txt`, and the `seat_form` BUILD visibility if needed.
Two modules plus the rules file; about 80–110 coder turns.

### Derived data

None for the simulation (render and modelling presentation only; no sim target depends on `:anatomy`'s new deps): kernel hashes, snapshot version and hold tables are untouched. Male meshes are unchanged (asserted).

## Acceptance criteria

- `female_form.hpp/.cpp` exist with the API above, and the three forms follow the stated rules on every suit.
- `buildSuitMeshes` reads its anatomy bases from `anatomyBaseMeshes(suit, Gender::k_male, style)`, and its output is unchanged. The existing suit-mesh, anatomy and seat-form tests pass unedited.
- Every old signature (`anatomyHost(suit, i)`, `undersuitOutsideMm(suit, i, …)`, `undersuitCellMm(suit, i)`, `buildUndersuitPartMesh(suit, i)`) remains and equals the `k_male` overload.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `tools/run_tests.sh` pass.

## Test contract

`female_form_test.cc` (render; deps as `seat_form_test` plus `:female_form`, `//unbound/modelling:female_body`), for each suit:
- **Forms by rule:** compute `T`, `H`, `P`, `S`, `U`, `F` from `genderProportions`/`genderCoreBody` and compare each centre, radius and `radius_down` within 1e-9 mm.
- **Glute:**
  - Rearmost point `center[1] - radii[1] == P + k_glute_pack_inset_mm`.
  - `radius_down > radii[2]`.
  - The cheeks overlap: `center[0] < radii[0]`, so `femaleGluteForm`'s value at `(0, center[1], center[2])` is negative.
- **Flare:** its outermost point `center[0] + radii[0] == (1 + k_flare_hip_share)(hip_half_width + T)`.
- **Bust:**
  - The apex lies in front of `torsoHalfForwardAt(p, U)`.
  - S grows strictly from light to heavy.
- **`eggFormOutsideMm`:**
  - Negative at the centres.
  - Zero (within 1e-9) at the six axis points of each mirror, using `radius_down` below.
  - Positive outside and never above the Euclidean distance to dense surface samples.
  - Even in `right`.
  - Boundary at `up == center[2]`: both branches give the same value.
- **`femaleSeatOutsideMm`, `femaleSeatJoinOutsideMm`:**
  - Neither is ever above `min(glute, flare)`.
  - Even in `right`.
  - The join equals the seat where `|S - B| >= k_seat_hip_blend_mm`.
- **Bounds:** `femaleSeatJoinBounds` and `bustBounds` hold every grid point (10 mm) where the respective solid is ≤ 0.
- **Rest relations** (dense surface samples of both glutes and both flares; numbers from the probe table):
  - Every stow solid of `armLayoutStowsAt(suit, stow_floor_up)` stays at least `k_seat_clear_mm` off.
  - No thruster orb ball of `suitThrusters(suit)` comes closer than −2 mm, i.e. it enters a glute or flare by at most 2 mm (measured 0.1 mm clear on the light).
  - The deepest `exhaustCarveMm(suitExhaustRays(suit), ·)` is at most `k_female_seat_column_overlap_mm`.

`anatomy_test.cc` additions:
- `anatomyHost(suit, k_male, i) == anatomyHost(suit, i)` for every part.
- The female host is contained in `genderBody(suit, k_female)[i]`, sampled.
- The female neck end radius is clamped by the helmet rule.

`anatomy_mesh_test.cc` additions:
- `buildUndersuitPartMesh(suit, k_male, i)` equals the two-argument call, vertex for vertex.
- Female meshes are closed, non-empty, and every vertex is `k_undersuit` and within one cell of its solid (the chest and pelvis with their forms).
- Some female chest vertex lies in front of the male chest's drawn front (the breasts show).
- Some female pelvis vertex lies behind the male glute's rearmost point (`seatForm(suit)`).
- Per suit, the female triangle total is at most `k_female_undersuit_suit_triangle_max`.

`suit_mesh_test.cc` additions:
- For every suit and each distinct faction style, `anatomyBaseMeshes(suit, k_male, style)[i]` equals `buildSuitMeshes(suit, style, k_high)[i].base` for every anatomy part.
- `anatomyBaseMeshes(suit, k_female, style)` is non-empty exactly on the anatomy parts, and its left parts are the mirrors of the right ones.
- With the grown style the female result equals the male one.

Smoke: `anatomyBaseMeshes` for all three suits, female, MERC style, within 1500 ms under `-c opt` is not asserted (timing is not a test); the smoke is that it returns 13 non-empty meshes per suit.

Must not be tested: the share and mm constants' values, triangle counts beyond the budgets, exact vertex positions of female meshes.

## Playtest steps

None: nothing is drawn until FB-3c.

## Sequencing

1. `anatomy.hpp/.cpp` gender overloads; `//unbound/modelling:anatomy` deps. Builds alone. (The only edit to a 96-dependent header; additions only.)
2. `female_form.hpp/.cpp`, its BUILD block and the three `dependency_rules.txt` lines.
3. `anatomy_mesh.hpp/.cpp` gender overloads and deps.
4. `suit_mesh.hpp/.cpp`: extract `anatomyBaseMeshes`, call it from `buildSuitMeshes` with `k_male`, deps.

May run beside FB-2 (disjoint files); not beside FB-3c (FB-3c builds on it).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer's picks; probes `female-look-1` … `-3`, `female-clear-1`, `female-clear-2`, `female-build-1`, BASE `5ffefa16c`), and the forms were recomputed against the probe's FORM lines.
- [x] Current state cited from `anatomy.hpp/.cpp`, `anatomy_mesh.hpp/.cpp`, `seat_form.hpp`, `suit_mesh.cpp` read for this plan.
- [x] Clearance premises carry probe results with passed sanity lines; the exceptions are the developer's decisions.
- [x] No playtest step (nothing drawn).
- [x] New dependency edges named and added to the rules file.
- [x] Blast radius filled in; the shared-header edit (anatomy) is step 1 of its own and additive.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.

What could not be established without building: the female triangle totals (budget 90000 is an estimate with about 25 % headroom over the area estimate) and the exact time of `anatomyBaseMeshes` per style (bounded by the measured undersuit time plus the skin passes).
