# PLAN-tutorial-armory-gallery: booth outlines, gallery layout, arm-weapon booths, item models, teaching popups, flag purge, ball-launcher niche

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md ("SE building" booths, "Things that needs figuring out: pickup mechanic") plus the developer's round of 2026-10-27 (quoted under Goal).
Concept sources: guidance/unbound - weapons - public summary.csv rows "(kinetic),half damage, same knockback; can force flagdrop on direct hit (flies away (conced..))", "(shock),overcharge enemy (see melee); can force flagdrop on direct hit (drop without extra impuls)", "deployables,alternative to grenades, one takes all greande slots", "(marker),has target laser, marks enemies (one at a time) within certain range", "(protector),has beam gun, shoots down incoming projectiles within certain range/frequency"; guidance/unbound - loadout.csv row "arm-slot,all armors; usually grenades (# carried varies on armor), or deployables but also unique choices for replacing the arm are available (though this affects flagplay (see below))". No `guidance/deviation-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Runs after PLAN-tutorial-course-fixes (shared files: `gen_tutorial.py` and its outputs, `map_test.cc`, `gen_tutorial_test.py`, `director.*`, `ui/tutorial_view.hpp`, `shell/frame_assembly.*`).

## Goal

The developer's armory round, verbatim:

- "no Podest, just have an outline on the ground, the small bump catapults ego when walking over it."
- "the armor shall always be the first in the line (East most)"
- "grenades/mines lack models?"
- "order as follows: per payload per column (n-s) south-most: bouncy, then impact, sticky, hover mine, ground mine; payloads (west to east): explosive, kinetic, shock, rubber; this cluster is below the medium balcony."
- "melee weapons have their booths closer to the bots, at the same west level as the throwables (shock lance in shock column, normal in kinetic)"
- "deployables are in front of the heavy balcony, next to the west wall"
- "special weapons (rail, grapple) are further down the west wall, followed by the light weapons as arm weapons"
- "add popup dialog explaining: shock effect = Overcharged at first shock pick-up, cause flag drop without momentum; kinetic load: half damage, same impulse, cause flag drop with momentum; deployables: each gets their own short explanation; the protector mentions that the heavy deploys one if you pick it up; special and arm weapons: cannot play flag (will be purged when going into tunnel)"
- "remove the ball launcher from it's place, extend the leaky tube by 2m into the SW house, place it in a small niche ... (it is only available as Easter egg)" -- decided: the niche is behind the extended pipe's end, in the north wall; it may be reachable only by getting onto the pipe.
- Follow-up round: "only use light weapons for the arm-slot booths, add an "utility arm:" line above the weapon names for the arm variants. Shock popup should trigger also on shocklance" -- light weapons = the small (`_s`) weapons; side arms get no arm booth.

The armory is where the tutorial shows every weapon (backlog: "showcase all movement and weapon mechanics"); a sorted gallery, visible items, and one short explanation per mechanic that changes flag play make it teach instead of list.

## Scope

- In:
  1. Booth pads removed from the map; each live booth draws a glowing outline on the floor (3D).
  2. Strip floors: the armour booth first (east-most) on the small, medium and large floors; the ball launcher leaves the top floor.
  3. Ground: a 4 x 5 cluster of grenades and mines under the medium floor (columns by payload, rows by chassis), a melee row south of it; along the west wall, north to south: protector, marker, railgun, grapple, then the arm guns.
  4. Arm-weapon booths: every small (`_s`) weapon, handed to the arm; their name tags carry a "UTILITY ARM:" line above the weapon's name (a new optional `prefix` on name signs).
  5. Booth items with zero held box get models: thrown grenades, hover mines, ground mines, protector, marker, grapple.
  6. Teaching popups: shock (shock grenades and mines, and the shock lance), impulse (kinetic) payload, protector, marker, arm weapons; every popup (the existing two included) stays until dismissed.
  7. From the tunnel on (k_volcano), an arm that cannot handle a flag goes back to the default throw, respawns included.
  8. The leaky pipe continues 2 m into the house; a niche in the north wall behind its end holds the ball launcher booth.
  9. The k_booths tutor text describes the new layout.
- Out (follow-ups below): sign legibility and rim (issue 26-10-27-10), the 0.1 m box catapult in physics, booth sounds, any new weapon rule.

## Current state

- Booths: `tutorial/course.hpp` `Booth{kind, weapon, suit}`, `BoothKind {k_weapon, k_suit}`, `booths()` (`course.cpp` `makeBooths`: every WeaponType after `k_none` before `k_flag_throw`, then three armours), `boothZoneName`, `boothEquip` (slot by `weapon::category`; arm category -> `k_arm`), `suitSwapWeapons`. The director (`tutorial/director.{hpp,cpp}`) queues a booth on entry (`m_booth_inside`, `m_booth_queue`), applies it in `applyBooths` (refusal lines, `setAgentArm` for the arm, `setAgentWeapons`/`setAgentSuit` otherwise), makes it the respawn tools; booths live from k_booths; the protector booth triggers the heavy bot's own protector.
- Map (`maps/tutorial_source/gen_tutorial.py`): `BOOTH_FLOORS` (top floor: pistol, shotgun, thumper, ball_launcher; floors 1-3: the sized weapons then the suit, so the suit is west-most), `GROUND_BOOTHS` (three rows at `BOOTH_ROWS_Y` from `BOOTH_X0` westward), `booths()`, `booth_pads()` (0.1 m boxes, the bump), `booth_stands()`, `ground_tag_zs()`, `signs()`, `sw_building()` (north wall open only at the tunnel mouth), `leaky_pipe()` (15 segments `PIPE_A` -> `PIPE_B`, B at the east wall's inner face x -5), `zones()` (one `booth_<name>` zone per booth, `BOOTH_PAD` square, floor top to + `BOOTH_ZONE_H`). Measured: strip floors (x0, x1, top) = (-71, -5, 29), (-137, -71, 22), (-203, -137, 15), (-269, -203, 8); `STRIP_Y` (-24, -19); `HALL_X` (-269, -5); pipe plan direction (-0.990, -0.139); the pipe's floor at B is z 29 = the top floor's top; terrain outside the north wall at x -8..-4 is about 1 m.
- Props: `ui::TutorialProp` (`ui/tutorial_view.hpp`), `CourseProp` (`render/renderer_api.hpp`), `render/course_prop.hpp` (`coursePropEnvelope` uses `weaponBoxHalfExtents`, zero for every arm item, hence no grenade/mine/turret/grapple model), `render/entity_effects.cpp` `addCourseProp`. Helpers to reuse: `addDeployableModel`, the hover-mine discs and grenade sphere of `addHeldThrowable`, `heldGunHalfExtents` (`kinematics/weapon_pose.hpp`, non-zero for the grapple).
- Popups: `ui::TutorialPopupKind {k_shield, k_grenades}`, `TutorialView::popup` set "exactly while the active phase is k_disc or k_grenades" (`director.cpp` `popupFor`, `rebuildView`); `TutorialShell` (`tutorial/shell_state.hpp`) shows the view's popup unless that kind was dismissed (`std::array<bool, 2> m_popup_dismissed`), gates sim input while one is shown. Issue low-26-09-22-00 (popup flashes for one tick when a group dies early) is closed by this plan: delete the file and the `\todo ISSUE 26-09-22-00` link in `shell_state.hpp`.
- Signs: `SignContent` (`unbound/common/sign_content.hpp`: source, `text`, weapon, suit) reads `text` for k_text only; `signLines` (`unbound/game/sign_text.hpp`) gives the lines (names wrapped at `k_sign_wrap_columns` 14); `parseManifest` (`world/map_compile_lib.hpp`) accepts exactly text / weapon+show / suit+show plus placement keys and rejects unknown fields; `serializeManifest` exports signs 1:1; the `.fpsmap` writer (`world/map_data.cpp`) already stores `text` for every sign, whatever its source, so no binary layout changes. The segment font has a glyph for every printable character, ':' included.
- Flag arm: `TutorialDirector::ensureFlagArm` swaps a non-flag arm to the default throw only during k_grab and k_capture; `game::armCanHandleFlag` (grenade, protector, marker). Arm items: `ArmItem::k_weapon` (railgun and any arm gun), `k_grapple` cannot handle a flag.
- Issues touched (the orchestrator updates them): nit-26-10-26-23 (b) (suit capsules float above the pad) stays; nit-26-10-26-22 (a) and (g) change wording; low-26-10-27-10 (h) loses its `TAG_BLOCK_HALF` and "ground-row tags sit 7-10 m above" points (`ground_tag_zs` is deleted).

## Design

### Map layout (`gen_tutorial.py`, re-baked outputs)

All positions are booth (zone) centres; `BOOTH_DX` 6 m, `BOOTH_PAD` 2.5 m and `BOOTH_FLOOR_INSET` 13 m keep their values.

- Strip floors, each from `x1 - BOOTH_FLOOR_INSET` westward by `BOOTH_DX` on `STRIP_Y`'s middle, facing south:
  - floor 0 (top): pistol, shotgun, thumper;
  - floor 1: suit_light, then the six `_s` weapons (`SIZED_WEAPONS` order);
  - floor 2: suit_medium, then the six `_m`;
  - floor 3: suit_heavy, then the six `_l`, mortar, boom_blaster (west-most at x -264, inside the hall).
- Ground cluster under the medium floor, facing south: `CLUSTER_PAYLOADS = ("explosive", "impulse", "shock", "rubber")` columns west to east at x = (medium floor's x0 + x1) / 2 + (c - 1.5) * BOOTH_DX (= -179, -173, -167, -161); `CLUSTER_ROWS = ("ground_mine_%s", "mine_%s", "grenade_sticky_%s", "grenade_impact_%s", "grenade_bouncy_%s")` north to south at y = `CLUSTER_Y0` (-30) - r * `CLUSTER_DY` (8). Melee row one `CLUSTER_DY` further south (y -70): melee in the impulse column, shock_lance in the shock column (developer: "shock lance in shock column, normal in kinetic"; the game's kinetic payload is `k_impulse`, named "impulse" on every booth and screen).
- West-wall line, facing east, at x = `HALL_X[0] + WEST_LINE_INSET` (4.0; = -265) from y `WEST_LINE_Y0` (-30, 6 m south of the large floor's edge) southward by `WEST_LINE_DY` (6): protector, marker, railgun, grapple, then `arm_` + each `SIZED_WEAPONS` entry + `_s` (chaingun_s, disc_launcher_s, shuriken_launcher_s, impaler_s, impaler_ex_s, grenade_launcher_s; south-most at y -84; the heavy target bot's zone is 29 m east of the line and further south).
- Niche booth: ball_launcher, centre (`NICHE_X` middle, `SW_Y1 + NICHE_DEPTH / 2`) = (-6.5, -16.75), floor `NICHE_FLOOR_Z` 35.5; no facing (no stand, no tags: an Easter egg).
- `booths()` returns `(name, cx, cy, top, facing)`, facing "south", "east" or None, in the order above (strip floors top to large, cluster rows north to south each west to east, melee row, west line, niche).
- Pads: `booth_pads()` and `BOOTH_PAD_H` go; nothing solid marks a booth.
- Stands (`booth_stands()`, every booth with a facing): south-facing as today (north of the zone); east-facing: west of the zone, x from `cx - BOOTH_PAD / 2 - STAND_GAP - STAND_DEPTH` to `cx - BOOTH_PAD / 2 - STAND_GAP`, y `cy +- STAND_W / 2`.
- Signs: name tag `TAG_Z` above the booth's floor for every booth with a facing (ground rows no longer rise: delete `ground_tag_zs`, `TAG_VIEW_DIST`, `TAG_EYE_H`, `TAG_ROW_GAP`, `TAG_BLOCK_HALF`); south: at `(cx, tag_y(cy))`, yaw `SIGN_YAW_SOUTH`; east: at `(cx - BOOTH_PAD / 2 - TAG_BACK, cy)`, yaw 0. Stats sign on the stand's face toward the booth (south face, yaw `SIGN_YAW_SOUTH`; east face, yaw 0), `STATS_FACE_GAP` off it. An `arm_<w>` booth's sign content is `{"weapon": "<w>", ...}` (the `arm_` prefix stripped); its name tag adds `"prefix": "UTILITY ARM:"` (`ARM_TAG_PREFIX`), so the tag reads that line above the weapon's name; its stats sign has no prefix.
- Pipe extension: `pipe_extension()` = one level arc (no slope) of plan length `PIPE_EXTENSION` 2.0 m continuing the pipe's plan direction past `PIPE_B`, axis z = `PIPE_B`'s z, radius `PIPE_R`, thickness `PIPE_WALL`, sweep `PIPE_SWEEP_DEG`, edge rounded, its open quarter at 6 o'clock (`sweep_start_deg` = 45 by `leaky_pipe()`'s rule). Its floor is open onto the top floor's slab (top 29 = the pipe's floor at B), its top closed (outer top at z 35.3), so a player can stand on it. `leaky_pipe()` keeps its 15 segments.
- Niche: `NICHE_X = (-8.0, -5.0)` (interior x; its east side is the east wall's line x -5..-4), `NICHE_DEPTH = 2.5` (interior y from `SW_Y1` -18 to -15.5), `NICHE_FLOOR_Z = 35.5` (0.2 m above the extension's top), `NICHE_H = 2.5` (fits the heavy suit), `NICHE_WALL = 0.5`. `sw_building()` splits the north wall's east box around the opening x `NICHE_X`, z `NICHE_FLOOR_Z .. NICHE_FLOOR_Z + NICHE_H` (the wall stands below and above it). `niche()` = the alcove outside the wall: floor box (x `NICHE_X[0] - NICHE_WALL .. SW_X1`, y `SW_Y1 .. SW_Y1 + NICHE_DEPTH + NICHE_WALL`, z `NICHE_FLOOR_Z - NICHE_WALL .. NICHE_FLOOR_Z`), roof box (same x/y, z `NICHE_FLOOR_Z + NICHE_H .. + NICHE_WALL`), west wall (x `NICHE_X[0] - NICHE_WALL .. NICHE_X[0]`), east wall (x `NICHE_X[1] .. SW_X1`), back wall (y `SW_Y1 + NICHE_DEPTH .. + NICHE_WALL`), the walls over the floor-to-roof span. Reached from the top floor by jetting up the north wall under the opening, or from the extension's top (3.8 m north of it).
- `structures()` loses `booth_pads()`, gains `pipe_extension()` (after the catch ramp) and `niche()` (after `sw_building()`).

### Booth table and director (tutorial)

- `BoothKind::k_arm_weapon`: a weapon handed to the arm. `booths()` appends one per weapon whose category is `k_small`, in WeaponType order (6 booths; developer: "only use light weapons for the arm-slot booths"). `boothZoneName`: `"booth_arm_" + weapon::name`. `boothEquip`: slot `k_arm` for `k_arm_weapon`. The director's existing arm path (`setAgentArm`, switching off the arm slot first) applies it unchanged.
- Popups: `boothPopup(booth)` (pure, `course.hpp`) names the popup an applied booth raises; the shock lance raises the shock popup (developer), the blade nothing. The director keeps `m_popup_raised` (one bool per kind) and `m_popup_queue` (kinds in raise order): raising a kind not raised before this run appends it; entering a row with `Step::popup` raises that kind; applying a booth (not refused) raises `boothPopup(booth)` when set. Every `beforeTick` drops from the queue each kind `app_state.popups_dismissed` holds. `rebuildView` sets `view.popup = popupFor(front)`, nullopt for an empty queue.
- `TutorialAppState::popups_dismissed` carries the shell's dismissed set to the director; `TutorialShell` sizes its dismissed array by `k_tutorial_popup_kind_count` and reports it in `appState()`.
- Flag purge: `ensureFlagArm` runs while k_volcano, k_grab or k_capture is active (k_volcano is entered by reaching "tunnel_entrance"); besides swapping the live arm it sets the stored respawn tools' k_arm entry to `k_none` when that arm cannot handle a flag, so a respawn never brings it back. The tutor line stays once per phase.
- Texts (`director.cpp` `popupFor`; `{throw}` is a key placeholder, `{S}`/`{P}`/`{R}` numbers formatted from the named constants):
  - k_shock_payload, "SHOCK": "Shock weapons -- the shock lance, shock grenades and shock mines -- overcharge whoever they hit for {S} s: no energy regeneration and no arm, and the hit costs them {P} % of their energy as armour. An overcharged flag carrier drops the flag where they are, without a push." (True for the lance too: its hit overcharges, and `dropFlagsOfOverchargedCarriers` drops an overcharged carrier's flag.) ({S} whole seconds of `k_overcharge_ns`, {P} `k_shock_damage_percent_of_energy`, `unbound/game/shock.hpp`.)
  - k_impulse_payload, "IMPULSE": "Impulse rounds do half the damage of explosive ones but push just as hard: move enemies around, or yourself. A direct hit with a thrown impulse grenade or mine knocks a carried flag loose and sends it flying."
  - k_protector, "PROTECTOR": "The protector turret shoots down slow enemy rounds near it: grenades, discs, mortar shells. It takes every grenade slot, so only the heavy suit carries one; set it down with {throw}. Stepping onto this booth makes the heavy target bot set down its own -- see what still gets through."
  - k_marker, "MARKER": "The marker turret locks its laser on the nearest enemy it can see within {R} m and keeps them marked, so your whole team sees where they are. Set it down with {throw}." ({R} whole metres of the marker row's range, `weapon::Marker`.)
  - k_arm_weapons, "ARM WEAPONS": "The rail gun, the grappling hook and the guns along the west wall replace your grenade arm, and an arm holding one cannot carry a flag. When you head into the tunnel to the volcano, your arm goes back to grenades."
- `steps.hpp` k_booths message: "This is the armory. Step into a booth's outline to take what it shows. Side arms are on this floor; small, medium and large weapons on the floors stepping down to the west, each with its armour booth first in line -- bigger weapons need heavier armour. On the ground: grenades and mines by payload below the medium floor with the melee weapons in front, and turrets, rail gun, hook and arm guns along the west wall. The floors are open to the hall; jet up from there."

### Sign prefix (common, game, world)

- A weapon or suit name sign may carry a literal first line: `SignContent::text`, read for k_weapon_name and k_suit_name as that prefix (empty = none). No new field, so `SignContent` equality, the `.fpsmap` writer and reader (which already store `text` for every source) are unchanged; re-bake all maps anyway (the tutorial's tags change).
- Manifest key `"prefix"` (string): allowed only on a weapon or suit entry with `"show": "name"`; non-empty, printable ASCII, no '\n', at most `k_sign_wrap_columns` characters. Failures: `"prefix needs show name"` (on a stats entry; on a text entry "prefix" stays an unknown field), `"prefix is empty"`, `"prefix holds a character outside printable ASCII"`, `"prefix is longer than 14 characters"` (the number from `k_sign_wrap_columns`). `validateSigns` checks the same for a baked map's name signs (a non-empty `text` on a stats sign fails `"stats sign carries text"`). `serializeManifest` writes `"prefix"` when `text` is non-empty on a name sign, so export -> re-bake round-trips.
- `signLines`: for k_weapon_name / k_suit_name with a non-empty `text`, that text is the first line, then the wrapped name lines. The block stays centred on `position_mm`, so a prefixed tag grows by one line pitch upward and downward; at the tag's 0.32 m cap height that is 0.24 m each way, well inside the 6 m booth pitch.
- Edges: none new (`world -> game`, `render -> game` exist). `maps/tools/map_pack.py` passes sign JSON through unchanged; the map editor's sign support is out of scope (issue 26-09-13-12 tracks its unverified state).

### Rendering (render, shell)

- `ui::TutorialProp` gains the booth zone's footprint AABB half extents and its z_span min (the director fills them where it builds the props in `rebuildView`); `frame_assembly.cpp` copies them into `CourseProp`.
- `render/course_prop.hpp`: `CoursePropFigure`, `coursePropFigure`, `coursePropOutline`; `coursePropEnvelope` switches to `heldGunHalfExtents` (non-zero for the grapple). `addCourseProp` draws by figure: k_gun as today (the grapple's parts in `k_grapple_line_color`, like `addArmWeaponBox`); k_grenade an opaque sphere of `projectileHeadRenderRadiusMm(projectile(w)) * k_course_prop_scale` in `color_for_weapon(w)`; k_hover_mine the two hover-mine discs at their own size in `mineCoreColor(payload(w))` (as `addHeldThrowable`); k_placed `addDeployableModel` of a `DeployableState` with kind k_protector_turret / k_marker_turret / k_mine (payload `payload(w)`, not hovering, full hitpoints) at its own size, turning like a gun, owner colours `k_course_prop_outline_color`; then the outline bars, each `addOrientedBox` in `k_course_prop_outline_color` glowing `GlowLevel::k_bright`.
- Constants (engineering choices): `k_course_prop_outline_color` {0.85, 0.65, 0.2, 1} (the booth tags' gold, `BOOTH_COLOR`), `k_course_prop_outline_width_mm` 80, `k_course_prop_outline_height_mm` 20, `k_course_prop_outline_lift_mm` 5 (clear of the floor's face, no z-fight).
- No new dependency edge: `render -> common` (weapon behaviour, payload), `render -> kinematics` (deployable half extents) and `render -> animation` exist.

### Public API sketch

```cpp
// src/unbound/tutorial/course.hpp
/// \brief What a booth hands out.
/// \detail k_weapon: a weapon into the slot its category selects; k_suit: an armour;
///   k_arm_weapon: a small-category weapon into the arm (InventorySlot::k_arm).
enum class BoothKind : std::uint8_t { k_weapon, k_suit, k_arm_weapon };

