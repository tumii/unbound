# PLAN-sidearm-reloads: the pistol's magazine in the left palm, the revolver's drum swap (SA-7b)

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md: "light pistol magazine becomes box within grip (a bit smaller but longer -> peaking out at the bottom for some cm); heavy pistol has a cylindrical magazine (...like a classic revolver drum) that is swapped whole when reloading (cylinder is ejected to the right, left hand puts a new one into the square hole)"
Concept sources: none (presentation only). Runway: `docs/plans/PLAN-RUNWAY-sidearms.md` decisions 6, 10, 28.
Owner of the plan: planner + developer.
Needs: `PLAN-sidearm-reload-pose.md` (SA-7a) merged. Its reload pitch bands were measured for exactly the paths below.

## Goal

The two side arms reload like guns:
- **Pistol:** its magazine slides out of the grip onto the open left palm and back in.
- **Revolver:** its drum is ejected to the right and falls away, and the left hand brings a new drum from the left and slides it into the frame.

Today the revolver borrows the pistol's placeholder, and the pistol's loose magazine floats about 45 mm ahead of the left fist (ISSUE 26-11-28-10). Every viewer sees the same, from the reload timer alone.

## Scope

- In:
  - `ReloadKind::k_revolver_drum`, which the revolver's reload now reports.
  - **Pistol:** the magazine's new path (out to just below the right fist and back) and the left hand's hold (palm up under the magazine, flat hand, 20 mm short of the seat).
  - **Revolver:** the old drum's ejection and fall; the left hand's path beside, then further left (the fetch), back and in; the new drum against the palm.
  - The loose parts drawn by both renderers in place of the seated part.
  - Closing ISSUE 26-11-28-10.
- Out:
  - The reload pose (SA-7a).
  - The shotgun's break: unchanged.
  - The revolver's drum-edge dashes (ISSUE 26-11-28-11, model).
  - The side-arm ring link (SA-6).
  - Sounds.
  - Any change to reload timing (`magazine.hpp` rows: pistol 650 ms, revolver 500 ms).

## Current state

- **`reloadMotion`** (`src/unbound/animation/weapon_progress.hpp`):
  - `ReloadKind { k_pistol_magazine, k_shotgun_break }`.
  - A pistol or revolver reports `k_pistol_magazine` with progress `1 - remaining / magazineReload(w)`.
  - Engaged only after a complete switch.
