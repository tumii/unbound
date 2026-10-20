#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/animation/sidearm_model.hpp"
#include "tools/arm_layout/hold_search.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "tools/arm_layout/tube_search.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"

namespace {

using namespace unbound;

/// \brief `v` in whole millimetres.
long long mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief `v` in whole degrees.
long long degOf(DegreeI32 v) { return v.numerical_value_in(deg); }

/// \brief Prints the usage line and returns the error exit code.
int usage() {
    std::fprintf(stderr,
                 "usage: search --suit light|medium|heavy [--l <mm> | --steady] [--verbose]\n"
                 "       search --hold [--suit light|medium|heavy] [--class side|small|medium|"
                 "large|arm] [--report] [--rows FILE]\n"
                 "       search --tubes [--suit light|medium|heavy] [--report]\n"
                 "       search --sidearm [--suit light|medium|heavy] [--verbose]\n"
                 "Prints the searched arm fields of the row as C++ to paste\n"
                 "(the shortest arm that passes; with --l the stages at that segment length;\n"
                 "with --steady the left hand's steady intervals on the row's holds, read from\n"
                 "the suit's baked joint-limit table in the runfiles; with --hold the hold\n"
                 "curves refined from the table's rows (or the rows of FILE) within their budget,\n"
                 "with --report only their report; with --tubes the tube switch keys refined\n"
                 "within their budget and their report, with --report only the report;\n"
                 "with --sidearm the side-arm link report, with --verbose every\n"
                 "violation of the result).\n");
    return 2;
}

/// \brief The enumerator name of `kind`.
char const* kindName(ArmViolationKind kind) {
    switch (kind) {
        case ArmViolationKind::k_unreached:
            return "k_unreached";
        case ArmViolationKind::k_hint_chord:
            return "k_hint_chord";
        case ArmViolationKind::k_arm_body:
            return "k_arm_body";
        case ArmViolationKind::k_arm_orb:
            return "k_arm_orb";
        case ArmViolationKind::k_arm_gun:
            return "k_arm_gun";
        case ArmViolationKind::k_arm_stow:
            return "k_arm_stow";
        case ArmViolationKind::k_arm_other:
            return "k_arm_other";
        case ArmViolationKind::k_gun_body:
            return "k_gun_body";
        case ArmViolationKind::k_gun_orb:
            return "k_gun_orb";
        case ArmViolationKind::k_gun_stow:
            return "k_gun_stow";
        case ArmViolationKind::k_gun_gun:
            return "k_gun_gun";
        case ArmViolationKind::k_idle:
            return "k_idle";
        case ArmViolationKind::k_gun_gun_moving:
            return "k_gun_gun_moving";
        case ArmViolationKind::k_uneven:
            return "k_uneven";
        case ArmViolationKind::k_long:
            return "k_long";
        case ArmViolationKind::k_gun_head:
            return "k_gun_head";
        case ArmViolationKind::k_arm_head:
            return "k_arm_head";
        case ArmViolationKind::k_view:
            return "k_view";
        case ArmViolationKind::k_silhouette:
            return "k_silhouette";
        case ArmViolationKind::k_root:
            return "k_root";
    }
    return "?";
}

/// \brief How `printViolations` marks an entry asserted: whole, by the fire band or by the ready
///   exemptions.
enum class Rule : unsigned char { k_whole, k_band, k_ready };

/// \brief Prints `violations` of the predicate `what` of suit `type` as `what side weapon pitch
///   kind obstacle asserted|measured`, one per line, the mark by `rule`.
void printViolations(suit::SuitType type, char const* what,
                     std::vector<ArmViolation> const& violations, Rule rule) {
    for (ArmViolation const& v : violations) {
        bool const asserted = rule == Rule::k_whole  ? true
                              : rule == Rule::k_band ? armViolationAsserted(v)
                                                     : armReadyViolationAsserted(type, v);
        std::printf("%s %d %s %d %s %zu %s\n", what, v.side,
                    std::string(weapon::name(v.weapon)).c_str(), v.pitch_deg, kindName(v.kind),
                    v.obstacle, asserted ? "asserted" : "measured");
    }
}

/// \brief Prints one via component triple.
void printTriple(char const* name, FrameOffsetMm o, char const* tail) {
    std::printf("%s{.right = %lld * mm, .forward = %lld * mm, .up = %lld * mm}%s\n", name,
                mmOf(o.right), mmOf(o.forward), mmOf(o.up), tail);
}

/// \brief Prints `result` as the row's C++ to paste, its counts and scores, and with `verbose`
///   every violation.
void printResult(suit::SuitType type, tools::ArmSearchResult const& result, bool verbose) {
    ArmLayout const& layout = result.layout;
    std::printf("                    .idle_tilt_back = %lld * deg,\n",
                degOf(layout.idle_tilt_back));
    printTriple("                    .arm_root = ", layout.root, ",");
    // ISSUE 26-10-12-03 Plain-suit pass: tool and scene-script leftovers
    std::printf("                    .weapon_arm_segment_length = %lld * mm,\n",
                mmOf(layout.segment_length));
    std::printf(
        "                    .arm_hang = {.segment1_back = %lld * deg,\n"
        "                                 .segment2_back = %lld * deg,\n"
        "                                 .rear_drop = %lld * mm},\n",
        degOf(layout.hang.segment1_back), degOf(layout.hang.segment2_back),
        mmOf(layout.hang.rear_drop));
    printTriple("                    .arm_ready =\n                        {.via_level = ",
                layout.ready.via_level, ",");
    printTriple("                         .via_pitch = ", layout.ready.via_pitch, ",");
    std::printf(
        "                         .via_hint = {.polar = %lld * deg, .azimuth = %lld * deg},\n",
        degOf(layout.ready.via_hint.polar), degOf(layout.ready.via_hint.azimuth));
    std::printf(
        "                         .large_via_hint = {.polar = %lld * deg, .azimuth = %lld * "
        "deg}},\n",
        degOf(layout.ready.large_via_hint.polar), degOf(layout.ready.large_via_hint.azimuth));
    std::printf(
        "found %d firing %zu/%zu hang %zu idle %zu ready %zu/%zu root %zu score_f %lld "
        "score_h %lld score_r %lld\n",
        result.found ? 1 : 0, result.firing_asserted, result.firing_total, result.hang_violations,
        result.idle_violations, result.ready_asserted, result.ready_total,
        armRootViolations(layout, type).size(), static_cast<long long>(result.score_f),
        static_cast<long long>(result.score_h), static_cast<long long>(result.score_r));
    if (!verbose) return;
    printViolations(type, "root", armRootViolations(layout, type), Rule::k_whole);
    printViolations(type, "firing", armFiringViolations(layout, type), Rule::k_band);
    printViolations(type, "hang", armHangViolations(layout, type), Rule::k_whole);
    printViolations(type, "idle", idleTiltViolations(layout, type), Rule::k_whole);
    printViolations(type, "ready", armReadyViolations(layout, type), Rule::k_ready);
}

/// \brief The suit's baked joint-limit table from the runfiles
///   (`src/unbound/animation/joint_limits_<suit>.jlt`), or `nullopt` when it cannot be read or
///   parsed.
std::optional<JointLimitTable> bakedTable(suit::SuitType type) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(type)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    if (!in.good()) return std::nullopt;
    std::vector<char> const chars((std::istreambuf_iterator<char>(in)),
                                  std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return parseJointLimitTable(std::span<std::byte const>(bytes));
}

/// \brief The enumerator name of `kind`.
char const* heldKindName(HeldArmViolationKind kind) {
    switch (kind) {
        case HeldArmViolationKind::k_reach:
            return "k_reach";
        case HeldArmViolationKind::k_limits:
            return "k_limits";
        case HeldArmViolationKind::k_limb:
            return "k_limb";
        case HeldArmViolationKind::k_arm_gun:
            return "k_arm_gun";
    }
    return "?";
}

/// \brief One held case as `carrier weapon family pitch laser`, with the label.
std::string caseLine(HeldArmCase const& c) {
    char line[160];
    std::snprintf(line, sizeof(line), "%d %s %d %g %d", static_cast<int>(c.carrier),
                  std::string(weapon::name(c.weapon)).c_str(), static_cast<int>(c.driven.family),
                  c.driven.pitch_deg, c.laser ? 1 : 0);
    return std::string(line) + " (" + c.driven.label + ")";
}

/// \brief The steady stage: `searchSteadyIntervals` of `type` with its baked table on the row's
///   holds; prints the entries ready to paste into `k_steady_pitch_intervals` and, with `verbose`,
///   the report of `k_full` with them (every violation and the greenlit count). Returns the exit
///   code (3 when the table cannot be read).
int runSteady(suit::SuitType type, bool verbose) {
    std::optional<JointLimitTable> const table = bakedTable(type);
    if (!table.has_value()) {
        std::fprintf(stderr, "search: cannot read the joint-limit table of %s\n",
                     std::string(suit::name(type)).c_str());
        return 3;
    }
    std::vector<SteadyPitchEntry> const entries = tools::searchSteadyIntervals(type, *table);
    char const* suit_name = type == suit::SuitType::k_light    ? "k_light"
                            : type == suit::SuitType::k_medium ? "k_medium"
                                                               : "k_heavy";
    for (SteadyPitchEntry const& e : entries) {
        std::printf(
            "    {suit::SuitType::%s, weapon::WeaponType::k_%s, {.min_deg = %d, .max_deg = %d}},\n",
            suit_name, std::string(weapon::name(e.weapon)).c_str(), e.interval.min_deg,
            e.interval.max_deg);
    }
    if (!verbose) return 0;
    HeldArmReport const report = heldArmReportFor(
        *table, type, HeldCaseSet::k_full, k_hold_curves[static_cast<std::size_t>(type)], entries);
    for (HeldArmViolation const& v : report.violations) {
        std::printf("held %s %s %s %.2f\n", caseLine(v.where).c_str(),
                    v.arm == BodySide::k_left ? "left" : "right", heldKindName(v.kind), v.depth_mm);
    }
    std::printf("greenlit %zu\n", report.greenlit.size());
    return 0;
}

/// \brief The command-line name of `cls`: side, small, medium, large or arm.
char const* holdClassName(HoldClass cls) {
    switch (cls) {
        case HoldClass::k_side_arm:
            return "side";
        case HoldClass::k_small:
            return "small";
        case HoldClass::k_medium:
            return "medium";
        case HoldClass::k_large:
            return "large";
        case HoldClass::k_arm:
            return "arm";
        case HoldClass::k_count:
            break;
    }
    return "?";
}

/// \brief The hold class named `name`, if any.
std::optional<HoldClass> holdClassFromName(std::string_view name) {
    for (std::size_t i = 0; i < k_hold_class_count; ++i) {
        auto const cls = static_cast<HoldClass>(i);
        if (name == holdClassName(cls)) return cls;
    }
    return std::nullopt;
}

/// \brief The suit named `name`, if any.
std::optional<suit::SuitType> suitFromArgument(std::string_view name) {
    if (name == "light") return suit::SuitType::k_light;
    if (name == "medium") return suit::SuitType::k_medium;
    if (name == "heavy") return suit::SuitType::k_heavy;
    return std::nullopt;
}

/// \brief `curves` with the rows of the file `path` in place: one row per line, `suit class key
///   grip_right grip_forward grip_up barrel_right barrel_forward barrel_up hint_right hint_forward
///   hint_up` (integers; `key` 0..6), the format `printHoldRows` writes; `nullopt` when the file
///   cannot be read or a line does not parse.
std::optional<std::array<SuitHoldCurves, 3>> withRows(std::array<SuitHoldCurves, 3> curves,
                                                      std::string const& path) {
    std::ifstream in(path);
    if (!in.good()) return std::nullopt;
    std::string word;
    std::string suit_name;
    std::string class_name;
    while (in >> word) {
        if (word != "row") return std::nullopt;
        std::array<int, 9> v{};
        int key = 0;
        in >> suit_name >> class_name >> key;
        for (int& x : v) in >> x;
        if (!in) return std::nullopt;
        std::optional<suit::SuitType> const s = suitFromArgument(suit_name);
        std::optional<HoldClass> const c = holdClassFromName(class_name);
        if (!s.has_value() || !c.has_value() || key < 0 ||
            key >= static_cast<int>(k_hold_key_count)) {
            return std::nullopt;
        }
        HoldKey& k = curves[static_cast<std::size_t>(*s)][static_cast<std::size_t>(*c)]
                           [static_cast<std::size_t>(key)];
        k.grip = {.right = v[0] * mm, .forward = v[1] * mm, .up = v[2] * mm};
        k.barrel = {.right = static_cast<std::int16_t>(v[3]),
                    .forward = static_cast<std::int16_t>(v[4]),
                    .up = static_cast<std::int16_t>(v[5])};
        k.elbow_hint = {.right = v[6] * mm, .forward = v[7] * mm, .up = v[8] * mm};
    }
    return curves;
}

/// \brief Prints `curve` of `type` and `cls` as `row` lines (the format `withRows` reads).
void printHoldRows(suit::SuitType type, HoldClass cls, HoldCurve const& curve) {
    for (std::size_t k = 0; k < k_hold_key_count; ++k) {
        HoldKey const& key = curve[k];
        std::printf("row %s %s %zu %lld %lld %lld %d %d %d %lld %lld %lld\n",
                    std::string(suit::name(type)).c_str(), holdClassName(cls), k,
                    mmOf(key.grip.right), mmOf(key.grip.forward), mmOf(key.grip.up),
                    key.barrel.right, key.barrel.forward, key.barrel.up, mmOf(key.elbow_hint.right),
                    mmOf(key.elbow_hint.forward), mmOf(key.elbow_hint.up));
    }
}

/// \brief Prints `curves` as the C++ of `k_hold_curves` to paste.
void printHoldTable(std::array<SuitHoldCurves, 3> const& curves) {
    std::printf("inline constexpr std::array<SuitHoldCurves, 3> k_hold_curves{{\n");
    for (SuitHoldCurves const& suit_curves : curves) {
        std::printf("    SuitHoldCurves{{\n");
        for (HoldCurve const& curve : suit_curves) {
            std::printf("        HoldCurve{{\n");
            for (HoldKey const& key : curve) {
                std::printf(
                    "            {.grip = {.right = %lld * mm, .forward = %lld * mm, .up = %lld * "
                    "mm}, .barrel = {%d, %d, %d}, .elbow_hint = {.right = %lld * mm, .forward = "
                    "%lld * mm, .up = %lld * mm}},\n",
                    mmOf(key.grip.right), mmOf(key.grip.forward), mmOf(key.grip.up),
                    key.barrel.right, key.barrel.forward, key.barrel.up, mmOf(key.elbow_hint.right),
                    mmOf(key.elbow_hint.forward), mmOf(key.elbow_hint.up));
            }
            std::printf("        }},\n");
        }
        std::printf("    }},\n");
    }
    std::printf("}};\n");
}

/// \brief Prints the report of `type` and `cls`: one `key` line per key pitch (worst over the
///   guns: aim error, cover, gun share, reach margin), one `fail` line per hard failure and one
///   `residual` line per residual sample (as `k_hold_cover_residuals` entries, each value its
///   measure rounded half away from zero to thousandths); returns the
///   residual entries' C++ lines.
std::vector<std::string> printHoldReport(JointLimitTable const& table, suit::SuitType type,
                                         HoldClass cls, HoldCurve const& curve) {
    std::vector<tools::HoldSampleReport> const reports = tools::holdReport(table, type, cls, curve);
    std::vector<std::string> residuals;
    char const* suit_name = type == suit::SuitType::k_light    ? "k_light"
                            : type == suit::SuitType::k_medium ? "k_medium"
                                                               : "k_heavy";
    char const* class_names[] = {"k_side_arm", "k_small", "k_medium", "k_large", "k_arm"};
    for (std::int16_t const key_pitch : k_hold_key_pitches_deg) {
        double aim = 0.0;
        double cover = 0.0;
        double gun = 1.0;
        double reach = 1e9;
        for (tools::HoldSampleReport const& r : reports) {
            if (std::abs(r.pitch_deg - key_pitch) > 1e-9) continue;
            aim = std::max(aim, r.measure.aim_error_deg);
            cover = std::max(cover, r.measure.cover.cover);
            gun = std::min(gun, r.measure.cover.gun);
            reach = std::min(reach, r.measure.reach_margin_mm);
        }
        std::printf("key %s %s %d aim %.2f cover %.3f gun %.3f reach %.1f\n",
                    std::string(suit::name(type)).c_str(), holdClassName(cls), key_pitch, aim,
                    cover, gun, reach);
    }
    std::size_t hard = 0;
    for (tools::HoldSampleReport const& r : reports) {
        tools::HoldMeasure const& m = r.measure;
        if (tools::holdHardFailure(cls, r.pitch_deg, m)) {
            ++hard;
            std::printf(
                "fail %s %s %s %g aim %.2f cover %.3f gun %.3f reach %.1f limits %d clip %zu/%zu "
                "up %.5f\n",
                std::string(suit::name(type)).c_str(), holdClassName(cls),
                std::string(weapon::name(r.weapon)).c_str(), r.pitch_deg, m.aim_error_deg,
                m.cover.cover, m.cover.gun, m.reach_margin_mm, m.limits_ok ? 1 : 0, m.gun_clip,
                m.holder_clip, m.barrel_up);
        }
        if (!tools::holdResidual(cls, r.pitch_deg, m)) continue;
        bool const cover_over = m.cover.cover > tools::k_hold_cover_max;
        double const value =
            std::round((cover_over ? m.cover.cover : m.cover.gun) * 1000.0) / 1000.0;
        double const gun = std::round(m.cover.gun * 1000.0) / 1000.0;
        std::printf("residual %s %s %s %g %s %.3f\n", std::string(suit::name(type)).c_str(),
                    holdClassName(cls), std::string(weapon::name(r.weapon)).c_str(), r.pitch_deg,
                    cover_over ? "cover" : "gun", value);
        char line[256];
        std::snprintf(line, sizeof(line),
                      "    {.suit = suit::SuitType::%s, .cls = HoldClass::%s, .weapon = "
                      "weapon::WeaponType::k_%s, .pitch_deg = %d, .kind = HoldResidualKind::%s, "
                      ".value = %.3f},",
                      suit_name, class_names[static_cast<std::size_t>(cls)],
                      std::string(weapon::name(r.weapon)).c_str(),
                      static_cast<int>(std::lround(r.pitch_deg)), cover_over ? "k_cover" : "k_gun",
                      value);
        residuals.emplace_back(line);
        if (cover_over && tools::holdGunBand(cls, r.pitch_deg) &&
            m.cover.gun < tools::k_hold_gun_min) {
            std::snprintf(line, sizeof(line),
                          "    {.suit = suit::SuitType::%s, .cls = HoldClass::%s, .weapon = "
                          "weapon::WeaponType::k_%s, .pitch_deg = %d, .kind = "
                          "HoldResidualKind::k_gun, .value = %.3f},",
                          suit_name, class_names[static_cast<std::size_t>(cls)],
                          std::string(weapon::name(r.weapon)).c_str(),
                          static_cast<int>(std::lround(r.pitch_deg)), gun);
            residuals.emplace_back(line);
        }
    }
    std::printf("summary %s %s hard %zu residuals %zu\n", std::string(suit::name(type)).c_str(),
                holdClassName(cls), hard, residuals.size());
    return residuals;
}

/// \brief The hold stage: for every suit (or `only_suit`) and every class it has a carrier of (or
///   `only_class`), `searchHold` from the table's row (or the row of `rows`) within
///   `k_hold_budget_s` unless `report_only`, then its report; prints every curve as `row` lines,
///   the whole table as C++ (a class the suit has no carrier of takes the curve of the next smaller
///   class it has) and the residual list. Returns the exit code (2 for an unreadable rows
///   file, 3 when a joint-limit table cannot be read).
int runHold(std::optional<suit::SuitType> only_suit, std::optional<HoldClass> only_class,
            bool report_only, std::optional<std::string> const& rows) {
    std::array<SuitHoldCurves, 3> curves = k_hold_curves;
    if (rows.has_value()) {
        std::optional<std::array<SuitHoldCurves, 3>> const read = withRows(curves, *rows);
        if (!read.has_value()) {
            std::fprintf(stderr, "search: cannot read the hold rows %s\n", rows->c_str());
            return 2;
        }
        curves = *read;
    }
    std::vector<std::string> residuals;
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        if (only_suit.has_value() && *only_suit != type) continue;
        std::optional<JointLimitTable> const table = bakedTable(type);
        if (!table.has_value()) {
            std::fprintf(stderr, "search: cannot read the joint-limit table of %s\n",
                         std::string(suit::name(type)).c_str());
            return 3;
        }
        for (std::size_t c = 0; c < k_hold_class_count; ++c) {
            auto const cls = static_cast<HoldClass>(c);
            if (only_class.has_value() && *only_class != cls) continue;
            if (tools::holdGunSet(type, cls).empty()) continue;
            SuitHoldCurves& suit_curves = curves[static_cast<std::size_t>(type)];
            if (!report_only) {
                tools::HoldSearchResult const result = tools::searchHold(
                    *table, type, cls, suit_curves[c], suit_curves, tools::k_hold_budget_s);
                suit_curves[c] = result.curve;
                std::printf("searched %s %s in %.1f s, %zu hard failures\n",
                            std::string(suit::name(type)).c_str(), holdClassName(cls),
                            result.seconds, result.hard_failures);
            }
            printHoldRows(type, cls, suit_curves[c]);
            std::vector<std::string> const of_class =
                printHoldReport(*table, type, cls, suit_curves[c]);
            residuals.insert(residuals.end(), of_class.begin(), of_class.end());
        }
    }
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SuitHoldCurves& suit_curves = curves[static_cast<std::size_t>(type)];
        for (std::size_t c = 1; c < k_hold_class_count; ++c) {
            if (tools::holdGunSet(type, static_cast<HoldClass>(c)).empty()) {
                suit_curves[c] = suit_curves[c - 1];
            }
        }
    }
    printHoldTable(curves);
    std::printf("inline constexpr std::array<HoldCoverResidual, %zu> k_hold_cover_residuals{{\n",
                residuals.size());
    for (std::string const& line : residuals) std::printf("%s\n", line.c_str());
    std::printf("}};\n");
    return 0;
}

}  // namespace

