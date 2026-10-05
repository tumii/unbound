// PLAN-weapon-carrier-arms, acceptance criterion 3: for every suit and every loadout that passes
// `validateLoadout` (every combination of side arm .. large weapons in the suit's positions, any
// melee weapon in the melee slot), with any occupied position drawn (or the melee slot), at view
// pitches -45..+45 degrees:
//   - no two rest boxes (`idleWeaponPose`) of different slots overlap, except a small stow and a
//     medium stow that are together taller than the pack less `k_medium_stow_drop` and the small
//     stow's lift, which may
//     overlap by that excess and no more (`swingKeyframe`), and the ball launcher (a development
//     tool, exempt from the stow clearances, developer 2026-09-29);
//   - no small, medium or large rest box enters the static body (`bodyPartPoses`);
//   - a sidearm or melee rest box enters no part of `posedBodyPartPoses` other than its own
//     forearm, elbow and hand and the parts its own posed forearm capsule itself enters (never
//     excluding the own upper arm; orchestrator decision D2, 2026-09-28).
// Each box's six faces are sampled on a 9x9 grid; a sample counts when it lies strictly inside
// (deeper than 1e-6 mm, absorbing rounding on touching faces) another box or a body part.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr int k_grid = 9;
constexpr double k_strict_mm = 1e-6;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<double, 7> k_pitches_deg = {-45.0, -30.0, -15.0, 0.0, 15.0, 30.0, 45.0};