- **`src/unbound/animation/reload_hand.hpp/.cpp`:**
  - `k_pistol_magazine_out_mm` (146 mm, twice the magazine's half height plus 20) and `k_pistol_magazine_drop_mm` (150 mm).
  - `k_reload_hand_in` 0.2, `k_reload_hand_out` 0.8, `k_pistol_magazine_seated_from` 0.8.
  - `detail::pistolMagazineCenter(box, weapon, p)`: seat, out, dropped, out, seat over the fifths.
  - `shotgunBreakShare`, `shotgunBreechPoint`.
- **`humanArmPoses` reload block** (`src/unbound/animation/human_arm_pose.cpp` around line 515):
  - `K(p)` is a `k_fist` target with its palm on `X(p)`, `forward = G.forward`, `up = -G.up` for the magazine and `+G.up` for the break.
  - The wrist is clamped to reach.
  - Blends: `blend(N, K, p/0.2)`, then `K`, then `blend(K, N, (p-0.8)/0.2)`.
  - The arm bends toward the ready elbow when `N` was ready (`ready_elbow_share`).
  - Probe `sidearm-reload-1` measured no elbow or wrist jump at the reload's start or end (0.00 mm, every suit, both side arms, pitches -60..60).
- **`src/unbound/animation/weapon_motion.hpp`:**
  - `pistolMagazinePose(state, aim, now, motion, presentation)`: the loose magazine box. It slides out of the grip for `p < 0.2`, then rides `b + t + e` ahead of the left fist. This is ISSUE 26-11-28-10's \todo.
  - `withoutSeatedMagazine(parts, type, carrier)` drops the pistol's seated magazine, the last entry.
- **Renderers:**
  - `src/unbound/render/entity_effects.cpp` `addWeaponBoxes` (3D, target `:entity_effects`, 23 dependents) and `src/unbound/render/renderer.cpp` `drawWeaponBoxes` (2D, target `:backend_2d`) draw `pistolMagazinePose` as one box in the reloading weapon's colour.
  - While it is drawn, they draw the current slot through `withoutSeatedMagazine`.
- **Models** (`unbound/modelling/weapon/weapon_geometry.hpp`):
  - The pistol's seated magazine is `weaponMagazineBox`: half extents (10, 20, 63), top face on the trigger box's top face. `k_pistol_magazine_seat_drop` is 23 mm.
  - The revolver's twelve parts: index 5 is the drum cylinder (radius `k_revolver_drum_radius` 41, half length `k_revolver_drum_half_length` 30, centred at forward -21 on the envelope axis), indices 6 to 11 the six dark chambers. `drawnWeaponParts` appends the trigger box after them.
  - The frame is `k_revolver_frame_half_width` 20 mm wide.
- **Hand** (`unbound/modelling/suit/hand.hpp`):
  - `grip_span + palm_half.right`, the right fist's lowest point below the gun's bottom face: 91 / 100 / 109 mm (light, medium, heavy; probe `sidearm-reload-1`, measured on the posed right hand).
  - `palm_half.up` 15 / 16 / 18 mm.
  - With `k_open` the digits lie in the palm's slab (half thickness `t < c`).
- **SA-7a:** `reloadHoldAim(state, aim, now)` (`src/unbound/animation/reload_pose.hpp`) poses the current side arm at its reload pitch during the reload. `humanArmPoses`' `G` and `pistolMagazinePose`'s `G` read it.
- **ISSUE 26-11-28-10** (`docs/issues/low-26-11-28-10-pistol-reload-magazine-hovers.md`): (a) the magazine hovers ahead of the fist; (b) the slide-out grew to 146 mm, and the revolver uses the same placeholder.

## Design

### Pistol

`G` is the reload gun (`firingWeaponPose(state, reloadHoldAim(...), current)`, as SA-7a defines it) and `S` the seated magazine's centre (`triggerGripPoint(G, k_pistol) - G.up * k_pistol_magazine_seat_drop`).
- **Travel:** `T(suit) = grip_span + palm_half.right + k_pistol_magazine_clearance`, with `k_pistol_magazine_clearance` = 10 mm. That is 101 / 110 / 119 mm: at `T` the magazine's top face is 10 mm below the right fist.
- **Depth** of the magazine below its seat at progress `p` (`p < 0` counts as 0):
  - `T * p / 0.4` on `[0, 0.4)` (out);
  - `T * (0.8 - p) / 0.4` on `[0.4, 0.8)` (back in);
  - seated from 0.8.

  `k_pistol_magazine_turn` = 0.4. The magazine that comes back is the new one; the swap happens at the turn and is not shown. This follows the draft's "slides out and back along the grip". A separate fetch point under the gun failed at level aim on every suit (probe `sidearm-reload-4`: a 50 mm drop is 7 mm out of the light's reach).
- **Loose magazine:** centre `S - G.up * depth`, `G`'s axes, half extents `k_pistol_magazine_half_extents`; drawn for `p < 0.8`.
- **Left hand** (`k_reload` target `K(p)` for every `p`):
  - palm `S - G.up * (max(depth, g) + k_pistol_magazine_half_extents.up + palm_half.up)`;
  - `forward = G.forward`, `up = -G.up` (palm up);
  - grip `k_open`;
  - `g = k_pistol_magazine_hand_gap` = 20 mm.

  So the magazine's bottom face lies on the palm's inner face wherever its depth is at least 20 mm. For the last 20 mm of insertion the hand stops and the magazine slides in alone. That keeps the left forearm off the right arm at the seat: probe `sidearm-reload-5` measured the heavy's left arm 7.9 mm into the right with no gap and 1.7 mm with 15 mm.
- **Timing:** light, medium and heavy all reload in 650 ms: 260 ms out, 260 ms in, 130 ms back to the hold. The hand reaches the magazine at 0.2, halfway out: `blend(N, K(p), p/0.2)` with `K` moving along.

### Revolver

