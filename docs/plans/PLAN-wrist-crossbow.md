# PLAN-wrist-crossbow: one-shot side-arm versions of the impaler and the ex-tip impaler

Status: ready
Pair: normal
Backlog source: developer request in the planning session of PLAN-arm-slot-weapons ("side-arm version of the impaler and ex impaler"); no backlog file
Concept sources: guidance/unbound - weapons - public summary.csv rows "wrist crossbow,arrow projectile, singleshot", "general,in this category there are quite some unique choices [...]; side arms are mounted to the right arm, always ready", "impaler,arrow projectile(s) (low arc, medium velocity); available with or without explosive tips; first does good direct-hit damage, but has no splash, latter has small splash (direct hit gives small extra damage) [...]"; guidance/unbound - numbers - weapons.csv rows "small impaler,s,arced highly-aerodynamic,375,fast burst/slow,medium+,-,2,,,", "small ex-tip impaler,s,arced highly-aerodynamic,375,fast burst/slow,medium,small,2,small direct hit dmg,,". The numbers sheet has no wrist crossbow row. No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of three plans. `PLAN-arm-slot-weapons.md` and `PLAN-sidearm-carrier-cases.md` must have landed: without them each new side arm would need arm, tube and steady data for carriers it can no longer ride.

## Goal

Give every suit a crossbow on the forearm: the concept's wrist crossbow, a one-shot side arm that trades the impaler's burst for an always-ready single bolt. It comes in a plain and an explosive-tip version, sized down to fit the arm, rated as a side arm, on the tutorial's gun range and on the info page.

## Scope

- In:
  - Weapons `k_wrist_crossbow` and `k_wrist_crossbow_ex`, category side arm, magazine 1, no burst and not automatic.
  - Damage from the rating rule at the side-arm size factor; fire rate below the S impaler's.
  - Model: the pistol's body (never longer or thicker than the pistol) with a single thin horizontal bar instead of the S's two, folding at rest and during the reload.
  - Fire sounds.
  - Two booths on the tutorial's side-arm floor of the SW building, with name and stats signs.
  - The info page: cards, graph matrix and weapon table.
  - A scene script for the art critic.
- Out (non-goals and follow-ups):
  - Impaler balance in general (issue 26-10-28-09): these rows follow the rating rule and move with that pass.
  - The impaler art issues 26-09-16-00, 26-09-16-03, 26-09-29-03.
  - The side-arm mechanism rework (26-10-26-07) and its unmeasured clearance (26-10-26-08). The rested gun stays inside the side-arm class target, so it adds nothing to the second.
  - Shortening the pistol: another plan. This plan's length rule follows it (see Design).
  - A row in `guidance/unbound - numbers - weapons.csv`: human-owned, the developer's to add.
  - A left-hand reload motion: `reloadMotion` stays pistol and shotgun only.

## Current state