struct P3 {
    double x;
    double y;
    double z;
};
P3 operator+(P3 a, P3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
P3 operator-(P3 a, P3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
P3 operator*(P3 a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double dot3(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double length3(P3 a) { return std::sqrt(dot3(a, a)); }
P3 mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}
P3 dirOf(Vec3<double> const& v) { return {v.x, v.y, v.z}; }

// The 9x9 grid of each of the box's six faces.
std::vector<P3> faceSamples(WeaponBoxPose const& box) {
    P3 const c = mmOf(box.center);
    std::array<P3, 3> const axes = {dirOf(box.right), dirOf(box.up), dirOf(box.forward)};
    std::array<double, 3> const half = {box.half_extents.x.numerical_value_in(mm),
                                        box.half_extents.y.numerical_value_in(mm),
                                        box.half_extents.z.numerical_value_in(mm)};
    std::vector<P3> points;
    for (int normal = 0; normal < 3; ++normal) {
        int const u = (normal + 1) % 3;
        int const v = (normal + 2) % 3;
        for (double const sign : {-1.0, 1.0}) {
            for (int i = 0; i < k_grid; ++i) {
                for (int j = 0; j < k_grid; ++j) {
                    double const a = -half[u] + 2.0 * half[u] * i / (k_grid - 1);
                    double const b = -half[v] + 2.0 * half[v] * j / (k_grid - 1);
                    points.push_back(c + axes[normal] * (sign * half[normal]) + axes[u] * a +
                                     axes[v] * b);
                }
            }
        }
    }
    return points;
}

// How deep `p` lies inside the oriented box (<= 0 outside or on it).
double depthInBox(WeaponBoxPose const& box, P3 p) {
    P3 const rel = p - mmOf(box.center);
    double const dx =
        box.half_extents.x.numerical_value_in(mm) - std::abs(dot3(rel, dirOf(box.right)));
    double const dy =
        box.half_extents.y.numerical_value_in(mm) - std::abs(dot3(rel, dirOf(box.up)));
    double const dz =
        box.half_extents.z.numerical_value_in(mm) - std::abs(dot3(rel, dirOf(box.forward)));
    return std::min({dx, dy, dz});
}

// How far the world point `(x, y, z)` (mm) lies outside the posed part `part` (<= 0 inside): the
// part's solid (`bodyPartOutsideMm`, body_solid.hpp) carried by its posed `a`, `b` or `box`.
double posedPartOutsideMm(BodyPartPose const& part, double x, double y, double z) {
    auto const in_mm = [](Length v) { return v.numerical_value_in(mm); };
    double const p[3] = {x, y, z};
    double const a[3] = {in_mm(part.a.x), in_mm(part.a.y), in_mm(part.a.z)};
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return std::sqrt(((x - a[0]) * (x - a[0])) + ((y - a[1]) * (y - a[1])) +
                             ((z - a[2]) * (z - a[2]))) -
                   in_mm(part.radius);
        case BodyPartShape::k_capsule: {
            double const b[3] = {in_mm(part.b.x), in_mm(part.b.y), in_mm(part.b.z)};
            return detail::roundConeDistanceMm(p, a, b, in_mm(part.radius), in_mm(part.end_radius));
        }
        case BodyPartShape::k_ellipsoid:
        case BodyPartShape::k_box: {
            WeaponBoxPose const& box = part.box;
            double const rel[3] = {x - in_mm(box.center.x), y - in_mm(box.center.y),
                                   z - in_mm(box.center.z)};
            auto const along = [&](Vec3<double> const& axis) {
                return (rel[0] * axis.x) + (rel[1] * axis.y) + (rel[2] * axis.z);
            };
            auto const whole = [&](Length v) {
                return static_cast<std::int32_t>(std::llround(in_mm(v))) * mm;
            };
            BodyPart const solid{.kind = part.kind,
                                 .side = part.side,
                                 .shape = part.shape,
                                 .a = {},
                                 .b = {},
                                 .radius = 0 * mm,
                                 .end_radius = 0 * mm,
                                 .half_extents = {.right = whole(box.half_extents.x),
                                                  .forward = whole(box.half_extents.z),
                                                  .up = whole(box.half_extents.y)},
                                 .taper_bottom_half_right = whole(part.taper_bottom_half_right),
                                 .rounding = whole(part.rounding)};
            return bodyPartOutsideMm(solid, along(box.right), along(box.forward), along(box.up));
        }
    }
    return 0.0;
}

// How deep `p` lies inside `part` (<= 0 outside or on it).
double depthInPart(BodyPartPose const& part, P3 p) {
    return -posedPartOutsideMm(part, p.x, p.y, p.z);
}

// The deepest sample of `a`'s faces inside `b` or of `b`'s faces inside `a`.
double overlapDepth(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    double deepest = 0.0;
    for (P3 const& p : faceSamples(a)) deepest = std::max(deepest, depthInBox(b, p));
    for (P3 const& p : faceSamples(b)) deepest = std::max(deepest, depthInBox(a, p));
    return deepest;
}

bool isForearmCarrier(Category c) { return c == Category::k_side_arm || c == Category::k_melee; }

constexpr std::array<char const*, 19> k_part_names = {
    "head",     "jaw",      "neck",      "yoke",  "chest",   "abdomen", "pelvis",
    "backpack", "shoulder", "upper_arm", "elbow", "forearm", "hand",    "hip",
    "thigh",    "knee",     "shin",      "ankle", "foot"};
constexpr std::array<char const*, 3> k_side_names = {"", "left ", "right "};

std::string partName(BodyPartPose const& part) {
    return std::string(k_side_names[static_cast<std::size_t>(part.side)]) +
           k_part_names[static_cast<std::size_t>(part.kind)];
}

// Whether the capsule `a`..`b` of `radius` (mm) enters `part`, on 41 axis samples.
bool capsuleEnters(P3 a, P3 b, double radius, BodyPartPose const& part) {
    for (int i = 0; i <= 40; ++i) {
        if (depthInPart(part, a + (b - a) * (i / 40.0)) + radius > k_strict_mm) return true;
    }
    return false;
}

// Whether `part` is excluded for a forearm rest on `own_side` (orchestrator decision D2): that
// side's forearm, elbow and hand, and every part the own forearm capsule enters -- except the own
// upper arm, which is never excluded.
bool excludedForForearmRest(BodyPartPoses const& body, BodySide own_side,
                            BodyPartPose const& part) {
    bool const own = part.side == own_side;
    if (own && (part.kind == BodyPartKind::k_forearm || part.kind == BodyPartKind::k_elbow_joint ||
                part.kind == BodyPartKind::k_hand)) {
        return true;
    }
    if (own && part.kind == BodyPartKind::k_upper_arm) return false;
    for (std::size_t k = 0; k < body.count; ++k) {
        BodyPartPose const& forearm = body.parts[k];
        if (forearm.kind != BodyPartKind::k_forearm || forearm.side != own_side) continue;
        return capsuleEnters(mmOf(forearm.a), mmOf(forearm.b),
                             forearm.radius.numerical_value_in(mm), part);
    }
    return false;
}

// The deepest face sample of `box` inside a part of `body`; for a forearm rest (`own_side` left
// or right) the parts `excludedForForearmRest` names are skipped. Sets `part_kind` to the index of
// the part hit.
double bodyDepth(WeaponBoxPose const& box, BodyPartPoses const& body,
                 std::optional<BodySide> own_side, int* part_kind) {
    double deepest = 0.0;
    std::vector<P3> const samples = faceSamples(box);
    for (std::size_t j = 0; j < body.count; ++j) {
        BodyPartPose const& part = body.parts[j];
        if (own_side.has_value() && excludedForForearmRest(body, *own_side, part)) continue;
        for (P3 const& p : samples) {
            double const d = depthInPart(part, p);
            if (d > deepest) {
                deepest = d;
                *part_kind = static_cast<int>(j);
            }
        }
    }
    return deepest;
}

// Every legal loadout of `suit` with `melee` in the melee slot (arm slot empty).
std::vector<SlotWeapons> legalLoadouts(suit::SuitType suit, weapon::WeaponType melee) {
    std::vector<weapon::WeaponType> choices = {weapon::WeaponType::k_none};
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const c = weapon::category(w);
        if (c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium ||
            c == Category::k_large) {
            choices.push_back(w);
        }
    }
    std::size_t const positions = suit::weaponPositionCount(suit);
    std::size_t combinations = 1;
    for (std::size_t p = 0; p < positions; ++p) combinations *= choices.size();
    std::vector<SlotWeapons> legal;
    for (std::size_t code = 0; code < combinations; ++code) {
        Loadout loadout;
        loadout.suit = suit;
        loadout.weapons.fill(weapon::WeaponType::k_none);
        loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = melee;
        std::size_t rest = code;
        for (std::size_t p = 0; p < positions; ++p) {
            loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1) + p] =
                choices[rest % choices.size()];
            rest /= choices.size();
        }
        if (validateLoadout(loadout)) legal.push_back(loadout.weapons);
    }
    return legal;
}