/// \brief Every booth of the armory: one k_weapon booth per WeaponType except k_none and
///   k_flag_throw, in WeaponType order; then the light, medium and heavy armour (k_suit); then
///   one k_arm_weapon booth per weapon whose weapon::category is k_small, in WeaponType order.
///   Pure.
[[nodiscard]] std::span<Booth const> booths();

/// \brief "booth_" + weapon::name(b.weapon) for a k_weapon booth, "booth_arm_" +
///   weapon::name(b.weapon) for a k_arm_weapon booth, "booth_suit_" + suit::name(b.suit) for a
///   k_suit booth. Pure.
[[nodiscard]] std::string boothZoneName(Booth const& b);

/// \brief Weapon booth `booth.weapon` taken by a `suit` holding `weapons` (loadout form) with
///   `current_slot` equipped.
/// \detail The slot: k_arm for a k_arm_weapon booth; for a k_weapon booth by weapon::category
///   (side arm k_weapon_1, small k_weapon_2, medium k_weapon_3, large k_weapon_4, melee k_melee,
///   arm k_arm). Then as before: new = weapons with that slot set; valid for `suit`: refusal
///   k_none, weapons new, current_slot the booth's slot (unchanged `current_slot` when the slot
///   is k_arm); otherwise unchanged with k_needs_medium when valid for medium, else
///   k_needs_heavy. Pure.
/// \pre booth.kind is k_weapon or k_arm_weapon; validateLoadout(Loadout{suit, weapons});
///   weapons[current_slot] != k_none.
[[nodiscard]] BoothResult boothEquip(Booth const& booth, suit::SuitType suit,
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
    std::uint8_t current_slot);

