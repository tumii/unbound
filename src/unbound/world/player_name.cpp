/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/player_name.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace unbound {

namespace {

/// \brief One well-formed UTF-8 sequence: the character it encodes and its length in bytes.
struct Utf8Character {
    std::uint32_t code_point = 0;
    std::size_t length = 0;
};

/// \brief The well-formed UTF-8 sequence `bytes` starts with; empty when it starts with none.
/// \pre !bytes.empty().
std::optional<Utf8Character> leadingCharacter(std::string_view bytes) {
    auto const byte_at = [&](std::size_t index) {
        return static_cast<std::uint32_t>(static_cast<unsigned char>(bytes[index]));
    };
    std::uint32_t const lead = byte_at(0);
    if (lead < 0x80U) return Utf8Character{lead, 1};
    Utf8Character character;
    std::uint32_t smallest = 0;
    if ((lead & 0xE0U) == 0xC0U) {
        character = {lead & 0x1FU, 2};
        smallest = 0x80U;
    } else if ((lead & 0xF0U) == 0xE0U) {
        character = {lead & 0x0FU, 3};
        smallest = 0x800U;
    } else if ((lead & 0xF8U) == 0xF0U) {
        character = {lead & 0x07U, 4};
        smallest = 0x10000U;
    } else {
        return std::nullopt;
    }
    if (bytes.size() < character.length) return std::nullopt;
    for (std::size_t index = 1; index < character.length; ++index) {
        if ((byte_at(index) & 0xC0U) != 0x80U) return std::nullopt;
        character.code_point = (character.code_point << 6U) | (byte_at(index) & 0x3FU);
    }
    bool const surrogate = character.code_point >= 0xD800U && character.code_point <= 0xDFFFU;
    if (character.code_point < smallest || character.code_point > 0x10FFFFU || surrogate) {
        return std::nullopt;
    }
    return character;
}

/// \brief Whether `code_point` is neither a control, a line break nor an invisible or direction
///   character (the groups cleanPlayerName lists).
bool isShown(std::uint32_t code_point) {
    auto const within = [code_point](std::uint32_t first, std::uint32_t last) {
        return code_point >= first && code_point <= last;
    };
    return !(within(0x0000U, 0x001FU) || within(0x007FU, 0x009FU) || within(0x2028U, 0x2029U) ||
             code_point == 0x00ADU || code_point == 0x061CU || within(0x200BU, 0x200FU) ||
             within(0x202AU, 0x202EU) || within(0x2060U, 0x206FU) || code_point == 0xFEFFU);
}

/// \todo ISSUE 26-12-22-48 A name of unusual blank characters passes as visible
/// \brief Whether `code_point` is a space a name must not consist of alone.
bool isSpace(std::uint32_t code_point) {
    return code_point == 0x0020U || code_point == 0x00A0U || code_point == 0x3000U;
}

}  // namespace

std::string cleanPlayerName(std::string_view raw, std::size_t max_bytes) {
    std::string out;
    if (raw.empty()) return out;
    out.reserve(std::min(raw.size(), max_bytes));
    bool visible = false;
    std::size_t at = 0;
    while (at < raw.size()) {
        std::optional<Utf8Character> const character = leadingCharacter(raw.substr(at));
        if (!character) {
            ++at;
            continue;
        }
        if (isShown(character->code_point)) {
            if (out.size() + character->length > max_bytes) break;
            out.append(raw.substr(at, character->length));
            visible = visible || !isSpace(character->code_point);
        }
        at += character->length;
    }
    if (!visible) out = k_invalid_player_name;
    return out;
}

}  // namespace unbound