std::vector<weapon::WeaponType> meleeWeapons() {
    std::vector<weapon::WeaponType> melee;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::category(w) == Category::k_melee) melee.push_back(w);
    }
    return melee;
}

struct Rest {
    InventorySlot slot;
    Category carrier;
    weapon::WeaponType weapon;
};

// How far a small stow and a medium stow may overlap (`swingKeyframe`): the excess of their two
// folded heights (`2 * right` each, the stowed guns lie with their width vertical) over the pack
// height less `k_medium_stow_drop` and the small stow's lift (small pair radius + `k_stow_gap`); 0
// for any other pair.
double stowOverlapAllowance(suit::SuitType suit, Rest const& a, Rest const& b) {
    bool const small_medium = (a.carrier == Category::k_small && b.carrier == Category::k_medium) ||
                              (a.carrier == Category::k_medium && b.carrier == Category::k_small);
    if (!small_medium) return 0.0;
    double const pack =
        (2 * suitGeometry(suit).body_proportions.backpack_half.up - k_medium_stow_drop -
         suitGeometry(suit).carriers.small_pair.segment_radius - k_stow_gap)
            .numerical_value_in(mm);
    double const stacked =
        (2 * weaponFoldedHalfExtents(a.weapon).right + 2 * weaponFoldedHalfExtents(b.weapon).right)
            .numerical_value_in(mm);
    return std::max(0.0, stacked - pack);
}

