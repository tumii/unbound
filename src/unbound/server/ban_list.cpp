/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/ban_list.hpp"

#include "src/unbound/server/server_command.hpp"

namespace unbound {

void banUid(BanList& bans, std::uint64_t uid, std::int64_t now_ns) {
    constexpr std::int64_t k_ns_per_s = 1'000'000'000;
    if (uid == 0) return;
    bans.ends_ns[uid] = now_ns + k_kickban_duration_s * k_ns_per_s;
}

bool uidBanned(BanList const& bans, std::uint64_t uid, std::int64_t now_ns) {
    if (uid == 0) return false;
    auto const entry = bans.ends_ns.find(uid);
    return entry != bans.ends_ns.end() && now_ns < entry->second;
}

}  // namespace unbound
