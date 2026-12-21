/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/json_text.hpp"

#include <string>

namespace unbound {

std::string jsonString(std::string const& s) {
    std::string out = "\"";
    for (char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    constexpr char k_hex_digits[] = "0123456789abcdef";
                    out += "\\u00";
                    out += k_hex_digits[(static_cast<unsigned char>(c) >> 4) & 0xF];
                    out += k_hex_digits[static_cast<unsigned char>(c) & 0xF];
                } else {
                    out += c;
                }
        }
    }
    out += "\"";
    return out;
}

}  // namespace unbound
