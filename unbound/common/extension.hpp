/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>        // for array
#include <cstddef>      // for size_t
#include <type_traits>  // for remove_cvref_t

#include "unbound/common/enum.hpp"               // for toUnderlying
#include "unbound/common/fundamental_types.hpp"  // for U8

namespace unbound {
inline namespace common {

/// @brief One row of a sparse extension table: the extension \p Ext of the entity \p key
template <typename Key, typename Ext>
struct ExtensionEntry {
    Key key;
    Ext value;
};

/// @brief Registers the sparse table holding extension \p Ext
/// @details specialize with <tt>static constexpr auto const& k_entries = k_my_table;</tt>, where
///          the table is a <tt>std::array</tt> of \ref ExtensionEntry; the key enum must have a
///          \c k_count sentinel
template <typename Ext>
struct ExtensionTable;

/// @brief \p Ext is an extension with a registered table
template <typename Ext>
concept Extension = requires { ExtensionTable<Ext>::k_entries; };

namespace extension_detail {

inline constexpr U8 k_no_extension_row = 0xFF;

template <Extension Ext>
using ExtensionKey = std::remove_cvref_t<decltype(ExtensionTable<Ext>::k_entries[0].key)>;

/// @brief dense key -> row index map of the sparse table of \p Ext; a key listed twice does not
///        compile
template <Extension Ext>
consteval auto makeExtensionIndex() {
    constexpr auto const& k_entries = ExtensionTable<Ext>::k_entries;
    static_assert(k_entries.size() < k_no_extension_row, "extension table too large for U8 index");
    std::array<U8, toUnderlying(ExtensionKey<Ext>::k_count)> index{};
    index.fill(k_no_extension_row);
    for (std::size_t i = 0; i < k_entries.size(); ++i) {
        auto& slot = index[toUnderlying(k_entries[i].key)];
        if (slot != k_no_extension_row) {
            throw "key listed twice in an extension table";  // compile error in consteval
        }
        slot = static_cast<U8>(i);
    }
    return index;
}

template <Extension Ext>
inline constexpr auto k_extension_index = makeExtensionIndex<Ext>();

}  // namespace extension_detail

/// @brief The extension \p Ext of \p key, or \c nullptr if \p key has none
/// @details one indexed load; folds to a constant for a constant \p key
template <Extension Ext>
[[nodiscard]] constexpr Ext const* extension(extension_detail::ExtensionKey<Ext> key) {
    U8 const row = extension_detail::k_extension_index<Ext>[toUnderlying(key)];
    return row == extension_detail::k_no_extension_row ? nullptr
                                                       : &ExtensionTable<Ext>::k_entries[row].value;
}

/// @brief Whether \p key has the extension \p Ext
template <Extension Ext>
[[nodiscard]] constexpr bool hasExtension(extension_detail::ExtensionKey<Ext> key) {
    return extension<Ext>(key) != nullptr;
}

}  // namespace common
}  // namespace unbound