/// \brief The tube stage: for every suit (or `only_suit`) the row of `k_tube_rows`, refined by
///   `refineTubeRow` within `k_tube_budget_s` per slot unless `report_only`; prints the refined
///   row's C++, its score and time, and its report.
int runTubes(std::optional<suit::SuitType> only_suit, bool report_only) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        if (only_suit.has_value() && *only_suit != type) continue;
        TubeSuitRow row = k_tube_rows[static_cast<std::size_t>(type)];
        std::string_view const name = suit::describe(type).name;
        if (!report_only) {
            std::size_t slots = 0;
            for (auto const& slot : row.slots) slots += slot.has_value() ? 1 : 0;
            double const before = tools::tubeRowScore(type, row, tools::k_tube_search_sample_mm);
            tools::TubeSearchResult const result = tools::refineTubeRow(
                type, row, tools::k_tube_budget_s * static_cast<double>(slots));
            row = result.row;
            std::printf("%.*s: score %.1f -> %.1f, %zu evaluations, %.1f s\n",
                        static_cast<int>(name.size()), name.data(), before, result.score,
                        result.evaluations, result.seconds);
        }
        std::printf("%.*s row:\n    %s\n", static_cast<int>(name.size()), name.data(),
                    tools::tubeRowText(row).c_str());
        for (std::string const& line : tools::tubeReport(type, row)) {
            std::printf("  %s\n", line.c_str());
        }
    }
    return 0;
}

