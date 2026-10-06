#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "tools/thruster_layout/layout_search.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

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

/// \brief The name of `kind`.
char const* obstacleName(FiredObstacle kind) {
    switch (kind) {
        case FiredObstacle::k_body_part:
            return "body_part";
        case FiredObstacle::k_stow:
            return "stow";
        case FiredObstacle::k_pan:
            return "pan";
        case FiredObstacle::k_connector:
            return "connector";
        case FiredObstacle::k_yoke:
            return "yoke";
        case FiredObstacle::k_chest_base:
            return "chest_base";
        case FiredObstacle::k_socket:
            return "socket";
        case FiredObstacle::k_harness:
            return "harness";
    }
    return "?";
}

/// \brief `v` in whole millimetres.
long long mmOf(MilliMeterI32 v) { return v.numerical_value_in(mm); }

/// \brief Prints the usage line and returns the error exit code.
int usage() {
    std::fprintf(stderr,
                 "usage: search --suit light|medium|heavy [--verbose] [--current]\n"
                 "Prints the searched .thrusters initializer, the two pack fields, the pan row and "
                 "the keys; --current evaluates the table's own candidate without searching.\n");
    return 2;
}

/// \brief Prints every per-twin excess input, every fired-flame hit and every strict-field
///   violation of `c` on `type`.
void printDetails(suit::SuitType type, ThrusterCandidate const& c) {
    MilliMeterF64 const length = render::k_thruster_flame_length_mm * mm;
    std::array<BodyPart, k_body_part_max> const parts = buildBody(c.body);
    std::array<ThrusterGeometry, k_max_thrusters> const all = derivedThrusters(c.layout);
    std::span<ThrusterGeometry const> const pods(all.data(), thrusterEntries(c.layout));
    std::vector<ThrusterMount> const mounts = thrusterMounts(type, c, length);
    std::vector<ArmLayoutStow> const stows =
        armLayoutStowsAt(type, derivedStowFloor(c.body, c.layout));
    std::printf("excess %lld: stow floor %lld, pack bottom %lld (cap %lld), stow fit %lld\n",
                static_cast<long long>(thrusterLayoutExcess(type, c, length)),
                mmOf(derivedStowFloor(c.body, c.layout)), mmOf(c.body.backpack_bottom_up),
                mmOf(k_pack_bottom_up_cap[static_cast<std::size_t>(type)]),
                static_cast<long long>(stowFitDepthMm(type, c)));
    std::printf("coverage deficit %zu\n", thrusterCoverageDeficit(type, c, length));
    ThrusterClearance const clearance = buildThrusterClearance(parts, pods, length);
    for (ThrusterCheckPose const& pose : thrusterCheckPoses()) {
        ThrusterCheckScene const scene = thrusterCheckScene(type, pose);
        for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
            ThrusterCheckFiring const firing =
                thrusterCheckFiring(type, c, clearance, scene, e, length);
            std::size_t n = 0;
            for (std::size_t i = 0; i < firing.count; ++i) n += firing.fires[i].firing ? 1 : 0;
            if (n >= k_thruster_min_firing) continue;
            JetDirection const g = k_jet_directions[e];
            std::printf("coverage %s (%d,%d,%d) fires %zu%s\n", pose.name, int{g.out},
                        int{g.forward}, int{g.up}, n,
                        coverageExempt(type, pose, e) ? " (exempt)" : "");
        }
    }
    for (std::size_t i = 1; i < pods.size(); i += 2) {
        ThrusterGeometry const& pod = pods[i];
        Vec3<double> const centre{static_cast<double>(mmOf(pod.center.right)),
                                  static_cast<double>(mmOf(pod.center.forward)),
                                  static_cast<double>(mmOf(pod.center.up))};
        double stow = std::numeric_limits<double>::infinity();
        for (ArmLayoutStow const& s : stows) {
            for (std::size_t k = 0; k < s.solid_count; ++k) {
                stow = std::min(stow, weaponBoxOutsideMm(s.solids[k], centre));
            }
        }
        std::printf("  %s gap %.1f (bounds %.1f..%.1f) poke %lld stow %.1f\n", roleName(pod.role),
                    thrusterOrbGapMm(parts, pod), thrusterOrbGapMinMm(pod.role),
                    thrusterOrbGapMaxMm(pod.role, pod.radius, c.body),
                    static_cast<long long>(thrusterCapsulePokeMm(type, pod)), stow);
    }
    ThrusterExcessTerms const terms = thrusterExcessTerms(type, c, length);
    std::printf("excess terms: pack_cap %lld stow_fit %lld coverage %lld\n",
                static_cast<long long>(terms.pack_cap), static_cast<long long>(terms.stow_fit),
                static_cast<long long>(terms.coverage));
    for (ThrusterTwinExcess const& t : terms.twins) {
        std::printf(
            "  %s gap_high %lld gap_low %lld poke %lld stow_keep_out %lld mount_stow %lld "
            "strut_body %lld shoulder_rest %lld main_height %lld\n",
            roleName(t.role), static_cast<long long>(t.gap_high), static_cast<long long>(t.gap_low),
            static_cast<long long>(t.poke), static_cast<long long>(t.stow_keep_out),
            static_cast<long long>(t.mount_stow), static_cast<long long>(t.strut_body),
            static_cast<long long>(t.shoulder_rest), static_cast<long long>(t.main_height));
    }
    std::vector<ThrusterCheckPose> const poses = thrusterCheckPoses();
    for (FiredFlameHit const& hit : thrusterFiredFlameHits(type, c, length)) {
        JetDirection const g = k_jet_directions[hit.exhaust];
        ThrusterGeometry const& pod = pods[hit.pod];
        std::printf("hit %s (%d,%d,%d) %s %s %s %zu\n", poses[hit.pose].name, int{g.out},
                    int{g.forward}, int{g.up}, roleName(pod.role),
                    pod.side == ThrusterSide::k_left ? "left" : "right", obstacleName(hit.kind),
                    hit.obstacle);
    }
    for (FieldViolation const& v : thrusterFieldViolations(parts, pods, length)) {
        JetDirection const g = k_jet_directions[v.direction];
        ThrusterGeometry const& pod = pods[v.pod];
        std::printf("field rest (%d,%d,%d) %s %s %s %zu\n", int{g.out}, int{g.forward}, int{g.up},
                    roleName(pod.role), pod.side == ThrusterSide::k_left ? "left" : "right",
                    v.kind == FieldObstacleKind::k_body_part ? "body_part" : "orb", v.obstacle);
    }
}

}  // namespace

