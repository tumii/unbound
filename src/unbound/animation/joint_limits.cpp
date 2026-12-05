/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/joint_limits.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

namespace {

/// \brief The magic bytes every table file starts with.
constexpr std::array<char, 4> k_magic{'U', 'B', 'J', 'L'};

/// \brief Degrees per radian.
constexpr double k_deg_per_rad = 180.0 / std::numbers::pi;

/// \brief The relative tolerance of a root grid's width against its domain's.
constexpr double k_grid_width_tolerance = 1e-9;

/// \brief Appends little-endian values to a byte buffer.
struct ByteWriter {
    std::vector<std::byte> bytes;

    /// \brief Appends the low `count` bytes of `value`, least significant first.
    void put(std::uint64_t value, int count) {
        for (int i = 0; i < count; ++i) {
            bytes.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFU));
        }
    }

    /// \brief Appends `value`'s IEEE-754 bits.
    void putF64(double value) { put(std::bit_cast<std::uint64_t>(value), 8); }
};

/// \brief Reads little-endian values from a byte span; `ok` turns false on the first read past the
///   end, after which every read returns 0.
struct ByteReader {
    std::span<std::byte const> bytes;
    std::size_t at = 0;
    bool ok = true;

    /// \brief The next `count` bytes as an unsigned value, least significant first.
    std::uint64_t get(int count) {
        if (!ok || bytes.size() - at < static_cast<std::size_t>(count)) {
            ok = false;
            return 0;
        }
        std::uint64_t value = 0;
        for (int i = 0; i < count; ++i) {
            value |= std::to_integer<std::uint64_t>(bytes[at + static_cast<std::size_t>(i)])
                     << (8 * i);
        }
        at += static_cast<std::size_t>(count);
        return value;
    }

    /// \brief The next `f64`; `ok` turns false when it is not finite.
    double getF64() {
        double const value = std::bit_cast<double>(get(8));
        if (!std::isfinite(value)) ok = false;
        return value;
    }
};

/// \brief The number of roots of `tree` (the product of its root counts).
std::uint64_t rootCount(LimbLimitTree const& tree) {
    std::uint64_t count = 1;
    for (std::uint16_t const n : tree.root_counts) count *= n;
    return count;
}

/// \brief The grid origin of dimension `k` of `tree`.
double gridOrigin(LimbLimitTree const& tree, std::size_t k) {
    switch (k) {
        case 0:
            return tree.theta_u.min;
        case 1:
            return tree.alpha_u.min;
        case 2:
            return k_theta_v_domain.min;
        default:
            break;
    }
    return k_alpha_v_domain.min;
}

/// \brief The domain width of dimension `k` of `tree`.
double gridWidth(LimbLimitTree const& tree, std::size_t k) {
    switch (k) {
        case 0:
            return tree.theta_u.max - tree.theta_u.min;
        case 1:
            return tree.alpha_u.max - tree.alpha_u.min;
        case 2:
            return k_theta_v_domain.max - k_theta_v_domain.min;
        default:
            break;
    }
    return k_alpha_v_domain.max - k_alpha_v_domain.min;
}

/// \brief Writes one tree.
void writeTree(ByteWriter& out, LimbLimitTree const& tree) {
    out.putF64(tree.theta_u.min);
    out.putF64(tree.theta_u.max);
    out.putF64(tree.alpha_u.min);
    out.putF64(tree.alpha_u.max);
    for (std::uint16_t const n : tree.root_counts) out.put(n, 2);
    for (double const cell : tree.root_cell_deg) out.putF64(cell);
    out.put(tree.max_depth, 1);
    out.put(tree.nodes.size(), 4);
    for (std::uint32_t const node : tree.nodes) out.put(node, 4);
}