`S_d` is the seated drum's centre (part 5 of `weaponPartPoses(G, k_revolver, 0, 0, 0, k_side_arm)`). `T_d = k_revolver_frame_half_width + k_revolver_drum_radius + k_revolver_drum_clearance` = 20 + 41 + 10 = 71 mm, so at `T_d` the drum's edge is 10 mm clear of the frame's side face.
- **Points:**
  - `A = S_d - G.right * T_d`: beside the hole, on the left;
  - `D = A - G.right * k_revolver_drum_fetch` (60 mm): the fetch;
  - `O = S_d + G.right * T_d`: ejected, on the right.
- **Old drum** (`p < 0` counts as 0):
  - `S_d + G.right * T_d * p / 0.2` on `[0, 0.2)`: slides out to the right;
  - `O + G.right * T_d * s - (0, 0, k_revolver_drum_fall) * s²` on `[0.2, 0.4)`, with `s = (p - 0.2) / 0.2` and `k_revolver_drum_fall` 150 mm: flies on at its sliding speed and drops;
  - gone from 0.4.
- **New drum:** `D + (A - D) (p - 0.4) / 0.2` on `[0.4, 0.6)`, `A + (S_d - A) (p - 0.6) / 0.2` on `[0.6, 0.8)`; seated from 0.8.
- **Drum parts:** each drum is drawn as the seated drum's seven parts (5 to 11: the cylinder and its six dark chambers) translated by `centre - S_d`, keeping `G`'s axes.
- **Left hand** (`k_reload` target for every `p`):
  - palm `C(p) - G.right * (k_revolver_drum_radius + palm_half.up)`, so the palm's inner face is on the drum's left side;
  - `forward = G.forward`, `up = -G.right`;
  - grip `k_open`;
  - its carry point `C(p)`:
    - `A` on `[0, 0.2)`;
    - `A -> D` on `[0.2, 0.4)` (fetch);
    - `D -> A` on `[0.4, 0.6)`;
    - `A -> S_d` on `[0.6, 0.8)`;
    - `S_d` from 0.8.

    Each leg is linear, so `C(p)` is the new drum's centre wherever the new drum is drawn.
- **Timing:** 500 ms in fifths of 100 ms.
- The drum passes through the straps' inner 6 mm for its first 41 mm of travel. Accepted: the seated model already overlaps them, `k_revolver_drum_radius` 41 against the straps' inner face at 35.

### Reach and clearance

Probes `sidearm-reload-5` and `-6`, `generated/probe/sidearm-reload-6/`, BASE `019caa6`. Points were checked at the quarter fractions of the pistol path `S -> S - G.up T`, with `g` = 20, and at S, mid(S, A), A, mid(A, D), D for the revolver. On today's settled hold, at every pitch of SA-7a's reload bands, every point keeps:
- the left wrist target within reach;
- no left-hand box more than 1 mm inside a right-hand box or a gun part;
- the out magazine (depth `T`) and every drum point clear of the right hand;
- no `heldArmPoseViolations` finding.

During the reload the gun is held at a pitch inside the band (SA-7a). So the left palm is on its target and the drawn part is in or against the left hand from 0.2 to 0.8 at every view pitch.

### API changes

- `weapon_progress.hpp`:
  - `enum class ReloadKind : std::uint8_t { k_pistol_magazine, k_revolver_drum, k_shotgun_break };`
  - `reloadMotion` gives a revolver `{k_revolver_drum, ...}` with the same progress rule.
- `reload_hand.hpp`:
  - Remove `k_pistol_magazine_out_mm` and `k_pistol_magazine_drop_mm`.
  - Add the constants and functions below.
  - `pistolMagazineCenter` changes signature (suit instead of weapon).
- `weapon_motion.hpp`:
  - `pistolMagazinePose` becomes `looseReloadParts`;
  - `withoutSeatedMagazine` becomes `withoutSeatedReloadPart`.
- `human_arm_pose.cpp`: the reload block takes `K(p)` from `pistolMagazineHand` or `revolverDrumHand`, or the break as today.

