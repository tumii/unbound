/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/chat_line_rated.hpp"

#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"

namespace unbound {

bool chatLineRated(std::string_view raw) { return !isChatCommand(sanitizeChatText(raw)); }

}  // namespace unbound