/// \brief Whether the grid and the nodes of `tree` are well formed (`parseJointLimitTable`).
bool treeValid(LimbLimitTree const& tree) {
    if (tree.max_depth > k_max_file_depth) return false;
    if (!(tree.theta_u.min < tree.theta_u.max) || tree.theta_u.min < 0.0 ||
        tree.theta_u.max > 180.0) {
        return false;
    }
    if (!(tree.alpha_u.min < tree.alpha_u.max) || tree.alpha_u.max - tree.alpha_u.min > 360.0) {
        return false;
    }
    for (std::size_t k = 0; k < 4; ++k) {
        double const width = gridWidth(tree, k);
        if (tree.root_counts[k] == 0 || !(tree.root_cell_deg[k] > 0.0)) return false;
        if (std::fabs((tree.root_cell_deg[k] * tree.root_counts[k]) - width) >
            k_grid_width_tolerance * width) {
            return false;
        }
    }
    std::uint64_t const roots = rootCount(tree);
    std::uint64_t const count = tree.nodes.size();
    if (count < roots) return false;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint32_t const node = tree.nodes[i];
        std::uint32_t const bits = limitNodeStateBits(node);
        std::uint64_t const child = limitNodeFirstChild(node);
        if (bits > 2U) return false;
        if (bits != static_cast<std::uint32_t>(LimitNodeState::k_split)) {
            if (child != 0) return false;
            continue;
        }
        if (child <= i || child < roots || child + k_limit_child_count > count) return false;
    }
    std::vector<int> depth(count, -1);
    for (std::uint64_t root = 0; root < roots; ++root) depth[root] = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint32_t const node = tree.nodes[i];
        if (depth[i] < 0 || limitNodeState(node) != LimitNodeState::k_split) continue;
        if (depth[i] >= tree.max_depth) return false;
        for (std::uint32_t c = 0; c < k_limit_child_count; ++c) {
            std::size_t const child = limitNodeFirstChild(node) + c;
            depth[child] = std::max(depth[child], depth[i] + 1);
        }
    }
    return true;
}

/// \brief Reads one tree; `nullopt` on a short buffer or a malformed tree.
std::optional<LimbLimitTree> readTree(ByteReader& in) {
    LimbLimitTree tree{};
    tree.theta_u.min = in.getF64();
    tree.theta_u.max = in.getF64();
    tree.alpha_u.min = in.getF64();
    tree.alpha_u.max = in.getF64();
    for (std::uint16_t& n : tree.root_counts) n = static_cast<std::uint16_t>(in.get(2));
    for (double& cell : tree.root_cell_deg) cell = in.getF64();
    tree.max_depth = static_cast<std::uint8_t>(in.get(1));
    std::uint64_t const count = in.get(4);
    if (!in.ok || (in.bytes.size() - in.at) / 4 < count) return std::nullopt;
    tree.nodes.resize(count);
    for (std::uint32_t& node : tree.nodes) node = static_cast<std::uint32_t>(in.get(4));
    if (!in.ok) return std::nullopt;
    return tree;
}

/// \brief `x` taken modulo 360 into `[low, low + 360)`.
double wrapFrom(double x, double low) {
    double wrapped = x - (360.0 * std::floor((x - low) / 360.0));
    if (wrapped >= low + 360.0) wrapped -= 360.0;
    if (wrapped < low) wrapped = low;
    return wrapped;
}

/// \brief The root cell index of `x` in dimension `k` of `tree`, the upper cell on a boundary and
///   the last cell at and above the upper end; `nullopt` below the grid's origin.
std::optional<std::uint32_t> rootCell(LimbLimitTree const& tree, std::size_t k, double x) {
    double const origin = gridOrigin(tree, k);
    double const cell = tree.root_cell_deg[k];
    std::int64_t const count = tree.root_counts[k];
    if (x < origin) return std::nullopt;
    auto const low_of = [&](std::int64_t i) { return origin + (static_cast<double>(i) * cell); };
    std::int64_t index = static_cast<std::int64_t>(std::floor((x - origin) / cell));
    index = std::clamp<std::int64_t>(index, 0, count - 1);
    while (index > 0 && x < low_of(index)) --index;
    while (index + 1 < count && x >= low_of(index + 1)) ++index;
    return static_cast<std::uint32_t>(index);
}