```cpp
// reload_hand.hpp

/// \brief How far below the right fist the pistol's magazine slides before it turns back: its top
///   face this far below the fist's lowest point. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_clearance = 10.0 * mm;

/// \brief The reload progress at which the pistol's magazine is fully out and turns back in.
inline constexpr double k_pistol_magazine_turn = 0.4;

/// \brief How far below the seated magazine's position the left palm stops: the last this much
///   of the insertion the magazine slides in alone. Engineering (clear of the right arm on every
///   suit).
inline constexpr MilliMeterF64 k_pistol_magazine_hand_gap = 20.0 * mm;

/// \brief How far the revolver's drum stands clear of the frame's side face when out:
///   the drum's travel is `k_revolver_frame_half_width + k_revolver_drum_radius + this` (71 mm).
inline constexpr MilliMeterF64 k_revolver_drum_clearance = 10.0 * mm;

/// \brief How far further left of the drum's approach point the left hand fetches the new drum.
inline constexpr MilliMeterF64 k_revolver_drum_fetch = 60.0 * mm;

/// \brief How far (world `-z`) the ejected drum drops over its flight.
inline constexpr MilliMeterF64 k_revolver_drum_fall = 150.0 * mm;

namespace detail {

/// \brief The pistol magazine's travel out of the grip for `suit`: `grip_span + palm_half.right`
///   of `suitHand(suit)` (the right fist's lowest point below the gun's bottom face) plus
///   `k_pistol_magazine_clearance`.
/// \pre `suit` valid.
[[nodiscard]] Length pistolMagazineTravel(suit::SuitType suit);

/// \brief The loose pistol magazine's centre on the reload gun `box` at magazine reload progress
///   `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on (seated, part of the gun).
///   With `S = triggerGripPoint(box, k_pistol) - box.up * k_pistol_magazine_seat_drop` (the seated
///   magazine's centre) and `T = pistolMagazineTravel(suit)`: `S - box.up * T * q / 0.4` for `q <
///   0.4` and `S - box.up * T * (0.8 - q) / 0.4` for `0.4 <= q < 0.8`, `q = max(p, 0)`. So it is
///   `S` at `p = 0`, `S - box.up * T` at 0.4, and tends to `S` as `p -> 0.8`.
/// \pre `box` a pose of the pistol's envelope with unit orthogonal axes; `suit` valid.
[[nodiscard]] std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                               suit::SuitType suit, double p);

/// \brief The left hand's reload target on the pistol `box` at progress `p` (every `p`): with
///   `S`, `T` as `pistolMagazineCenter`, `d` the magazine's depth (`T * q / 0.4`, `T * (0.8 - q) /
///   0.4`, or 0 from 0.8) and `c = suitHand(suit).palm_half.up`: palm `S - box.up * (max(d,
///   k_pistol_magazine_hand_gap) + k_pistol_magazine_half_extents.up + c)`, `forward =
///   box.forward`, `up = -box.up` (palm up), grip `k_open`. So, where `d >= 20 mm`, the palm's
///   inner face (`palm + box.up * c`) lies on the magazine's bottom face.
/// \pre as `pistolMagazineCenter`.
[[nodiscard]] HandTarget pistolMagazineHand(WeaponBoxPose const& box, suit::SuitType suit,
                                            double p);

/// \brief The seated drum's centre on the revolver `box`: part 5 of `weaponPartPoses(box,
///   k_revolver, 0, 0, 0, k_side_arm)`.
/// \pre `box` a pose of the revolver's envelope with unit orthogonal axes.
[[nodiscard]] Vec3<Length> revolverDrumSeat(WeaponBoxPose const& box);

/// \brief The ejected drum's centre at progress `p`, `nullopt` from 0.4: with `S =
///   revolverDrumSeat(box)`, `T = k_revolver_frame_half_width + k_revolver_drum_radius +
///   k_revolver_drum_clearance` and `q = max(p, 0)`: `S + box.right * T * q / 0.2` for `q < 0.2`;
///   `S + box.right * T * (1 + s) - (0, 0, k_revolver_drum_fall) * s * s` with `s = (q - 0.2) / 0.2`
///   for `0.2 <= q < 0.4`. Continuous on [0, 0.4); `S` at 0.
/// \pre as `revolverDrumSeat`.
[[nodiscard]] std::optional<Vec3<Length>> revolverOldDrumCenter(WeaponBoxPose const& box, double p);

