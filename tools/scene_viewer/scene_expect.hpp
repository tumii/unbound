/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// Expectations a scene script states about its own scene_trace run, and their check.
//
// Lines. In the scene file, a line that starts (column 0) with `# expect:` or `# expect[<tag>]:`
// (`<tag>` is [a-z0-9_]+) followed by one space holds one expectation, the rest of the line. Any
// other line is ignored (`# Expect ...`, `#expect:`, ` # expect:`, `# expected ...` included). A
// line that starts with `# expect[` but has a malformed tag is a parse error.
//
// Records. The trace (appendTrace, scene_runner.hpp) is read as records: each `tick <ns>` line
// opens a record at time ns / 1'000'000 ms; the lines up to the next `tick` belong to it. Record
// times are 10, 20, ... ms. `start` is the first record's time, `end` the last one's. An event line
// happens at its record's time. Lines before the first `tick` and lines with another first word
// are ignored.
//
// clang-format off
// Subjects and fields (positional fields of appendTrace's lines, named). A subject is written with
// its number attached: `agent<id>` (the agent line's id), `deployable<id>` (the deployable line's
// id), `flag<index>` (the flag line's first field, its index). Token fields (marked T) hold a word,
// all others a number.
//   agent:      team x y z vx vy vz armor shield energy slot weapon(T) items_ready arm_item(T)
//               skiing ski_locked ski_lock_assisting ski_preparing axis_x axis_y axis_z, and the
//               derived speed = sqrt(vx² + vy² + vz²), hspeed = sqrt(vx² + vy²)
//   deployable: owner kind(T) x y z hitpoints armed
//   flag:       team phase(T) holder x y z
// Events, `<kind>` then its fields in trace order:
//   damage:               source_owner target_agent amount source(T)
//   death:                killer victim
//   fire:                 owner projectile_id weapon(T)
//   explosion:            owner projectile_id weapon(T) x y z
//   despawn:              owner projectile_id weapon(T)
//   melee:                owner
//   deployable_damage:    source_owner deployable_id amount
//   deployable_destroyed: killer deployable_id
//   flag:                 kind(T) agent flag_team agent_team zone (-1 for a flag without a zone)
//   buckler_block:        source_owner target_agent absorbed weapon(T) x y z dropped
// Units are the trace's: mm, mm/s, ms (times), plain counts and 0/1.
//
// Grammar (whitespace between tokens is free; keywords lowercase):
//   expectation := relation | ("always" | "never" | "ever") relation "during" window
//   relation    := expr cmp expr | expr "in" "[" expr "," expr "]"        (inclusive band)
//   cmp         := "<" | "<=" | ">" | ">=" | "==" | "!="
//   expr        := term { ("+" | "-") term }
//   term        := unary { ("*" | "/") unary }
//   unary       := "-" unary | primary
//   primary     := number | "(" expr ")" | sample | aggregate | word
//   number      := digits ["." digits] [unit]       (unit attached, no space; a "." must be
//                                                    followed by a digit, so 4000..4100 is a
//                                                    window)
//   unit        := "mm" | "m" (×1000) | "mm/s" | "m/s" (×1000) | "km/h" (×1000/3.6)
//                | "ms" | "s" (×1000) | "%" (×0.01)  (longest match; no dimension check)
//   sample      := subject "." field ["@" time]     ("@" is required outside a quantified relation
//                                                    and outside first/last; inside them a sample
//                                                    without "@" reads the record being tested;
//                                                    the `subject.field` and `event.field` inside
//                                                    min/max/sum take no "@")
//   aggregate   := ("min" | "max") "(" subject "." field "during" window ")"
//                | "count" "(" event "during" window ")"
//                | ("sum" | "min" | "max") "(" event "." field "during" window ")"
//                | ("first" | "last") "(" (event | relation) "during" window ")"
//   event       := kind ["[" filter {"," filter} "]"]
//   filter      := field "=" value
//   window      := time ".." time
//   time        := number (bare, "ms" or "s") | "start" | "end"
//   word        := [a-z_][a-z0-9_]* that is no keyword (a token literal)
// clang-format on
// Inside first/last, an event kind name as the first token starts an event; anything else a
// relation. Keywords: always never ever during in min max count sum first last start end. A filter
// value is a word or a number (an optional leading "-" included), compared by its text as written.
//
// Static rules (parse errors): an unknown subject kind, field, event kind or filter field; a token
// field in arithmetic, in min/max/sum or with < <= > >=; a token compared with a number; a word
// compared with a word; a word anywhere but as an operand of == or != against a token field; a time
// that is not a whole multiple of 10 ms after its unit, or with a unit other than ms or s; a number
// with an unknown unit or with a letter right after its unit; a sample without "@" where "@" is
// required; a window whose two numeric ends are in the wrong order; anything left after the
// expectation. A token field in a band (`in [...]`) is a parse error too.
//
// Values. Numbers are doubles. A value can be absent: a sample of a subject missing from its
// record, min/max over no record or no event, first/last with no match, a division by zero;
// arithmetic with an absent operand is absent. count and sum over nothing are 0. first/last give
// the matching record's time in ms. A filter matches when the event's field text equals the value
// text exactly. A token field compares as text, with a word or with another token field (== and
// != only). A numeric field whose text is not a number reads as
// absent.
//
// Truth. A relation with an absent operand is false. `always R during W` holds when R holds at
// every record of W, `never` when it holds at none, `ever` when it holds at one at least. A window
// selects the records whose time t satisfies a <= t <= b (`start`/`end` resolved first).
namespace unbound::tools {

/// \brief scene_trace's own two flags, split off its argv before `parseSceneArgs` sees the rest.
struct ExpectArgs {
    /// `--expect <path>`; empty when not given.
    std::string path;
    /// `--expect-tag <tag>`; empty when not given.
    std::string tag;
    /// Every other argument, in its original order.
    std::vector<std::string_view> rest;
};

/// \brief Removes `--expect <path>` and `--expect-tag <tag>` (each anywhere, in any order) from
///   `args`.
/// \detail The argument after a flag is its value whatever it looks like. Errors, as the returned
///   string: a flag as the last argument `"'--expect' needs a value"` / `"'--expect-tag' needs a
///   value"`; a flag given twice `"--expect given twice"` / `"--expect-tag given twice"`; a tag
///   that is not [a-z0-9_]+ `"invalid --expect-tag '<v>'"`; `--expect-tag` without `--expect`
///   `"--expect-tag needs --expect"`. When several apply, the first one met scanning `args` from
///   the front wins; the last two are checked after the scan. Pure.
/// \pre None; every input either splits or returns an error.
[[nodiscard]] std::variant<ExpectArgs, std::string> splitExpectArgs(
    std::vector<std::string_view> const& args);

/// \brief Where and why parsing an expectation file failed.
struct ExpectParseError {
    /// 1-based line of the file; 0 for a whole-file error.
    int line = 0;
    std::string message;
};

struct ExpectResult;

/// \brief The parsed expectations of one file that apply to one run, in file order.
/// \detail Opaque; its representation is scene_expect.cpp's.
class ExpectationSet {
   public:
    /// \brief How many expectations apply to the run (at least one for a parsed set).
    [[nodiscard]] std::size_t size() const;