std::string describe(Rest const& r) {
    return std::string(weapon::name(r.weapon)) + "(class " +
           std::to_string(static_cast<int>(r.carrier)) + ")";
}

// The findings of one criterion, one line per distinct case.
struct Findings {
    std::map<std::string, double> lines;
    void add(std::string const& line, double depth) {
        auto [it, inserted] = lines.emplace(line, depth);
        if (!inserted) it->second = std::max(it->second, depth);
    }
    std::string report() const {
        std::ostringstream out;
        for (auto const& [line, depth] : lines) out << "  " << line << ": " << depth << " mm\n";
        return out.str();
    }
};

struct Run {
    Findings overlaps;
    Findings back_body;
    Findings forearm_body;
    std::size_t loadouts = 0;
};

Run runCriterion3() {
    Run run;
    std::set<std::string> checked;
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const melee : meleeWeapons()) {
            for (SlotWeapons const& weapons : legalLoadouts(suit, melee)) {
                ++run.loadouts;
                std::vector<InventorySlot> drawn = {InventorySlot::k_melee};
                for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
                     i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
                    if (weapons[i] != weapon::WeaponType::k_none) {
                        drawn.push_back(static_cast<InventorySlot>(i));
                    }
                }
                for (InventorySlot const current : drawn) {
                    Category const held = carrierClass(suit, weapons, current);
                    weapon::WeaponType const held_weapon =
                        weapons[static_cast<std::size_t>(current)];
                    std::vector<Rest> rests;
                    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                        auto const slot = static_cast<InventorySlot>(i);
                        if (slot == InventorySlot::k_arm ||
                            weapons[i] == weapon::WeaponType::k_none ||
                            (slot == current && slot != InventorySlot::k_melee)) {
                            continue;
                        }
                        rests.push_back({slot, carrierClass(suit, weapons, slot), weapons[i]});
                    }
                    for (double const pitch_deg : k_pitches_deg) {
                        std::string const context =
                            std::string(suit::name(suit)) + " holding " +
                            std::string(weapon::name(held_weapon)) + "(class " +
                            std::to_string(static_cast<int>(held)) + ") pitch " +
                            std::to_string(static_cast<int>(pitch_deg));
                        PlayerState state;
                        state.suit_type = suit;
                        state.loadout.weapons = weapons;
                        state.slots.current = static_cast<std::uint8_t>(current);
                        state.slots.previous = state.slots.current;
                        state.look.view_pitch =
                            pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
                        Vec3<double> const view =
                            aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi / 180.0);
                        WeaponAim const aim =
                            weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
                        std::optional<BodyPartPoses> posed;
                        std::optional<BodyPartPoses> still;
                        std::vector<std::optional<WeaponBoxPose>> poses(rests.size());
                        auto const pose = [&](std::size_t i) -> WeaponBoxPose const& {
                            if (!poses[i].has_value()) {
                                poses[i] = idleWeaponPose(state, aim, k_now, rests[i].slot);
                            }
                            return *poses[i];
                        };
                        // A back rest depends on the heading only; key it without the context.
                        auto const key_of = [&](Rest const& r) {
                            return isForearmCarrier(r.carrier)
                                       ? context + " " + describe(r)
                                       : std::string(suit::name(suit)) + " " + describe(r);
                        };
                        for (std::size_t i = 0; i < rests.size(); ++i) {
                            std::string const key = "body " + key_of(rests[i]);
                            if (!checked.insert(key).second) continue;
                            int part = -1;
                            if (isForearmCarrier(rests[i].carrier)) {
                                if (!posed.has_value())
                                    posed = posedBodyPartPoses(state, aim, k_now);
                                BodySide const own = rests[i].carrier == Category::k_side_arm
                                                         ? BodySide::k_right
                                                         : BodySide::k_left;
                                double const d = bodyDepth(pose(i), *posed, own, &part);
                                if (d > k_strict_mm) {
                                    BodyPartPose const* forearm = nullptr;
                                    for (std::size_t k = 0; k < posed->count; ++k) {
                                        if (posed->parts[k].kind == BodyPartKind::k_forearm &&
                                            posed->parts[k].side == own) {
                                            forearm = &posed->parts[k];
                                        }
                                    }
                                    BodyPartPose const& hit =
                                        posed->parts[static_cast<std::size_t>(part)];
                                    bool const forearm_inside =
                                        forearm != nullptr &&
                                        capsuleEnters(mmOf(forearm->a), mmOf(forearm->b),
                                                      forearm->radius.numerical_value_in(mm), hit);
                                    run.forearm_body.add(
                                        key + " into " + partName(hit) +
                                            (hit.side == own &&
                                                     hit.kind == BodyPartKind::k_upper_arm
                                                 ? " [own upper arm, joined to the forearm]"
                                             : forearm_inside ? " [own forearm also inside it]"
                                                              : " [own forearm clear of it]"),
                                        d);
                                }
                            } else {
                                if (!still.has_value()) still = bodyPartPoses(state, aim.frame);
                                double const d = bodyDepth(pose(i), *still, std::nullopt, &part);
                                if (d > k_strict_mm) {
                                    run.back_body.add(
                                        key + " into " +
                                            partName(still->parts[static_cast<std::size_t>(part)]),
                                        d);
                                }
                            }
                        }
                        for (std::size_t i = 0; i < rests.size(); ++i) {
                            for (std::size_t j = i + 1; j < rests.size(); ++j) {
                                bool const heading_only = !isForearmCarrier(rests[i].carrier) &&
                                                          !isForearmCarrier(rests[j].carrier);
                                std::string const key =
                                    "pair " +
                                    (heading_only ? std::string(suit::name(suit)) : context) + " " +
                                    describe(rests[i]) + " / " + describe(rests[j]);
                                if (!checked.insert(key).second) continue;
                                if (rests[i].weapon == weapon::WeaponType::k_ball_launcher ||
                                    rests[j].weapon == weapon::WeaponType::k_ball_launcher) {
                                    continue;
                                }
                                double const d = overlapDepth(pose(i), pose(j));
                                if (d >
                                    k_strict_mm + stowOverlapAllowance(suit, rests[i], rests[j])) {
                                    run.overlaps.add(key, d);
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return run;
}

Run const& criterion3() {
    static Run const k_run = runCriterion3();
    return k_run;
}

TEST(CarrierRestClearanceTest, EnumeratesLegalLoadoutsForEverySuit) {
    EXPECT_GT(criterion3().loadouts, 100u);
}

TEST(CarrierRestClearanceTest, NoTwoRestBoxesOfDifferentSlotsOverlap) {
    EXPECT_TRUE(criterion3().overlaps.lines.empty())
        << criterion3().overlaps.lines.size() << " overlapping cases:\n"
        << criterion3().overlaps.report();
}

TEST(CarrierRestClearanceTest, NoSmallMediumOrLargeRestEntersTheStaticBody) {
    EXPECT_TRUE(criterion3().back_body.lines.empty())
        << criterion3().back_body.lines.size() << " cases:\n"
        << criterion3().back_body.report();
}

TEST(CarrierRestClearanceTest,
     SidearmAndMeleeRestsEnterNoPosedPartButTheirOwnForearmElbowHandAndWhatTheForearmEnters) {
    EXPECT_TRUE(criterion3().forearm_body.lines.empty())
        << criterion3().forearm_body.lines.size() << " cases:\n"
        << criterion3().forearm_body.report();
}

}  // namespace
}  // namespace unbound