/// \brief The teaching popup applying `booth` raises, or nullopt.
/// \detail k_shock_payload for k_shock_lance and for a weapon with weapon::isArmThrowable and
///   payload k_shock; k_impulse_payload for an arm throwable with payload k_impulse; k_protector for k_protector; k_marker
///   for k_marker; k_arm_weapons for a booth whose weapon goes into the arm (boothEquip's slot
///   k_arm) with armItemForWeapon ArmItem::k_weapon or ArmItem::k_grapple (railgun, grapple,
///   every k_arm_weapon booth); nullopt for every other weapon (the melee blade included) and
///   every k_suit booth. Pure.
[[nodiscard]] std::optional<ui::TutorialPopupKind> boothPopup(Booth const& booth);
```

```cpp
// unbound/common/sign_content.hpp, SignContent
/// \detail `text` is read for k_text (the whole sign: printable ASCII and '\n') and, when
///   non-empty, for k_weapon_name and k_suit_name (a prefix line: printable ASCII, no '\n', at
///   most k_sign_wrap_columns characters); it is empty for the two stats sources. `weapon` for
///   the two weapon sources (never k_none); `suit` for the two suit sources. Equality compares
///   every field.

// unbound/game/sign_text.hpp
/// \brief The lines a sign shows, top to bottom, every line printable ASCII (0x20..0x7E).
/// \detail As today, plus: for k_weapon_name / k_suit_name with a non-empty `text`, `text` is
///   the first line, followed by the wrapped name lines (the name wraps as without a prefix).
/// \pre As today; a name source's non-empty `text` is printable ASCII without '\n'.
[[nodiscard]] std::vector<std::string> signLines(SignContent const& content);

