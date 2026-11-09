# PLAN-small-6-flag-reach-head-clearance: the arm reaching for a flag goes over the head

Status: draft (waits on probe 3's run, see "Probe 3"; the developer's decision is taken: the reach goes over the head and points over the flag, not at it)
Pair: normal (one new pose rule in one module, relation tests whose pins move, a probe-picked constant)
Backlog source: docs/backlog/list-of-small-changes.md, line 8: "when reaching for flag sometimes the arm clips head (you look into it, but is also seen from 3d) -> animation shall lift the arm so it clears the head"
Concept sources: none (presentation pose; no sheet row on arm animation).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

While a suit reaches for a flag or pulls a grabbed one in, its utility arm never passes through its own helmet. In first person the camera sits in the head and sees the arm's inside; in third person the arm visibly cuts the helmet. The arm rises over the head (segments 1 and 2 straight up the chest, as in the carry) and its hand segment points over the helmet toward the flag. It no longer touches a flag ahead: the grab radius (1500 mm) is larger than the 800 mm arm for gameplay reasons, and the flag flies to the hand on its own path ("magnetic"), which `heldFlagPose` already draws independently of the arm.

## Scope

- In:
  - the two flag poses of the utility arm, both posed through `detail::flagReachJoints`: the approach reach of an `armCanHandleFlag` item and the pull-in of a grabbed flag;
  - every suit, every view pitch in [-80, +45] degrees, every bearing of the flag;
  - every distance at which the reach is shown in play: horizontal `d` in (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`) for the approach, and every grab distance for the pull-in;
  - flag heights: `|dz| <= k_flag_grab_half_height_mm / 2` (1500 mm) promised.
  - The approach blends from the idle through the flag-carry pose (`FK(k_flag_carry)`) to the reach, so the hand swings up behind and over the head rather than forward through it.
  - The comment of `tools/scene_viewer/scenes/rig_f_flag_reach.sh`, which describes the old reach.
- Out:
  - `|dz|` above 1500 mm, up to the grab's 3000 mm (hovering over a flag, a flag on a tall structure): measured by probe 3, not promised;
  - the human arms; the throw (already routed through `k_fling_ready`); the flag pole clipping the body (`k_flag_swing_clearance_mm`); the pull-in path `flagPullInGrip` (unchanged; the flag still travels along it); the arm root's position; 2D (draws the same chain, has no head); the carried flag (`k_flag_carry`, unchanged);
  - issue `low-26-11-08-04` (the reach-weight paragraph says `FK(k_idle)` where it means `I`): not closed here;
  - the `armPose` throw bullet's stale 1020/1300/1300 mm (see follow-ups).

## Current state (read on `main` 2d7fe01; `arm_reach`, `arm_pose`, `arm_rig`, `flag_pose`, `flag_step` unchanged since 1160028)

- `src/unbound/animation/arm_reach.{hpp,cpp}` (part of target `//src/unbound/animation:pose`):
  - `detail::armReachJoints(root, target, lengths, hint)` (`arm_reach.hpp:52`, body `arm_reach.cpp:15-20`): the two-bone solve, segments 1 and 2 in line. It is also used by the throw's release pose (`arm_pose.cpp:137`) and stays as it is.
  - `detail::flagReachJoints(root, grip, lengths, chest)` (`arm_reach.hpp:56-66`, body `arm_reach.cpp:23-27`): `armReachJoints(root, grip, lengths, chest.up)`. Its two call sites are `arm_pose.cpp:169` (the pull-in, unblended) and `arm_pose.cpp:178-183` (the approach, `blend(I, flagReachJoints(...), w)`).
  - `k_flag_reach_lead_mm = 3000 mm` (`arm_reach.hpp:27`), `k_flag_pull_in_ns = 300 ms` (`:41`), `detail::flagReach` (`arm_reach.cpp:43-63`, weight `w = clamp((k_flag_grab_radius_mm + lead - d) / lead, 0, 1)`), `flagPullInGrip` (`arm_reach.hpp:152`): path `G0 -> W1 -> W2 -> G1`, `W1` and `W2` beside the body at the upright carry hand's height, `G1 = FK(k_flag_carry)[3]` on the moved body.
- `unbound/game/flag.hpp:70,72`: `k_flag_grab_radius_mm = 1500 mm`, `k_flag_grab_half_height_mm = 3000 mm`. The sim grabs on the tick an `armCanHandleFlag` agent `flagTouches` the flag (`src/unbound/physics/flag_step.cpp:310-343`; `unbound/kinematics/flag.hpp:60-69`), so the approach reach is drawn for `d` in (1500, 4500) mm, and a pull-in can start at any `d <= 1500` mm.
- The arm: segments 200 / 200 / 400 mm on every suit (`unbound/modelling/suit/suit_geometry.hpp:139-144`), segment radius 35 mm (`:150`, "capped by the light's head clearance: its root is 170 mm behind the head centre and the head radius is 130 mm"). Roots (right, forward, up): light (0, -140, 1465), medium (0, -175, 1615), heavy (230, -150, 1850) mm. The light's drawn head top is at 1800 mm (`2δ + S`, `.inflation 20`, `.stature 1760`), 335 mm above its root, so an elbow 400 mm straight up the chest sits 65 mm above the helmet top.
- `armKeyframeDirections` (`src/unbound/animation/arm_rig.hpp:131-217`): `k_flag_carry` is `(0, 0, 1), (0, 0, 1), (0, -1, 0)`, segments 1 and 2 straight up the chest and the hand straight back; `k_idle` is `(0, -sin φ, cos φ), (0, -1, 0), (0, 0, -1)`.
- `blendArmJoints` (`arm_rig.hpp:240-264`) slerps each segment's direction with `slerpUnit(.., chest.right)`. `slerpUnit` (`src/unbound/animation/arm_chain.hpp:20-31`) takes the great circle, and for antiparallel ends rotates about `chest.right` by the right-hand rule. So a hand blended from straight back to straight forward would swing down, not over the head. The plan's floor keeps a forward target off exactly antiparallel to the carry's hand.
- `armPose` (`arm_pose.cpp:92`), idle phase (`:157-185`), as above. Its Doxygen (`arm_pose.hpp:203-216`) describes both flag sites ("the hand on the travelling flag when it is within reach"). Its "Body clearance" paragraph (`:261-268`) covers flag arms with `flags` empty only; the head is "measured, not promised" there for the idle (8.37 mm deep on the light, 1.17 on the medium).
- The flag drawn during the pull-in: `heldFlagPose` (`src/unbound/animation/flag_pose.hpp:29-82`) uses `flagPullInGrip` while it is set and the arm's hand only outside the pull-in. So the arm change does not move the flag.
- Tests that pin today's reach (`src/unbound/animation/arm_pose_test.cc`):
  - `reachPose` helper (line 1069, `armReachJoints(.., (0, 0, 1))`), used by `ArmPoseFlagReachTest.AFlagWithinTheGrabRadiusGivesTheFullReachPose` (1092), `.InsideTheLeadTheArmIsTheIdleBlendedTowardTheReachByTheWeight` (1105), `.TheNearestHandleableFlagIsReached` (1121) and `ArmPoseFlagPullInTest.StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` (1178, which also calls `armReachJoints(.., (0, 0, 1))` at 1211);
  - `ArmPoseFlagPullInTest.TheHandIsOnTheTravellingFlagWhenItIsWithinReach` (1557): no longer true.
  - `flag_pose_test.cc` and the `FlagPullInGripTest` / `FlagPullInGripPathTest` suites read the grip, not the arm: unaffected.
- Playtest steps that describe the old reach: `P-ARM-11` ("fully extended at the grab") and `P-ARM-20` ("is on the flag at the grab") in `docs/PLAYTEST.md`, and `P-ARM-10` names `rig_f_flag_reach.sh`.
- No open issue covers the reach clipping the head.

## Decisions taken

- Developer (2026-11-09): the arm goes over the head, not through it. The hand points over the flag, with less forward reach; the reach no longer has to touch a flag ahead ("magnetic attraction" bridges the gap). The plan's earlier option A, with the elbow straight up instead of tilted back.
- Head envelope: the drawn layer's `k_head` and `k_jaw` (`bodyPartPosesOn(state, torso, BodyLayer::k_drawn)`), posed by the look's head pitch, because the defect is the drawn helmet the player sees.
- Motion: `bodyMotionTarget(state, aim)`, a standing player (`body_motion_drive.hpp:406`), and the zero motion. The zero motion is the pitch-0 geometry; the chest stays upright.
- The rule (the "over-head reach"), in the chest frame `Q` of the posed torso:
  - segments 1 and 2 straight up `Q.up`, exactly the carry's; elbow `E = R + Q.up (l1 + l2)`;
  - the hand segment from `E` toward the grip, its elevation over `Q`'s horizontal raised to at least `φ = α max(0, dot(h, Q.forward))`, where `h` is the level direction toward the grip and `α = k_flag_reach_hand_floor_deg`;
  - so a flag ahead is pointed at from above the helmet, a flag to the side or behind is pointed at directly, and the floor fades continuously with the bearing.
  - Why: probe 2 showed that every pose whose hand points at a flag ahead from an elbow near the head crosses the helmet. And a pose whose hand meets the grip at `G1` gives `FK(k_flag_carry)` exactly: at `G1` the direction is `-Q.forward` and the floor is 0. So the pull-in ends on the carry with no step and no lift slerp.
- Approach blend: via the carry. Writing the reach target as `T`, the pose is `blend(I, FK(k_flag_carry), 2w)` for `w < 1/2` and `blend(FK(k_flag_carry), T, 2w - 1)` from `w = 1/2` on.
  - So at `d = 3000 mm` the arm is the carry, and from there the hand swings from straight back up over the head to `T`. With `α > 0`, the direction straight back and a floored forward direction are never antiparallel, so `slerpUnit` takes the way over the top.
  - Probe 3 also measures the direct blend `blend(I, T, w)`; the via-carry blend is preferred by the decision rule because it is the "over the head" motion asked for.
- Pull-in: the pose is `flagReachJoints(R, grip, lengths, Q)` as today, now the over-head reach. The hand points at, or over, the travelling flag and meets it at the carry.
- Heights: `|dz| <= 1500 mm` promised, up to 3000 measured; see "Scope".

## Probe 1 and 2 (results; sources in git at 2d7fe01)

- Probe 1 (on 0f72680, `generated/probe/small-6-probe-output.txt`):
  - the approach is always out of reach, so the two-bone arm is straight toward the grip and no elbow hint changes it;
  - today's worst head+jaw margins: light -131.7, medium -152.3, heavy -176.0 mm.
- Probe 2 (on 1160028, `generated/probe/small-6-probe2-output.txt`): a lifted elbow (up, tilted back 20 or 40 degrees, outboard 30) with the hand still aimed at the grip.
  - Best head+jaw margins: light -116.2, medium -143.6, heavy -76.6 mm.
  - The deepest sample of every lifted rule is on segment 3: a hand aimed at a flag ahead from an elbow near the head crosses the helmet. That premise led to the floor.
  - Its pull-in steps (h2 reference, `R0` today): light 241.8, medium 256.3, heavy 259.7 mm per 10 ms frame.

## Probe 3 (to run; fills `α`, confirms the via-carry blend)

Rules, every suit, pitches -80/-45/-20/0/+20/+45, bearings 0..345 in 15-degree steps, `dz` in {-H/2, 0, +H/2} (`H = 3000 mm`):
- approach (`d` = 1501..4401 mm in 100 mm steps):
  - `R0` (today, sanity against `armPose`);
  - `D15`, `D30`, `D45`: `blend(FK(k_idle), over(G, α), w)`;
  - `V15`, `V30`, `V45`: the via-carry blend above.
- pull-in (grabbed from 300, 750 and 1500 mm, 0..290 ms in 10 ms steps, then the step to `FK(k_flag_carry)`):
  - `R0`;
  - `F15`, `F30`, `F45`: `over(grip, α)`.
- Margins as probe 2: 41 samples per segment; drawn parts except the backpack and human-arm parts, minus the segment radius.
- Baselines: the head+jaw margins of `FK(k_idle)` and `FK(k_flag_carry)` themselves at each pitch, which every approach starts or passes through.
- "ahead offset": the angle between the floored hand and the true grip direction at pitch 0, bearing 0, `d = 1501`, for `dz = 0` and `-H/2`. It says how far over the flag the hand points.

Expected cost: approach 3 x 6 x 24 x 3 x 30 x 7 = 272 160 poses; pull-in 3 x 6 x 24 x 3 x 3 x 30 x 4 = 466 560; together about probe 2's 777 600, so about 4 minutes. Output: per suit one sanity line, one baseline line, 7 x 2 approach lines and 4 x 2 pull-in lines; 72 lines.

Run: in a scratch worktree of `main`, add `src/unbound/animation/flag_head_probe_test.cc` with the source below and this BUILD block to `src/unbound/animation/BUILD.bazel`, then run:

```python
cc_test(
    name = "flag_head_probe_test",
    srcs = ["flag_head_probe_test.cc"],
    deps = [
        ":arm_chain",
        ":arm_rig",
        ":body",
        ":body_motion",
        ":body_motion_drive",
        ":pose",
        ":skeleton_frame",
        "//unbound/common:enum",
        "//unbound/common:suit",
        "//unbound/common:units",
        "//unbound/common:vec3",
        "//unbound/game:arm_item",
        "//unbound/game:flag",
        "//unbound/kinematics:weapon_pose",
        "//unbound/modelling:suit",
        "//unbound/state:agent",
        "//unbound/state:agent_presentation",
        "//unbound/state:flag",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
    ],
)
```

(Labels from `bazel query 'attr(hdrs, ...)'` on 2d7fe01, one per included header.)

```sh
bazel test //src/unbound/animation:flag_head_probe_test --test_output=all --cache_test_results=no
```

Save the output as `generated/probe/small-6-probe3-output.txt`.

```cpp
// Throwaway probe 3 for PLAN-small-6; never merged.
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
constexpr std::size_t k_pitch_count = 6;
constexpr std::array<double, k_pitch_count> k_pitches_deg = {-80.0, -45.0, -20.0, 0.0, 20.0, 45.0};

struct ReachRule {
    char const* name;
    double floor_deg;  // < 0: today's two-bone reach
    bool via_carry;
};
constexpr std::size_t k_rules = 7;  // table width
constexpr std::size_t k_reach_rules = 7;
constexpr std::array<ReachRule, k_reach_rules> k_reach = {{{"R0 today", -1.0, false},
                                                           {"D15", 15.0, false},
                                                           {"D30", 30.0, false},
                                                           {"D45", 45.0, false},
                                                           {"V15", 15.0, true},
                                                           {"V30", 30.0, true},
                                                           {"V45", 45.0, true}}};
constexpr std::size_t k_pull_rules = 4;
constexpr std::array<double, k_pull_rules> k_pull_floor_deg = {-1.0, 15.0, 30.0, 45.0};
constexpr std::array<char const*, k_pull_rules> k_pull_names = {"R0 today", "F15", "F30",
                                                                "F45"};
constexpr std::size_t k_groups = 4;
constexpr std::size_t k_heights = 3;
constexpr std::array<double, k_heights> k_dz_share = {-0.5, 0.0, 0.5};

struct Worst {
    double margin_mm = std::numeric_limits<double>::infinity();
    double bearing_deg = 0.0;
    double pitch_deg = 0.0;
    double dz_mm = 0.0;
    double at = 0.0;  // distance (mm) for the reach, ms since the grab for the pull-in
    int segment = -1;
};
// [pitch][rule][group], worst over |dz| <= H/2
using Table = std::array<std::array<std::array<Worst, k_groups>, k_rules>, k_pitch_count>;
using Joints = std::array<Vec3<Length>, 4>;

// Segments 1 and 2 straight up the chest (FK(k_flag_carry)'s), the hand from the elbow toward
// `grip`, its elevation over the chest's horizontal raised to at least
// floor * max(0, dot(h, chest.forward)), h the level direction toward the grip.
Joints overHead(Vec3<Length> const& root, Vec3<Length> const& grip,
                std::array<Length, 3> const& lengths, BoneFrame const& chest, double floor_deg) {
    Vec3<Length> const joint1 = root + chest.up * lengths[0];
    Vec3<Length> const elbow = joint1 + chest.up * lengths[1];
    if (magnitude(grip - elbow).numerical_value_in(mm) <= 1e-9) {
        return {root, joint1, elbow, elbow - chest.forward * lengths[2]};
    }
    Vec3<double> const toward = normalized(grip - elbow);
    double const rise = dot(toward, chest.up);
    Vec3<double> const level = toward - chest.up * rise;
    double const level_length = magnitude(level);
    Vec3<double> hand = toward;
    if (level_length > 1e-9) {
        Vec3<double> const h = level * (1.0 / level_length);
        double const floor =
            floor_deg * std::numbers::pi / 180.0 * std::max(0.0, dot(h, chest.forward));
        if (rise < std::sin(floor)) hand = h * std::cos(floor) + chest.up * std::sin(floor);
    }
    return {root, joint1, elbow, elbow + hand * lengths[2]};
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

double angleDeg(Vec3<double> const& a, Vec3<double> const& b) {
    return std::acos(std::clamp(dot(a, b), -1.0, 1.0)) * 180.0 / std::numbers::pi;
}

Worst worstOverPitches(Table const& t, std::size_t rule, std::size_t group) {
    Worst w = t[0][rule][group];
    for (std::size_t p = 1; p < k_pitch_count; ++p) {
        if (t[p][rule][group].margin_mm < w.margin_mm) w = t[p][rule][group];
    }
    return w;
}

void print(std::string const& suit_name, char const* phase, Table const& t, std::size_t count,
           std::array<char const*, k_rules> const& names,
           std::array<std::string, k_rules> const& extra) {
    for (std::size_t r = 0; r < count; ++r) {
        std::printf("%s %s %-9s head+jaw", suit_name.c_str(), phase, names[r]);
        for (std::size_t p = 0; p < k_pitch_count; ++p) {
            std::printf(" p%.0f %.1f", k_pitches_deg[p], t[p][r][0].margin_mm);
        }
        Worst const w = worstOverPitches(t, r, 0);
        std::printf(" | worst: pitch %.0f bearing %.0f dz %.0f at %.0f seg %d\n", w.pitch_deg,
                    w.bearing_deg, w.dz_mm, w.at, w.segment);
        std::printf("%s %s %-9s neck %.1f yoke+chest %.1f other %.1f %s\n", suit_name.c_str(),
                    phase, names[r], worstOverPitches(t, r, 1).margin_mm,
                    worstOverPitches(t, r, 2).margin_mm, worstOverPitches(t, r, 3).margin_mm,
                    extra[r].c_str());
    }
}

TEST(FlagHeadProbe3, Report) {
    double const grab_mm = k_flag_grab_radius_mm.numerical_value_in(mm);
    double const outer_mm = (k_flag_grab_radius_mm + k_flag_reach_lead_mm).numerical_value_in(mm);
    double const half_mm = k_flag_grab_half_height_mm.numerical_value_in(mm);
    double const pull_ns = static_cast<double>(toNanos(k_flag_pull_in_ns));
    std::array<char const*, k_rules> reach_names{};
    for (std::size_t r = 0; r < k_reach_rules; ++r) reach_names[r] = k_reach[r].name;
    std::array<char const*, k_rules> pull_names{};
    for (std::size_t p = 0; p < k_pull_rules; ++p) pull_names[p] = k_pull_names[p];
    for (suit::SuitType const suit : k_suits) {
        SuitGeometry const& geometry = suitGeometry(suit);
        double const r_mm = static_cast<double>(geometry.arm.segment_radius.numerical_value_in(mm));
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        Table reach_table{};
        Table pull_table{};
        std::array<double, k_rules> max_step{};
        std::array<std::array<double, 2>, k_rules> offset{};  // [rule][dz -H/2, 0]
        std::array<double, k_pitch_count> idle_margin{};
        std::array<double, k_pitch_count> carry_margin{};
        double sanity_mm = 0.0;
        for (std::size_t pi = 0; pi < k_pitch_count; ++pi) {
            double const pitch_deg = k_pitches_deg[pi];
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
            std::array<Worst, k_groups> idle_worst{};
            std::array<Worst, k_groups> carry_worst{};
            measure(state, body, idle, r_mm, idle_worst, Worst{});
            measure(state, body, carry, r_mm, carry_worst, Worst{});
            idle_margin[pi] = idle_worst[0].margin_mm;
            carry_margin[pi] = carry_worst[0].margin_mm;
            PlayerState carrier = state;
            carrier.live.arm.item = ArmItem::k_flag;
            for (int bi = 0; bi < 24; ++bi) {
                double const bearing_deg = 15.0 * bi;
                double const bearing = bearing_deg * std::numbers::pi / 180.0;
                for (std::size_t z = 0; z < k_heights; ++z) {
                    double const dz = k_dz_share[z] * half_mm;
                    bool first = true;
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
                        double const w = reach->weight;
                        Vec3<Length> const grip = detail::standingFlagGrip(flag.live.position);
                        for (std::size_t r = 0; r < k_reach_rules; ++r) {
                            ReachRule const& rule = k_reach[r];
                            Joints const target =
                                rule.floor_deg < 0.0
                                    ? detail::armReachJoints(root, grip, lengths, chest.up)
                                    : overHead(root, grip, lengths, chest, rule.floor_deg);
                            Joints const joints =
                                !rule.via_carry
                                    ? blendArmJoints(idle, target, lengths, 3, w, chest)
                                : w < 0.5
                                    ? blendArmJoints(idle, carry, lengths, 3, 2.0 * w, chest)
                                    : blendArmJoints(carry, target, lengths, 3, 2.0 * w - 1.0,
                                                     chest);
                            if (r == 0) {
                                sanity_mm = std::max(
                                    sanity_mm,
                                    maxJointError(joints,
                                                  armPose(state, aim, k_now, flags, motion).joint));
                            }
                            if (first && pitch_deg == 0.0 && bi == 0 && z <= 1) {
                                offset[r][z] = angleDeg(normalized(target[3] - target[2]),
                                                        normalized(grip - target[2]));
                            }
                            measure(state, body, joints, r_mm, reach_table[pi][r],
                                    Worst{.bearing_deg = bearing_deg,
                                          .pitch_deg = pitch_deg,
                                          .dz_mm = dz,
                                          .at = d});
                        }
                        first = false;
                    }
                    for (double const d : {300.0, 0.5 * grab_mm, grab_mm}) {
                        FlagState flag;
                        flag.spawn.team_id = 1;
                        flag.live.phase = FlagPhase::k_carried;
                        flag.live.holder = carrier.spawn.agent_id;
                        FlagPresentation presentation;
                        presentation.grabbed_from = groundPoint(d, bearing, dz);
                        std::array<Joints, k_pull_rules> previous{};
                        bool have_previous = false;
                        for (std::int64_t t_ms = 0; t_ms < 300; t_ms += 10) {
                            presentation.grabbed_at = k_now - t_ms * 1'000'000 * ns;
                            std::optional<Vec3<Length>> const grip =
                                flagPullInGrip(carrier, aim, k_now, flag, presentation, motion);
                            if (!grip.has_value()) continue;
                            std::array<FlagState, 1> const flags{flag};
                            std::array<FlagPresentation, 1> const presentations{presentation};
                            for (std::size_t p = 0; p < k_pull_rules; ++p) {
                                Joints const joints =
                                    k_pull_floor_deg[p] < 0.0
                                        ? detail::armReachJoints(root, *grip, lengths, chest.up)
                                        : overHead(root, *grip, lengths, chest,
                                                   k_pull_floor_deg[p]);
                                if (p == 0) {
                                    sanity_mm = std::max(
                                        sanity_mm,
                                        maxJointError(joints, armPose(carrier, aim, k_now, flags,
                                                                      motion, {}, presentations)
                                                                  .joint));
                                }
                                measure(carrier, body, joints, r_mm, pull_table[pi][p],
                                        Worst{.bearing_deg = bearing_deg,
                                              .pitch_deg = pitch_deg,
                                              .dz_mm = dz,
                                              .at = static_cast<double>(t_ms)});
                                if (have_previous) {
                                    max_step[p] =
                                        std::max(max_step[p], maxJointError(joints, previous[p]));
                                }
                                previous[p] = joints;
                            }
                            have_previous = true;
                        }
                        if (have_previous) {
                            for (std::size_t p = 0; p < k_pull_rules; ++p) {
                                max_step[p] =
                                    std::max(max_step[p], maxJointError(carry, previous[p]));
                            }
                        }
                        (void)pull_ns;
                    }
                }
            }
        }
        std::string const name{suit::name(suit)};
        std::printf("%s sanity: R0 vs armPose max joint error %.3g mm\n", name.c_str(), sanity_mm);
        std::printf("%s baseline head+jaw idle", name.c_str());
        for (std::size_t p = 0; p < k_pitch_count; ++p) {
            std::printf(" p%.0f %.1f", k_pitches_deg[p], idle_margin[p]);
        }
        std::printf(" | carry");
        for (std::size_t p = 0; p < k_pitch_count; ++p) {
            std::printf(" p%.0f %.1f", k_pitches_deg[p], carry_margin[p]);
        }
        std::printf("\n");
        std::array<std::string, k_rules> reach_extra{};
        for (std::size_t r = 0; r < k_reach_rules; ++r) {
            char buffer[96];
            std::snprintf(buffer, sizeof buffer, "| ahead offset dz0 %.1f dz-H/2 %.1f deg",
                          offset[r][1], offset[r][0]);
            reach_extra[r] = buffer;
        }
        std::array<std::string, k_rules> pull_extra{};
        for (std::size_t p = 0; p < k_pull_rules; ++p) {
            char buffer[64];
            std::snprintf(buffer, sizeof buffer, "| max step %.1f mm", max_step[p]);
            pull_extra[p] = buffer;
        }
        print(name, "reach", reach_table, k_reach_rules, reach_names, reach_extra);
        print(name, "pull ", pull_table, k_pull_rules, pull_names, pull_extra);
    }
}

}  // namespace
}  // namespace unbound
```

## Decision rule (probe 3; fixed now, applied to its table)

Let `B(s, p)` be the smaller of the `FK(k_idle)` and `FK(k_flag_carry)` head+jaw margins on suit `s` at pitch `p` (the baseline line). An approach starts at the idle and a pull-in ends at the carry, so no reach can beat its keyframes there.

Hard requirements, ranked first, every suit, every pitch, both phases (a `D`/`V` approach rule and the `F` pull-in rule of the same `α`):
- (h1) worst head+jaw margin at that pitch `>= min(10 mm, B(s, p))`. The 10 mm is an engineering gap over the segment radius the margin already subtracts; it covers the meshes' tessellation and the test grid's coarser sampling.
- (h2) pull-in max step at most 1.5 times `R0`'s on the same suit (probe 2: 241.8 / 256.3 / 259.7 mm).

Then:
- (s1) a `V` rule before a `D` rule (the asked-for motion over the head);
- (s2) the smaller `α` (the hand points nearer the flag);
- (s3) the larger worst neck margin.

The result is one `α` for every suit.

Fallbacks:
- If no rule meets (h1) at 10 mm, but some meet (h2) with every pitch's margin `>= min(0, B(s, p))`: take the best of those by (s1) to (s3); the promise is "not inside the helmet unless a keyframe is".
- If none does: the plan stays parked with the table.

Once probe 3 has run, the planner writes into this plan:
- the result table;
- `α` into `k_flag_reach_hand_floor_deg` and its Doxygen;
- `V` or `D` into the Design;
- the promised margin into `armPose`'s clearance clause;
- the current margins into "Derived data".

Only then does the plan become `ready`. The design below is written for the expected outcome, `V` with the smallest passing `α`. If `D` wins, `arm_pose.cpp`'s approach site keeps `blend(I, T, w)`, and the via-carry clauses below are dropped.

## Design

- One module, `src/unbound/animation` (target `:pose`). No BUILD change, no new dependency edge.
- `arm_reach.hpp`:
  - new constant `k_flag_reach_hand_floor_deg` (degrees, `double`, `α` from probe 3);
  - the `flagReachJoints` Doxygen rewritten (below). Signature unchanged.
- `arm_reach.cpp`: `flagReachJoints`'s body becomes the over-head reach, exactly the probe's `overHead` with `floor_deg = k_flag_reach_hand_floor_deg`. Use `detail::armRadians` for the degree conversion (`arm_rig.hpp`; `arm_reach.cpp` already includes `arm_pose.hpp`, which includes it). `armReachJoints` is unchanged.
- `arm_pose.cpp`, the idle phase's approach (lines 178-183): with `T = detail::flagReachJoints(root, standingFlagGrip(..), lengths, chest)`, `C = forward_pose(ArmKeyframe::k_flag_carry)` and `w = reach->weight`, `joints = w < 0.5 ? blend(joints, C, 2.0 * w) : blend(C, T, 2.0 * w - 1.0)`. The pull-in site (line 169) is unchanged in code; it now gets the over-head reach.
- `arm_pose.hpp`, the `armPose` Doxygen:
  - the `k_flag` pull-in bullet (lines 203-209): "the hand on the travelling flag when it is within reach, straight toward it otherwise" becomes "the over-head reach toward the travelling grip (`flagReachJoints`: the hand points at the flag, or over it while it is ahead and low, and meets it at the carry)". The `FK(k_flag_carry)` end clause stays.
  - the approach bullet (lines 213-216): `blend(I, detail::flagReachJoints(R, G, lengths, Q), w)` becomes the via-carry form: `blend(I, FK(k_flag_carry), 2w)` for `w < 1/2`, `blend(FK(k_flag_carry), detail::flagReachJoints(R, G, lengths, Q), 2w - 1)` from `w = 1/2` on; exactly `FK(k_flag_carry)` at `w == 1/2` and the reach pose at `w == 1`.
  - "Body clearance" gains a flag-reach clause (text in the sketch below). The existing idle and throw numbers stay as they are.
- `tools/scene_viewer/scenes/rig_f_flag_reach.sh`: its comment (lines 2-5). "At 2000mm the arm leans halfway toward the flag's pole below the cloth" becomes "At 2000mm the arm has risen through the carry pose and its hand swings over the head toward the flag". "At 1400mm it grabs on the first tick and pulls the flag in over 300ms" stays. Add: "the hand points over the flag, not at it; the flag flies to it". The commands are unchanged; every `--at` is already a multiple of 10 ms.
- Numbers:
  - `α` from probe 3 (an engineering choice, measured);
  - the via-carry split at `w = 1/2` (an engineering choice: the arm is in the carry pose at `d = 3000 mm`, halfway through the lead);
  - the floor's `max(0, dot(h, Q.forward))` weighting (an engineering choice: the head is only in front of the elbow, so a flag to the side or behind needs no floor).

### Public API sketch

```cpp
// arm_reach.hpp

/// \brief The lowest the utility arm's hand segment points while it reaches for a flag straight
///   ahead of the chest, in degrees above the chest's horizontal (`detail::flagReachJoints`; the
///   floor fades to 0 for a flag to the side). Engineering, sized by a throwaway probe of the
///   head clearance: the smallest tried floor that keeps every suit's reach out of the drawn head
///   and jaw.
inline constexpr double k_flag_reach_hand_floor_deg = /* α from probe 3 */;

namespace detail {

/// \brief The utility arm from `root` reaching over the head for the flag grip `grip`: segments
///   1 and 2 straight up the chest, `joint[1] = root + chest.up * l1`, `joint[2] = joint[1] +
///   chest.up * l2` (the `k_flag_carry` keyframe's), and the hand segment from the elbow
///   `joint[2]` toward `grip`, raised over the helmet while the grip is ahead and low. `armPose`
///   poses both flag reaches through it: the approach toward a standing or lying flag and the
///   pull-in of a grabbed one. Pure.
/// \pre `chest` orthonormal; `lengths` positive.
/// \detail With `E = joint[2]`, `(l1, l2, l3) = lengths`, `t = unit(grip - E)`, `ρ = dot(t,
///   chest.up)` and `ℓ = t - chest.up * ρ`:
///   - `|grip - E| <= 1e-9 mm`: the hand direction is `-chest.forward` (the carry's);
///   - `|ℓ| <= 1e-9` (the grip straight above or below the elbow): `t`;
///   - otherwise, with `h = unit(ℓ)` and the floor `φ = k_flag_reach_hand_floor_deg` (as radians)
///     `* max(0, dot(h, chest.forward))`: `t` when `ρ >= sin φ`, else `h cos φ + chest.up sin φ`;
///   and `joint[3] = E + direction * l3`. So the hand's level bearing is always the grip's (in the
///   last case); a grip behind the chest's side plane (`dot(h, chest.forward) <= 0`) or above the
///   floor is pointed at exactly; a grip ahead and below the floor is pointed over, at elevation
///   `φ`. The hand is on `grip` iff `|grip - E| == l3` and the grip is pointed at; at `grip =
///   FK(k_flag_carry)[3]` (the hand of `armForward(root, chest, armKeyframeDirections(
///   k_flag_carry, suit, 1), lengths, 3)`) the result is that pose within 1e-6 mm. The direction
///   is continuous in `grip` except across the elbow's vertical line. The pulled-in flag is drawn
///   on its own path (`flagPullInGrip`, `heldFlagPose`), so the hand meets it only at the carry.
[[nodiscard]] std::array<Vec3<Length>, 4> flagReachJoints(Vec3<Length> const& root,
                                                          Vec3<Length> const& grip,
                                                          std::array<Length, 3> const& lengths,
                                                          BoneFrame const& chest);

}  // namespace detail
```

The `\pre` drops "`lengths[0] == lengths[1]`" (no two-bone solve any more); the old Doxygen's elbow-hint sentence goes.

`armPose` (arm_pose.hpp), the new "Body clearance" clause, after the existing one:

```text
///   Flag reach: with `flags` holding one handleable flag at horizontal distance `d` in
///   (`k_flag_grab_radius_mm`, `k_flag_grab_radius_mm + k_flag_reach_lead_mm`) and `|dz| <=
///   k_flag_grab_half_height_mm / 2` from the body (the approach), or during a pull-in of a flag
///   grabbed at any horizontal distance up to `k_flag_grab_radius_mm` with that `|dz|`, at any
///   bearing, any aim pitch in [-80, +45] degrees and `motion` either zero or
///   `bodyMotionTarget(state, aim)`: every point of every segment axis stays outside the drawn
///   `k_head` and `k_jaw` (`bodyPartPosesOn(state, torsoSkeletonPose(state, aim.frame, motion),
///   BodyLayer::k_drawn)`) grown by `segment_radius` [, or no deeper inside them than the deeper
///   of `FK(k_idle)` and `FK(k_flag_carry)` at the same aim and motion -- kept only if probe 3's
///   baseline is negative somewhere]. Measured over the flag's height up to
///   `k_flag_grab_half_height_mm`, promised up to half of it.
```

### Blast radius

- `src/unbound/animation/arm_reach.hpp` (`//src/unbound/animation:pose`): 41 dependents (`bazel query 'rdeps(//..., //src/unbound/animation:pose)' | wc -l` on 2d7fe01). The header change is one constant and Doxygen; the signature is unchanged.
- `arm_pose.hpp` (same target): Doxygen only.
- Files: `arm_reach.hpp`, `arm_reach.cpp`, `arm_pose.cpp`, `arm_pose.hpp`, `rig_f_flag_reach.sh`, plus the existing tests in `arm_pose_test.cc` that follow the behaviour change. That is 6 files in one module plus one script. About 40 coder turns.