/// \brief The enumerator name of `kind`.
char const* sidearmKindName(SidearmViolationKind kind) {
    switch (kind) {
        case SidearmViolationKind::k_gun_body:
            return "k_gun_body";
        case SidearmViolationKind::k_gun_head:
            return "k_gun_head";
        case SidearmViolationKind::k_gun_arm:
            return "k_gun_arm";
        case SidearmViolationKind::k_gun_view:
            return "k_gun_view";
        case SidearmViolationKind::k_gun_hand:
            return "k_gun_hand";
        case SidearmViolationKind::k_gun_gun:
            return "k_gun_gun";
        case SidearmViolationKind::k_strap:
            return "k_strap";
        case SidearmViolationKind::k_limits:
            return "k_limits";
        case SidearmViolationKind::k_limb:
            return "k_limb";
        case SidearmViolationKind::k_reach:
            return "k_reach";
        case SidearmViolationKind::k_uneven:
            return "k_uneven";
        case SidearmViolationKind::k_long:
            return "k_long";
        case SidearmViolationKind::k_gun_transit:
            return "k_gun_transit";
        case SidearmViolationKind::k_handover:
            return "k_handover";
        case SidearmViolationKind::k_gun_tube:
            return "k_gun_tube";
    }
    return "?";
}

/// \brief The name of `kind`.
char const* sidearmCaseName(SidearmCaseKind kind) {
    switch (kind) {
        case SidearmCaseKind::k_rest:
            return "rest";
        case SidearmCaseKind::k_draw:
            return "draw";
        case SidearmCaseKind::k_put_away:
            return "put_away";
    }
    return "?";
}