/// \brief The new drum's centre at progress `p`, engaged exactly for `0.4 <= p < 0.8`: with `S`,
///   `T` as above, `A = S - box.right * T`, `D = A - box.right * k_revolver_drum_fetch`: `D + (A -
///   D) (p - 0.4) / 0.2` on [0.4, 0.6), `A + (S - A) (p - 0.6) / 0.2` on [0.6, 0.8). Tends to `S` as
///   `p -> 0.8`.
/// \pre as `revolverDrumSeat`.
[[nodiscard]] std::optional<Vec3<Length>> revolverNewDrumCenter(WeaponBoxPose const& box, double p);

/// \brief The left hand's reload target on the revolver `box` at progress `p` (every `p`): with
///   `C` the carry point (`A` for `q < 0.2`, `A -> D` linear on [0.2, 0.4), `D -> A` on [0.4,
///   0.6), `A -> S` on [0.6, 0.8), `S` from 0.8; `q = max(p, 0)`; `C ==
///   *revolverNewDrumCenter(box, p)` wherever that is engaged) and `c =
///   suitHand(suit).palm_half.up`: palm `C - box.right * (k_revolver_drum_radius + c)`, `forward =
///   box.forward`, `up = -box.right`, grip `k_open`. So the palm's inner face touches the drum's
///   left side.
/// \pre as `revolverDrumSeat`; `suit` valid.
[[nodiscard]] HandTarget revolverDrumHand(WeaponBoxPose const& box, suit::SuitType suit, double p);

}  // namespace detail
```

```cpp
// weapon_motion.hpp

/// \brief The loose reload parts of the current slot at `now`, in world space: with `G =
///   heldWeaponPose(state, reloadHoldAim(state, aim, now))` and `p` the progress of
///   `reloadMotion(state, now)`:
///   - `k_pistol_magazine` and `p < 0.8`: one `k_box` part, centre
///     `*detail::pistolMagazineCenter(G, suit, p)`, `G`'s axes, half extents
///     `weaponFrameVec(k_pistol_magazine_half_extents)`, not dark;
///   - `k_revolver_drum` and `p < 0.8`: the seven parts 5 to 11 of `weaponPartPoses(G,
///     k_revolver, 0, 0, 0, k_side_arm)` (the drum cylinder, then its six dark chambers, in that
///     order), each translated by `X - detail::revolverDrumSeat(G)` with `X` the old drum's centre
///     for `p < 0.4` and the new drum's for `0.4 <= p < 0.8`, axes and half extents unchanged;
///   - otherwise (no reload, `k_shotgun_break`, `p >= 0.8`) none (`count == 0`).
///   At `p = 0` the parts coincide with the seated ones. Pure.
/// \pre as `weaponBoxPoses`.
[[nodiscard]] WeaponPartPoses looseReloadParts(PlayerState const& state, WeaponAim const& aim,
                                               TickPoint now);

/// \brief `parts` without the seated reload part of `type` on `carrier`: for `k_pistol` with
///   `weaponMagazineBox(type, carrier)` engaged, `parts` with its last entry dropped; for
///   `k_revolver`, `parts` with entries 5 to 11 (the drum and its chambers) removed and the
///   entries after them moved up in order; `parts` unchanged otherwise. Meant for
///   `drawnWeaponParts` of the same `type` and `carrier`, while `looseReloadParts` is not empty.
///   Pure.
/// \pre for `k_pistol` with the magazine engaged `parts.count >= 1`; for `k_revolver`
///   `parts.count >= 12`.
[[nodiscard]] WeaponPartPoses withoutSeatedReloadPart(WeaponPartPoses parts,
                                                      weapon::WeaponType type,
                                                      weapon::WeaponCategoryType carrier);