// src/unbound/world/map_compile_lib.hpp, parseManifest's sign paragraph, added:
/// A weapon or suit entry with "show": "name" may carry "prefix" (a string, into
/// SignContent::text): failures "prefix needs show name" (on a stats entry; on a text entry it
/// is an unknown field as today), "prefix is empty", "prefix holds a character outside
/// printable ASCII" ('\n' included), "prefix is longer than <k_sign_wrap_columns> characters".
// validateSigns: the same prefix checks on a baked name sign; a stats sign with non-empty text
// fails "stats sign carries text". serializeManifest writes "prefix" for a name sign with
// non-empty text.
```

```cpp
// src/unbound/ui/tutorial_view.hpp
/// \brief Which teaching popup the tutorial shows.
enum class TutorialPopupKind : std::uint8_t {
    k_shield, k_grenades, k_shock_payload, k_impulse_payload, k_protector, k_marker,
    k_arm_weapons
};
/// \brief Number of TutorialPopupKind values.
inline constexpr std::size_t k_tutorial_popup_kind_count = 7;

// TutorialProp, added:
/// \brief Half the booth zone's footprint AABB in x and y, mm: the floor outline's extent; 0 =
///   no outline.
double half_x_mm = 0.0, half_y_mm = 0.0;
/// \brief The booth zone's z_span min, mm: the floor the outline lies on.
double floor_z_mm = 0.0;

