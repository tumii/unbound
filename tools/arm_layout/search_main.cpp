#include <charconv>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/carrier_layout.hpp"
#include "src/unbound/animation/handover_pose.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace {

using namespace unbound;

/// \brief `v` in whole millimetres.
long long mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief `v` in whole degrees.
long long degOf(DegreeI32 v) { return v.numerical_value_in(deg); }

/// \brief Prints the usage line and returns the error exit code.
int usage() {
    std::fprintf(stderr,
                 "usage: search --suit light|medium|heavy [--l <mm> | --hands [--no-growth] | "
                 "--steady | --grip | --pairs [--key LEAD,RISE]] [--verbose]\n"
                 "Prints the searched arm fields and firing offsets of the row as C++ to paste\n"
                 "(the shortest arm that passes; with --l the stages at that segment length;\n"
                 "with --hands only the hand-held mounts against the held-arm model, read from\n"
                 "the suit's baked joint-limit table in the runfiles; with --steady the left\n"
                 "hand's steady intervals on the row's mounts; with --grip the right hand's grip\n"
                 "tops on the row's mounts; with --pairs the carrier pairs' layouts and the\n"
                 "hand-over key against the carrier-pair model).\n");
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

/// \brief Prints one firing row entry.
void printOffset(FrameOffsetMm o) {
    std::printf(
        "                        {.right = %lld * mm, .forward = %lld * mm, .up = %lld * mm},\n",
        mmOf(o.right), mmOf(o.forward), mmOf(o.up));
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
    std::printf("                    .firing = {{\n");
    for (std::size_t m = 0; m < result.firing.size(); ++m) {
        if (static_cast<FiringMount>(m) == FiringMount::k_throw) {
            std::printf("                        {},\n");
            continue;
        }
        printOffset(result.firing[m]);
    }
    std::printf("                    }},\n");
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
    std::printf(
        "                    .arm_fire_hint = {.polar = %lld * deg, .azimuth = %lld * deg},\n",
        degOf(layout.fire_hint.polar), degOf(layout.fire_hint.azimuth));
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
        "found %d firing %zu/%zu hang %zu idle %zu ready %zu/%zu hand %zu root %zu score_f "
        "%lld "
        "score_h %lld score_r %lld\n",
        result.found ? 1 : 0, result.firing_asserted, result.firing_total, result.hang_violations,
        result.idle_violations, result.ready_asserted, result.ready_total, result.hand_violations,
        armRootViolations(layout, type).size(), static_cast<long long>(result.score_f),
        static_cast<long long>(result.score_h), static_cast<long long>(result.score_r));
    if (!verbose) return;
    printViolations(type, "root", armRootViolations(layout, type), Rule::k_whole);
    printViolations(type, "firing", armFiringViolations(layout, type), Rule::k_band);
    printViolations(type, "hang", armHangViolations(layout, type), Rule::k_whole);
    printViolations(type, "idle", idleTiltViolations(layout, type), Rule::k_whole);
    printViolations(type, "ready", armReadyViolations(layout, type), Rule::k_ready);
    for (HandMountViolation const& v :
         handMountViolations(type, suitGeometry(type).body_proportions,
                             result.firing[toUnderlying(FiringMount::k_hand)],
                             result.firing[toUnderlying(FiringMount::k_sidearm)])) {
        std::printf("hand %d %s %d\n", static_cast<int>(v.carrier),
                    std::string(weapon::name(v.weapon)).c_str(), v.pitch_deg);
    }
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

/// \brief The hand stage: `searchHeldMounts` of `type` with its baked table; prints the two
///   `.firing` entries to paste (`k_hand` first, `k_sidearm` second), the counts, and with
///   `verbose` every remaining violation as `carrier weapon family pitch laser arm kind depth` and
///   the greenlit cases. Returns the exit code (3 when the table cannot be read).
int runHands(suit::SuitType type, bool verbose, tools::MountGrowth growth) {
    std::optional<JointLimitTable> const table = bakedTable(type);
    if (!table.has_value()) {
        std::fprintf(stderr, "search: cannot read the joint-limit table of %s\n",
                     std::string(suit::name(type)).c_str());
        return 3;
    }
    tools::HeldMountSearchResult const result = tools::searchHeldMounts(type, *table, growth);
    std::printf("firing[k_hand]:\n");
    printOffset(result.hand);
    std::printf("firing[k_sidearm]:\n");
    printOffset(result.sidearm);
    std::printf("mount %zu held %zu distance %lld\n", result.mount_violations,
                result.held_violations, static_cast<long long>(result.distance));
    if (!verbose) return 0;
    for (HandMountViolation const& v : handMountViolations(
             type, suitGeometry(type).body_proportions, result.hand, result.sidearm)) {
        std::printf("hand %d %s %d\n", static_cast<int>(v.carrier),
                    std::string(weapon::name(v.weapon)).c_str(), v.pitch_deg);
    }
    HeldArmReport const report =
        heldArmReportFor(*table, type, HeldCaseSet::k_full, result.hand, result.sidearm,
                         std::span<SteadyPitchEntry const>{}, std::span<GripPitchEntry const>{});
    for (HeldArmViolation const& v : report.violations) {
        if (v.arm != BodySide::k_right) continue;
        std::printf("held %s %s %s %.2f\n", caseLine(v.where).c_str(),
                    v.arm == BodySide::k_left ? "left" : "right", heldKindName(v.kind), v.depth_mm);
    }
    std::printf("greenlit %zu\n", report.greenlit.size());
    for (HeldArmCase const& c : report.greenlit) {
        std::printf("greenlit %s\n", caseLine(c).c_str());
    }
    return 0;
}

/// \brief The enumerator name of `kind`.
char const* carrierKindName(CarrierViolationKind kind) {
    switch (kind) {
        case CarrierViolationKind::k_unreached:
            return "k_unreached";
        case CarrierViolationKind::k_link_body:
            return "k_link_body";
        case CarrierViolationKind::k_link_pack:
            return "k_link_pack";
        case CarrierViolationKind::k_link_orb:
            return "k_link_orb";
        case CarrierViolationKind::k_link_stow:
            return "k_link_stow";
        case CarrierViolationKind::k_link_arm:
            return "k_link_arm";
        case CarrierViolationKind::k_link_pair:
            return "k_link_pair";
        case CarrierViolationKind::k_link_human:
            return "k_link_human";
        case CarrierViolationKind::k_hand_reach:
            return "k_hand_reach";
        case CarrierViolationKind::k_hand_limits:
            return "k_hand_limits";
        case CarrierViolationKind::k_hand_limb:
            return "k_hand_limb";
        case CarrierViolationKind::k_hand_gun:
            return "k_hand_gun";
        case CarrierViolationKind::k_key_gun_body:
            return "k_key_gun_body";
    }
    return "?";
}

/// \brief The enumerator name of `key`.
char const* swingKeyName(SwingKey key) {
    switch (key) {
        case SwingKey::k_stow:
            return "k_stow";
        case SwingKey::k_hand_over:
            return "k_hand_over";
        case SwingKey::k_hand_back:
            return "k_hand_back";
    }
    return "?";
}

/// \brief The enumerator name of `side`.
char const* sideName(BodySide side) {
    switch (side) {
        case BodySide::k_left:
            return "k_left";
        case BodySide::k_right:
            return "k_right";
        default:
            return "k_center";
    }
}

/// \brief `layout` as the designated initializer of a `CarrierPairLayout` row field.
void printPairLayout(char const* field, CarrierPairLayout const& layout) {
    if (layout == CarrierPairLayout{}) {
        std::printf("                    .%s = {},\n", field);
        return;
    }
    std::printf(
        "                    .%s = {.root_up = %lld * mm,\n"
        "                           .root_forward = %lld * mm,\n"
        "                           .segment_count = %d,\n"
        "                           .segment_length = %lld * mm,\n"
        "                           .rest_standoff = %d,\n"
        "                           .key_standoff = %d},\n",
        field, mmOf(layout.root_up), mmOf(layout.root_forward), layout.segment_count,
        mmOf(layout.segment_length), layout.rest_standoff, layout.key_standoff);
}

/// \brief The pair stage: `searchCarrierPairs` of `type` with its baked table; prints the rows'
///   `.small_pair`, `.medium_pair` and `.handover`, the counts and the score, and with `verbose`
///   every remaining violation as `pair weapon key theta member kind obstacle`. Returns the exit
///   code (3 when the table cannot be read).
int runPairs(suit::SuitType type, bool verbose, std::optional<HandoverKey> key) {
    std::optional<JointLimitTable> const table = bakedTable(type);
    if (!table.has_value()) {
        std::fprintf(stderr, "search: cannot read the joint-limit table of %s\n",
                     std::string(suit::name(type)).c_str());
        return 3;
    }
    tools::CarrierSearchResult const result = tools::searchCarrierPairs(type, *table, key);
    printPairLayout("small_pair", result.layout.small);
    printPairLayout("medium_pair", result.layout.medium);
    std::printf("                    .handover = {.lead = %lld * mm, .rise = %lld * mm},\n",
                mmOf(result.layout.key.lead), mmOf(result.layout.key.rise));
    std::printf("key violations %zu, pair violations %zu, score %lld\n", result.key_violations,
                result.pair_violations, static_cast<long long>(result.score));
    if (!verbose) return 0;
    for (CarrierViolation const& v : carrierPairViolations(*table, result.layout, type)) {
        std::printf("%s %s %s %d %s %s %zu\n",
                    v.pair == CarrierPairId::k_small ? "small" : "medium",
                    std::string(weapon::name(v.weapon)).c_str(), swingKeyName(v.key),
                    v.torso_pitch_deg, sideName(v.member), carrierKindName(v.kind), v.obstacle);
    }
    return 0;
}

/// \brief The grip stage: `searchGripTops` of `type` with its baked table on the row's mounts;
///   prints the entries ready to paste into `k_grip_pitch_tops`. Returns the exit code (3 when the
///   table cannot be read).
int runGrip(suit::SuitType type) {
    std::optional<JointLimitTable> const table = bakedTable(type);
    if (!table.has_value()) {
        std::fprintf(stderr, "search: cannot read the joint-limit table of %s\n",
                     std::string(suit::name(type)).c_str());
        return 3;
    }
    char const* suit_name = type == suit::SuitType::k_light    ? "k_light"
                            : type == suit::SuitType::k_medium ? "k_medium"
                                                               : "k_heavy";
    for (GripPitchEntry const& e : tools::searchGripTops(type, *table)) {
        std::printf("    {suit::SuitType::%s, weapon::WeaponType::k_%s, %d},\n", suit_name,
                    std::string(weapon::name(e.weapon)).c_str(), e.top_deg);
    }
    return 0;
}

/// \brief The steady stage: `searchSteadyIntervals` of `type` with its baked table on the row's
///   mounts; prints the entries ready to paste into `k_steady_pitch_intervals` and, with `verbose`,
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
    HeldArmReport const report =
        heldArmReportFor(*table, type, HeldCaseSet::k_full, firingOffset(type, FiringMount::k_hand),
                         firingOffset(type, FiringMount::k_sidearm), entries);
    for (HeldArmViolation const& v : report.violations) {
        std::printf("held %s %s %s %.2f\n", caseLine(v.where).c_str(),
                    v.arm == BodySide::k_left ? "left" : "right", heldKindName(v.kind), v.depth_mm);
    }
    std::printf("greenlit %zu\n", report.greenlit.size());
    return 0;
}

}  // namespace

