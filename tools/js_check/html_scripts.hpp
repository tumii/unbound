/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace unbound::tools {

/// \brief How a page script is compiled.
enum class ScriptKind {
    k_classic,  ///< a classic script (no type, empty type, text/javascript, application/javascript)
    k_module,   ///< type="module"
    k_json,     ///< type="application/json" or "importmap": parsed as JSON
};

/// \brief One inline script of an HTML document.
struct PageScript {
    ScriptKind kind = ScriptKind::k_classic;
    /// The 1-based line on which the body starts: the line of the opening tag's closing `>`.
    std::size_t first_line = 1;
    /// The body: everything between the opening tag's `>` and the next `</script`, verbatim.
    std::string text;
};

/// \brief The inline scripts of `html`, in document order.
/// \detail An opening tag is `<script` (ASCII case-insensitive) followed by `>` or whitespace
///   (`<scripts` is not one); it ends at the next `>`. Its body runs to the next `</script`
///   (case-insensitive) or the end of the input. Attribute names and values are compared
///   lower-cased; a value may be double-quoted, single-quoted or bare. A tag with a `src`
///   attribute (a whole word, so `data-src` does not count) is skipped. Its `type` decides the
///   kind (see ScriptKind); any other type is skipped. HTML comments are not recognised: a
///   `<script` inside `<!-- -->` counts. Never throws for any input; an empty or script-free
///   input gives an empty vector.
[[nodiscard]] std::vector<PageScript> inlineScripts(std::string_view html);

}  // namespace unbound::tools