/// \brief `x` (a direction in `from`'s axes) turned into `to`'s axes.
Vec3<double> carriedDirection(Vec3<double> const& x, BoneFrame const& from, BoneFrame const& to) {
    return to.right * dot(x, from.right) + to.forward * dot(x, from.forward) +
           to.up * dot(x, from.up);
}

/// \brief `frame` carried rigidly by the transform that takes `from` onto `to`.
BoneFrame carriedFrame(BoneFrame const& frame, BoneFrame const& from, BoneFrame const& to) {
    Vec3<Length> const offset = frame.origin - from.origin;
    return BoneFrame{.origin = to.origin + to.right * dot(offset, from.right) +
                               to.forward * dot(offset, from.forward) +
                               to.up * dot(offset, from.up),
                     .right = carriedDirection(frame.right, from, to),
                     .forward = carriedDirection(frame.forward, from, to),
                     .up = carriedDirection(frame.up, from, to)};
}

/// \brief `x` clamped into `range` shrunk by `k_clamp_inset_deg` at each end (its middle when the
///   range is narrower than twice that).
double clampInset(double x, AngleRange range) {
    double const low = range.min + k_clamp_inset_deg;
    double const high = range.max - k_clamp_inset_deg;
    if (low > high) return 0.5 * (range.min + range.max);
    return std::clamp(x, low, high);
}

/// \brief The gap from `x` to `range`, zero inside.
double gapTo(double x, AngleRange range) { return std::max({0.0, range.min - x, x - range.max}); }

/// \brief The gap from angle `x` to `range` the short way round the circle, zero inside.
double cyclicGapTo(double x, AngleRange range) {
    double best = std::numeric_limits<double>::infinity();
    for (double const shift : {-360.0, 0.0, 360.0}) best = std::min(best, gapTo(x + shift, range));
    return best;
}

/// \brief `x` clamped into `range` shrunk by the inset, the short way round when outside it.
double cyclicClampInset(double x, AngleRange range) {
    double best_gap = std::numeric_limits<double>::infinity();
    double best = x;
    for (double const shift : {-360.0, 0.0, 360.0}) {
        double const gap = gapTo(x + shift, range);
        if (gap < best_gap) {
            best_gap = gap;
            best = clampInset(x + shift, range);
        }
    }
    return best;
}