/// \brief `search --suit light|medium|heavy [--l <mm> | --hands [--no-growth] | --steady |
/// --grip | --pairs [--key LEAD,RISE]] [--verbose]`.
int main(int argc, char** argv) {
    std::vector<std::string_view> const args(argv + 1, argv + argc);
    std::optional<suit::SuitType> type;
    std::optional<int> length;
    bool verbose = false;
    bool hands = false;
    bool steady = false;
    bool grip = false;
    bool pairs = false;
    std::optional<HandoverKey> key;
    tools::MountGrowth growth = tools::MountGrowth::k_kept;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--verbose") {
            verbose = true;
        } else if (args[i] == "--hands") {
            hands = true;
        } else if (args[i] == "--grip") {
            grip = true;
        } else if (args[i] == "--pairs") {
            pairs = true;
        } else if (args[i] == "--key" && i + 1 < args.size()) {
            std::string_view const value = args[++i];
            std::size_t const comma = value.find(',');
            if (comma == std::string_view::npos) return usage();
            int lead = 0;
            int rise = 0;
            auto const [lead_end, lead_error] =
                std::from_chars(value.data(), value.data() + comma, lead);
            auto const [rise_end, rise_error] =
                std::from_chars(value.data() + comma + 1, value.data() + value.size(), rise);
            if (lead_error != std::errc{} || rise_error != std::errc{} ||
                lead_end != value.data() + comma || rise_end != value.data() + value.size()) {
                return usage();
            }
            if (lead < 0 || lead > 200 || rise < -100 || rise > 200 || lead % 10 != 0 ||
                rise % 10 != 0) {
                return usage();
            }
            key = HandoverKey{.lead = lead * mm, .rise = rise * mm};
        } else if (args[i] == "--steady") {
            steady = true;
        } else if (args[i] == "--no-growth") {
            growth = tools::MountGrowth::k_ignored;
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
            std::string_view const name = args[++i];
            if (name == "light") type = suit::SuitType::k_light;
            if (name == "medium") type = suit::SuitType::k_medium;
            if (name == "heavy") type = suit::SuitType::k_heavy;
            if (!type.has_value()) return usage();
        } else {
            return usage();
        }
    }
    if (!type.has_value()) return usage();
    if (hands && length.has_value()) return usage();
    if (!hands && growth != tools::MountGrowth::k_kept) return usage();
    if (steady && (hands || length.has_value())) return usage();
    if (grip && (hands || steady || length.has_value())) return usage();
    if (pairs && (hands || steady || grip || length.has_value())) return usage();
    if (key.has_value() && !pairs) return usage();
    if (pairs) return runPairs(*type, verbose, key);
    if (grip) return runGrip(*type);
    if (steady) return runSteady(*type, verbose);
    if (hands) return runHands(*type, verbose, growth);
    tools::ArmSearchResult const result = length.has_value()
                                              ? tools::searchArmLayoutAt(*type, *length * mm)
                                              : tools::searchArmLayout(*type);
    printResult(*type, result, verbose);
    return 0;
}
