/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/fragment.hpp"

#include <algorithm>
#include <utility>

namespace unbound {

std::vector<std::vector<std::byte>> fragmentPayload(std::span<std::byte const> payload,
                                                    std::uint32_t message_id) {
    std::vector<std::vector<std::byte>> out;
    if (payload.size() > k_max_message_bytes) return out;
    if (payload.size() <= k_max_whole_payload_bytes &&
        (payload.empty() || payload[0] != k_fragment_tag)) {
        out.emplace_back(payload.begin(), payload.end());
        return out;
    }
    std::size_t const n = (payload.size() + k_fragment_chunk_bytes - 1) / k_fragment_chunk_bytes;
    out.reserve(n);
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t const begin = i * k_fragment_chunk_bytes;
        std::size_t const end = std::min(payload.size(), begin + k_fragment_chunk_bytes);
        std::vector<std::byte> d;
        d.reserve(k_fragment_header_bytes + (end - begin));
        d.push_back(k_fragment_tag);
        for (unsigned b = 0; b < 4; ++b) {
            d.push_back(static_cast<std::byte>((message_id >> (8 * b)) & 0xFFU));
        }
        d.push_back(static_cast<std::byte>(i));
        d.push_back(static_cast<std::byte>(n));
        d.insert(d.end(), payload.begin() + static_cast<std::ptrdiff_t>(begin),
                 payload.begin() + static_cast<std::ptrdiff_t>(end));
        out.push_back(std::move(d));
    }
    return out;
}

std::optional<std::vector<std::byte>> FragmentAssembler::accept(
    std::span<std::byte const> datagram) {
    if (datagram.empty() || datagram[0] != k_fragment_tag) {
        return std::vector<std::byte>(datagram.begin(), datagram.end());
    }
    if (datagram.size() < k_fragment_header_bytes + 1) return std::nullopt;
    std::uint32_t id = 0;
    for (unsigned b = 0; b < 4; ++b) {
        id |= static_cast<std::uint32_t>(std::to_integer<std::uint8_t>(datagram[1 + b])) << (8 * b);
    }
    auto const index = std::to_integer<std::uint8_t>(datagram[5]);
    auto const count = std::to_integer<std::uint8_t>(datagram[6]);
    std::span<std::byte const> const chunk = datagram.subspan(k_fragment_header_bytes);
    if (count == 0 || count > k_max_fragments || index >= count ||
        chunk.size() > k_fragment_chunk_bytes) {
        return std::nullopt;
    }
    auto it = std::find_if(m_partials.begin(), m_partials.end(),
                           [id](Partial const& p) { return p.id == id; });
    if (it != m_partials.end() && it->count != count) {
        m_partials.erase(it);
        return std::nullopt;
    }
    if (it == m_partials.end()) {
        if (count == 1) return std::vector<std::byte>(chunk.begin(), chunk.end());
        if (m_partials.size() >= k_max_partial_messages) m_partials.erase(m_partials.begin());
        Partial fresh;
        fresh.id = id;
        fresh.count = count;
        fresh.chunks.resize(count);
        m_partials.push_back(std::move(fresh));
        it = m_partials.end() - 1;
    }
    if (it->chunks[index].has_value()) return std::nullopt;
    it->chunks[index] = std::vector<std::byte>(chunk.begin(), chunk.end());
    ++it->received;
    if (it->received < it->count) return std::nullopt;
    std::vector<std::byte> message;
    for (auto const& c : it->chunks) message.insert(message.end(), c->begin(), c->end());
    m_partials.erase(it);
    return message;
}

std::size_t FragmentAssembler::partialCount() const { return m_partials.size(); }

void FragmentAssembler::clear() { m_partials.clear(); }

}  // namespace unbound