/// \brief The allowed leaf of `tree` nearest `d` in `clampToJointLimits`' metric (ties to the lower
///   node index), or `nullopt` when the tree has none. Branch and bound: a node's box distance
///   bounds every leaf below it.
std::optional<LimitLeaf> nearestAllowedLeaf(LimbLimitTree const& tree, LimbDirections const& d,
                                            std::array<double, 2> const& lengths) {
    double const sin_u = std::sin(d.theta_u / k_deg_per_rad);
    double const sin_v = std::sin(d.theta_v / k_deg_per_rad);
    std::array<double, 4> const weight{lengths[0], lengths[0] * sin_u, lengths[1],
                                       lengths[1] * sin_v};
    std::array<double, 4> const x{d.theta_u, d.alpha_u, d.theta_v, d.alpha_v};
    auto const distance = [&](LimitNodeBox const& box) {
        double sum = 0.0;
        for (std::size_t k = 0; k < 4; ++k) {
            double const gap =
                k == 1 || k == 3 ? cyclicGapTo(x[k], box.range[k]) : gapTo(x[k], box.range[k]);
            sum += (weight[k] * gap) * (weight[k] * gap);
        }
        return sum;
    };
    std::optional<LimitLeaf> best;
    double best_distance = std::numeric_limits<double>::infinity();
    struct Pending {
        std::uint32_t index;
        int depth;
        LimitNodeBox box;
    };
    std::vector<Pending> pending;
    std::array<std::vector<double>, 4> part{};
    for (std::size_t k = 0; k < 4; ++k) {
        for (std::uint32_t i = 0; i < tree.root_counts[k]; ++i) {
            double const low =
                gridOrigin(tree, k) + (static_cast<double>(i) * tree.root_cell_deg[k]);
            AngleRange const range{low, low + tree.root_cell_deg[k]};
            double const gap = k == 1 || k == 3 ? cyclicGapTo(x[k], range) : gapTo(x[k], range);
            part[k].push_back((weight[k] * gap) * (weight[k] * gap));
        }
    }
    std::uint32_t const n1 = tree.root_counts[1];
    std::uint32_t const n2 = tree.root_counts[2];
    std::uint32_t const n3 = tree.root_counts[3];
    auto const roots = static_cast<std::uint32_t>(rootCount(tree));
    for (std::uint32_t root = 0; root < roots; ++root) {
        std::uint32_t const i3 = root % n3;
        std::uint32_t const i2 = (root / n3) % n2;
        std::uint32_t const i1 = (root / (n3 * n2)) % n1;
        std::uint32_t const i0 = root / (n3 * n2 * n1);
        if (part[0][i0] + part[1][i1] + part[2][i2] + part[3][i3] > best_distance) continue;
        pending.push_back({root, 0, limitRootBox(tree, root)});
        while (!pending.empty()) {
            Pending const at = pending.back();
            pending.pop_back();
            double const bound = distance(at.box);
            if (bound > best_distance) continue;
            std::uint32_t const node = tree.nodes[at.index];
            LimitNodeState const state = limitNodeState(node);
            if (state == LimitNodeState::k_split) {
                for (std::uint32_t c = k_limit_child_count; c-- > 0;) {
                    pending.push_back(
                        {limitNodeFirstChild(node) + c, at.depth + 1, limitChildBox(at.box, c)});
                }
                continue;
            }
            if (state != LimitNodeState::k_allowed) continue;
            if (bound < best_distance || (bound == best_distance && at.index < best->index)) {
                best_distance = bound;
                best = LimitLeaf{at.index, state, at.depth, at.box};
            }
        }
    }
    return best;
}

/// \brief `pose` with its trunk moved into the table's ranges (`clampToJointLimits`' trunk step).
SkeletonPose clampedTrunk(JointLimitTable const& table, SkeletonPose const& pose,
                          JointAngles const& angles) {
    double const torso = angles.trunk.torso_pitch * k_deg_per_rad;
    double const head = angles.trunk.head_pitch * k_deg_per_rad;
    if (angles.trunk_consistent && torso >= table.torso_pitch.min &&
        torso <= table.torso_pitch.max && head >= table.head_pitch.min &&
        head <= table.head_pitch.max) {
        return pose;
    }
    PlayerState state;
    state.spawn.suit_type = table.suit;
    BodyMotion motion;
    motion.torso_pitch = clampInset(torso, table.torso_pitch) / k_deg_per_rad;
    motion.head_pitch = clampInset(head, table.head_pitch) / k_deg_per_rad;
    motion.neck_pitch = lookNeckPitch(motion.head_pitch);
    SkeletonPose const canonical = torsoSkeletonPose(state, Vec3<double>{1.0, 0.0, 0.0}, motion);
    BoneFrame const& canonical_pelvis = canonical.bones[toUnderlying(Bone::k_pelvis)];
    BoneFrame const& pelvis = pose.bones[toUnderlying(Bone::k_pelvis)];
    SkeletonPose result = pose;
    for (Bone const bone : {Bone::k_abdomen, Bone::k_chest, Bone::k_neck, Bone::k_head}) {
        result.bones[toUnderlying(bone)] =
            carriedFrame(canonical.bones[toUnderlying(bone)], canonical_pelvis, pelvis);
    }
    BoneFrame const& old_chest = pose.bones[toUnderlying(Bone::k_chest)];
    BoneFrame const& new_chest = result.bones[toUnderlying(Bone::k_chest)];
    for (Bone const bone : {Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand,
                            Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand}) {
        result.bones[toUnderlying(bone)] =
            carriedFrame(pose.bones[toUnderlying(bone)], old_chest, new_chest);
    }
    return result;
}

