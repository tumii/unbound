#include "src/unbound/render/thruster_layout.hpp"

#include <array>

#include "src/unbound/core/units.hpp"

namespace unbound::render {

namespace {

// Boot z fraction (of the capsule's half segment length h) that reproduces the plan's literal
// `-h - 0.6r` mm offset for `Suit`'s own radius/height -- computed once per suit from the suit
// table itself (never duplicated as a literal) so light/medium/heavy stay in sync with any future
// retuning of the suit dimensions.
template <typename Suit>
double bootZFraction() {
    double const r = Suit::radiusMm().numerical_value_in(unbound::mm);
    double const h = (Suit::heightMm().numerical_value_in(unbound::mm) - 2.0 * r) / 2.0;
    return (-h - 0.6 * r) / h;
}

std::array<ThrusterSpec, 3> const& lightThrusters() {
    static std::array<ThrusterSpec, 3> const k_table{{
        {{0.0, -0.8, -0.2}, 0.40, 2, ThrusterSide::k_none},
        {{-0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_left},
        {{0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_right},
    }};
    return k_table;
}

std::array<ThrusterSpec, 5> const& mediumThrusters() {
    static std::array<ThrusterSpec, 5> const k_table = [] {
        double const boot_z = bootZFraction<MediumSuit>();
        return std::array<ThrusterSpec, 5>{{
            {{0.0, -0.8, -0.2}, 0.45, 4, ThrusterSide::k_none},
            {{-0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_left},
            {{0.95, -0.3, 0.85}, 0.22, 1, ThrusterSide::k_right},
            {{-0.5, 0.0, boot_z}, 0.22, 1, ThrusterSide::k_down},
            {{0.5, 0.0, boot_z}, 0.22, 1, ThrusterSide::k_down},
        }};
    }();
    return k_table;
}

std::array<ThrusterSpec, 5> const& heavyThrusters() {
    static std::array<ThrusterSpec, 5> const k_table = [] {
        double const boot_z = bootZFraction<HeavySuit>();
        return std::array<ThrusterSpec, 5>{{
            {{0.0, -0.8, -0.2}, 0.50, 4, ThrusterSide::k_none},
            {{-0.95, -0.3, 0.85}, 0.26, 2, ThrusterSide::k_left},
            {{0.95, -0.3, 0.85}, 0.26, 2, ThrusterSide::k_right},
            {{-0.5, 0.0, boot_z}, 0.28, 4, ThrusterSide::k_down},
            {{0.5, 0.0, boot_z}, 0.28, 4, ThrusterSide::k_down},
        }};
    }();
    return k_table;
}

}  // namespace

std::span<ThrusterSpec const> thrusterLayout(unbound::SuitType suit) {
    switch (suit) {
        case unbound::SuitType::k_light:
            return lightThrusters();
        case unbound::SuitType::k_medium:
            return mediumThrusters();
        case unbound::SuitType::k_heavy:
            return heavyThrusters();
    }
    return lightThrusters();
}

bool thrusterFires(ThrusterSide side, unbound::Vec3<double> const& t,
                   unbound::Vec3<double> const& right) {
    switch (side) {
        case ThrusterSide::k_none:
            return true;
        case ThrusterSide::k_left:
            return !(unbound::dot(right * -1.0, t) > 0.0);
        case ThrusterSide::k_right:
            return !(unbound::dot(right, t) > 0.0);
        case ThrusterSide::k_down:
            return !(t.z < 0.0);
    }
    return true;
}

}  // namespace unbound::render
