/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/replay_format.hpp"

#include <algorithm>
#include <cctype>

namespace unbound::replay {

std::string_view fidelityName(Fidelity fidelity) {
    switch (fidelity) {
        case Fidelity::k_low:
            return "low";
        case Fidelity::k_high:
            return "high";
    }
    return "low";
}

std::string_view roleName(Role role) {
    switch (role) {
        case Role::k_server:
            return "server";
        case Role::k_client:
            return "client";
    }
    return "server";
}

std::optional<Fidelity> parseFidelity(std::string_view text) {
    auto const equals_ignoring_case = [&](std::string_view name) {
        return std::ranges::equal(text, name, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    };
    if (equals_ignoring_case("low")) return Fidelity::k_low;
    if (equals_ignoring_case("high")) return Fidelity::k_high;
    return std::nullopt;
}

std::string_view recordKindName(RecordKind kind) {
    switch (kind) {
        case RecordKind::k_world_key:
            return "world_key";
        case RecordKind::k_world_delta:
            return "world_delta";
        case RecordKind::k_input_key:
            return "input_key";
        case RecordKind::k_input_delta:
            return "input_delta";
        case RecordKind::k_own_controls:
            return "own_controls";
        case RecordKind::k_message:
            return "message";
        case RecordKind::k_viewer:
            return "viewer";
    }
    return "message";
}

}  // namespace unbound::replay