```

Doxygen to change:
- `human_arm_pose.hpp`, the "Reload." paragraph and the `k_reload` target bullet:
  - `K(p)` is `detail::pistolMagazineHand(G, suit, p)` for `k_pistol_magazine`, `detail::revolverDrumHand(G, suit, p)` for `k_revolver_drum`, and the break's fist on `shotgunBreechPoint` as today.
  - The wrist is still clamped to reach, the blends are unchanged, and the grip follows the blend for both side arms (`k_open` in the middle window).
  - Add the promise: "During a pistol or revolver reload on the side-arm carrier, for `0.2 <= p < 0.8`, the left palm centre is within 1 mm of `K(p)`'s palm at every view pitch (the reload pose keeps the gun inside the band where it is in reach), and no point of a part of `looseReloadParts` lies strictly inside a box of the left hand (`humanHandPoses`)."
- `weapon_progress.hpp`: `ReloadKind`'s brief ("the pistol's magazine change, the revolver's drum swap or the shotgun's break") and `reloadMotion`'s detail.
- `entity_effects.hpp` `addWeaponBoxes` and the comment above `drawWeaponBoxes` in `renderer.cpp`:
  - "plus every part of `looseReloadParts(state, aim, now)` in the colour of the weapon being reloaded (a dark part in the dark scale; the 2D view skips dark parts as everywhere)";
  - "while it is not empty, the current slot's parts are drawn through `withoutSeatedReloadPart`".

### Modules

`animation` (`:weapon_progress`, `:human_arm`, `:weapon`) and `render` (`:entity_effects`, `:backend_2d`). No new target or edge: `:weapon` already depends on `:human_arm` and on `//unbound/modelling:weapon`. No sim, wire, config or key change: the reload timer is already in the snapshot.

### Blast radius

| Header | Target | Dependent targets |
|---|---|---|
| `weapon_progress.hpp` | `//src/unbound/animation:weapon_progress` | 196 |
| `reload_hand.hpp`, `human_arm_pose.hpp` | `//src/unbound/animation:human_arm` | 184 |
| `weapon_motion.hpp` | `//src/unbound/animation:weapon` | 134 |
| `entity_effects.hpp` | `//src/unbound/render:entity_effects` | 23 |

- The enum gains one value in a header 196 targets include. That is step 1 of its own and API-stable: the new value is not yet produced.
- Size: 10 files (9 code files plus the issue file), 2 modules, about 80 to 110 coder turns.

### Derived data

None. No hold, steady or residual table, kernel hash or snapshot version. The settled holds are untouched (A4, A7). held_arm_model_test's reload report counts (measured, not asserted) change.

## Acceptance criteria

1. `reloadMotion` reports `k_revolver_drum` for a revolver and `k_pistol_magazine` for the pistol, with the progress rule unchanged (test).
2. **Pistol**, every suit: the loose magazine is at its seat at `p = 0`, `pistolMagazineTravel(suit)` below it along `-G.up` at `p = 0.4`, and back toward the seat as `p -> 0.8`. From 0.8 there is no loose part and the seated magazine is drawn (test).
3. **Revolver:**
   - the old drum leaves its seat to the right (`+G.right`) over [0, 0.2) and is gone from 0.4;
   - the new drum is drawn on [0.4, 0.8), arriving from the left (`-G.right`);
   - at `p = 0` the loose drum parts equal the seated ones;
   - while loose parts are drawn, the seated drum and chambers are not (test on `looseReloadParts` and `withoutSeatedReloadPart`).
4. For every suit, both side arms, view pitches -89..89 and `0.2 <= p < 0.8`:
   - the left palm centre is within 1 mm of `pistolMagazineHand` / `revolverDrumHand`'s palm;
   - no point of a loose part lies strictly inside a left-hand box (test).
5. The shotgun's break, its hand and its parts are unchanged (existing tests pass).
6. ISSUE 26-11-28-10's file and its \todo in `weapon_motion.hpp` are gone (`check_docs_refs.py --orphans` lists no orphan for it).
7. `tools/run_tests.sh` green; the gate scripts pass.

## Test contract

- **`reloadMotion`:**
  - the revolver reports `k_revolver_drum` and the pistol `k_pistol_magazine`;
  - progress and clamping as before, for both;
  - the shotgun is unchanged.
- **`pistolMagazineTravel`:**
  - equals `grip_span + palm_half.right` of `suitHand(suit)` plus `k_pistol_magazine_clearance`;
  - greater than the posed right hand's lowest point below the gun's bottom face (measure it from `humanHandPoses` at level aim on every suit).
- **`pistolMagazineCenter`:**
  - `S` at `p` -0.5 and 0;
  - `S - up T` at 0.4;
  - on the `S`, `-up` line for every `p` in [0, 0.8);
  - depth increasing on [0, 0.4] and decreasing on [0.4, 0.8);
  - `nullopt` at 0.8 and 0.9;
  - continuous: steps of 1e-4 move it at most `T * 1e-4 / 0.4` plus 1e-6 mm.