/// \brief `pose` with limb `limb` moved to directions `d` (`clampToJointLimits`' limb step).
void placeLimb(suit::SuitType suit, Limb limb, LimbDirections const& d, SkeletonPose& pose) {
    LimbBones const bones = limbBones(limb);
    BoneFrame const parent = pose.bones[toUnderlying(bones.parent)];
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const parent_joint = skeleton.joint[toUnderlying(bones.parent)];
    auto const rest_on_parent = [&](Bone bone) {
        FrameOffsetMm const joint = skeleton.joint[toUnderlying(bone)];
        return bonePoint(parent, FrameOffsetMm{.right = joint.right - parent_joint.right,
                                               .forward = joint.forward - parent_joint.forward,
                                               .up = joint.up - parent_joint.up});
    };
    std::array<Vec3<Length>, 3> const rest{rest_on_parent(bones.first),
                                           rest_on_parent(bones.second), rest_on_parent(bones.end)};
    std::array<Vec3<Length>, 2> const joints = limbJointsFrom(suit, limb, parent, d);
    detail::LimbFrames const frames =
        detail::limbFrames(parent, rest, {rest[0], joints[0], joints[1]});
    BoneFrame const old_second = pose.bones[toUnderlying(bones.second)];
    BoneFrame end = pose.bones[toUnderlying(bones.end)];
    end.right = carriedDirection(end.right, old_second, frames.second);
    end.forward = carriedDirection(end.forward, old_second, frames.second);
    end.up = carriedDirection(end.up, old_second, frames.second);
    end.origin = joints[1];
    pose.bones[toUnderlying(bones.first)] = frames.first;
    pose.bones[toUnderlying(bones.second)] = frames.second;
    pose.bones[toUnderlying(bones.end)] = end;
}

/// \brief Whether `angles` is `trunk_consistent` and both trunk angles (degrees) lie in `table`'s
///   closed ranges.
bool trunkWithinRanges(JointLimitTable const& table, JointAngles const& angles) {
    double const torso = angles.trunk.torso_pitch * k_deg_per_rad;
    double const head = angles.trunk.head_pitch * k_deg_per_rad;
    return angles.trunk_consistent && torso >= table.torso_pitch.min &&
           torso <= table.torso_pitch.max && head >= table.head_pitch.min &&
           head <= table.head_pitch.max;
}

}  // namespace

std::optional<JointLimitTable> parseJointLimitTable(std::span<std::byte const> bytes) {
    ByteReader in{.bytes = bytes};
    for (char const c : k_magic) {
        if (in.get(1) != static_cast<std::uint64_t>(static_cast<unsigned char>(c))) {
            return std::nullopt;
        }
    }
    std::uint64_t const suit = in.get(1);
    if (!in.ok || suit >= static_cast<std::uint64_t>(suit::SuitType::k_count)) return std::nullopt;
    for (int i = 0; i < 3; ++i) {
        if (in.get(1) != 0) return std::nullopt;
    }
    JointLimitTable table{};
    table.suit = static_cast<suit::SuitType>(suit);
    std::optional<LimbLimitTree> arm = readTree(in);
    if (!arm) return std::nullopt;
    std::optional<LimbLimitTree> leg = readTree(in);
    if (!leg) return std::nullopt;
    table.torso_pitch.min = in.getF64();
    table.torso_pitch.max = in.getF64();
    table.head_pitch.min = in.getF64();
    table.head_pitch.max = in.getF64();
    arm->roll_rest = in.getF64();
    leg->roll_rest = in.getF64();
    if (!in.ok || in.at != bytes.size()) return std::nullopt;
    if (table.torso_pitch.min > table.torso_pitch.max ||
        table.head_pitch.min > table.head_pitch.max) {
        return std::nullopt;
    }
    if (!treeValid(*arm) || !treeValid(*leg)) return std::nullopt;
    table.arm = std::move(*arm);
    table.leg = std::move(*leg);
    return table;
}

