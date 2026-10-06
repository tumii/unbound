#include <cstddef>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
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
                 "usage: search --suit light|medium|heavy [--ready] [--verbose]\n"
                 "Prints the searched arm fields and firing offsets of the row as C++ to paste;\n"
                 "with --ready the searched ready via (.arm_ready) instead.\n");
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
    }
    return "?";
}

/// \brief Prints `violations` as `side weapon pitch kind obstacle`, one per line.
void printViolations(std::vector<ArmViolation> const& violations) {
    for (ArmViolation const& v : violations) {
        std::printf("%d %s %d %s %zu\n", v.side, std::string(weapon::name(v.weapon)).c_str(),
                    v.pitch_deg, kindName(v.kind), v.obstacle);
    }
}

/// \brief Prints one firing row entry.
void printOffset(FrameOffsetMm o) {
    std::printf(
        "                        {.right = %lld * mm, .forward = %lld * mm, .up = %lld * mm},\n",
        mmOf(o.right), mmOf(o.forward), mmOf(o.up));
}

/// \brief Prints one ready via component triple.
void printTriple(char const* name, FrameOffsetMm o, char const* tail) {
    std::printf("%s{.right = %lld * mm, .forward = %lld * mm, .up = %lld * mm}%s\n", name,
                mmOf(o.right), mmOf(o.forward), mmOf(o.up), tail);
}

/// \brief The `--ready` stage (PLAN-arm-weapon-ready Design §4): prints `.arm_ready = {...}` to
///   paste, the count and the score, and with `verbose` every remaining violation.
int printReady(suit::SuitType type, bool verbose) {
    tools::ArmReadySearchResult const result = tools::searchArmReady(type);
    printTriple("                    .arm_ready = {.via_level = ", result.ready.via_level, ",");
    printTriple("                                  .via_pitch = ", result.ready.via_pitch, ",");
    std::printf(
        "                                  .via_hint = {.polar = %lld * deg, .azimuth = %lld * "
        "deg},\n",
        degOf(result.ready.via_hint.polar), degOf(result.ready.via_hint.azimuth));
    std::printf(
        "                                  .large_via_hint = {.polar = %lld * deg, .azimuth = %lld "
        "* deg}},\n",
        degOf(result.ready.large_via_hint.polar), degOf(result.ready.large_via_hint.azimuth));
    std::printf("ready %zu score_r %lld\n", result.violations,
                static_cast<long long>(result.score_r));
    if (verbose) {
        ArmLayout layout = suitArmLayout(type);
        layout.ready = result.ready;
        printViolations(armReadyViolations(layout, type));
    }
    return 0;
}

}  // namespace

/// \brief `search --suit light|medium|heavy [--ready] [--verbose]` (PLAN-utility-arm-layout,
///   PLAN-arm-weapon-ready).
int main(int argc, char** argv) {
    std::vector<std::string_view> const args(argv + 1, argv + argc);
    std::optional<suit::SuitType> type;
    bool verbose = false;
    bool ready = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--verbose") {
            verbose = true;
        } else if (args[i] == "--ready") {
            ready = true;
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
    if (ready) return printReady(*type, verbose);
    tools::ArmSearchResult const result = tools::searchArmLayout(*type);
    ArmLayout const& layout = result.layout;
    if (suit::describe(*type).capacity.large > 0) {
        std::printf("                            .backpack_top_half_right = %lld * mm,\n",
                    mmOf(layout.body.backpack_top_half_right));
    }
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
    std::printf("                    .arm_root_right = %lld * mm,\n", mmOf(layout.root.right));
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
    std::printf("firing %zu hang %zu idle %zu hand %zu score_f %lld score_h %lld\n",
                result.firing_violations, result.hang_violations, result.idle_violations,
                result.hand_violations, static_cast<long long>(result.score_f),
                static_cast<long long>(result.score_h));
    if (verbose) {
        printViolations(armFiringViolations(layout, *type));
        printViolations(armHangViolations(layout, *type));
        printViolations(idleTiltViolations(layout, *type));
        for (HandMountViolation const& v : handMountViolations(
                 *type, layout.body, result.firing[toUnderlying(FiringMount::k_hand)],
                 result.firing[toUnderlying(FiringMount::k_sidearm)])) {
            std::printf("hand %d %s %d\n", static_cast<int>(v.carrier),
                        std::string(weapon::name(v.weapon)).c_str(), v.pitch_deg);
        }
    }
    return 0;
}
