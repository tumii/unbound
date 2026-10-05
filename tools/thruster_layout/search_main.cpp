#include <array>
#include <cstddef>
#include <cstdio>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "tools/thruster_layout/layout_search.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"

namespace {

using namespace unbound;

/// \brief The enumerator name of `role`.
char const* roleName(ThrusterRole role) {
    switch (role) {
        case ThrusterRole::k_main_lower:
            return "k_main_lower";
        case ThrusterRole::k_main_upper:
            return "k_main_upper";
        case ThrusterRole::k_main_lower_outer:
            return "k_main_lower_outer";
        case ThrusterRole::k_main_upper_outer:
            return "k_main_upper_outer";
        case ThrusterRole::k_shoulder:
            return "k_shoulder";
        case ThrusterRole::k_hip:
            return "k_hip";
        case ThrusterRole::k_ankle_outer:
            return "k_ankle_outer";
        case ThrusterRole::k_ankle_inner:
            return "k_ankle_inner";
    }
    return "?";
}

/// \brief `v` in whole millimetres.
long long mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief Prints the usage line and returns the error exit code.
int usage() {
    std::fprintf(stderr,
                 "usage: search --suit light|medium|heavy [--verbose]\n"
                 "Prints the searched .thrusters initializer and the two pack fields.\n");
    return 2;
}

/// \brief Prints every remaining violation of `result` as `role side direction(o,f,u) obstacle`.
void printViolations(tools::SearchResult const& result) {
    std::array<BodyPart, k_body_part_max> const parts = buildBody(result.body);
    std::array<ThrusterGeometry, k_max_thrusters> const pods = derivedThrusters(result.layout);
    std::span<ThrusterGeometry const> const used(pods.data(), thrusterEntries(result.layout));
    std::vector<FieldViolation> const violations =
        thrusterFieldViolations(parts, used, render::k_thruster_flame_length_mm * mm);
    for (FieldViolation const& v : violations) {
        JetDirection const g = k_jet_directions[v.direction];
        ThrusterGeometry const& pod = used[v.pod];
        if (v.kind == FieldObstacleKind::k_body_part) {
            std::printf("%s %s (%d,%d,%d) part %zu kind %d\n", roleName(pod.role),
                        pod.side == ThrusterSide::k_left ? "left" : "right", int{g.out},
                        int{g.forward}, int{g.up}, v.obstacle,
                        static_cast<int>(parts[v.obstacle].kind));
        } else {
            ThrusterGeometry const& other = used[v.obstacle];
            std::printf("%s %s (%d,%d,%d) orb %s %s\n", roleName(pod.role),
                        pod.side == ThrusterSide::k_left ? "left" : "right", int{g.out},
                        int{g.forward}, int{g.up}, roleName(other.role),
                        other.side == ThrusterSide::k_left ? "left" : "right");
        }
    }
}

}  // namespace

/// \brief `search --suit light|medium|heavy [--verbose]` (PLAN-thruster-layout).
int main(int argc, char** argv) {
    std::vector<std::string_view> const args(argv + 1, argv + argc);
    std::optional<suit::SuitType> type;
    bool verbose = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--verbose") {
            verbose = true;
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
    tools::SearchResult const result = tools::searchThrusterLayout(*type);
    std::printf("                            .backpack_bottom_up = %lld * mm,\n",
                mmOf(result.body.backpack_bottom_up));
    std::printf("                            .backpack_bottom_half_right = %lld * mm,\n",
                mmOf(result.body.backpack_bottom_half_right));
    std::printf("                    .thrusters =\n");
    std::printf("                        {.pod_radius = %lld * mm,\n",
                mmOf(result.layout.pod_radius));
    std::printf("                         .right = {{\n");
    for (std::size_t q = 0; q < result.layout.pair_count; ++q) {
        ThrusterPlacement const& twin = result.layout.right[q];
        std::printf("                             {.role = ThrusterRole::%s,\n",
                    roleName(twin.role));
        std::printf(
            "                              .center = {.right = %lld * mm, .forward = %lld * mm, "
            ".up = %lld * mm}},\n",
            mmOf(twin.center.right), mmOf(twin.center.forward), mmOf(twin.center.up));
    }
    std::printf("                         }},\n");
    std::printf("                         .pair_count = %d},\n", int{result.layout.pair_count});
    std::printf("violations %zu score %lld\n", result.violations,
                static_cast<long long>(result.score));
    if (verbose) printViolations(result);
    return 0;
}