std::vector<std::byte> serializeJointLimitTable(JointLimitTable const& table) {
    ByteWriter out;
    for (char const c : k_magic) out.put(static_cast<unsigned char>(c), 1);
    out.put(static_cast<std::uint64_t>(table.suit), 1);
    out.put(0, 3);
    writeTree(out, table.arm);
    writeTree(out, table.leg);
    out.putF64(table.torso_pitch.min);
    out.putF64(table.torso_pitch.max);
    out.putF64(table.head_pitch.min);
    out.putF64(table.head_pitch.max);
    out.putF64(table.arm.roll_rest);
    out.putF64(table.leg.roll_rest);
    return std::move(out.bytes);
}

LimitNodeBox limitRootBox(LimbLimitTree const& tree, std::uint32_t root) {
    LimitNodeBox box{};
    std::uint32_t rest = root;
    for (std::size_t k = 4; k-- > 0;) {
        std::uint32_t const index = rest % tree.root_counts[k];
        rest /= tree.root_counts[k];
        double const low =
            gridOrigin(tree, k) + (static_cast<double>(index) * tree.root_cell_deg[k]);
        box.range[k] = AngleRange{low, low + tree.root_cell_deg[k]};
    }
    return box;
}

LimitNodeBox limitChildBox(LimitNodeBox const& box, std::uint32_t child) {
    LimitNodeBox half = box;
    for (std::size_t k = 0; k < 4; ++k) {
        AngleRange const r = box.range[k];
        double const mid = r.min + (0.5 * (r.max - r.min));
        half.range[k] = ((child >> k) & 1U) != 0 ? AngleRange{mid, r.max} : AngleRange{r.min, mid};
    }
    return half;
}

std::vector<LimitLeaf> limitLeaves(LimbLimitTree const& tree) {
    std::vector<LimitLeaf> leaves;
    struct Pending {
        std::uint32_t index;
        int depth;
        LimitNodeBox box;
    };
    std::vector<Pending> pending;
    std::uint64_t const roots = rootCount(tree);
    for (std::uint64_t root = 0; root < roots; ++root) {
        auto const r = static_cast<std::uint32_t>(root);
        pending.push_back({r, 0, limitRootBox(tree, r)});
        while (!pending.empty()) {
            Pending const at = pending.back();
            pending.pop_back();
            std::uint32_t const node = tree.nodes[at.index];
            LimitNodeState const state = limitNodeState(node);
            if (state != LimitNodeState::k_split) {
                leaves.push_back({at.index, state, at.depth, at.box});
                continue;
            }
            for (std::uint32_t c = k_limit_child_count; c-- > 0;) {
                pending.push_back(
                    {limitNodeFirstChild(node) + c, at.depth + 1, limitChildBox(at.box, c)});
            }
        }
    }
    return leaves;
}

bool limbAllowed(LimbLimitTree const& tree, LimbDirections const& d) {
    if (!std::isfinite(d.theta_u) || !std::isfinite(d.alpha_u) || !std::isfinite(d.theta_v) ||
        !std::isfinite(d.alpha_v)) {
        return false;
    }
    if (d.theta_u < tree.theta_u.min || d.theta_u > tree.theta_u.max) return false;
    if (d.theta_v < k_theta_v_domain.min || d.theta_v > k_theta_v_domain.max) return false;
    double const alpha_u = wrapFrom(d.alpha_u, tree.alpha_u.min);
    if (alpha_u > tree.alpha_u.max) return false;
    std::array<double, 4> const x{d.theta_u, alpha_u, d.theta_v,
                                  wrapFrom(d.alpha_v, k_alpha_v_domain.min)};
    std::uint32_t root = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        std::optional<std::uint32_t> const cell = rootCell(tree, k, x[k]);
        if (!cell) return false;
        root = (root * tree.root_counts[k]) + *cell;
    }
    LimitNodeBox box = limitRootBox(tree, root);
    std::uint32_t node = tree.nodes[root];
    while (limitNodeState(node) == LimitNodeState::k_split) {
        std::uint32_t child = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            AngleRange const r = box.range[k];
            if (x[k] >= r.min + (0.5 * (r.max - r.min))) child |= 1U << k;
        }
        box = limitChildBox(box, child);
        node = tree.nodes[limitNodeFirstChild(node) + child];
    }
    return limitNodeState(node) == LimitNodeState::k_allowed;
}

