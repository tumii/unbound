/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/summary.hpp"

#include <cstdio>
#include <optional>
#include <vector>

#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/sync/serialization.hpp"

namespace unbound::replay {

Summary summarize(std::span<std::byte const> file) {
    DecodedReplay const decoded = decodeReplay(file);
    Summary summary;
    summary.header = decoded.header;
    summary.file_bytes = file.size();
    summary.truncated = decoded.truncated;
    if (!decoded.records.empty()) {
        summary.first_time = decoded.records.front().time;
        summary.last_time = decoded.records.back().time;
    }
    ChainDecoder chains;
    for (Record const& record : decoded.records) {
        std::size_t const record_bytes = k_record_header_bytes + record.payload.size();
        Tally& kind_tally = summary.kinds[static_cast<std::size_t>(record.kind)];
        ++kind_tally.count;
        kind_tally.bytes += record_bytes;
        if (record.kind == RecordKind::k_message && !record.payload.empty()) {
            Tally& message_tally = summary.messages[static_cast<std::uint8_t>(record.payload[0])];
            ++message_tally.count;
            message_tally.bytes += record_bytes;
        }
        std::optional<std::vector<std::byte>> const full = chains.feed(record);
        if (!full) continue;
        if (record.kind == RecordKind::k_world_key || record.kind == RecordKind::k_world_delta) {
            (void)deserializeWorldState(*full);
        } else {
            (void)deserializeWorldInput(*full);
        }
        ++summary.decoded_chain_records;
    }
    summary.orphan_deltas = chains.orphanDeltas();
    return summary;
}

std::string formatSummary(Summary const& summary) {
    std::string out;
    auto const line = [&out](std::string const& key, std::string const& value) {
        out += key + ": " + value + "\n";
    };
    auto const tally_text = [](Tally const& tally) {
        return std::to_string(tally.count) + " records, " + std::to_string(tally.bytes) + " bytes";
    };
    double const duration_s =
        static_cast<double>(toNanos(summary.last_time - summary.first_time)) / 1e9;
    std::array<char, 64> duration_text{};
    std::snprintf(duration_text.data(), duration_text.size(), "%.1f", duration_s);
    std::size_t const bytes_per_min =
        duration_s > 0.0
            ? static_cast<std::size_t>(static_cast<double>(summary.file_bytes) * 60.0 / duration_s)
            : 0;
    line("role", std::string(roleName(summary.header.role)));
    line("fidelity", std::string(fidelityName(summary.header.fidelity)));
    line("map", summary.header.map_stem);
    line("duration_s", duration_text.data());
    line("bytes", std::to_string(summary.file_bytes));
    line("bytes_per_min", std::to_string(bytes_per_min));
    line("truncated", summary.truncated ? "yes" : "no");
    line("orphan_deltas", std::to_string(summary.orphan_deltas));
    for (std::uint8_t kind = 0; kind < k_record_kind_count; ++kind) {
        Tally const& tally = summary.kinds[kind];
        if (tally.count == 0) continue;
        line("kind " + std::string(recordKindName(static_cast<RecordKind>(kind))),
             tally_text(tally));
    }
    for (auto const& [type, tally] : summary.messages) {
        line("message " + std::to_string(type), tally_text(tally));
    }
    return out;
}

}  // namespace unbound::replay