// TutorialView::popup, contract replaced:
/// \brief The front of the director's popup queue (TutorialDirector::afterTick): the oldest
///   raised kind the shell has not reported dismissed (TutorialAppState::popups_dismissed), its
///   title and body key-substituted and free of `{`; nullopt when none is pending. A kind is
///   raised at most once per run.
std::optional<TutorialPopup> popup;
```

```cpp
// src/unbound/tutorial/app_state.hpp, TutorialAppState
/// \brief Per TutorialPopupKind (index = its value): the shell dismissed that kind's popup this
///   run; stays true. The director drops a dismissed kind from its popup queue.
std::array<bool, ui::k_tutorial_popup_kind_count> popups_dismissed{};
```

`TutorialShell` (`shell_state.hpp`): class detail and `appState()` add "popups_dismissed: true for every kind whose popup_dismissed was taken this run"; `m_popup_dismissed` sized `ui::k_tutorial_popup_kind_count`; the `\todo ISSUE 26-09-22-00` line goes.

`TutorialDirector` Doxygen (`director.hpp`), added to `beforeTick`: "Drops from the popup queue every kind `app_state.popups_dismissed` holds (before any other effect of this call)." Added to `afterTick`: "Popups: entering a row with `Step::popup` raises that kind; applying a booth (not refused) raises `boothPopup(booth)` when set; raising a kind not raised before this run appends it to the popup queue, raising it again does nothing; `view().popup` is popupFor(the queue's front), nullopt when empty." `ensureFlagArm`: "While k_volcano, k_grab or k_capture is active (not completed) ... additionally, when the stored respawn tools hold an arm entry whose arm item cannot handle a flag, that entry becomes k_none." The class's "Booths" paragraph names k_arm_weapon booths with the arm path.

```cpp
// src/unbound/render/renderer_api.hpp, CourseProp, added:
/// \brief Half extents (x, y) of the booth's floor outline and the floor's z, world mm; the
///   outline is drawn only when both half extents are > 0.
double outline_half_x_mm = 0.0, outline_half_y_mm = 0.0, floor_z_mm = 0.0;
```

```cpp
// src/unbound/render/course_prop.hpp
/// \brief How a course prop is drawn.
enum class CoursePropFigure : std::uint8_t { k_none, k_suit, k_gun, k_grenade, k_hover_mine,
                                             k_placed };