bool limbWithinAnatomy(LimbKind kind, LimbDirections const& d, double roll_rest) {
    LimbDomain const& domain = limbDomain(kind);
    auto const inside = [](double x, AngleRange r) { return x >= r.min && x <= r.max; };
    if (!inside(d.theta_u, domain.theta_u)) return false;
    double const alpha = d.alpha_u - (360.0 * std::floor((d.alpha_u + 180.0) / 360.0));
    if (!inside(alpha, domain.alpha_u) && !inside(alpha + 360.0, domain.alpha_u)) return false;
    LimbBend const bend = limbBend(kind, d);
    if (!inside(bend.phi, domain.bend)) return false;
    if (bend.phi < rollRuleMinBend(kind) || !bend.psi) return true;
    double offset = *bend.psi - roll_rest;
    offset -= 360.0 * std::floor((offset + 180.0) / 360.0);
    if (offset <= -180.0) offset += 360.0;
    return offset >= -domain.roll_half_window.min && offset <= domain.roll_half_window.max;
}

JointLimitCheck withinAnatomy(JointLimitTable const& table, SkeletonPose const& pose) {
    JointAngles const angles = jointAngles(table.suit, pose);
    JointLimitCheck check{};
    check.trunk_ok = trunkWithinRanges(table, angles);
    check.all_ok = check.trunk_ok;
    for (std::size_t i = 0; i < k_limb_count; ++i) {
        LimbKind const kind = limbKind(static_cast<Limb>(i));
        check.limb_ok[i] =
            limbWithinAnatomy(kind, angles.limbs[i], limbTree(table, kind).roll_rest);
        check.all_ok = check.all_ok && check.limb_ok[i];
    }
    return check;
}

JointLimitCheck withinJointLimits(JointLimitTable const& table, SkeletonPose const& pose) {
    JointAngles const angles = jointAngles(table.suit, pose);
    JointLimitCheck check{};
    check.trunk_ok = trunkWithinRanges(table, angles);
    check.all_ok = check.trunk_ok;
    for (std::size_t i = 0; i < k_limb_count; ++i) {
        check.limb_ok[i] =
            limbAllowed(limbTree(table, limbKind(static_cast<Limb>(i))), angles.limbs[i]);
        check.all_ok = check.all_ok && check.limb_ok[i];
    }
    return check;
}

SkeletonPose clampToJointLimits(JointLimitTable const& table, SkeletonPose const& pose) {
    SkeletonPose result = clampedTrunk(table, pose, jointAngles(table.suit, pose));
    JointAngles const angles = jointAngles(table.suit, result);
    for (std::size_t i = 0; i < k_limb_count; ++i) {
        Limb const limb = static_cast<Limb>(i);
        LimbLimitTree const& tree = limbTree(table, limbKind(limb));
        LimbDirections const& d = angles.limbs[i];
        if (limbAllowed(tree, d)) continue;
        std::optional<LimitLeaf> const leaf =
            nearestAllowedLeaf(tree, d, limbRestLengthsMm(table.suit, limb));
        if (!leaf) continue;
        std::array<AngleRange, 4> const& r = leaf->box.range;
        LimbDirections const clamped{.theta_u = clampInset(d.theta_u, r[0]),
                                     .alpha_u = cyclicClampInset(d.alpha_u, r[1]),
                                     .theta_v = clampInset(d.theta_v, r[2]),
                                     .alpha_v = cyclicClampInset(d.alpha_v, r[3])};
        placeLimb(table.suit, limb, clamped, result);
    }
    return result;
}

}  // namespace unbound