   private:
    struct Line {
        int number = 0;
        std::string text;
    };
    std::vector<Line> m_lines;

    friend std::variant<ExpectationSet, ExpectParseError> parseExpectations(
        std::string_view file_text, std::string_view tag);
    friend std::vector<ExpectResult> evaluateExpectations(ExpectationSet const& set,
                                                          std::string_view trace);
};

/// \brief Parses every expectation line of `file_text` and keeps the ones that apply to a run with
///   `tag` (empty: no tag): untagged lines always, lines tagged `tag` when `tag` is not empty.
/// \detail Every expectation line is parsed, applicable or not; the first error in file order is
///   returned with its line. Whole-file errors (line 0): without a tag and no untagged line
///   `"no '# expect:' line"`; with a tag and no line tagged with it `"no '# expect[<tag>]:' line"`.
///   An expectation's text is the line after the `: ` with trailing whitespace removed. Lines are
///   split at `\n`; a trailing `\r` counts as whitespace. Pure.
/// \pre `tag` is empty or [a-z0-9_]+ (splitExpectArgs guarantees it).
[[nodiscard]] std::variant<ExpectationSet, ExpectParseError> parseExpectations(
    std::string_view file_text, std::string_view tag);

/// \brief The outcome of one expectation.
enum class ExpectVerdict : std::uint8_t {
    k_pass,
    /// The relation or quantifier does not hold on the trace.
    k_fail,
    /// The expectation cannot be evaluated on this trace: a sample time with no record, a window
    /// selecting no record, `start` after `end` in a window, an empty trace.
    k_error,
};

/// \brief One evaluated expectation.
struct ExpectResult {
    /// 1-based line in the file.
    int line = 0;
    /// The expectation text as parsed.
    std::string text;
    ExpectVerdict verdict = ExpectVerdict::k_pass;
    /// Empty for a pass; for a fail or an error a non-empty human-readable reason (the compared
    /// values, the first offending record's time, or which operand was absent).
    std::string detail;
};

/// \brief Evaluates `set` on `trace` (appendTrace's text): one result per expectation, in file
///   order.
/// \detail Semantics as in the file comment. An expectation that meets an error anywhere in its
///   evaluation is `k_error`, whatever the rest would give. Pure.
/// \pre `trace` is appendTrace output (or hand-built in its format); field counts per line as
///   listed in the file comment.
[[nodiscard]] std::vector<ExpectResult> evaluateExpectations(ExpectationSet const& set,
                                                             std::string_view trace);

/// \brief The report line scene_trace prints on stderr for `result`, without a newline:
///   `scene_trace: <path>:<line>: pass: <text>`, `scene_trace: <path>:<line>: FAIL: <text>
///   (<detail>)` or `scene_trace: <path>:<line>: ERROR: <text> (<detail>)`. Pure.
[[nodiscard]] std::string formatExpectResult(std::string_view path, ExpectResult const& result);

}  // namespace unbound::tools