/// \brief The figure of `prop`: k_suit when prop.suit is set; else by prop.weapon: k_none for
///   k_none; k_hover_mine for a weapon whose weapon::behavior is k_hover; k_placed for
///   k_protector, k_marker and every weapon whose behavior is k_placed (ground mines);
///   k_grenade for every other weapon::isArmThrowable weapon (impact, bouncy, sticky
///   grenades); k_gun for every other weapon (slot guns, melee weapons, railgun, grapple), each
///   with heldGunHalfExtents > 0 on every axis. Pure.
[[nodiscard]] CoursePropFigure coursePropFigure(CourseProp const& prop);

/// \brief The prop's weapon envelope at `now_ns`: as before, with half_extents =
///   heldGunHalfExtents(prop.weapon) * k_course_prop_scale.
/// \pre coursePropFigure(prop) == k_gun; now_ns >= 0.
[[nodiscard]] WeaponBoxPose coursePropEnvelope(CourseProp const& prop, std::int64_t now_ns);

/// \brief One axis-aligned bar of a booth's floor outline, world mm.
struct CourseOutlineBar {
    Vec3d center_mm;
    Vec3d half_extents_mm;
};

/// \brief The floor outline of `prop`: empty unless outline_half_x_mm > 0 and
///   outline_half_y_mm > 0; else four bars, k_course_prop_outline_height_mm tall, bottoms at
///   floor_z_mm + k_course_prop_outline_lift_mm, k_course_prop_outline_width_mm wide, their
///   outer faces on the rectangle centre_mm.xy +- (outline_half_x_mm, outline_half_y_mm): north
///   and south bars spanning the full x extent, east and west bars between them (no overlap).
///   Pure.
[[nodiscard]] std::vector<CourseOutlineBar> coursePropOutline(CourseProp const& prop);
```

Generator (`gen_tutorial.py`, docstrings carry these; `gen_tutorial_test.py` tests them): `booths()` -> `(name, cx, cy, top, facing)` per the layout above; `booth_stands()` one stand per booth with a facing, on the side away from the hall's view; `pipe_extension()`; `niche()`; `sw_building()` with the niche opening.

## Acceptance criteria

1. No structure top lies within 0.2 m above any booth zone's floor inside its footprint (no pad); every live booth draws a glowing outline of its footprint in 3D.
2. On floors 1, 2 and 3 the armour booth is the east-most booth; the top floor holds pistol, shotgun and thumper only.
3. The ground cluster: four columns west to east explosive, impulse, shock, rubber, x-centred under the medium floor; rows north to south ground mine, hover mine, sticky, impact, bouncy, the north row south of the medium floor's edge; melee and shock lance south of the bouncy row in the impulse and shock columns.
4. The west line: protector, marker, railgun, grapple, then the six small arm guns, north to south in that order, every one within 5 m of the west wall's inner face, the first south of the large floor's edge and in front of it (x within the large floor's range); each faces east (stand west of the booth, tags facing east).
5. `booths()` holds the arm booths per its Doxygen (small weapons only); taking an arm booth puts its weapon in the arm for every suit and leaves the current slot (or moves off the arm slot first). Each arm booth's name tag shows "UTILITY ARM:" above the weapon's name; no other sign has a prefix.
5a. The `"prefix"` manifest key parses, validates, bakes, exports and re-bakes per its Doxygen; every other map's signs are unchanged.
6. Every booth's prop draws a model: `coursePropFigure` is not k_none for any booth.
7. Applying the first shock booth (a shock throwable or the shock lance), impulse-payload throwable, protector, marker, and arm-weapon booth each raises its popup once per run; every popup, the shield and grenade ones included, stays until dismissed; queued popups follow one another after dismissal; a dismissed kind never returns.
8. From k_volcano on, the ego's arm never holds the railgun, the grapple or an arm gun after a `beforeTick`, respawns included; the tutor line comes at most once per phase.
9. The pipe continues 2 m into the house with a closed top and an open bottom flush with the top floor; the ball launcher booth lies in a niche behind its end, through an opening in the north wall; every suit can reach it from the top floor (physics test).
10. The k_booths message matches the layout; `resolveCourseMap(tutorial map).problems` is empty.
11. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`, `gen_tutorial.py --check` all pass.

