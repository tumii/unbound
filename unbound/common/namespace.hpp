#pragma once

/// @brief namespace for the project \c unbound
/// @details every header is situated in a package with a sub-namespace and homonymous directory,
/// e.g.:
///     a package <tt>physics</tt> would live in the
///     namespace <tt>unbound::physics::</tt> and its headers would be
///     included as <tt>#include <unbound/physics/header_name.hpp></tt>
namespace unbound {
/// @brief namespace for common types usable by ALL subpackages
/// @details note that this is an INLINE namespace, meaning it does not have to be typed out
inline namespace common {}
}  // namespace unbound