# PLAN-small-6-flag-reach-head-clearance: the arm reaching for a flag passes clear of the head

Status: draft (parked for the developer: probes 1 and 2 show that neither an elbow hint nor a lifted elbow keeps the arm out of the helmet; the remaining fixes change how the reach looks or where the arm is mounted, see "Open questions". Probe sources stay below for the next probe.)
Pair: normal (expected; one new pose rule in one file, relation tests whose pins move)
Backlog source: docs/backlog/list-of-small-changes.md, line 8: "when reaching for flag sometimes the arm clips head (you look into it, but is also seen from 3d) -> animation shall lift the arm so it clears the head"
Concept sources: none (presentation pose; no sheet row on arm animation).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

While a suit reaches for a flag or pulls a grabbed one in, its utility arm never passes through its own helmet. In first person the camera sits in the head and sees the arm's inside; in third person the arm visibly cuts the helmet. The draft's fix direction: lift the arm so it clears the head.

## Scope

- In: the two flag poses of the utility arm, both posed through `detail::flagReachJoints` (the approach reach of an `armCanHandleFlag` item and the pull-in of a grabbed flag), for every suit, every view pitch in [-80, +45] degrees, every bearing of the flag, every distance at which the reach is shown in play (horizontal `d` in (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`), see "Current state"), and flag heights `|dz| <= k_flag_grab_half_height_mm / 2` (1500 mm) promised; `|dz|` up to the full 3000 mm measured, not promised.
- Out:
  - the human arms (`human_arm_pose.hpp`, `PLAN-anim-split-2-human-arm`);
  - the throw (already routed through `k_fling_ready` to keep segment 3 out of the head, `armPose` Doxygen, `arm_pose.hpp` "`via(A, B, t)` passes through the fling-ready pose");
  - the flag pole clipping the body (`k_flag_swing_clearance_mm` handles the pole);
  - the pull-in path itself (`flagPullInGrip`'s waypoints stay; only the arm that follows the grip changes);
  - the arm root's position (`suitGeometry(suit).arm.root`): moving the mount is a suit-layout change, not this plan;
  - 2D (draws the same chain, has no head);
  - the carried flag (`k_flag_carry` keyframe, idle, no reach).

## Current state (read on `main` 0f72680; `arm_reach`, `arm_pose` and `flag_step` unchanged by 2db5ea6 and 1160028)

- `src/unbound/animation/arm_reach.{hpp,cpp}` (part of target `//src/unbound/animation:pose`):
  - `detail::armReachJoints(root, target, lengths, hint)` (`arm_reach.hpp:52`, body `arm_reach.cpp:15-20`): `solveTwoBone(root, target, l1 + l2, l3, hint)`; `joint[1]` the midpoint of `root` and `joint[2]`, so segments 1 and 2 are in line and the elbow `joint[2]` bends toward `hint`.
  - `detail::flagReachJoints(root, grip, lengths, chest)` (`arm_reach.hpp:63`, body `arm_reach.cpp:23-27`): `armReachJoints(root, grip, lengths, chest.up)`. Its Doxygen says the elbow bends toward `chest.up` and names both flag sites.
  - `k_flag_reach_lead_mm = 3000 mm` (`arm_reach.hpp:27`), `k_flag_pull_in_ns = 300 ms` (`arm_reach.hpp:41`), `detail::flagReach` (`arm_reach.cpp:43-63`, weight `clamp((k_flag_grab_radius_mm + lead - d) / lead, 0, 1)`), `flagPullInGrip` (`arm_reach.hpp:152`).
- `unbound/game/flag.hpp:70,72`: `k_flag_grab_radius_mm = 1500 mm`, `k_flag_grab_half_height_mm = 3000 mm`.
- Where the reach is seen: the sim grabs a takeable enemy flag (or returns an own dropped one) on the tick an `armCanHandleFlag` agent `flagTouches` it (`src/unbound/physics/flag_step.cpp:310-343`; `unbound/kinematics/flag.hpp:60-69`: horizontal distance `<= 1500 mm` and `|dz| <= 3000 mm`). `flagReach` uses the same `flagHandleable` set, so the approach reach is drawn for horizontal `d` in (1500, 4500) mm only (a frame drawn between the touch and the next tick aside).
- The arm: segments 200 / 200 / 400 mm on every suit (`unbound/modelling/suit/suit_geometry.hpp:139-144`), reach 800 mm; segment radius 35 mm (`k_utility_arm_segment_radius`, line 150, "capped by the light's head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm"). Roots (body frame, right / forward / up): light (0, -140, 1465) mm (line 465), medium (0, -175, 1615) mm (line 543), heavy (230, -150, 1850) mm (line 621). Light and medium mount the arm on the mid-plane behind the head; the heavy 230 mm to the right.
- `solveTwoBone` (`src/unbound/animation/arm_chain.hpp`, Doxygen above line 121): out of reach the limb is "exactly straight toward `target`" with no component along the hint; within reach the joint lies "in the plane of `target - root` and `bend_hint`, on `bend_hint`'s side".
- So the approach reach is always out of reach (the grip is at least 1500 mm minus the root's 140 to 175 mm setback away, the arm 800 mm long): the arm is a straight line from the root toward the flag's grip, independent of the hint. On the light and medium, a straight line from a root 170 mm behind the head centre toward any flag ahead passes through the helmet.
- `src/unbound/animation/arm_pose.cpp`, `armPose` (line 92), idle phase (lines 157-185):
  - item `k_flag`, carried flag with a pull-in grip: `joints = detail::flagReachJoints(root, *grip, lengths, chest)` (line 169), unblended.
  - `armCanHandleFlag` item with reach weight `w > 0`: `blend(idle-or-lift pose, detail::flagReachJoints(root, standingFlagGrip(flag), lengths, chest), w)` (lines 178-183), `blend = blendArmJoints(from, to, lengths, 3, t, chest)`.
  - The root is `restPointOn(suit, torso, Bone::k_chest, geometry.arm.root)` on `torsoSkeletonPose(state, aim.frame, motion)`; the head pitch of `motion` moves the head, not the root.
- `arm_pose.hpp` `armPose` Doxygen (lines 167-290): the idle bullets (line 203 on) name `detail::flagReachJoints`; the "Body clearance" paragraph (line 261 on) covers grenade, protector and flag arms **with `flags` empty** only, so no current contract or test covers the reach against the head; the head is already "measured, not promised" for the idle and throw on the light and medium (8.37 and 1.17 mm deep). Issue `low-26-11-08-04` (reach-weight paragraph contradicts the idle bullet) sits on this block; this plan does not close it.
- Tests that pin the current hint: `animation/arm_pose_test.cc` `reachPose` (helper above `ArmPoseFlagReachTest`, hint `(0, 0, 1)`) and `ArmPoseFlagPullInTest.StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` (hint `(0, 0, 1)`); `ArmPoseFlagPullInTest.TheHandIsOnTheTravellingFlagWhenItIsWithinReach` (hand position on the grip within reach). `app/motion_relations_test.cc` has no flag-reach relation.
- No open issue covers the reach clipping the head (`grep -il head` over the flag and arm issues).

## Decisions taken

- Head envelope: the **drawn** layer's `k_head` and `k_jaw` parts (`bodyPartPosesOn(state, torso, BodyLayer::k_drawn)`), posed by the look's head pitch. Reason: the draft's defect is what the player sees (first-person view from inside the helmet, third-person helmet cut), which is the drawn helmet; the core body lies inside it.
- Motion: the body motion of a standing player, `bodyMotionTarget(state, aim)` (`body_motion_drive.hpp:406`: a level aim standing still gives the zero motion; a pitched aim bends the torso and pitches the head by `applyLookPose`).
- Heights: promised for `|dz| <= 1500 mm` (a flag on the ground or a low ledge while running at it, the draft's case); `|dz|` up to 3000 mm (hovering over a flag, a flag on a tall structure) is measured and reported, not promised, because a hand pointing 3 m down from a shoulder-high mount crosses the torso whatever the lift.
- Fix shape tried by probe 2, and failed (see "Probe 2"; the next shape is the developer's choice under "Open questions"): the "lifted reach" (rules R1 to R5). Segments 1 and 2 point along a lift direction `e`, fixed in the chest frame. While the hand cannot reach the grip from the lifted elbow `E = R + (l1 + l2) e`, the hand segment points from `E` toward the grip. Otherwise the arm is the two-bone reach with `e` as the elbow hint. Both cases give the same pose where they meet, by `solveTwoBone`'s plane-and-side rule. In the pull-in, `e` turns to `Q.up` by the pull-in share, so the reach still ends on `FK(k_flag_carry)`. This is the draft's "lift the arm". The probe picks `e`.

## Probe 1 (ran on 0f72680; result)

Four elbow hints for today's two-bone reach (`up`, `up+out`, `out`, `up+back`), every suit, pitches -80/-45/0/+45, 24 bearings, `dz` in {-3000, 0, +3000} mm, approach `d` 0..4400 mm, pull-in from 750 and 1500 mm. Output: `generated/probe/small-6-probe-output.txt` (147 lines, from the orchestrator's probe worktree). Sanity: hint `up` equals `armPose` with 0 mm joint error on every suit.

- Head+jaw margin with today's hint (worst): light -131.7 mm, medium -152.3 mm, heavy -176.0 mm, all at `dz = 0`. The worst cases sit at bearings 0 to 30 degrees (ahead, left of ahead for the heavy), on segment 2 or 3. Negative margin means the segment surface is inside the helmet.
- Approach reach: identical for all four hints on every suit. The grip is always out of the arm's reach, and an out-of-reach two-bone solve is straight.
- Pull-in: the hints differ only late in the pull-in, once the grip comes within reach. The worst case at `dz = 0` is unchanged by any hint, because it lies at its start (0 ms, the arm still straight). Best single hint: `up+back`, -0.95 mm on the medium, only at `dz = -3000`.
- Yoke+chest, neck and "other" at -100 to -216 mm come from cases the game never draws: `d < 1500` (grabbed before drawn; at `d = 0` the grip is inside the body, the heavy's neck -150 mm) and `dz = -3000` (arm straight down through the torso). Probe 2 drops `d <= 1500` and reports heights separately.
- Conclusion: no hint fixes it. The probe-1 decision rule's step 4 applies: a lifted pose, measured by probe 2.

## Probe 2 (ran on `main` 1160028; result)

Output: `generated/probe/small-6-probe2-output.txt` (75 lines; 241 s). Sanity: `R0` equals `armPose` with 0 mm joint error on every suit. Worst head+jaw margin over `dz` in {-H/2, 0, +H/2} (`H` = 3000 mm), every pitch, bearing, distance and time; negative is depth inside the helmet:

| suit | reach R0 (today) | best lifted reach | pull R0 (today) | best lifted pull |
|---|---|---|---|---|
| light | -131.9 | -116.2 (R3 back20 out30) | -130.4 | -95.9 (R5 back40) |
| medium | -154.6 | -143.6 (R5 back40) | -147.5 | -90.4 (R5 back40) |
| heavy | -172.9 | -76.6 (R3 back20 out30) | -175.7 | -115.1 (R3 back20 out30) |

- The deepest sample of every lifted rule is on segment 3 (the 400 mm hand segment), mostly at pitch +45 (looking up, the head tilted back) or a bearing of 0 to 60 degrees (ahead, toward the left). With segments 1 and 2 lifted, the hand segment still has to point from an elbow at most 400 mm from a root just behind the head toward a flag ahead, so it crosses the helmet.
- Continuity (h2) holds for every lifted rule: pull-in max step 152 to 166 mm against `R0`'s 242 to 260 mm.
- Only at `dz = -H` and on the heavy at `dz = -H/2` do some lifted rules clear (light R5 -0.8, medium R5 +20.4, heavy R3 +89.8 / +7.1 mm), all outside the promised band.
- Decision rule outcome: no rule meets (h1), and none reaches a non-negative margin, so the plan parks.

### Probe 2 source (kept for a probe 3)

Rules, every suit, pitches -80/-45/0/+45, bearings 0..345 in 15-degree steps, `dz` in {-H, -H/2, 0, +H/2, +H} (`H = 3000 mm`):

- `R0`: today (`armReachJoints(R, G, lengths, Q.up)`); sanity against `armPose`.
- `R1` .. `R5`: the lifted reach with `e = unit(Q.up - tan(b) Q.forward + s tan(o) Q.right)`, `s` the sign of the root's `right` (+1 on the mid-plane), with `(b, o)` = R1 (0, 0), R2 (20, 0), R3 (20, 30), R4 (0, 30), R5 (40, 0) degrees (lift tilted back by `b`, outboard by `o`).
- (a) approach: `d` = 1501..4401 mm in 100 mm steps, pose `blendArmJoints(FK(k_idle), rule(G), lengths, 3, w, Q)`.
- (b) pull-in: grabbed from 750 and 1500 mm, 0..290 ms in 10 ms steps, pose `rule(grip)` with the lift `slerpUnit(e, Q.up, s_pull, Q.right)` (`s_pull = elapsed / 300 ms`; `R0` keeps `Q.up`). The largest joint jump between consecutive 10 ms frames is reported, including the step from the 290 ms frame to `FK(k_flag_carry)` (what `armPose` draws from 300 ms on).
- Margins as probe 1 (41 samples per segment, drawn parts except backpack and human-arm parts, minus the segment radius). Per rule it prints head+jaw at each height, and neck, yoke+chest and other as the worst over `|dz| <= H/2`.

Expected cost: (a) 3 x 4 x 24 x 5 x 30 x 6 = 259 200 poses; (b) 3 x 4 x 24 x 5 x 2 x 30 x 6 = 518 400 poses; about twice probe 1.

Run: in the probe worktree, replace `src/unbound/animation/flag_head_probe_test.cc` with the source below (the BUILD block from probe 1 stays; it already depends on `:arm_chain` through `:pose`, and the source adds `arm_chain.hpp`, so add `":arm_chain",` to the probe's `deps` first), then:

```sh
bazel test //src/unbound/animation:flag_head_probe_test --test_output=all --cache_test_results=no
```

```cpp
// Throwaway probe 2 for PLAN-small-6; never merged.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <numbers>
#include <optional>
#include <string>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/arm_reach.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"

namespace unbound {
namespace {

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<double, 4> k_pitches_deg = {-80.0, -45.0, 0.0, 45.0};

struct Lift {
    char const* name;
    double back_deg;
    double out_deg;
};
constexpr std::size_t k_rules = 6;
constexpr std::array<Lift, k_rules> k_lifts = {{{"R0 today", 0.0, 0.0},
                                                {"R1 up", 0.0, 0.0},
                                                {"R2 back20", 20.0, 0.0},
                                                {"R3 back20 out30", 20.0, 30.0},
                                                {"R4 out30", 0.0, 30.0},
                                                {"R5 back40", 40.0, 0.0}}};
constexpr std::size_t k_groups = 4;
constexpr std::array<char const*, k_groups> k_group_names = {"head+jaw", "neck", "yoke+chest",
                                                             "other"};
constexpr std::size_t k_heights = 5;
constexpr std::array<double, k_heights> k_dz_share = {-1.0, -0.5, 0.0, 0.5, 1.0};
constexpr std::array<char const*, k_heights> k_dz_names = {"-H", "-H/2", "0", "+H/2", "+H"};

struct Worst {
    double margin_mm = std::numeric_limits<double>::infinity();
    double bearing_deg = 0.0;
    double pitch_deg = 0.0;
    double dz_mm = 0.0;
    double at = 0.0;  // distance (mm) for the reach, ms since the grab for the pull-in
    int segment = -1;
};
// [height][rule][group]
using Table = std::array<std::array<std::array<Worst, k_groups>, k_rules>, k_heights>;
using Joints = std::array<Vec3<Length>, 4>;

Vec3<double> liftOf(Lift const& lift, BoneFrame const& chest, double side) {
    double const back = lift.back_deg * std::numbers::pi / 180.0;
    double const out = lift.out_deg * std::numbers::pi / 180.0;
    return normalized(chest.up - chest.forward * std::tan(back) +
                      chest.right * (side * std::tan(out)));
}

// Segments 1-2 along `lift` while the hand cannot reach `grip` from the lifted elbow, the hand
// segment toward `grip`; otherwise the two-bone reach with `lift` as the hint (equal where the
// two meet: solveTwoBone's joint lies in the plane of the target and the hint, on its side).
Joints lifted(Vec3<Length> const& root, Vec3<Length> const& grip,
              std::array<Length, 3> const& lengths, Vec3<double> const& lift) {
    Length const upper = lengths[0] + lengths[1];
    Vec3<Length> const elbow = root + lift * upper;
    if (magnitude(grip - elbow) > lengths[2]) {
        return {root, root + lift * (upper * 0.5), elbow,
                elbow + normalized(grip - elbow) * lengths[2]};
    }
    return detail::armReachJoints(root, grip, lengths, lift);
}

bool humanArm(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_elbow_joint ||
           k == BodyPartKind::k_forearm || k == BodyPartKind::k_hand;
}

std::size_t groupOf(BodyPartKind k) {
    if (k == BodyPartKind::k_head || k == BodyPartKind::k_jaw) return 0;
    if (k == BodyPartKind::k_neck) return 1;
    if (k == BodyPartKind::k_yoke || k == BodyPartKind::k_chest) return 2;
    return 3;
}

Vec3Point<ExactLength> groundPoint(double d_mm, double bearing_rad, double dz_mm) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(d_mm * std::cos(bearing_rad))),
                                  exactLengthFromMm(std::llround(d_mm * std::sin(bearing_rad))),
                                  exactLengthFromMm(std::llround(dz_mm))};
}

void measure(PlayerState const& state, BodyPartPoses const& body, Joints const& j, double r_mm,
             std::array<Worst, k_groups>& worst, Worst const& where) {
    for (std::size_t s = 0; s < 3; ++s) {
        for (int i = 0; i <= 40; ++i) {
            Vec3<Length> const p = j[s] + (j[s + 1] - j[s]) * (static_cast<double>(i) / 40.0);
            for (std::size_t b = 0; b < body.count; ++b) {
                BodyPartPose const& part = body.parts[b];
                if (part.kind == BodyPartKind::k_backpack || humanArm(part.kind)) continue;
                double const m =
                    posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p) - r_mm;
                Worst& w = worst[groupOf(part.kind)];
                if (m < w.margin_mm) {
                    w = where;
                    w.margin_mm = m;
                    w.segment = static_cast<int>(s) + 1;
                }
            }
        }
    }
}

double maxJointError(Joints const& a, Joints const& b) {
    double e = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        e = std::max(e, magnitude(a[i] - b[i]).numerical_value_in(mm));
    }
    return e;
}

Worst worstOver(Table const& t, std::size_t rule, std::size_t group, std::size_t from,
                std::size_t to) {
    Worst w = t[from][rule][group];
    for (std::size_t z = from + 1; z <= to; ++z) {
        if (t[z][rule][group].margin_mm < w.margin_mm) w = t[z][rule][group];
    }
    return w;
}

void print(std::string const& suit_name, char const* phase, Table const& t,
           std::array<double, k_rules> const& steps, bool with_steps) {
    for (std::size_t r = 0; r < k_rules; ++r) {
        std::printf("%s %s %-16s head+jaw", suit_name.c_str(), phase, k_lifts[r].name);
        for (std::size_t z = 0; z < k_heights; ++z) {
            std::printf(" %s %.1f", k_dz_names[z], t[z][r][0].margin_mm);
        }
        Worst const w = worstOver(t, r, 0, 1, 3);
        std::printf(" | worst |dz|<=H/2: bearing %.0f pitch %.0f dz %.0f at %.0f seg %d\n",
                    w.bearing_deg, w.pitch_deg, w.dz_mm, w.at, w.segment);
        std::printf("%s %s %-16s |dz|<=H/2: neck %.1f yoke+chest %.1f other %.1f",
                    suit_name.c_str(), phase, k_lifts[r].name,
                    worstOver(t, r, 1, 1, 3).margin_mm, worstOver(t, r, 2, 1, 3).margin_mm,
                    worstOver(t, r, 3, 1, 3).margin_mm);
        if (with_steps) std::printf(" max step %.1f mm", steps[r]);
        std::printf("\n");
    }
}

TEST(FlagHeadProbe2, Report) {
    double const grab_mm = k_flag_grab_radius_mm.numerical_value_in(mm);
    double const outer_mm = (k_flag_grab_radius_mm + k_flag_reach_lead_mm).numerical_value_in(mm);
    double const half_mm = k_flag_grab_half_height_mm.numerical_value_in(mm);
    double const pull_ns = static_cast<double>(toNanos(k_flag_pull_in_ns));
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& geometry = suitGeometry(suit);
        double const r_mm = static_cast<double>(geometry.arm.segment_radius.numerical_value_in(mm));
        double const side = geometry.arm.root.right.numerical_value_in(mm) < 0 ? -1.0 : 1.0;
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        Table reach_table{};
        Table pull_table{};
        std::array<double, k_rules> max_step{};
        double sanity_mm = 0.0;
        for (double const pitch_deg : k_pitches_deg) {
            double const pitch = pitch_deg * std::numbers::pi / 180.0;
            Vec3<double> const frame{std::cos(pitch), 0.0, std::sin(pitch)};
            PlayerState state;
            state.spawn.suit_type = suit;
            state.spawn.team_id = 2;
            state.spawn.agent_id = 5;
            state.live.arm.item = ArmItem::k_grenade;
            WeaponAim const aim{frame, eyePoint(state) + frame * k_view_aim_distance_mm};
            BodyMotion const motion = bodyMotionTarget(state, aim);
            SkeletonPose const torso = torsoSkeletonPose(state, frame, motion);
            BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
            Vec3<Length> const root = restPointOn(suit, torso, Bone::k_chest, geometry.arm.root);
            BodyPartPoses const body = bodyPartPosesOn(state, torso, BodyLayer::k_drawn);
            Joints const idle = armForward(
                root, chest, armKeyframeDirections(ArmKeyframe::k_idle, suit, 1.0), lengths, 3);
            Joints const carry = armForward(
                root, chest, armKeyframeDirections(ArmKeyframe::k_flag_carry, suit, 1.0), lengths,
                3);
            PlayerState carrier = state;
            carrier.live.arm.item = ArmItem::k_flag;
            for (int bi = 0; bi < 24; ++bi) {
                double const bearing_deg = 15.0 * bi;
                double const bearing = bearing_deg * std::numbers::pi / 180.0;
                for (std::size_t z = 0; z < k_heights; ++z) {
                    double const dz = k_dz_share[z] * half_mm;
                    for (double d = grab_mm + 1.0; d < outer_mm; d += 100.0) {
                        FlagState flag;
                        flag.spawn.team_id = 1;
                        flag.live.phase = FlagPhase::k_home;
                        flag.spawn.stand = groundPoint(d, bearing, dz);
                        flag.live.position = flag.spawn.stand;
                        std::array<FlagState, 1> const flags{flag};
                        std::optional<detail::FlagReach> const reach =
                            detail::flagReach(state, flags);
                        if (!reach.has_value() || !(reach->weight > 0.0)) continue;
                        Vec3<Length> const grip = detail::standingFlagGrip(flag.live.position);
                        for (std::size_t r = 0; r < k_rules; ++r) {
                            Joints const target =
                                r == 0 ? detail::armReachJoints(root, grip, lengths, chest.up)
                                       : lifted(root, grip, lengths,
                                                liftOf(k_lifts[r], chest, side));
                            Joints const joints =
                                blendArmJoints(idle, target, lengths, 3, reach->weight, chest);
                            if (r == 0) {
                                sanity_mm = std::max(
                                    sanity_mm,
                                    maxJointError(joints,
                                                  armPose(state, aim, k_now, flags, motion).joint));
                            }
                            measure(state, body, joints, r_mm, reach_table[z][r],
                                    Worst{.bearing_deg = bearing_deg,
                                          .pitch_deg = pitch_deg,
                                          .dz_mm = dz,
                                          .at = d});
                        }
                    }
                    for (double const d : {0.5 * grab_mm, grab_mm}) {
                        FlagState flag;
                        flag.spawn.team_id = 1;
                        flag.live.phase = FlagPhase::k_carried;
                        flag.live.holder = carrier.spawn.agent_id;
                        FlagPresentation presentation;
                        presentation.grabbed_from = groundPoint(d, bearing, dz);
                        std::array<Joints, k_rules> previous{};
                        bool have_previous = false;
                        for (std::int64_t t_ms = 0; t_ms < 300; t_ms += 10) {
                            presentation.grabbed_at = k_now - t_ms * 1'000'000 * ns;
                            std::optional<Vec3<Length>> const grip =
                                flagPullInGrip(carrier, aim, k_now, flag, presentation, motion);
                            if (!grip.has_value()) continue;
                            double const share = static_cast<double>(t_ms) * 1e6 / pull_ns;
                            std::array<FlagState, 1> const flags{flag};
                            std::array<FlagPresentation, 1> const presentations{presentation};
                            for (std::size_t r = 0; r < k_rules; ++r) {
                                Joints const joints =
                                    r == 0 ? detail::armReachJoints(root, *grip, lengths, chest.up)
                                           : lifted(root, *grip, lengths,
                                                    slerpUnit(liftOf(k_lifts[r], chest, side),
                                                              chest.up, share, chest.right));
                                if (r == 0) {
                                    sanity_mm = std::max(
                                        sanity_mm,
                                        maxJointError(joints, armPose(carrier, aim, k_now, flags,
                                                                      motion, {}, presentations)
                                                                  .joint));
                                }
                                measure(carrier, body, joints, r_mm, pull_table[z][r],
                                        Worst{.bearing_deg = bearing_deg,
                                              .pitch_deg = pitch_deg,
                                              .dz_mm = dz,
                                              .at = static_cast<double>(t_ms)});
                                if (have_previous) {
                                    max_step[r] =
                                        std::max(max_step[r], maxJointError(joints, previous[r]));
                                }
                                previous[r] = joints;
                            }
                            have_previous = true;
                        }
                        if (have_previous) {
                            for (std::size_t r = 0; r < k_rules; ++r) {
                                max_step[r] =
                                    std::max(max_step[r], maxJointError(carry, previous[r]));
                            }
                        }
                    }
                }
            }
        }
        std::string const name{suit::name(suit)};
        std::printf("%s sanity: R0 vs armPose max joint error %.3g mm\n", name.c_str(), sanity_mm);
        print(name, "reach", reach_table, max_step, false);
        print(name, "pull ", pull_table, max_step, true);
    }
}

}  // namespace
}  // namespace unbound
```

Output: per suit one sanity line and 2 phases x 6 rules x 2 lines = 24 lines, 75 in all.

## Decision rule (probe 2; fixed now, applied to the table)

Hard requirements, ranked first, every suit, both phases, `|dz| <= H/2`, every pitch, bearing, distance and time:
- (h1) head+jaw margin `>= 10 mm`. This is an engineering gap on top of the 35 mm segment radius, which the margin already subtracts; it covers the arm and helmet meshes' tessellation.
- (h2) pull-in max step at most 1.5 times `R0`'s on the same suit. `R0` is continuous today, so a larger step is a visible jump, including the hand-over to `FK(k_flag_carry)` at 300 ms.

Then, among the rules that meet both:
- (s1) neck margin `>= 0` at `|dz| <= H/2`;
- (s2) the largest smallest head+jaw margin at `dz = ±H`;
- (s3) the smaller `b + o` (less flare), ties to the lower index.

Fallbacks:
- If no rule meets (h1) at 10 mm but some meet (h2) with a head+jaw margin `>= 0`: take the best of those by (s1) to (s3), and promise its measured margin rounded down to whole mm.
- If none clears the helmet at all: park the plan for the developer with the table. The next step would be moving the arm root or a different reach style, which are his calls.

## Design, API sketch, acceptance criteria, test contract, sequencing

Filled in from probe 2 by the rule above. Fixed already, whatever the outcome:

- The change lives in `src/unbound/animation/arm_reach.{hpp,cpp}`:
  - `detail::flagReachJoints` takes the lift (and, for the pull-in, the pull-in share) and returns the lifted reach;
  - `armPose`'s two call sites in `arm_pose.cpp` (lines 169 and 180) pass them;
  - the lift direction is one `inline constexpr` pair of angles in `arm_reach.hpp` with its source (this probe).
- The tester:
  - replaces the hint `(0, 0, 1)` in `arm_pose_test.cc`'s `reachPose` helper and in `ArmPoseFlagPullInTest.StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` with `detail::flagReachJoints` (the contract is "the reach pose is `flagReachJoints`", not a hint literal);
  - adds a head-clearance relation: every segment sample of the approach reach and the pull-in stays outside the drawn `k_head` and `k_jaw`, grown by `segment_radius` plus the promised gap, on every suit, at the probe's pitches, bearings and `|dz| <= H/2`;
  - adds a continuity relation for the pull-in (consecutive 10 ms frames and the hand-over to `FK(k_flag_carry)`).
- `ArmPoseFlagPullInTest.TheHandIsOnTheTravellingFlagWhenItIsWithinReach` changes meaning: with the lift, the hand is on the grip only within reach of the lifted elbow. Its new class boundary goes into `flagReachJoints`' `\detail`.
- `armPose`'s "Body clearance" paragraph gains the flag-reach head clause; the "measured, not promised" head numbers for the idle and throw stay as they are.
- Blast radius: `//src/unbound/animation:pose` has 41 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` on 0f72680; 30 of them tests). One module, about 4 files (`arm_reach.{hpp,cpp}`, `arm_pose.cpp` call sites, `arm_pose.hpp` Doxygen), no BUILD change.
- Derived data: none expected (no hold table, layout row, baked map, kernel hash or snapshot field reads the flag reach); rechecked once the design is fixed.

## Playtest steps (provisional; the ID is taken when the plan lands)

- Light, medium and heavy, grenade arm, CTF map, run at an enemy flag from its left side while looking 45 degrees down, then while looking level:
  - correct: in first person the arm never fills the screen from inside; in third person (`scene_viewer` orbit) the arm rises over or beside the helmet and its hand segment points at the flag;
  - wrong: the arm passes through the helmet;
  - over-corrected: the arm stands straight up like a mast, or flares far to the side.

## Out of scope / follow-ups

- The `armPose` Doxygen (`arm_pose.hpp`, `k_throw` bullet) still states `l1 + l2 + l3` as 1020, 1300 and 1300 mm, while the same block and `suit_geometry.hpp:139-144` give 200 / 200 / 400 mm (800 mm) on every suit. This is a doc defect for an issue (orchestrator); this plan does not touch the throw.
- Moving the light's and medium's arm root off the mid-plane (the head-clearance cap on `k_utility_arm_segment_radius` comes from it).

## Open questions

1. For the developer: with the arm mounted where it is, no pose that points the whole arm at the flag stays out of the helmet (probes 1 and 2). Which of these does the reach become?
   - A (recommended): lift the hand segment's aim too. Segments 1 and 2 lift as R5 (40 degrees back, the best neck and torso margins). While the line from the elbow to the grip would cross the helmet, the hand segment pitches up just until it clears, so it points over the helmet toward the flag rather than at it. Once the grip is clear of that shadow, the hand goes to the grip as today. This is the draft's "lift the arm so it clears the head" taken for the whole arm. It needs a probe 3: clearance, how many degrees above the grip the hand points, and pull-in continuity. Look: a flag ahead is "pointed at from above"; the arm does not touch it until the pull-in.
   - B: one raised "ready" pose beside the head. The approach reach stops tracking the flag; the idle blends into one keyframe per suit, measured clear once. The pull-in still needs its own fix (it fails as well).
   - C: move the light's and medium's arm root off the mid-plane, outboard like the heavy's 230 mm. This is a suit-layout change (hold tables, arm layout search, `k_utility_arm_segment_radius`'s head cap). The heavy's numbers (-77 mm at best) show it does not fix the reach alone.
   Recommendation A: it keeps the flag tracking the draft's animation was built for, stays inside `arm_reach.{hpp,cpp}`, and probe 2's source extends to it in one function.

Disjoint from `small-7` and `anim-split-2` (no shared file).
