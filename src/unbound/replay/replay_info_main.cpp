/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/replay/summary.hpp"

/// \brief `replay_info FILE`: prints `formatSummary(summarize(<file bytes>))` to stdout and exits
///   0; on an unreadable or invalid file prints `replay_info: <file>: <reason>` to stderr and exits
///   1; with any other argument count prints `usage: replay_info FILE` to stderr and exits 2.
int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: replay_info FILE\n");
        return 2;
    }
    std::string const path = argv[1];
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open file");
        std::vector<char> const raw{std::istreambuf_iterator<char>(in),
                                    std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i) bytes[i] = static_cast<std::byte>(raw[i]);
        std::fputs(unbound::replay::formatSummary(unbound::replay::summarize(bytes)).c_str(),
                   stdout);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "replay_info: %s: %s\n", path.c_str(), e.what());
        return 1;
    }
    return 0;
}