## Test contract

- `signLines` (sign_text_test): a weapon name and a suit name with a prefix: the prefix first, then exactly the unprefixed lines; empty prefix: unchanged; a prefix of exactly `k_sign_wrap_columns` characters stays one line; text and stats sources unchanged.
- `parseManifest` / `validateSigns` / `serializeManifest` (map_compile tests): a prefixed weapon and suit name sign parses into `text`; each failure message above in its class (stats entry, empty, '\n', a byte >= 0x7F, one character too long); export of a prefixed sign writes "prefix" and re-bakes to an equal `MapSign`; an unprefixed sign exports without "prefix".
- `booths()` / `boothZoneName` (course_test): the k_arm_weapon booths are exactly the small-category weapons, in WeaponType order, after the armours; names unique; zone names for each kind follow the prefix rule. Relations, not counts as literals (count = number of WeaponTypes matching the category rule).
- `boothEquip` (course_test): classes: k_arm_weapon booth on each suit -> weapons[k_arm] = the booth weapon, current_slot unchanged, refusal none; k_weapon booths keep today's behaviour (existing tests). Precondition violation (k_suit booth) is undefined: not tested.
- `boothPopup` (course_test): one representative per class: shock / impulse grenades and mines (each chassis), shock lance (k_shock_payload), melee blade (nullopt), protector, marker, railgun, grapple, an arm booth, the same weapon as a k_weapon slot booth (chaingun_s: nullopt), explosive and rubber throwables (nullopt), every armour (nullopt).
- Director (director_test, existing harness): (a) entering k_disc shows k_shield; it stays after k_disc completes until `popups_dismissed[k_shield]`, then the view's popup is the next queued kind or nullopt; (b) booth popups: applying a shock grenade booth then a protector booth on a heavy queues SHOCK then PROTECTOR; reapplying a shock booth does not requeue; a refused protector booth (light) raises nothing; (c) every popup body is free of `{`; (d) arm booth applied: arm item k_weapon, slot unchanged; from the arm slot, moved off first; (e) flag purge: with the grapple or an arm gun in the arm at the k_tunnel -> k_volcano advance, the next beforeTick leaves the default throw, the tutor line once; a later respawn (K) during k_volcano arrives without it; before k_volcano the arm is kept.
- `TutorialShell` (shell_state_test): `appState().popups_dismissed[k]` turns true exactly when a dismiss of kind k is taken (after the minimum open time); a view still reporting a dismissed kind shows nothing; a new kind reported after a dismissal shows with its own minimum open time.
- `coursePropFigure` / `coursePropOutline` (render test, new or course_prop_test): figure per class (suit, each behaviour, protector, marker, grapple, a slot gun, melee); every WeaponType except k_none and k_flag_throw (the booths' weapons; render must not depend on tutorial) maps to a figure other than k_none; outline: four bars inside the rectangle, outer faces on it, bottoms at floor + lift, no two bars overlapping; empty for a zero half extent. Do not test colours or the draw calls.
- frame_assembly_test: a TutorialProp with half extents and floor z yields a CourseProp with the same outline fields.
- Map (map_test.cc from the baked map; gen_tutorial_test.py for generator functions): criteria 1-4 and 9 as relations over zones and structures; every arm booth's name sign has `text` "UTILITY ARM:" (the developer's wording, a documented contract) and no other sign of the map is a name sign with non-empty `text`; `TheNorthWallIsSolidExceptAtTheTunnelMouth` becomes "... except at the tunnel mouth and the niche opening"; the booth tests (`test_booths_are_unique_rows_westward_on_known_floors`, `test_booth_pads_sit_on_their_floor_under_each_booth`, `test_every_booth_has_a_course_zone`) are rewritten for the new layout and the pad's absence; `FifteenPipeSegments...` still finds exactly 15 segments; the extension's axis z equals B's, its floor equals the top floor's top, its open quarter is at 6 o'clock.
- Physics (map_test.cc, `TutorialMapPhysicsTest`): for every suit, standing on the top floor 0.6 m south of the north wall under the niche's opening, controller: yaw north, forward held, jet held while the feet are below `NICHE_FLOOR_Z` + 0.3 m: within 4 s the feet lie in the "booth_ball_launcher" zone. `EverySuitWalksFromTheArmoryIntoTheTunnel` and the pipe-ride tests stay green.
- Smoke (director_test): from k_booths with the ego on the ground: step into "booth_grenade_impact_shock" -> arm holds that grenade, popup SHOCK; report it dismissed -> no popup; step into "booth_arm_chaingun_s" -> arm item k_weapon, popup ARM WEAPONS; dismiss; advance to k_volcano -> default throw and the tutor line.
- Not tested: popup wording beyond "no `{` left" and titles, outline constants, booth spacings, sign positions as literals, model looks.