/// \brief `search --suit light|medium|heavy [--verbose] [--current]` (PLAN-compact-pods).
int main(int argc, char** argv) {
    std::vector<std::string_view> const args(argv + 1, argv + argc);
    std::optional<suit::SuitType> type;
    bool verbose = false;
    bool current = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--verbose") {
            verbose = true;
        } else if (args[i] == "--current") {
            current = true;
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
    tools::SearchResult const result =
        current
            ? tools::SearchResult{.candidate = suitThrusterCandidate(*type),
                                  .keys = tools::searchKeys(*type, suitThrusterCandidate(*type))}
            : tools::searchThrusterLayout(*type);
    ThrusterCandidate const& c = result.candidate;
    std::printf("                            .backpack_bottom_up = %lld * mm,\n",
                mmOf(c.body.backpack_bottom_up));
    std::printf("                            .backpack_bottom_half_right = %lld * mm,\n",
                mmOf(c.body.backpack_bottom_half_right));
    std::printf("                    .thrusters =\n");
    std::printf("                        {.pod_radius = %lld * mm,\n", mmOf(c.layout.pod_radius));
    std::printf("                         .right = {{\n");
    for (std::size_t q = 0; q < c.layout.pair_count; ++q) {
        ThrusterPlacement const& twin = c.layout.right[q];
        std::printf("                             {.role = ThrusterRole::%s,\n",
                    roleName(twin.role));
        std::printf(
            "                              .center = {.right = %lld * mm, .forward = %lld * mm, "
            ".up = %lld * mm}},\n",
            mmOf(twin.center.right), mmOf(twin.center.forward), mmOf(twin.center.up));
    }
    std::printf("                         }},\n");
    std::printf("                         .pair_count = %d},\n", int{c.layout.pair_count});
    std::printf("        {.pan_deg = {");
    for (std::size_t q = 0; q < c.mounts.pan_deg.size(); ++q) {
        std::printf("%s%d", q == 0 ? "" : ", ", int{c.mounts.pan_deg[q]});
    }
    std::printf("}, .strut_deg = {");
    for (std::size_t q = 0; q < c.mounts.strut_deg.size(); ++q) {
        std::printf("%s%d", q == 0 ? "" : ", ", int{c.mounts.strut_deg[q]});
    }
    std::printf("}},\n");
    std::printf("stow fit %lld%s\n", static_cast<long long>(stowFitDepthMm(*type, c)),
                stowFitDeferred(*type) ? " (deferred, measured)" : "");
    std::printf("keys excess %lld mount_hits %zu field_hits %zu score %lld\n",
                static_cast<long long>(result.keys.excess), result.keys.mount_hits,
                result.keys.field_hits, static_cast<long long>(result.keys.score));
    if (verbose) printDetails(*type, c);
    return 0;
}
