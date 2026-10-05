#include "src/unbound/animation/joint_limits.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>
#include <utility>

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

JointLimitCheck withinJointLimits(JointLimitTable const& table, SkeletonPose const& pose) {
    JointAngles const angles = jointAngles(table.suit, pose);
    double const torso = angles.trunk.torso_pitch * k_deg_per_rad;
    double const head = angles.trunk.head_pitch * k_deg_per_rad;
    JointLimitCheck check{};
    check.trunk_ok = angles.trunk_consistent && torso >= table.torso_pitch.min &&
                     torso <= table.torso_pitch.max && head >= table.head_pitch.min &&
                     head <= table.head_pitch.max;
    check.all_ok = check.trunk_ok;
    for (std::size_t i = 0; i < k_limb_count; ++i) {
        check.limb_ok[i] =
            limbAllowed(limbTree(table, limbKind(static_cast<Limb>(i))), angles.limbs[i]);
        check.all_ok = check.all_ok && check.limb_ok[i];
    }
    return check;
}

}  // namespace unbound
