/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstddef>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_backfill.hpp"

/// \brief `replay_enrich IN OUT`: reads IN, writes `encodeHeader` plus `encodeRecord` of every
///   record of `backfillRounds(decodeReplay(IN)).replay` to OUT (IN == OUT allowed: IN is read
///   whole first), prints `replay_enrich: <seen_rounds> seen, <unseen_rounds> unseen,
///   <insertions> insertions, <records_rewritten> records` to stdout and exits 0. An unreadable
///   or invalid IN, a back-fill error or an unwritable OUT prints `replay_enrich: <path>:
///   <reason>` to stderr and exits 1 (OUT is not created or left partial on a read or back-fill
///   error); any other argument count prints `usage: replay_enrich IN OUT` to stderr and exits 2.
int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: replay_enrich IN OUT\n");
        return 2;
    }
    std::string const in_path = argv[1];
    std::string const out_path = argv[2];
    std::vector<std::byte> encoded;
    unbound::replay::BackfillStats stats;
    try {
        std::ifstream in(in_path, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open file");
        std::vector<char> const raw{std::istreambuf_iterator<char>(in),
                                    std::istreambuf_iterator<char>()};
        std::vector<std::byte> bytes(raw.size());
        for (std::size_t i = 0; i < raw.size(); ++i) bytes[i] = static_cast<std::byte>(raw[i]);
        unbound::replay::BackfillResult const filled =
            unbound::replay::backfillRounds(unbound::replay::decodeReplay(bytes));
        stats = filled.stats;
        encoded = unbound::replay::encodeHeader(filled.replay.header);
        for (unbound::replay::Record const& record : filled.replay.records) {
            std::vector<std::byte> const one = unbound::replay::encodeRecord(record);
            encoded.insert(encoded.end(), one.begin(), one.end());
        }
    } catch (std::exception const& e) {
        std::fprintf(stderr, "replay_enrich: %s: %s\n", in_path.c_str(), e.what());
        return 1;
    }
    std::ofstream out(out_path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<char const*>(encoded.data()),
              static_cast<std::streamsize>(encoded.size()));
    out.close();
    if (!out) {
        std::fprintf(stderr, "replay_enrich: %s: cannot write file\n", out_path.c_str());
        return 1;
    }
    std::printf("replay_enrich: %zu seen, %zu unseen, %zu insertions, %zu records\n",
                stats.seen_rounds, stats.unseen_rounds, stats.insertions, stats.records_rewritten);
    return 0;
}
