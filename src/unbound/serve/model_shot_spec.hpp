/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"

// One model shot of the configure page's model viewer: what to draw and from where. The panel
// posts it as text, the server hands it to the client's `--model-shot` mode as argv flags; both
// forms share one key set and one set of value rules:
//
//   key           value                                              default
//   suit          light | medium | heavy (suit::suitFromName)         medium
//   suit_model    capsule | body | mesh                              mesh
//   mesh_armor    true | false                                       true
//   gender        male | female (genderFromName)                     male
//   melee            a loadout token [a-z0-9_]+                      default
//   weapon_1..4      a loadout token [a-z0-9_]+                      default
//   arm_item         a loadout token [a-z0-9_]+                      default
//   grenade_chassis  a loadout token [a-z0-9_]+                      default
//   grenade_payload  a loadout token [a-z0-9_]+                      default
//   arm_weapon       a loadout token [a-z0-9_]+                      default
//   in_hand       default | melee | weapon_1..weapon_4 | arm         default
//   team          merc | core | deep                                 merc
//   flag          none | core | deep (carries that team's flag)      none
//   body_color    RRGGBB or #RRGGBB, hex digits of either case       FFFFFF
//   effect_color  RRGGBB or #RRGGBB                                  00FFFF
//   look_yaw      degrees, any finite decimal                        0
//   look_pitch    degrees, finite, in [-89, 89]                      0
//   camera_at     a,b,c finite decimals, mm in the body frame        0,3500,1600
//   look_at       a,b,c finite decimals, mm in the body frame        0,0,1500
//   settle_ms     integer in [0, 5000], a multiple of 10             1000
//
// Integers are plain decimal digits with an optional leading '-' and nothing else; decimals are
// what std::from_chars accepts in general format (no leading '+', no surrounding text). The body
// frame is (right, forward, up) with its origin at the model's feet and forward along the
// model's view yaw. The default camera frames the tallest suit with an overhead arm item or a
// carried flag (pole top a few metres up) with a margin above it.
//
// The loadout tokens are the `loadouts` config domain's per-loadout tokens, checked here only for
// their syntax (non-empty, lowercase letters, digits and '_'); `default` stands for the suit
// default loadout's own token for that field. What a token means (and how an unknown one is
// repaired) is the game's loadout mapping, applied when the shot's world is built.
namespace unbound {

/// \brief The slot a model shot holds in hand (the spec's `in_hand`).
enum class ModelInHand : U8 {
    k_default,  ///< the loadout's default spawn slot
    k_melee,
    k_weapon_1,
    k_weapon_2,
    k_weapon_3,
    k_weapon_4,
    k_arm,
};

/// \brief The loadout token keys in table order: `ModelShotSpec::loadout_tokens[i]` is the value
///   of `k_model_loadout_keys[i]`.
inline constexpr std::array<std::string_view, 9> k_model_loadout_keys{
    "melee",    "weapon_1",        "weapon_2",        "weapon_3",  "weapon_4",
    "arm_item", "grenade_chassis", "grenade_payload", "arm_weapon"};

/// \brief One model shot: what to draw and from where (the key table above).
struct ModelShotSpec {
    suit::SuitType suit = suit::SuitType::k_medium;
    std::string suit_model = "mesh";  ///< "capsule" | "body" | "mesh"
    bool mesh_armor = true;
    Gender gender = Gender::k_male;  ///< the body the suit is drawn with
    /// The values of `k_model_loadout_keys`, in that order; "default" unless given.
    std::array<std::string, 9> loadout_tokens{"default", "default", "default", "default", "default",
                                              "default", "default", "default", "default"};
    ModelInHand in_hand = ModelInHand::k_default;
    U8 team = 0;        ///< 0 MERC, 1 CORE, 2 DEEP (parsed from merc | core | deep)
    int flag_team = 0;  ///< 0 no flag, 1 CORE, 2 DEEP (parsed from none | core | deep)
    std::array<int, 3> body_color{255, 255, 255};
    std::array<int, 3> effect_color{0, 255, 255};
    double look_yaw_deg = 0.0;
    double look_pitch_deg = 0.0;                           ///< [-89, 89]
    std::array<double, 3> camera_at{0.0, 3500.0, 1600.0};  ///< body frame (right, forward, up) mm
    std::array<double, 3> look_at{0.0, 0.0, 1500.0};       ///< body frame (right, forward, up) mm
    int settle_ms = 1000;                                  ///< [0, 5000], multiple of 10

    friend bool operator==(ModelShotSpec const&, ModelShotSpec const&) = default;
};

/// \brief Parses the panel's request body: `key = value` lines (keys and values per the key
///   table), lines whose first non-blank character is `#` and blank lines ignored, whitespace
///   around key and value trimmed, keys in any order, a missing key keeps its default.
/// \detail Lines split on '\n' (a trailing '\r' counts as whitespace). The first bad line
///   (1-based) yields "line <n>: expected key = value" (no '=' or an empty key), "line <n>:
///   unknown key '<k>'" or "line <n>: invalid <key> '<v>'" (v trimmed); a key given a second
///   time yields "duplicate key '<k>'"; after all lines parse, "camera_at and look_at coincide"
///   when the two points are less than 1 mm apart (Euclidean). Errors are checked line by line in
///   order, so the first offending line decides.
[[nodiscard]] std::variant<ModelShotSpec, std::string> parseModelShotText(std::string_view text);

/// \brief The child's argv for `spec`: `--<key>` followed by its value for every key in table
///   order (23 keys, 46 tokens), values printed so parseModelShotArgs returns an equal spec.
/// \detail suit and suit_model as their words, mesh_armor "true"/"false", gender as its
///   genderName, loadout tokens as stored, in_hand as its word, team as its team word (merc | core
///   | deep), flag as its flag word (none | core | deep), integers in decimal, colours as uppercase
///   RRGGBB without '#', doubles with `%.17g`, points as three `%.17g` values joined by ','. Never
///   contains `--out`.
/// \pre `spec.team` and `spec.flag_team` are in [0, 2], `spec.in_hand` and `spec.gender` are named
///   enumerators (the parsers only produce such specs); anything else is undefined.
[[nodiscard]] std::vector<std::string> modelShotArgs(ModelShotSpec const& spec);

/// \brief Parses `--<key> <value>` pairs (the same keys and value rules as parseModelShotText),
///   plus the required `--out <path>` (any non-empty token), returned beside the spec; flags in
///   any order, a missing key keeps its default.
/// \detail The token after a flag is always its value. Errors, the first offending token
///   deciding: "unknown flag '<f>'" for a token that is not `--<key>` or `--out`, "missing value
///   for '<f>'" when a flag is the last token, "invalid <key> '<v>'" (for `--out`: "invalid out
///   ''" when its value is empty), "duplicate flag '<f>'" for a flag given twice; then "--out is
///   required" when no `--out` was given, then "camera_at and look_at coincide" (less than 1 mm
///   apart).
[[nodiscard]] std::variant<std::pair<ModelShotSpec, std::string>, std::string> parseModelShotArgs(
    std::vector<std::string> const& args);

}  // namespace unbound
