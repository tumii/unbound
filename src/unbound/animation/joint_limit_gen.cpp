/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <chrono>
#include <cstdio>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/animation/joint_limit_build.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/suit/suits.hpp"

// joint_limit_gen <suit> <out.jlt>: bakes one suit's joint-limit table and
// prints its node counts and the wall time it took.

/// \brief Builds the table of the suit named by `argv[1]` and writes it to `argv[2]`; prints the
///   arm and leg node counts and the wall time to stdout. Returns 0 on success, 1 on a usage
///   error, an unknown suit or a failed write.
int main(int argc, char** argv) {
    using namespace unbound;
    if (argc != 3) {
        std::fprintf(stderr, "usage: joint_limit_gen <light|medium|heavy> <out.jlt>\n");
        return 1;
    }
    std::optional<suit::SuitType> const suit = suit::suitFromName(std::string_view{argv[1]});
    if (!suit) {
        std::fprintf(stderr, "joint_limit_gen: unknown suit '%s'\n", argv[1]);
        return 1;
    }
    auto const start = std::chrono::steady_clock::now();
    JointLimitTable const table = buildJointLimitTable(*suit);
    double const seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    std::vector<std::byte> const bytes = serializeJointLimitTable(table);
    std::FILE* const out = std::fopen(argv[2], "wb");
    if (out == nullptr) {
        std::fprintf(stderr, "joint_limit_gen: cannot open '%s'\n", argv[2]);
        return 1;
    }
    bool const written = std::fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
    bool const closed = std::fclose(out) == 0;
    if (!written || !closed) {
        std::fprintf(stderr, "joint_limit_gen: cannot write '%s'\n", argv[2]);
        return 1;
    }
    std::printf("joint_limit_gen %s: arm %zu nodes, leg %zu nodes, %.1f s\n", argv[1],
                table.arm.nodes.size(), table.leg.nodes.size(), seconds);
    return 0;
}