- **`pistolMagazineHand`:**
  - for depths at least 20 mm, the palm's inner face plane contains the magazine's bottom face centre, within 1e-6 mm;
  - for depth below 20 mm and from 0.8 on, the palm is fixed at the 20 mm position;
  - `forward == G.forward`, `up == -G.up`, grip `k_open`.
- **`revolverDrumSeat`:** equals part 5's centre.
- **`revolverOldDrumCenter`:**
  - `S` at 0;
  - `S + right T` at 0.2, continuous across it;
  - lower than its starting height after 0.2 on a level gun;
  - `nullopt` from 0.4.
- **`revolverNewDrumCenter`:**
  - `nullopt` below 0.4 and from 0.8;
  - `D` at 0.4 and `A` at 0.6, with `A - S` along `-right`, `|A - S| = 71 mm` and `|D - A| = 60 mm` as stated relations of the named constants;
  - tends to `S` as `p -> 0.8`.
- **`revolverDrumHand`:**
  - `C == revolverNewDrumCenter` where engaged;
  - the palm inner face (`palm + right * c`) at the drum's left extreme (`C - right * 41`), within 1e-6 mm;
  - `A` on [0, 0.2); continuous at 0.2, 0.4, 0.6 and 0.8.
- **`looseReloadParts`:**
  - counts 1 (pistol, `p < 0.8`), 7 (revolver, `p < 0.8`), 0 otherwise;
  - parts 2 to 7 of the drum dark, part 1 not;
  - a translated copy of the seated parts (same axes and half extents);
  - built on `heldWeaponPose(state, reloadHoldAim(...))`: at a pitch outside the band its centre follows the hold-aim gun, not the view aim's.
- **`withoutSeatedReloadPart`:**
  - the pistol drops the last entry;
  - the revolver removes 5 to 11 and keeps 0 to 4 and the trigger box in order;
  - every other weapon and carrier is unchanged.