/// \brief The side-arm report: for every suit (or `only_suit`) the count of asserted and reported
///   entries of `sidearmViolations` on the suit's baked joint-limit table and the seconds it took,
///   then per side arm the link on the settled side-arm hold at pitch 0 (`pin_back = -dot(pin -
///   wrist, f_a)`, `pin_below = -dot(pin - wrist, t_a)`, `rest` the rest angle in degrees); with
///   `verbose` every violation as `case partner sidearm pitch t kind depth` (`[reported]` after a
///   kind that is never asserted).
int runSidearm(std::optional<suit::SuitType> only_suit, bool verbose) {
    for (suit::SuitType const type :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        if (only_suit.has_value() && *only_suit != type) continue;
        std::optional<JointLimitTable> const table = bakedTable(type);
        if (!table.has_value()) {
            std::fprintf(stderr, "cannot read the baked joint-limit table\n");
            return 1;
        }
        std::string_view const name = suit::describe(type).name;
        auto const started = std::chrono::steady_clock::now();
        std::vector<SidearmViolation> const violations = sidearmViolations(*table, type);
        double const seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        std::size_t asserted = 0;
        for (SidearmViolation const& v : violations)
            asserted += sidearmViolationAsserted(v) ? 1 : 0;
        std::printf("%.*s: %zu asserted, %zu reported, %.1f s\n", static_cast<int>(name.size()),
                    name.data(), asserted, violations.size() - asserted, seconds);
        for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (w == weapon::WeaponType::k_none ||
                weapon::describe(w).category != weapon::WeaponCategoryType::k_side_arm) {
                continue;
            }
            auto const [weapons, slot] = placedOn(type, w, weapon::WeaponCategoryType::k_side_arm);
            PlayerState state;
            state.spawn.suit_type = type;
            state.spawn.loadout.weapons = weapons;
            state.live.body.grounded = true;
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            Vec3<double> const view = aimDirFromYawPitch(0.0, 0.0);
            WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
            HumanArmPose const arm = humanArmPoses(state, aim, TickPoint{}).right;
            SidearmLink const link = sidearmLink(type, w, arm);
            Vec3<double> const f_a = normalized(arm.wrist - arm.elbow);
            Vec3<double> const u_a = normalized(arm.hand_up - f_a * dot(arm.hand_up, f_a));
            Vec3<double> const t_a = cross(u_a, f_a);
            std::string_view const sidearm = weapon::describe(w).name;
            std::printf("  %.*s pin_back %.0f pin_below %.0f rest %.0f\n",
                        static_cast<int>(sidearm.size()), sidearm.data(),
                        -dot(link.pin - arm.wrist, f_a).numerical_value_in(mm),
                        -dot(link.pin - arm.wrist, t_a).numerical_value_in(mm),
                        link.rest_angle * 180.0 / std::numbers::pi);
        }
        if (!verbose) continue;
        for (SidearmViolation const& v : violations) {
            std::string_view const partner = weapon::describe(v.partner).name;
            std::string_view const sidearm = weapon::describe(v.sidearm).name;
            std::printf("  %s %.*s %.*s %d %.3f %s %.2f%s\n", sidearmCaseName(v.case_kind),
                        static_cast<int>(partner.size()), partner.data(),
                        static_cast<int>(sidearm.size()), sidearm.data(), v.pitch_deg, v.progress,
                        sidearmKindName(v.kind), v.depth,
                        sidearmViolationAsserted(v) ? "" : " [reported]");
        }
    }
    return 0;
}