- `WeaponType` (`unbound/common/weapon/weapon_type.hpp`) is a `U8` keyed to `k_weapons` by index (`isKeyedByIndex`). Side arms sit before `k_chaingun_s`.
- The impalers (`unbound/common/weapon/weapons.hpp`) share `k_bolt`, launch speed 104'167 mm/s and 4 s lifetime. Plain: `k_impact`, `k_kinetic`, `k_direct_impact`. Ex-tip: `k_sticky`, `k_explosive`, `k_explosive`.
- Extension rows: `magazine.hpp`, `explosion.hpp` (with the `onlyTheExTipImpalersExplodeAndHitDirectly` static_assert), `fuse.hpp` (`fuse_after_impact` 500 ms).
- Rating (`unbound/game/weapon_rating.hpp`): a magazine row rates `magazine * shot / ((magazine - 1) * cooldown + reload)` against `750 * size% * profile%`. `ratingApplies` is a switch whose `default` is false, so a new row must be listed. S impaler: 823 hp per bolt, 2 per 1.65 s.
- Penetrating hits deal their `hit_impulse` in kg m/s as hitpoints. `blastCentreHitpoints` is `bluntHitpoints(peak_impulse) + explosive_damage`, and a `peak_impulse` of 500'000 kg mm/s blunts to 81.25 hp (from the ex S row: rated 618.75 = 81.25 + 537.5).
- Model (`unbound/modelling/weapon/weapon_geometry.hpp`): every impaler rule hangs on `crossbowLimbCount`, the count of whole bars (S 2: rolls 0 and 180, so top and bottom). `impalerLimbHalfSpan`, `impalerEnvelope` (via `weaponBoxHalfExtents`), `weaponGripHalfExtents` and `weaponTriggerBox` read that count. `weaponParts` and `weaponFoldedHalfExtents` also list enumerators. `weaponMuzzleInset` is 0 for side arms by default.
- The impaler rules would make this gun far too big, so it must not inherit them unchanged:
  - `weaponBoreHalfExtents` builds the spine around the bolt's physics radius (`k_bolt` 40 mm) plus the 5 mm wall, a 90 mm square spine. The pistol's is 48 mm.
  - `impalerEnvelope` and `foldedRadius` bound a limb at every roll, because the impalers' bars turn. A bar that never turns needs no such bound.
  - Together with the impaler limb constants they would give a folded envelope of 136 x 312 x 136 mm and an open one of 272 x 312 x 272 mm, against the pistol's 48 x 312 x 48 mm.
- Precedent: the ball launcher's bore is the side-arm grip floor (24, 0, 24), not its 150 mm ball plus wall; the round pops out of the smaller muzzle by intent (P-WPN-38).
- Lengths: pistol 312 mm, forearm 255 / 280 / 305 mm (light / medium / heavy). A side arm already reaches past the elbow (issue 26-10-26-08).
- `crossbowSpinAngle` steps `2 pi / limbs`, so with one bar the angle wraps to 0. The bar's parts carry `spins = false`, so nothing reads it.
- `weaponOpenFraction` (`animation/weapon_motion.hpp`) folds by `k_fold_reload_fraction` for any folding parts, and a resting slot is folded. `sidearmRestBox` and `sidearmInHandBox` use `weaponFoldedHalfExtents`.
- `carrierClass` and hold class: the new guns use the side-arm hold curve (`HoldClass::k_side_arm`). The hold curves need no change if the rules pass; residual rows may be needed.
- Sound (`src/unbound/audio/sound_cues.cpp`): `inFamily` and `sizeOf` are enumerator arithmetic on the sized runs; `fireRecipe`'s final `switch` handles lone weapons. New side arms need their own cases.
- Family: `weapon::describe(w).family` selects crosshair groups (`hud_layout.cpp`), the spectator badge (`spectator_rows.cpp`) and info page groupings. `"impaler"` and `"impaler_ex"` give the crosshair and badge without code.
- Tutorial: `course.cpp` `makeBooths` builds one booth per `WeaponType`, and `resolveCourseMap` needs a zone for each, so a new weapon needs its map booth in the same commit. `maps/tutorial_source/gen_tutorial.py` `BOOTH_FLOORS[0]` is the top floor: `["pistol", "shotgun", "thumper"]`, booth x = -5 - 13 - 6k, floor x from -71 to -5. Booths k = 3, 4 at x -36, -42 fit. `tutorial.json` is generated and checked (`--check`).
- Info page (`src/unbound/serve/info_page/make_info_page.py`): `graph_rows` keys a side arm by family, so these two join the impaler and ex-tip impaler rows at column SA with no `SIDEARM_ROWS` entry. `weapon_card` ids and `weapon_row` links use the family, so a side-arm card named by family would collide with the sized card.
- Issues: 26-10-28-09 (rating decision) stays open.

## Design