- **`humanArmPoses`:**
  - `k_reload` exactly while a reload plays;
  - acceptance 4 as a sweep: pitches -89..89 every 7 degrees plus every band edge from `reloadPitchBand`, at `p` = 0.2, 0.3, ..., 0.7, 0.79;
  - grip `k_open` in the middle window for both side arms, `k_fist` for the shotgun;
  - no elbow step over 10 mm between progress steps of 1/650 (one ms of the pistol reload) at level aim, every suit, both side arms;
  - the right arm is unchanged by the hand rule (SA-7a's relation).
- **Smoke:** through `stepWorld`, a medium suit with the revolver drawn at level aim fires six rounds; the reload runs.
  - Every tick of the reload:
    - `looseReloadParts` has 7 parts while the progress is below 0.8;
    - none of them lies inside a left-hand box;
    - the drawn revolver (`weaponBoxPoses` through `drawnWeaponParts` and `withoutSeatedReloadPart`) has 6 parts.
  - After the reload: 0 loose parts and 13 drawn.
- **Do not test:** the constants' values (10, 20, 60, 150 mm, 0.4), the bands' values, held_arm_model_test's reload counts.
- **Expected test changes:**
  - In `reload_motion_test.cc`:
    - `PistolMagazineCenterTest`, all `PistolMagazinePoseTest`, `ReloadConstantsTest`: rewritten for the new schedule, `looseReloadParts` and the removed constants;
    - `ReloadMotionTest.ARevolverReloadRunsOverItsOwnReloadAsAMagazineChange`: now `k_revolver_drum`;
    - `HumanArmPosesReloadTest.InTheMiddleWindowTheLeftHandIsOnTheTargetClampedToReach`: new targets.
  - `weapon_motion_test.cc` `WithoutSeatedMagazineTest`: renamed function, plus the revolver case.
  - `src/unbound/app/hand_pose_test.cc` `PistolMagazinePoseTest.TheMagazineInTheLeftHandOverlapsNoBoxOfThatHand`: on `looseReloadParts`, both side arms.

## Playtest steps

P-ARM-77 Side-arm magazine and drum.

Scene viewer (the art critic):
```
bazel run //tools/scene_viewer -- --suit light --suit-model mesh --weapons sword,pistol --slot 1 --do fire@0 --do reload@100 --camera side --at 160,230,360,490,600,760
```
Shots, by reload progress:
- 160 ms: about 0.1, the magazine coming out;
- 230: 0.2, the hand under it;
- 360: 0.4, fully out;
- 490: 0.6, going in;
- 600: 0.77, the last 20 mm without the hand;
- 760: done.

The same with `--camera first` and `--camera front`, and with `--suit heavy`.

Revolver:
```
bazel run //tools/scene_viewer -- --suit medium --suit-model mesh --weapons sword,revolver --slot 1 --do fire@0 --do reload@100 --camera front --at 150,200,250,300,350,450,500
```
Shots, by reload progress:
- 150 ms: 0.1, ejecting;
- 200: 0.2, out on the right;
- 250: 0.3, falling, hand fetching;
- 300: 0.4, new drum in hand;
- 350: 0.5;
- 450: 0.7, going in;
- 500: seated.

The same with `--camera side` and `--camera first`.

In game: `./play --host` on `drop`, a loadout with the pistol and the revolver.
1. **Pistol, empty the magazine at level aim.**
   - Correct: the magazine slides straight down out of the grip onto the flat left palm, a hand's width below the right fist, and goes back up into the grip. The left palm stays just under it until it clicks home.
   - Wrong: the magazine floats beside the fist, passes through a finger, or the left hand closes into a fist round nothing.
   - Over-corrected: a magazine that leaves the hand and falls.
2. **Revolver, six shots.**
   - Correct: the drum pops out to the right of the frame and drops away. The left hand goes to the frame's left side, a bit further left, and slides a new drum in from the left.
   - Wrong: a drum floating with no hand near it, the new drum entering from the right, or two drums in the frame at once.
   - Over-corrected: the drum ejection hides the right hand.
3. **Both, looking steeply down:** the gun comes up (SA-7a) and the same reads.
4. **A second player watches both reloads:** they see the same.

## Sequencing

1. **Enum.**
   - `weapon_progress.hpp`: add `k_revolver_drum` and its Doxygen; `reloadMotion` still returns `k_pistol_magazine` for both side arms.
   - In `human_arm_pose.cpp`, make the reload block's kind test explicit, so that `k_revolver_drum` takes the magazine branch for now.
   - Green.
2. **Paths.** `reload_hand.hpp/.cpp`:
   - add the constants and the six `detail` functions;
   - keep the old `pistolMagazineCenter(box, weapon, p)` overload until step 4.
   - Green.
3. **Hand.**
   - `human_arm_pose.cpp`: `K(p)` from `pistolMagazineHand` / `revolverDrumHand` (grip `k_open`).
   - `reloadMotion` now returns `k_revolver_drum` for the revolver.
   - `human_arm_pose.hpp`: Doxygen and the promise.
   - Green, apart from tests that pin the old schedule; the tester owns those.
4. **Parts.**
   - `weapon_motion.hpp`: `looseReloadParts`, `withoutSeatedReloadPart`; remove `pistolMagazinePose`, `withoutSeatedMagazine`, the old `pistolMagazineCenter` overload, `k_pistol_magazine_out_mm` and `k_pistol_magazine_drop_mm`.
   - `entity_effects.cpp/.hpp` and `renderer.cpp`: draw the loose parts.
   - Delete `docs/issues/low-26-11-28-10-pistol-reload-magazine-hovers.md` and its \todo.
   - Green.

Not beside SA-7a (its base), SA-6 (`human_arm_pose.cpp`), or any plan editing `weapon_progress.hpp` or `weapon_motion.hpp`.

## Open questions

None.

## Not established (planner)

- **Old drum's flight:** checked against the right hand only at its two ends (out at `T_d` and at half of it; probe `sidearm-reload-1`, 13 mm clear). The 150 mm fall was not checked against the right hand or the body.
- **Ease windows:** the poses where the hand blends from its hold to the reload target while SA-7a's gun moves were not checked for clipping.
- **Medium pistol below its band:** at the seat, the left arm meets the right by 4.1 mm. It doesn't occur during a reload, because the gun is held inside the band, but it bounds how far the band could widen.
- **The look:** P-ARM-77.
