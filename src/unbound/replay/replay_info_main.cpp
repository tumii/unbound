/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/replay/highlights.hpp"
#include "src/unbound/replay/kill_list.hpp"
#include "src/unbound/replay/playtest_facts.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/summary.hpp"

/// \brief `replay_info FILE`: prints `formatSummary(summarize(<file bytes>))` to stdout and exits
///   0. `replay_info --highlights FILE`: prints `formatHighlightLine` of each `findHighlights`
///   entry, one per line, and exits 0 (nothing for a file without a world). `replay_info --kills
///   FILE`: prints `formatKillLine` of each `findKills` entry, one per line, and exits 0 (nothing
///   for a file without a world). `replay_info --facts FILE`: prints each `formatPlaytestFacts`
///   line of `findPlaytestFacts`, followed by a newline, and exits 0 (nothing for a file without
///   a world). On an unreadable or invalid file each prints `replay_info: <file>: <reason>` to
///   stderr and exits 1; with any other argument shape prints
///   `usage: replay_info [--highlights|--kills|--facts] FILE` to stderr and exits 2.
int main(int argc, char** argv) {
    bool const highlights = argc == 3 && std::string(argv[1]) == "--highlights";
    bool const kills = argc == 3 && std::string(argv[1]) == "--kills";
    bool const facts = argc == 3 && std::string(argv[1]) == "--facts";
    if (argc != 2 && !highlights && !kills && !facts) {
        std::fprintf(stderr, "usage: replay_info [--highlights|--kills|--facts] FILE\n");
        return 2;
    }
    std::string const path = argv[argc - 1];
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open file");
        std::vector<char> const raw{std::istreambuf_iterator<char>(in),
                                    std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i) bytes[i] = static_cast<std::byte>(raw[i]);
        if (highlights) {
            unbound::replay::ReplayReader reader(unbound::replay::decodeReplay(bytes));
            if (!reader.hasWorld()) return 0;
            for (auto const& h : unbound::replay::findHighlights(reader)) {
                std::printf("%s\n", unbound::replay::formatHighlightLine(h).c_str());
            }
            return 0;
        }
        if (kills) {
            unbound::replay::ReplayReader reader(unbound::replay::decodeReplay(bytes));
            if (!reader.hasWorld()) return 0;
            for (auto const& k : unbound::replay::findKills(reader)) {
                std::printf("%s\n", unbound::replay::formatKillLine(k).c_str());
            }
            return 0;
        }
        if (facts) {
            unbound::replay::ReplayReader reader(unbound::replay::decodeReplay(bytes));
            if (!reader.hasWorld()) return 0;
            auto const found = unbound::replay::findPlaytestFacts(reader);
            for (auto const& line : unbound::replay::formatPlaytestFacts(found)) {
                std::printf("%s\n", line.c_str());
            }
            return 0;
        }
        std::fputs(unbound::replay::formatSummary(unbound::replay::summarize(bytes)).c_str(),
                   stdout);
    } catch (std::exception const& e) {
        std::fprintf(stderr, "replay_info: %s: %s\n", path.c_str(), e.what());
        return 1;
    }
    return 0;
}