- Modules: `common` (rows), `game` (rating), `modelling` (model, residual rows), `audio`, `sync` (version), `maps/tutorial_source`, `serve/info_page`. No new dependency edge.
- Threads: none. No new sim mechanic: magazine, `stepMagazine`, off-hand half-rate reload, sticky bolts and fuses all exist.
- Enumerators after `k_ball_launcher`, plain first. `k_flag_throw` stays last. The sized runs keep their adjacency.
- Wire: the `WeaponType` range and values shift, so `k_snapshot_format_version` goes 71 to 72 and `k_kernel_identity_hash` changes; the commit names both.
- Config: no key added. The tokens appear in the position choices automatically (`wrist_crossbow`, `wrist_crossbow_ex`). KEYS.md unchanged.

### Numbers

| Value | Plain | Ex-tip | Source |
|---|---|---|---|
| name, display | `wrist_crossbow`, "Wrist Crossbow" | `wrist_crossbow_ex`, "Ex-Tip Wrist Crossbow" | developer; concept row |
| family | `impaler` | `impaler_ex` | developer |
| behavior, payload, profile | as impaler | as ex-tip impaler | concept row |
| launch speed, lifetime | 104'167 mm/s, 4 s | same | impaler rows; numbers sheet 375 km/h |
| `automatic` | false | false | developer: no burst |
| magazine rounds | 1 | 1 | developer |
| reload | 1.0 s | 1.0 s | developer choice: below S's rate of 2 bolts per 1.65 s |
| `cooldown` | 1.0 s | 1.0 s | equals the reload, so the page's RoF reads 1.0/s, not the burst interval |
| `hit_impulse` | 748.0 kg m/s (748 hp) | 112.5 kg m/s | plain: target 750 x 75 % x 133 % = 748.1 dps at one bolt per second; ex: 75 % of ex S's 150, the side-arm size factor |
| explosion | none | radius 3'000 mm, peak 500'000 kg mm/s, `explosive_damage` 481.25 | radius and push as the ex-tip family; damage: target 750 x 75 % x 100 % = 562.5, minus 81.25 blunt |
| fuse | none | `fuse_after_impact` 500 ms | ex-tip family |
| bars | 1, roll 0, `spins = false` | same | developer: single horizontal part; one bar has nothing to rotate to |
| spine half extents | the pistol's: `classRuleHalfExtents(k_pistol)`, today (24, 156, 24) | same | developer: not longer than the pistol |
| bore | the side-arm grip floor (24, 0, 24) | same | ball launcher precedent; the bolt is not what sizes this gun |
| limb half span | `spine.forward / 4`, today 39 mm: bar 156 mm, half the gun's length | same | engineering choice: shrinks with the pistol |
| limb half width | `k_wrist_crossbow_limb_half_width` 15 mm | same | engineering choice: inside the spine's width when folded |
| limb half thickness | `k_wrist_crossbow_limb_half_thickness` 5 mm | same | engineering choice |
| hinge standoff | `k_wrist_crossbow_hinge_standoff` 4 mm | same | engineering choice: folded section 48 x 66 mm, inside the side-arm class target |
| trigger box | the pistol's rule, `n = 4` | same | the same hold as the pistol; the impalers' `n = 3` exists for their long spines |
| fire cue size factor | `k_size_sa` 1.19 | same | one size step above S, the inverse of `k_size_m` 0.84 |

Size result, today's pistol as the reference:

| | Width x length x height, mm |
|---|---|
| Pistol | 48 x 312 x 48 |
| Wrist crossbow folded (on the forearm) | 48 x 312 x 66 |
| Wrist crossbow open (in hand), envelope | 156 x 312 x 66 |

Length rule: a `static_assert` in `weapon_geometry.hpp` holds `weaponBoxHalfExtents(k_wrist_crossbow).forward <= weaponBoxHalfExtents(k_pistol).forward`, and the same for `right` of the folded envelope. If the pistol shortens through the side-arm class target, the crossbow follows by itself. If it shortens through a pistol case of its own, the assert stops the build until the crossbow's spine follows.

Bar fallback: if the hold, arm or snap rules fail on a new gun, shrink the half span to `spine.forward / 5`. If that fails too, stop and report; do not add a new exception list.

### Public API sketch

`unbound/common/weapon/weapon_type.hpp`:

