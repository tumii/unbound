/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat.hpp"

namespace unbound {

std::string sanitizeChatText(std::string_view raw) {
    std::string out;
    out.reserve(raw.size() < k_max_chat_text_bytes ? raw.size() : k_max_chat_text_bytes);
    for (char const c : raw) {
        auto const byte = static_cast<unsigned char>(c);
        // control bytes never survive
        if (byte < 0x20U || byte == 0x7FU) continue;
        if (out.size() == k_max_chat_text_bytes) break;
        out.push_back(c);
    }
    return out;
}

}  // namespace unbound
