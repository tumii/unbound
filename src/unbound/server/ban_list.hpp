/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <map>

namespace unbound {

/// \brief The uids a server keeps out, with the host time (ns) each ban ends.
struct BanList {
    std::map<std::uint64_t, std::int64_t> ends_ns;
};

/// \brief Bans `uid` from `now_ns` for k_kickban_duration_s: its end becomes now_ns +
///   k_kickban_duration_s * 1'000'000'000 (a later ban of the same uid replaces the end). uid 0
///   is ignored. Pure apart from `bans`.
void banUid(BanList& bans, std::uint64_t uid, std::int64_t now_ns);

/// \brief Whether `uid` is banned at `now_ns`: it has an end and now_ns < end. uid 0: false.
///   Pure.
[[nodiscard]] bool uidBanned(BanList const& bans, std::uint64_t uid, std::int64_t now_ns);

}  // namespace unbound