```cpp
    k_ball_launcher,
    k_wrist_crossbow,
    k_wrist_crossbow_ex,
    k_chaingun_s,
```

`k_weapons`, `k_magazine_extensions`, `k_fuse_extensions` and `k_explosion_extensions` gain the rows of the table above. The explosion static_assert renames to `onlyTheExTipCrossbowsExplodeAndHitDirectly` and admits `k_wrist_crossbow_ex`; its comment in `weapon_description.hpp` says "the explosive-tip crossbows". `countsMidair` docs name the wrist crossbows with the impalers.

`unbound/game/weapon_rating.hpp`:

```cpp
/// \brief Whether the rating rule holds `t`'s `nominalDps` to `targetDps(...)` within
///   `k_rating_tolerance`. [exempt list as today] True for every other row, the wrist crossbows
///   included.
[[nodiscard]] constexpr bool ratingApplies(weapon::WeaponType t);
```

`unbound/modelling/weapon/weapon_geometry.hpp`:

```cpp
/// \brief Crossbow bars: impaler / ex-tip impaler s 2, m 4, l 6 (design data); wrist crossbow /
///   ex-tip wrist crossbow 1; 0 otherwise. Counts whole bars: equals
///   `(weaponParts(type).size() - 1) / 2` for those eight weapons.
[[nodiscard]] constexpr U8 crossbowLimbCount(weapon::WeaponType type);

/// \brief A crossbow half-limb's half span: `spine.forward / 4` for one bar (half the gun's
///   length, end to end), s/m/l 90/110/130 mm; 0 for a non-crossbow.
[[nodiscard]] constexpr MilliMeterI32 impalerLimbHalfSpan(weapon::WeaponType type);

/// \brief [as today, plus:] the wrist crossbows: the side-arm grip floor's section, like the ball
///   launcher: the muzzle is narrower than the bolt's physics radius, by intent.
[[nodiscard]] constexpr FrameOffsetMm weaponBoreHalfExtents(weapon::WeaponType type);

/// \brief [as today, plus:] wrist crossbow / ex-tip wrist crossbow (shared by both): 1 spine box
///   at offset 0 with the pistol's half extents, then 2 half-limbs of one bar at roll 0 with
///   `spins == false`, `folds == true`: the bar lies horizontal on the spine's top face, hinged at
///   `up = spine.up + k_wrist_crossbow_hinge_standoff`, `forward = spine.forward * 3 / 5`, half
///   width `k_wrist_crossbow_limb_half_width`, half thickness
///   `k_wrist_crossbow_limb_half_thickness`. Non-spinning at roll 0, so these parts fall under the
///   per-axis envelope rule, not the every-roll limb rule.
[[nodiscard]] constexpr std::span<WeaponPart const> weaponParts(weapon::WeaponType type);

/// \brief [as today, plus:] the wrist crossbows: `(max(spine.right, 2 * s), spine.forward,
///   max(spine.up, r + t))` with `s` the half span, `r` the hinge's `up`, `t` the half thickness:
///   the open bar at its one roll, not at every roll. Never longer than the pistol
///   (static_asserted).
[[nodiscard]] constexpr FrameOffsetMm weaponBoxHalfExtents(weapon::WeaponType type);

/// \brief [as today, plus:] the wrist crossbows: `(max(spine.right, w), spine.forward,
///   max(spine.up, r + t))` with `w` the limb's half width: the folded bar at its one roll. Its
///   `right` never exceeds the pistol's (static_asserted).
[[nodiscard]] constexpr FrameOffsetMm weaponFoldedHalfExtents(weapon::WeaponType type);

/// \brief [as today, with `n = 3` only for `crossbowLimbCount(type) > 1`]: a wrist crossbow takes
///   `n = 4`, the pistol's grip.
[[nodiscard]] constexpr std::optional<WeaponPart> weaponTriggerBox(
    weapon::WeaponType type, weapon::WeaponCategoryType carrier);
```

The `weaponBoxHalfExtents` and `classRuleHalfExtents` Doxygen widen "except the impalers" to name the wrist crossbows. `weaponMuzzleInset` keeps 0 ("the side arms"). `k_wrist_crossbow_parts` joins the `foldedLimbsStayOnTheSpine` static_asserts. `impalerEnvelope` and `foldedRadius` stay as they are, for two or more bars. The test for the every-roll limb bound limits itself to spinning limbs.

`src/unbound/audio/sound_cues.hpp`, `cueRecipe` `\detail`, k_fire families: "impaler (wrist crossbow, s, m, l); impaler ex (wrist crossbow ex, s, m, l)". Within those two families `nominal_hz` strictly falls from the wrist crossbow through s, m, l; the wrist crossbow is the family's recipe with every frequency times `k_size_sa`.

`src/unbound/serve/info_page/make_info_page.py`:

```python
def card_slug(weapon):
    """The anchor of a weapon's card: slug of its name for a sidearm (each sidearm has a card of
    its own, also when its family has sized rows), else slug of its family. `weapon_card` ids
    read `equipment-weapon-<card_slug>`, and `weapon_row` links `#equipment/weapon-<card_slug>`."""
```

Existing side arms' name equals their family, so their anchors stay.

`maps/tutorial_source/gen_tutorial.py`: `BOOTH_FLOORS[0]` gains `"wrist_crossbow"`, `"wrist_crossbow_ex"` after `"thumper"`. `tutorial.json` regenerated by running the script.

`k_snapshot_format_version = 72`.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `weapon_type.hpp`, `weapons.hpp`, `magazine.hpp`, `explosion.hpp`, `fuse.hpp` | `//unbound/common:weapon` | 777 |
| `unbound/modelling/weapon/weapon_geometry.hpp` | `//unbound/modelling:weapon` | 376 |
| `unbound/modelling/suit/hold_table.hpp` | `//unbound/modelling:hold_table` | 299 |
| `unbound/game/weapon_rating.hpp` | `//unbound/game:weapon_rating` | 127 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 108 |
| `src/unbound/audio/sound_cues.hpp` | `//src/unbound/audio:sound` | 48 |
| `maps/tutorial_source` | `//maps:all_fpsmaps` | 13 |

The tree has 979 cc and py targets, and `//unbound/common:weapon` reaches 777 targets. To keep the near-full rebuild to one, every edit to shared headers sits in step 1; steps 2 and 3 stay in `audio` and `serve`.

Expected size: 15 production and data files, about 5 test files, 1 scene script, 7 modules, about 90 coder turns. That is over the guide. Accepted: the developer split the draft into three plans and this is the last. A `WeaponType` cannot land without its table rows, model, booth and snapshot bump, because static_asserts and `TutorialMapArmoryTest` fail otherwise. Most of the files take one row.

Expensive architecture, for the developer: every weapon row rebuilds about 80 % of the tree, because one Bazel target (`//unbound/common:weapon`) holds the enum, the catalogue and every extension table, and each weapon also needs a physical booth. Worth a follow-up; not absorbed here.

## Acceptance criteria

1. Both weapons appear in the loadout screen and the browser config tab as side arms, on light, medium and heavy, and only for the side-arm slot.
2. Neither fits the arm slot or sits beside another side arm.
3. Each holds 1 round; firing empties it and no second round leaves before the reload ends. Holding the trigger fires once (not automatic).
4. Off-hand, a spent wrist crossbow reloads at half rate like every magazine weapon, and its row shows one pip.
5. Rounds per second over a reload cycle are below the S impaler's; each plain bolt's nominal damage is below the S impaler's; each passes the rating test for its category, profile and payload.
6. The plain bolt vanishes on contact as the impaler's does. The ex-tip bolt sticks, follows a walking target, and blasts after its fuse, with the ex-tip family's radius.
7. `weaponParts` holds a spine and two half-limbs of one horizontal bar, and every part lies inside the envelope. The gun is never longer than the pistol, and this holds at build time if the pistol changes. Folded, it is no wider than the pistol and inside the side-arm class target.
8. On every suit, the bar is folded while the gun rests on the forearm and opens in the hand; it folds at each end of the reload. The bar never turns.
9. On every suit, a shot leaves from the muzzle, and hold, arm and snap rules pass on the side-arm carrier.
10. `crosshair` for both is the impaler family's as defined by the default HUD: a vertical box with a centre line for the plain gun, a vertical box for the ex-tip.
11. Both have a fire cue of their family, higher than the S's.
12. The tutorial's top floor shows both booths west of the thumper, with name and stats signs. Taking a booth equips the gun in the side-arm position on every suit.
13. The info page shows a card for each under Sidearms, and an SA cell in the impaler and ex-tip impaler rows of the graph and table. All card ids are unique, and each row's link lands on its own card.
14. `k_snapshot_format_version` is 72 and the kernel hash is updated, with both named in the commit.
15. `tools/run_tests.sh` and the three merge gates pass.

## Test contract

Do not test: tuning literals (read the tables), exact mm of the bar, exact residuals, the hash value. A number appears below only where it is the developer's contract: magazine 1, one bar.

- `describe`, `weaponFromName`, `name`: both tokens round-trip; category side arm; family as in the Numbers table; projectile, behavior and payload equal the matching impaler's.
- `magazineRounds`: 1 for both. `magazineReload` > 0.
- `nominalDps`: `ratingApplies` true for both, and the rating test's tolerance holds for both.
- Relations to S: `nominalShotDamage(k_wrist_crossbow) < nominalShotDamage(k_impaler_s)`; `1 / reload` below `2 / (cooldown_s + reload_s)` of the S; explosion radius equals the ex S's.
- `countsMidair`: true for both. `countsForAccuracy`: true for both.
- `crossbowLimbCount`: 1 for both. `weaponParts(...).size() == 3`; the two half-limbs share roll 0, mirror in `offset.right`, fold, and do not spin. Same parts for both.
- `weaponBoxHalfExtents`: `forward <= ` the pistol's; both weapons equal; every part inside it per axis; `right` is `2 * impalerLimbHalfSpan`.
- `weaponBoreHalfExtents`: equals the ball launcher's.
- `weaponFoldedHalfExtents`: never larger than the box on any axis, strictly narrower in `right`, `right <=` the pistol's, and `right`, `forward` and `up` inside `weaponClassTarget(k_side_arm)`.
- `weaponGripHalfExtents`: equals the pistol's.
- `impalerLimbHalfSpan`: a quarter of the spine's half length for both; S, M and L unchanged.
- `weaponTriggerBox`: engaged on `k_side_arm`; its offset equals the pistol's.
- `crossbowSpinAngle`: 0 at every state of a shot and reload cycle.
- `weaponOpenFraction`: folded at rest, open held, and partly folded inside each end of the reload.
- `sidearmRestBox`, `sidearmInHandBox`, snap arc: add both guns to the `k_side_arms` arrays of `sidearm_snap_test.cc` and `forearm_mount_test.cc`.
- `weaponRowPipFills`: size 1; 1.0 when loaded, 0.0 when spent. `weaponRowReloadOverlay`: engaged during the reload.
- `cueRecipe`: both well formed; `nominal_hz` above the family's S; differ from every other family (`fireFamily` in the test maps them to impaler and impaler ex).
- Physics (through `stepWorld`): hold fire across two reload times with a wrist crossbow: exactly one `FireEvent`. Release and press after the reload: a second one. A press during the reload: none. An off-hand spent slot refills in twice the reload. The ex-tip bolt sticks to a wall and explodes after the fuse.
- Tutorial: `TutorialMapArmoryTest` covers both by its loops. `boothEquip` for each on each suit fills the side-arm position. Generator test: `booths()` unique and `--check` clean.
- `make_info_page`: `card_slug` of a sidearm with a sized family differs from that family's slug; `weapon_row`'s link equals its card's anchor; `graph_rows` places a sidearm of family `impaler` in that row's SA column; no duplicate `id=` in the rendered equipment section.
- Smoke: through `tools/info_stats` and the page build, `wrist_crossbow` carries `magazine` 1, is `graphed`, and its `ttk_s` passes the page's schedule check on every suit. In `GameServer`, a light with `melee,wrist_crossbow_ex,disc_launcher_s` spawns, switches to slot 1, fires once and reloads.

Existing suites that enumerate side arms or crossbows by hand and need the new rows (the coder lists them for the tester's audit): `weapon_geometry_test.cc` (`isImpaler`-style helper, limb counts), `sound_cues_test.cc` (`fireFamily`), `reload_motion_test.cc` only if a loop over magazine side arms assumes a left-hand motion.

## Playtest steps

Scene script for the art critic: `tools/scene_viewer/scenes/wrist_crossbow_a.sh`, modelled on `fold_a_impaler.sh`, for each of light, medium, heavy at 1280x720:

```sh
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit/held" --suit "$suit" \
    --weapons melee,wrist_crossbow --camera third --do "switch:1@0" --at 300 --size 1280x720
bazel-bin/tools/scene_viewer/scene_viewer --out "$out/$suit/rest" --suit "$suit" \
    --weapons melee,wrist_crossbow,chaingun_s --camera third --do "switch:2@0" --at 500 --size 1280x720
```

`P-WPN` (new step), `./play --host`, each suit in turn, 720p first person then third person:

- Loadout `L`: side arm Wrist Crossbow. In hand: the pistol's size with one thin horizontal bar across the top. Wrong: two bars, a gun longer or thicker than the pistol, or a bar through the fist. Over-corrected: too small to read as a crossbow.
- Draw a small gun: the crossbow lies folded on the right forearm, reading like the pistol with a thin rail on top. Wrong: the bar sticks out of the arm or through the torso.
- Fire at a wall from 5 m in third person: the bolt leaves the small muzzle. Judge whether a bolt larger than the muzzle reads as acceptable; the ball launcher does this by intent.
- Fire with the trigger held: one bolt, then the bar folds and opens within about 1 s; a second press fires. Wrong: a burst, or a shot with the bar folded.
- Ex-tip version at a wall and a bot: the bolt sticks, then a small blast after about 0.5 s.
- Judge: does one bolt per second feel like a side arm, next to the pistol and shotgun? Numbers follow the rule; the balance pass is issue 26-10-28-09.

Tutorial, gun range: ride the pipe to the top floor and walk west past pistol, shotgun and thumper to both new booths. Read both signs, take each one, shoot at the range.

Info page `/info`, Equipment: both cards under Sidearms; impaler rows show an SA cell in the graph; the weapon table links land on the wrist crossbow cards; both at 1280x720 and 1920x1080.

## Sequencing

1. One commit, because the tree only builds or passes with all of it. Work in this order, building as far as each part allows:
   - `weapon_type.hpp`, `weapons.hpp`, `magazine.hpp`, `fuse.hpp`, `explosion.hpp`. The tree builds, with `Tutorial*` red.
   - `weapon_rating.hpp`.
   - `weapon_geometry.hpp`.
   - `gen_tutorial.py`, then run it for `tutorial.json`. `Tutorial*` green.
   - Run the `search` binary of `tools/arm_layout` with `--suit <suit> --hold --report` for each suit. Paste only its `residual` lines for the two new guns on `k_side_arm` into `k_hold_cover_residuals`, and set the array size. Paste no curve. Apply the bar fallback if a hard rule fails.
   - Run the animation suites. `largestWeaponOf(k_side_arm)` still reads the open envelope, so it now returns a wrist crossbow, and the driven cases of `heldCases` run on it. A failure there takes the bar fallback.
   - `k_snapshot_format_version` 72, kernel hash last.
2. Sound: `k_size_sa`, `impalerFire()` and `impalerExFire()` helpers extracted from `fireRecipe`, `switch` cases, header Doxygen. Green.
3. Info page: `card_slug`, `weapon_card`, `weapon_row`. Green.
4. Scene script.

Depends on both earlier plans; runs alone.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan's excess over the size guide is stated and accepted.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