/// \brief `search --suit light|medium|heavy [--l <mm> | --steady] [--verbose]`, `search --hold
/// [--suit S] [--class C] [--report] [--rows FILE]`, or `search
///   --tubes [--suit S] [--report]`, or `search --sidearm [--suit S] [--verbose]`.
int main(int argc, char** argv) {
    std::vector<std::string_view> const args(argv + 1, argv + argc);
    std::optional<suit::SuitType> type;
    std::optional<int> length;
    bool verbose = false;
    bool steady = false;
    bool hold = false;
    bool tubes = false;
    bool sidearm = false;
    bool report = false;
    std::optional<HoldClass> hold_class;
    std::optional<std::string> rows;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--verbose") {
            verbose = true;
        } else if (args[i] == "--hold") {
            hold = true;
        } else if (args[i] == "--tubes") {
            tubes = true;
        } else if (args[i] == "--sidearm") {
            sidearm = true;
        } else if (args[i] == "--report") {
            report = true;
        } else if (args[i] == "--class" && i + 1 < args.size()) {
            hold_class = holdClassFromName(args[++i]);
            if (!hold_class.has_value()) return usage();
        } else if (args[i] == "--rows" && i + 1 < args.size()) {
            rows = std::string(args[++i]);
        } else if (args[i] == "--steady") {
            steady = true;
        } else if (args[i] == "--l" && i + 1 < args.size()) {
            std::string_view const value = args[++i];
            int parsed = 0;
            auto const [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (error != std::errc{} || end != value.data() + value.size()) return usage();
            if (parsed < tools::k_segment_length_min_mm ||
                parsed > tools::k_segment_length_max_mm ||
                parsed % tools::k_segment_length_step_mm != 0) {
                return usage();
            }
            length = parsed;
        } else if (args[i] == "--suit" && i + 1 < args.size()) {
            if (type.has_value()) return usage();
            type = suitFromArgument(args[++i]);
            if (!type.has_value()) return usage();
        } else {
            return usage();
        }
    }
    if (sidearm) {
        if (tubes || hold || steady || report || length.has_value() || hold_class.has_value() ||
            rows.has_value()) {
            return usage();
        }
        return runSidearm(type, verbose);
    }
    if (tubes) {
        if (hold || steady || length.has_value() || verbose || hold_class.has_value() ||
            rows.has_value()) {
            return usage();
        }
        return runTubes(type, report);
    }
    if (hold) {
        if (steady || length.has_value() || verbose) return usage();
        return runHold(type, hold_class, report, rows);
    }
    if (report || hold_class.has_value() || rows.has_value()) return usage();
    if (!type.has_value()) return usage();
    if (steady && length.has_value()) return usage();
    if (steady) return runSteady(*type, verbose);
    tools::ArmSearchResult const result = length.has_value()
                                              ? tools::searchArmLayoutAt(*type, *length * mm)
                                              : tools::searchArmLayout(*type);
    printResult(*type, result, verbose);
    return 0;
}