### Derived data

- No hold table, arm layout row, baked map, kernel hash, snapshot field or wire format reads the flag reach (`tools/arm_layout` and `arm_layout.cpp` pass no flags; `model_shot` poses a carried flag without a grab stamp, i.e. the carry).
- `docs/PLAYTEST.md` `P-ARM-11` ("fully extended at the grab") and `P-ARM-20` ("is on the flag at the grab") describe the old reach. The orchestrator rewrites both from "Playtest steps" when the plan lands; they are out of the coder's scope.
- STATUS.md's arm paragraph if it describes the reach (the orchestrator's).
- Relation margins: the new head clause is the only clearance relation the change touches. Its current margins (today's reach: light -131.7, medium -154.6, heavy -176.0 mm) and the new ones go here from probe 3.

## Acceptance criteria

1. `detail::flagReachJoints` implements the Doxygen of the sketch; `k_flag_reach_hand_floor_deg` equals probe 3's `α`, and its Doxygen states the probe as its source without a plan name.
2. `armPose`'s approach is the via-carry blend: `FK(k_flag_carry)` exactly at `w == 1/2` (a flag 3000 mm ahead), the reach pose at `w == 1` (`arm_pose.cpp`, `ArmPoseFlagReachTest`).
3. The pull-in pose is `flagReachJoints(R, grip, lengths, Q)` for every frame of the pull-in. Its last frame before `k_flag_pull_in_ns` is within 0.01 mm of `FK(k_flag_carry)`, so the hand-over to the carry is invisible.
4. The head clause of the sketch holds on light, medium and heavy at every pitch and bearing of the test grid, approach and pull-in, a test in `arm_pose_test.cc` shows it, and the margins in "Derived data" support it.
5. `rig_f_flag_reach.sh`'s comment describes the over-head reach; its commands are unchanged.
6. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

The tester works from `arm_reach.hpp` and `arm_pose.hpp`.

`detail::flagReachJoints(root, grip, lengths, chest)`, for each suit's `lengths`, with `chest` the chest of `restSkeletonPose(state, aim)` at cardinal and pitched aims and of `torsoSkeletonPose(state, aim, bodyMotionTarget(state, aim))`:
- Every result: `joint[0] == root`; `joint[1] - root` and `joint[2] - joint[1]` are `chest.up` times `l1` and `l2` (1e-6 mm); `|joint[3] - joint[2]| == l3` (relative 1e-9).
- Grip behind the chest's side plane (any height): the hand points exactly at the grip (directions within 1e-9).
- Grip ahead, above the floor: pointed at exactly.
- Grip ahead and below the floor (a standing flag 2000 mm straight ahead on the ground):
  - the hand's level direction equals the grip's (1e-9);
  - its elevation over `chest`'s horizontal is greater than the grip direction's;
  - it does not point at the grip.
- Floor boundary, for a grip straight ahead of the chest:
  - at elevation `k_flag_reach_hand_floor_deg + 0.01` degrees from the elbow, it is pointed at;
  - at `k_flag_reach_hand_floor_deg - 0.01` degrees, the hand's elevation is `k_flag_reach_hand_floor_deg` (1e-9 rad).
  - The test reads the constant's name; never a literal.
- Side boundary: a grip exactly on the side plane (`dot(h, forward) == 0`), below the elbow, is pointed at.
- `grip = FK(k_flag_carry)[3]`: the result is `FK(k_flag_carry)` within 1e-6 mm.
- `grip` at the elbow: the hand points along `-chest.forward`. `grip` straight below the elbow: it points straight down.
- Continuity: sweep a grip around the elbow at fixed distance and fixed depth below it, through 360 degrees of bearing. Per run, the largest hand step at 0.1-degree steps is at most a fifth of the largest at 1-degree steps (a jump would not shrink).

`armPose`, flag sites (existing helpers `reacher`, `puller`, `pulledFlag`, `keyframe`, `expectedRoot`):
- The reach helper becomes `detail::flagReachJoints(root, grip, lengths, chest)` with the rest chest; the tests that used `armReachJoints(.., (0, 0, 1))` for the flag follow it (the coder adapts them, see Sequencing).
- Approach weight classes:
  - `w == 0` (at or beyond the lead edge): exactly `I`;
  - `0 < w < 1/2` (a flag 3750 mm ahead, `w = 1/4`): `blend(I, FK(k_flag_carry), 2w)`;
  - `w == 1/2` (3000 mm): `FK(k_flag_carry)` exactly;
  - `1/2 < w < 1` (2250 mm, `w = 3/4`): `blend(FK(k_flag_carry), reach, 2w - 1)`;
  - `w == 1` (a flag at or inside the grab radius but still handleable): the reach pose.
- Pull-in:
  - before or at the grab: the reach toward `grabbed_from`'s grip;
  - during: `flagReachJoints` of `flagPullInGrip`;
  - at `k_flag_pull_in_ns - 1 ns`: within 0.01 mm of `FK(k_flag_carry)`;
  - at and after `k_flag_pull_in_ns`: `FK(k_flag_carry)` exactly.
  - `TheHandIsOnTheTravellingFlagWhenItIsWithinReach` is replaced by `TheHandPointsAtTheTravellingFlagOrOverIt`: at every 1/20 of the pull-in, the hand's level direction (chest frame) is the grip's, and its elevation is at least the grip direction's.
- Head clearance relation:
  - grid: light, medium and heavy; pitches -80, -45, 0 and +45 degrees with `bodyMotionTarget(state, aim)`, and the zero motion at pitch 0; 8 bearings; `dz` in {-1500, 0, +1500} mm; approach `d` in {1600, 2250, 3000, 3750, 4400} mm; pull-in from 750 and 1500 mm at every 1/10 of it;
  - check: every segment-axis sample (41 per segment) has `posedBodyPartOutsideMm(state, k_drawn, part, p) - segment_radius >= 0` for the `k_head` and `k_jaw` parts, or the clause's keyframe bound if the final Doxygen keeps it.
- Continuity relations:
  - the approach as `d` falls from 4400 to 1501 mm: the largest joint step at 1 mm steps is at most a fifth of the largest at 10 mm steps;
  - the pull-in: the same ratio for 1 ms against 10 ms frames.
- Smoke (end to end through `armPose` with flags and flag presentations, as `render/entity_effects.cpp` calls it):
  - a medium with grenades, level aim, `bodyMotionTarget`, walks toward an enemy flag 30 degrees left of ahead from 4400 to 1501 mm in 100 mm steps;
  - the flag is then grabbed (carried, `grabbed_from` its stand, `grabbed_at` now) and pulled in over 0..300 ms in 10 ms frames;
  - every frame is outside head and jaw as above;
  - the pose at 3000 mm is `FK(k_flag_carry)`;
  - the last approach frame and the first pull-in frame differ by less than one 100 mm step's largest joint step;
  - the pose after 300 ms is `FK(k_flag_carry)`.
- Must not be tested:
  - the value of `k_flag_reach_hand_floor_deg` or any angle literal from the probe;
  - the margins' size beyond `>= 0`;
  - the ahead offset;
  - the split `1/2` as a literal outside the documented `w` classes (the classes above follow from the Doxygen's `2w`).

## Playtest steps (the orchestrator takes the next free ID, `P-ARM-50`, when the plan lands)

- `P-ARM-50` Flag reach over the head:
  - Setup: light, medium and heavy with a grenade arm, a CTF map, an enemy flag at home.
  - Run straight at it looking level, then 45 degrees down, then 30 degrees up. Repeat from its left side and from behind it.
  - Correct:
    - the arm rises behind the head into the carry pose about 3 m out, then its hand swings up over the helmet and points toward the flag (over it when it is ahead and low);
    - in first person the arm never fills the screen from inside, only the hand's tip may show at the top;
    - on the grab the flag flies to the hand around the body side and ends upright behind the head, with no pop at the end.
  - Wrong: the arm passes through the helmet; the hand swings forward down through the face; a jump when the flag reaches the carry.
  - Over-corrected: the hand points straight up like a mast; the arm stays in the carry pose and never points at the flag.
  - Third person: `bazel build //tools/scene_viewer && tools/scene_viewer/scenes/rig_f_flag_reach.sh`. In `reach` and `grab`, the hand passes over the head, never through it.
- `P-ARM-11` and `P-ARM-20` get rewritten to the new reach: no longer "fully extended / on the flag at the grab", but "the hand points over the flag at the grab, the flag flies to it". This is the orchestrator's job.

## Sequencing

1. `arm_reach.hpp`: add `k_flag_reach_hand_floor_deg` and the new `flagReachJoints` Doxygen. `arm_reach.cpp`: the new body.
   - Adapt the existing tests that pinned the old reach, keeping their intent: in `arm_pose_test.cc`, the `reachPose` helper (1069) and the `armReachJoints(.., (0, 0, 1))` expectation in `StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry` (1211) become `detail::flagReachJoints` with the rest chest (`restSkeletonPose(state, along(state, aim)).bones[k_chest]`).
   - Delete `TheHandIsOnTheTravellingFlagWhenItIsWithinReach` (1557), which states the old behaviour, and list it under "Tests I rewrote or deleted".
   - Build and run `//src/unbound/animation:arm_pose_test` and `flag_pose_test`; `InsideTheLeadTheArmIsTheIdleBlendedTowardTheReachByTheWeight` still passes, since the blend form is unchanged until step 2.
   - Commit `animation: the flag reach goes over the head`.
2. `arm_pose.cpp`: the via-carry approach blend.
   - `arm_pose.hpp`: the two flag bullets and the "Body clearance" flag clause.
   - Adapt `InsideTheLeadTheArmIsTheIdleBlendedTowardTheReachByTheWeight` (1105) to the via-carry form (its weight classes per the test contract).
   - `tools/run_tests.sh`.
   - Commit `animation: the flag reach blends through the carry pose`.
3. `rig_f_flag_reach.sh` comment. Commit `tools: flag reach scene describes the reach over the head`. Then run the merge gate commands of acceptance criterion 6.

Steps 1 and 2 each leave the tree green. Disjoint from every plan in `docs/plans/` that is in progress (no shared file).

## Out of scope / follow-ups

- The `armPose` Doxygen (`arm_pose.hpp:236`, the `k_throw` bullet) still states `l1 + l2 + l3` as 1020, 1300 and 1300 mm, while the arm is 200 / 200 / 400 mm (800 mm) on every suit (`suit_geometry.hpp:139-144`). No issue is filed yet; the orchestrator files one.
- `|dz|` beyond 1500 mm (hovering over a flag): probe 3 measures it; if the developer wants it promised, a later plan.
- Moving the light's and medium's arm root off the mid-plane (the head cap on `k_utility_arm_segment_radius`).

## Open questions

1. Probe 3 has to run (scratch worktree; the planner cannot write source files). Then the planner fills `α`, `V`/`D`, the head clause and the margins, and sets `ready`.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [ ] Every number has a source (`α` and the margins wait on probe 3).
- [x] Every "Current state" claim is cited from code read on 2d7fe01.
- [ ] Geometric premise carries a probe result (probe 3 pending); derived data is listed.
- [x] Playtest ID `P-ARM-50` is free (last is `P-ARM-49`); scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared-header edit beyond Doxygen and one constant; fits the size limit.
- [x] Simulation invariants: presentation only, the sim is untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [ ] Open questions empty.