## Playtest steps

- P-MOD-28 Tutorial armory gallery (`./play --tutorial` to k_booths, 3D, 1280x720 and 1920x1080; light, then heavy via M):
  1. Walk over every kind of booth: no bump, no launch; each shows a gold outline on the floor and a turning model: grenades as balls, hover mines as discs, ground mines, protector, marker and hook as their models (Wrong: an empty booth; Over: outlines that glare from across the hall).
  2. Floors: each sized floor starts with its armour on the east; the top floor has no ball launcher. Ground: the 4 x 5 grid under the medium floor reads by column (payload) and row (chassis); melee and lance in front; the west wall line from protector to the arm guns, tags readable facing the hall; each arm gun's tag reads "UTILITY ARM:" above its name, no other tag has that line.
  3. Popups: first shock grenade -> SHOCK; first impulse grenade -> IMPULSE; protector (heavy) -> PROTECTOR and the heavy bot sets its own; marker -> MARKER; railgun, hook or an arm gun -> ARM WEAPONS; each once, each readable at both resolutions, none flashing away (take two quickly: the second follows the first).
  4. Take the hook, go into the tunnel: the arm returns to grenades with the tutor line; respawn (K): still grenades.
  5. Easter egg: get onto the pipe's end inside the house (or jet up the north wall above it) and find the niche with the ball launcher; take it (Wrong: unreachable for heavy; Over: visible from the hall entrance as an obvious target).
- P-MAP-31 SW house niche from outside (`/map tutorial`, roam, 3D): the alcove reads as a small box on the house's north face at about 35 m, not as a hole in the wall; no sky gap around the pipe's extension inside.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Popup kinds and queue: `TutorialPopupKind` + count, `TutorialAppState::popups_dismissed`, `TutorialShell` (dismissed array, appState), director queue (phase popups only), tests; delete issue 26-09-22-00 and its link.
2. Flag purge from k_volcano (director, tests).
3. Sign prefix: `SignContent` doc, `signLines`, `parseManifest`, `validateSigns`, `serializeManifest` and their tests; re-bake every map (`bazel build //maps:all_fpsmaps`); no map uses it yet.
4. Booth table and map, one commit (`resolveCourseMap` requires a zone for every booth, so the table and the baked map change together): `BoothKind::k_arm_weapon`, `booths()`, `boothZoneName`, `boothEquip`, `boothPopup`, director booth popups; generator layout, stands, signs, pad removal, pipe extension, niche, north wall split, re-bake (`python3 maps/tutorial_source/gen_tutorial.py`); k_booths message; course, director, gen and map tests.
5. Props: `TutorialProp` outline fields, director fill, frame_assembly copy, `CourseProp` fields, `coursePropFigure`, `coursePropOutline`, `coursePropEnvelope` on `heldGunHalfExtents`, `addCourseProp` figures and outline, tests.

Steps 1, 2, 4 and 5 touch `director.cpp`; run all five in order (step 3 touches none of their files and may go first). Not parallel with PLAN-tutorial-course-fixes.

## Open questions

None.

## Out of scope / follow-ups

- A walking suit is launched by a 0.1 m box (the old pads): a physics defect (step-up or depenetration at a low box edge) to file as an issue; this plan only removes the pads.
- Booth item scale for placed and hover figures (drawn at their own size; the art critic judges).
- Popups for explosive and rubber payloads.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
