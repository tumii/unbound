/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_expect.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace unbound::tools {

namespace {

/// \brief Whether `text` is non-empty and only [a-z0-9_].
[[nodiscard]] bool isTag(std::string_view text) {
    if (text.empty()) return false;
    return std::ranges::all_of(
        text, [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; });
}

/// \brief Whether `c` is an ASCII letter.
[[nodiscard]] bool isLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

/// \brief Whether `c` is an ASCII digit.
[[nodiscard]] bool isDigit(char c) { return c >= '0' && c <= '9'; }

/// \brief Whether `c` may start a word ([a-z_]).
[[nodiscard]] bool isWordStart(char c) { return (c >= 'a' && c <= 'z') || c == '_'; }

/// \brief Whether `c` may continue a word ([a-z0-9_]).
[[nodiscard]] bool isWordChar(char c) { return isWordStart(c) || isDigit(c); }

/// \brief Formats `value` with up to twelve significant digits, no trailing zeros.
[[nodiscard]] std::string formatNumber(double value) {
    std::array<char, 64> buffer{};
    auto const [end, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                         std::chars_format::general, 12);
    if (ec != std::errc{}) return "?";
    return {buffer.data(), end};
}

// ---- lexer ----------------------------------------------------------------------------------

enum class TokKind : std::uint8_t { k_number, k_word, k_punct, k_end };

struct Token {
    TokKind kind = TokKind::k_end;
    std::string text;
    double value = 0.0;
    std::string unit;
    std::size_t pos = 0;
};

struct UnitScale {
    std::string_view name;
    double multiplier;
    double divisor;
};

constexpr std::array<UnitScale, 8> k_units{{
    {.name = "mm/s", .multiplier = 1.0, .divisor = 1.0},
    {.name = "km/h", .multiplier = 10000.0, .divisor = 36.0},
    {.name = "m/s", .multiplier = 1000.0, .divisor = 1.0},
    {.name = "mm", .multiplier = 1.0, .divisor = 1.0},
    {.name = "ms", .multiplier = 1.0, .divisor = 1.0},
    {.name = "m", .multiplier = 1000.0, .divisor = 1.0},
    {.name = "s", .multiplier = 1000.0, .divisor = 1.0},
    {.name = "%", .multiplier = 1.0, .divisor = 100.0},
}};

/// \brief Splits `text` into tokens; an error message on a malformed number or a stray character.
/// \detail Units are matched longest first (`k_units` is ordered so); two-character punctuation
///   (`<=`, `>=`, `==`, `!=`, `..`) is matched before one-character.
[[nodiscard]] std::variant<std::vector<Token>, std::string> lex(std::string_view text) {
    std::vector<Token> tokens;
    std::size_t i = 0;
    while (i < text.size()) {
        char const c = text[i];
        if (c == ' ' || c == '\t') {
            ++i;
            continue;
        }
        Token token;
        token.pos = i;
        if (isDigit(c)) {
            std::size_t j = i;
            while (j < text.size() && isDigit(text[j])) ++j;
            if (j + 1 < text.size() && text[j] == '.' && isDigit(text[j + 1])) {
                ++j;
                while (j < text.size() && isDigit(text[j])) ++j;
            }
            std::string const digits(text.substr(i, j - i));
            double value = 0.0;
            std::from_chars(digits.data(), digits.data() + digits.size(), value);
            std::size_t k = j;
            if (k < text.size() && (isLetter(text[k]) || text[k] == '%')) {
                std::optional<UnitScale> found;
                for (UnitScale const& unit : k_units) {
                    if (text.substr(k).starts_with(unit.name)) {
                        found = unit;
                        break;
                    }
                }
                std::size_t unit_end = k;
                while (unit_end < text.size() && (isLetter(text[unit_end]) ||
                                                  text[unit_end] == '/' || text[unit_end] == '%')) {
                    ++unit_end;
                }
                if (!found.has_value()) {
                    return "unknown unit '" + std::string(text.substr(k, unit_end - k)) + "'";
                }
                k += found->name.size();
                if (k < text.size() && isLetter(text[k])) {
                    return "letter after the unit of '" +
                           std::string(text.substr(i, unit_end - i)) + "'";
                }
                token.unit = std::string(found->name);
                value = value * found->multiplier / found->divisor;
            }
            token.kind = TokKind::k_number;
            token.value = value;
            token.text = std::string(text.substr(i, k - i));
            tokens.push_back(std::move(token));
            i = k;
            continue;
        }
        if (isWordStart(c)) {
            std::size_t j = i;
            while (j < text.size() && isWordChar(text[j])) ++j;
            token.kind = TokKind::k_word;
            token.text = std::string(text.substr(i, j - i));
            tokens.push_back(std::move(token));
            i = j;
            continue;
        }
        static constexpr std::array<std::string_view, 5> k_two{"<=", ">=", "==", "!=", ".."};
        static constexpr std::string_view k_one = "<>()[],.@=+-*/";
        std::string_view const rest = text.substr(i);
        bool matched = false;
        for (std::string_view const two : k_two) {
            if (rest.starts_with(two)) {
                token.kind = TokKind::k_punct;
                token.text = std::string(two);
                tokens.push_back(std::move(token));
                i += 2;
                matched = true;
                break;
            }
        }
        if (matched) continue;
        if (k_one.find(c) != std::string_view::npos) {
            token.kind = TokKind::k_punct;
            token.text = std::string(1, c);
            tokens.push_back(std::move(token));
            ++i;
            continue;
        }
        return "unexpected character '" + std::string(1, c) + "'";
    }
    Token end;
    end.pos = text.size();
    tokens.push_back(std::move(end));
    return tokens;
}

// ---- schema ---------------------------------------------------------------------------------

struct FieldDef {
    std::string_view name;
    bool token;
};

enum class SubjectKind : std::uint8_t { k_agent, k_deployable, k_flag };

constexpr int k_field_speed = -1;
constexpr int k_field_hspeed = -2;

constexpr std::array<FieldDef, 21> k_agent_fields{{
    {.name = "team", .token = false},
    {.name = "x", .token = false},
    {.name = "y", .token = false},
    {.name = "z", .token = false},
    {.name = "vx", .token = false},
    {.name = "vy", .token = false},
    {.name = "vz", .token = false},
    {.name = "armor", .token = false},
    {.name = "shield", .token = false},
    {.name = "energy", .token = false},
    {.name = "slot", .token = false},
    {.name = "weapon", .token = true},
    {.name = "items_ready", .token = false},
    {.name = "arm_item", .token = true},
    {.name = "skiing", .token = false},
    {.name = "ski_locked", .token = false},
    {.name = "ski_lock_assisting", .token = false},
    {.name = "ski_preparing", .token = false},
    {.name = "axis_x", .token = false},
    {.name = "axis_y", .token = false},
    {.name = "axis_z", .token = false},
}};

constexpr std::array<FieldDef, 7> k_deployable_fields{{
    {.name = "owner", .token = false},
    {.name = "kind", .token = true},
    {.name = "x", .token = false},
    {.name = "y", .token = false},
    {.name = "z", .token = false},
    {.name = "hitpoints", .token = false},
    {.name = "armed", .token = false},
}};

constexpr std::array<FieldDef, 6> k_flag_fields{{
    {.name = "team", .token = false},
    {.name = "phase", .token = true},
    {.name = "holder", .token = false},
    {.name = "x", .token = false},
    {.name = "y", .token = false},
    {.name = "z", .token = false},
}};

struct EventDef {
    std::string_view kind;
    std::vector<FieldDef> fields;
};

/// \brief The event kinds of appendTrace and their fields in trace order.
[[nodiscard]] std::vector<EventDef> const& eventDefs() {
    static std::vector<EventDef> const k_defs{
        {.kind = "damage",
         .fields = {{"source_owner", false},
                    {"target_agent", false},
                    {"amount", false},
                    {"source", true}}},
        {.kind = "death", .fields = {{"killer", false}, {"victim", false}}},
        {.kind = "fire", .fields = {{"owner", false}, {"projectile_id", false}, {"weapon", true}}},
        {.kind = "explosion",
         .fields = {{"owner", false},
                    {"projectile_id", false},
                    {"weapon", true},
                    {"x", false},
                    {"y", false},
                    {"z", false}}},
        {.kind = "despawn",
         .fields = {{"owner", false}, {"projectile_id", false}, {"weapon", true}}},
        {.kind = "melee", .fields = {{"owner", false}}},
        {.kind = "deployable_damage",
         .fields = {{"source_owner", false}, {"deployable_id", false}, {"amount", false}}},
        {.kind = "deployable_destroyed", .fields = {{"killer", false}, {"deployable_id", false}}},
        {.kind = "flag",
         .fields = {{"kind", true},
                    {"agent", false},
                    {"flag_team", false},
                    {"agent_team", false},
                    {"zone", false}}},
        {.kind = "buckler_block",
         .fields = {{"source_owner", false},
                    {"target_agent", false},
                    {"absorbed", false},
                    {"weapon", true},
                    {"x", false},
                    {"y", false},
                    {"z", false},
                    {"dropped", false}}},
    };
    return k_defs;
}

/// \brief The index of event kind `name` in eventDefs(), or nullopt.
[[nodiscard]] std::optional<std::size_t> findEventKind(std::string_view name) {
    std::vector<EventDef> const& defs = eventDefs();
    for (std::size_t i = 0; i < defs.size(); ++i) {
        if (defs[i].kind == name) return i;
    }
    return std::nullopt;
}

/// \brief The fields of subject kind `kind`.
[[nodiscard]] std::vector<FieldDef> subjectFields(SubjectKind kind) {
    switch (kind) {
        case SubjectKind::k_agent:
            return {k_agent_fields.begin(), k_agent_fields.end()};
        case SubjectKind::k_deployable:
            return {k_deployable_fields.begin(), k_deployable_fields.end()};
        case SubjectKind::k_flag:
            return {k_flag_fields.begin(), k_flag_fields.end()};
    }
    return {};
}

/// \brief The index of `name` in `fields`, or nullopt.
[[nodiscard]] std::optional<int> findField(std::vector<FieldDef> const& fields,
                                           std::string_view name) {
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (fields[i].name == name) return static_cast<int>(i);
    }
    return std::nullopt;
}

/// \brief Whether `word` is a keyword of the grammar.
[[nodiscard]] bool isKeyword(std::string_view word) {
    static constexpr std::array<std::string_view, 13> k_keywords{
        "always", "never", "ever",  "during", "in",    "min", "max",
        "count",  "sum",   "first", "last",   "start", "end"};
    return std::ranges::find(k_keywords, word) != k_keywords.end();
}

// ---- tree -----------------------------------------------------------------------------------

enum class ValueType : std::uint8_t { k_number, k_token, k_word };

struct TimeRef {
    enum class Anchor : std::uint8_t { k_start, k_end, k_ms };
    Anchor anchor = Anchor::k_ms;
    std::int64_t ms = 0;
};

struct Window {
    TimeRef from;
    TimeRef to;
};

struct Sample {
    SubjectKind subject = SubjectKind::k_agent;
    std::string id;
    std::string name;
    int field = 0;
    std::optional<TimeRef> at;
};

struct EventSel {
    std::size_t kind = 0;
    std::vector<std::pair<std::size_t, std::string>> filters;
};

struct Relation;
struct Expr;

enum class AggOp : std::uint8_t { k_min, k_max, k_count, k_sum, k_first, k_last };

struct Aggregate {
    AggOp op = AggOp::k_count;
    std::optional<Sample> sample;
    std::optional<EventSel> event;
    std::optional<std::size_t> event_field;
    std::unique_ptr<Relation> relation;
    Window window;
};

struct NumberLit {
    double value = 0.0;
};

struct WordLit {
    std::string text;
};

struct Binary {
    char op = '+';
    std::unique_ptr<Expr> lhs;
    std::unique_ptr<Expr> rhs;
};

struct Negate {
    std::unique_ptr<Expr> operand;
};

struct Expr {
    std::variant<NumberLit, WordLit, Sample, Aggregate, Binary, Negate> node;
    ValueType type = ValueType::k_number;
};

enum class Cmp : std::uint8_t { k_lt, k_le, k_gt, k_ge, k_eq, k_ne, k_band };

struct Relation {
    Cmp cmp = Cmp::k_eq;
    std::unique_ptr<Expr> lhs;
    std::unique_ptr<Expr> rhs;
    std::unique_ptr<Expr> high;
};

enum class Quantifier : std::uint8_t { k_none, k_always, k_never, k_ever };

struct Expectation {
    Quantifier quantifier = Quantifier::k_none;
    Relation relation;
    std::optional<Window> window;
};

// ---- parser ---------------------------------------------------------------------------------

/// \brief Recursive-descent parser over one expectation's tokens; the first error wins.
class Parser {
   public:
    /// \brief A parser over `tokens` (lex output, ending in k_end).
    explicit Parser(std::vector<Token> tokens) : m_tokens(std::move(tokens)) {}

    /// \brief Parses the whole expectation; nullopt with error() set on failure.
    [[nodiscard]] std::optional<Expectation> parseExpectation() {
        Expectation result;
        Token const& head = peek();
        if (head.kind == TokKind::k_word &&
            (head.text == "always" || head.text == "never" || head.text == "ever")) {
            result.quantifier = head.text == "always"  ? Quantifier::k_always
                                : head.text == "never" ? Quantifier::k_never
                                                       : Quantifier::k_ever;
            advance();
            ++m_record_depth;
            std::optional<Relation> relation = parseRelation();
            --m_record_depth;
            if (!relation.has_value()) return std::nullopt;
            result.relation = std::move(*relation);
            if (!expectWord("during")) return std::nullopt;
            std::optional<Window> window = parseWindow();
            if (!window.has_value()) return std::nullopt;
            result.window = *window;
        } else {
            std::optional<Relation> relation = parseRelation();
            if (!relation.has_value()) return std::nullopt;
            result.relation = std::move(*relation);
        }
        if (peek().kind != TokKind::k_end)
            return fail("unexpected '" + peek().text + "' after the expectation");
        return result;
    }

    /// \brief The first error met, empty when none.
    [[nodiscard]] std::string const& error() const { return m_error; }

   private:
    /// \brief The token `ahead` places after the current one, clamped to the end token.
    [[nodiscard]] Token const& peek(std::size_t ahead = 0) const {
        std::size_t const index = std::min(m_pos + ahead, m_tokens.size() - 1);
        return m_tokens[index];
    }

    /// \brief Moves to the next token unless at the end token.
    void advance() {
        if (m_pos + 1 < m_tokens.size()) ++m_pos;
    }

    /// \brief Whether the token `ahead` places on is the punctuation `text`.
    [[nodiscard]] bool isPunct(std::string_view text, std::size_t ahead = 0) const {
        return peek(ahead).kind == TokKind::k_punct && peek(ahead).text == text;
    }

    /// \brief Records `message` as the error (when none yet) and returns nullopt.
    std::nullopt_t fail(std::string message) {
        if (m_error.empty()) m_error = std::move(message);
        return std::nullopt;
    }

    /// \brief Describes the current token for an error message.
    [[nodiscard]] std::string here() const {
        return peek().kind == TokKind::k_end ? std::string("end of line") : "'" + peek().text + "'";
    }

    /// \brief Consumes the punctuation `text`, or records an error and returns false.
    bool expectPunct(std::string_view text) {
        if (!isPunct(text)) {
            fail("expected '" + std::string(text) + "', got " + here());
            return false;
        }
        advance();
        return true;
    }

    /// \brief Consumes the word `text`, or records an error and returns false.
    bool expectWord(std::string_view text) {
        if (peek().kind != TokKind::k_word || peek().text != text) {
            fail("expected '" + std::string(text) + "', got " + here());
            return false;
        }
        advance();
        return true;
    }

    /// \brief Parses a relation and checks its operand types.
    std::optional<Relation> parseRelation() {
        Relation relation;
        relation.lhs = parseExpr();
        if (!relation.lhs) return std::nullopt;
        Token const& op = peek();
        if (op.kind == TokKind::k_word && op.text == "in") {
            advance();
            relation.cmp = Cmp::k_band;
            if (!expectPunct("[")) return std::nullopt;
            relation.rhs = parseExpr();
            if (!relation.rhs) return std::nullopt;
            if (!expectPunct(",")) return std::nullopt;
            relation.high = parseExpr();
            if (!relation.high) return std::nullopt;
            if (!expectPunct("]")) return std::nullopt;
            for (Expr const* operand :
                 {relation.lhs.get(), relation.rhs.get(), relation.high.get()}) {
                if (operand->type != ValueType::k_number) return fail("a band takes numbers only");
            }
            return relation;
        }
        static constexpr std::array<std::pair<std::string_view, Cmp>, 6> k_cmps{{
            {"<", Cmp::k_lt},
            {"<=", Cmp::k_le},
            {">", Cmp::k_gt},
            {">=", Cmp::k_ge},
            {"==", Cmp::k_eq},
            {"!=", Cmp::k_ne},
        }};
        bool found = false;
        if (op.kind == TokKind::k_punct) {
            for (auto const& [text, cmp] : k_cmps) {
                if (op.text == text) {
                    relation.cmp = cmp;
                    found = true;
                }
            }
        }
        if (!found) return fail("expected a comparison, got " + here());
        advance();
        relation.rhs = parseExpr();
        if (!relation.rhs) return std::nullopt;
        ValueType const left = relation.lhs->type;
        ValueType const right = relation.rhs->type;
        bool const equality = relation.cmp == Cmp::k_eq || relation.cmp == Cmp::k_ne;
        if (left == ValueType::k_number && right == ValueType::k_number) return relation;
        if (left == ValueType::k_word && right == ValueType::k_word) {
            return fail("a word compared with a word");
        }
        if (left == ValueType::k_number || right == ValueType::k_number) {
            return fail("a token or word compared with a number");
        }
        if (!equality) return fail("a token compares only with == or !=");
        return relation;
    }

    /// \brief Parses `expr := term {("+"|"-") term}`.
    std::unique_ptr<Expr> parseExpr() {
        std::unique_ptr<Expr> lhs = parseTerm();
        while (lhs && (isPunct("+") || isPunct("-"))) {
            char const op = peek().text[0];
            advance();
            std::unique_ptr<Expr> rhs = parseTerm();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    /// \brief Parses `term := unary {("*"|"/") unary}`.
    std::unique_ptr<Expr> parseTerm() {
        std::unique_ptr<Expr> lhs = parseUnary();
        while (lhs && (isPunct("*") || isPunct("/"))) {
            char const op = peek().text[0];
            advance();
            std::unique_ptr<Expr> rhs = parseUnary();
            if (!rhs) return nullptr;
            lhs = makeBinary(op, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    /// \brief A binary arithmetic node; null with an error when an operand is not a number.
    std::unique_ptr<Expr> makeBinary(char op, std::unique_ptr<Expr> lhs,
                                     std::unique_ptr<Expr> rhs) {
        if (lhs->type != ValueType::k_number || rhs->type != ValueType::k_number) {
            fail("a token or word in arithmetic");
            return nullptr;
        }
        auto node = std::make_unique<Expr>();
        node->node = Binary{.op = op, .lhs = std::move(lhs), .rhs = std::move(rhs)};
        return node;
    }

    /// \brief Parses `unary := "-" unary | primary`.
    std::unique_ptr<Expr> parseUnary() {
        if (isPunct("-")) {
            advance();
            std::unique_ptr<Expr> operand = parseUnary();
            if (!operand) return nullptr;
            if (operand->type != ValueType::k_number) {
                fail("a token or word in arithmetic");
                return nullptr;
            }
            auto node = std::make_unique<Expr>();
            node->node = Negate{.operand = std::move(operand)};
            return node;
        }
        return parsePrimary();
    }

    /// \brief Parses a primary: number, parenthesised expression, aggregate, sample or word.
    std::unique_ptr<Expr> parsePrimary() {
        Token const token = peek();
        if (token.kind == TokKind::k_number) {
            advance();
            auto node = std::make_unique<Expr>();
            node->node = NumberLit{.value = token.value};
            return node;
        }
        if (isPunct("(")) {
            advance();
            std::unique_ptr<Expr> inner = parseExpr();
            if (!inner) return nullptr;
            if (!expectPunct(")")) return nullptr;
            return inner;
        }
        if (token.kind != TokKind::k_word) {
            fail("expected a value, got " + here());
            return nullptr;
        }
        static constexpr std::array<std::string_view, 6> k_aggregates{"min", "max",   "count",
                                                                      "sum", "first", "last"};
        if (std::ranges::find(k_aggregates, token.text) != k_aggregates.end() && isPunct("(", 1)) {
            return parseAggregate();
        }
        if (isPunct(".", 1)) {
            std::optional<Sample> sample = parseSample(true);
            if (!sample.has_value()) return nullptr;
            bool const token_field = sampleIsToken(*sample);
            auto node = std::make_unique<Expr>();
            node->node = std::move(*sample);
            node->type = token_field ? ValueType::k_token : ValueType::k_number;
            return node;
        }
        if (isKeyword(token.text)) {
            fail("unexpected keyword '" + token.text + "'");
            return nullptr;
        }
        advance();
        auto node = std::make_unique<Expr>();
        node->node = WordLit{.text = token.text};
        node->type = ValueType::k_word;
        return node;
    }

    /// \brief Whether `sample` reads a token field.
    [[nodiscard]] static bool sampleIsToken(Sample const& sample) {
        if (sample.field < 0) return false;
        return subjectFields(sample.subject)[static_cast<std::size_t>(sample.field)].token;
    }

    /// \brief Parses `subject "." field ["@" time]`; `allow_at` false forbids the "@".
    std::optional<Sample> parseSample(bool allow_at) {
        Token const subject = peek();
        if (subject.kind != TokKind::k_word) return fail("expected a subject, got " + here());
        Sample sample;
        std::string_view name = subject.text;
        std::size_t digits = name.size();
        while (digits > 0 && isDigit(name[digits - 1])) --digits;
        std::string_view const kind = name.substr(0, digits);
        sample.id = std::string(name.substr(digits));
        if (kind == "agent") {
            sample.subject = SubjectKind::k_agent;
        } else if (kind == "deployable") {
            sample.subject = SubjectKind::k_deployable;
        } else if (kind == "flag") {
            sample.subject = SubjectKind::k_flag;
        } else {
            return fail("unknown subject '" + subject.text + "'");
        }
        if (sample.id.empty()) return fail("subject '" + subject.text + "' has no number");
        advance();
        if (!expectPunct(".")) return std::nullopt;
        Token const field = peek();
        if (field.kind != TokKind::k_word) return fail("expected a field, got " + here());
        sample.name = subject.text + "." + field.text;
        if (sample.subject == SubjectKind::k_agent && field.text == "speed") {
            sample.field = k_field_speed;
        } else if (sample.subject == SubjectKind::k_agent && field.text == "hspeed") {
            sample.field = k_field_hspeed;
        } else {
            std::optional<int> const index = findField(subjectFields(sample.subject), field.text);
            if (!index.has_value()) return fail("unknown field '" + sample.name + "'");
            sample.field = *index;
        }
        advance();
        if (isPunct("@")) {
            if (!allow_at) return fail("no '@' inside min/max");
            advance();
            std::optional<TimeRef> at = parseTime();
            if (!at.has_value()) return std::nullopt;
            sample.at = *at;
        } else if (allow_at && m_record_depth == 0) {
            return fail("'" + sample.name + "' needs '@<time>' here");
        }
        return sample;
    }

    /// \brief Parses `time := number (bare, ms or s) | start | end`.
    std::optional<TimeRef> parseTime() {
        Token const token = peek();
        if (token.kind == TokKind::k_word && (token.text == "start" || token.text == "end")) {
            advance();
            return TimeRef{
                .anchor = token.text == "start" ? TimeRef::Anchor::k_start : TimeRef::Anchor::k_end,
                .ms = 0};
        }
        if (token.kind != TokKind::k_number) return fail("expected a time, got " + here());
        if (!token.unit.empty() && token.unit != "ms" && token.unit != "s") {
            return fail("time '" + token.text + "' has a unit other than ms or s");
        }
        double const rounded = std::round(token.value);
        if (std::abs(token.value - rounded) > 1e-6 || std::fmod(rounded, 10.0) != 0.0) {
            return fail("time '" + token.text + "' is not a whole multiple of 10 ms");
        }
        advance();
        return TimeRef{.anchor = TimeRef::Anchor::k_ms, .ms = static_cast<std::int64_t>(rounded)};
    }

    /// \brief Parses `window := time ".." time`.
    std::optional<Window> parseWindow() {
        std::optional<TimeRef> from = parseTime();
        if (!from.has_value()) return std::nullopt;
        if (!expectPunct("..")) return std::nullopt;
        std::optional<TimeRef> to = parseTime();
        if (!to.has_value()) return std::nullopt;
        if (from->anchor == TimeRef::Anchor::k_ms && to->anchor == TimeRef::Anchor::k_ms &&
            from->ms > to->ms) {
            return fail("window ends in the wrong order");
        }
        return Window{.from = *from, .to = *to};
    }

    /// \brief Parses `kind ["[" filter {"," filter} "]"]`.
    std::optional<EventSel> parseEvent() {
        Token const token = peek();
        std::optional<std::size_t> const kind =
            token.kind == TokKind::k_word ? findEventKind(token.text) : std::nullopt;
        if (!kind.has_value()) return fail("unknown event kind " + here());
        advance();
        EventSel event{.kind = *kind, .filters = {}};
        if (!isPunct("[")) return event;
        advance();
        EventDef const& def = eventDefs()[*kind];
        while (true) {
            Token const field = peek();
            std::optional<int> const index =
                field.kind == TokKind::k_word ? findField(def.fields, field.text) : std::nullopt;
            if (!index.has_value()) {
                return fail("unknown filter field " + here() + " of '" + std::string(def.kind) +
                            "'");
            }
            advance();
            if (!expectPunct("=")) return std::nullopt;
            std::string value;
            if (isPunct("-") && peek(1).kind == TokKind::k_number) {
                advance();
                value = "-";
            }
            if (peek().kind != TokKind::k_number && peek().kind != TokKind::k_word) {
                return fail("expected a filter value, got " + here());
            }
            value += peek().text;
            advance();
            event.filters.emplace_back(static_cast<std::size_t>(*index), std::move(value));
            if (isPunct(",")) {
                advance();
                continue;
            }
            if (!expectPunct("]")) return std::nullopt;
            return event;
        }
    }

    /// \brief Parses an aggregate (the current token is its name, the next "(").
    std::unique_ptr<Expr> parseAggregate() {
        std::string const name = peek().text;
        advance();
        advance();
        Aggregate aggregate;
        bool const is_event_kind =
            peek().kind == TokKind::k_word && findEventKind(peek().text).has_value();
        if (name == "count") {
            aggregate.op = AggOp::k_count;
            std::optional<EventSel> event = parseEvent();
            if (!event.has_value()) return nullptr;
            aggregate.event = std::move(*event);
        } else if (name == "first" || name == "last") {
            aggregate.op = name == "first" ? AggOp::k_first : AggOp::k_last;
            if (is_event_kind) {
                std::optional<EventSel> event = parseEvent();
                if (!event.has_value()) return nullptr;
                aggregate.event = std::move(*event);
            } else {
                ++m_record_depth;
                std::optional<Relation> relation = parseRelation();
                --m_record_depth;
                if (!relation.has_value()) return nullptr;
                aggregate.relation = std::make_unique<Relation>(std::move(*relation));
            }
        } else {
            aggregate.op = name == "sum"   ? AggOp::k_sum
                           : name == "min" ? AggOp::k_min
                                           : AggOp::k_max;
            if (is_event_kind) {
                std::optional<EventSel> event = parseEvent();
                if (!event.has_value()) return nullptr;
                if (!expectPunct(".")) return nullptr;
                EventDef const& def = eventDefs()[event->kind];
                Token const field = peek();
                std::optional<int> const index = field.kind == TokKind::k_word
                                                     ? findField(def.fields, field.text)
                                                     : std::nullopt;
                if (!index.has_value()) {
                    fail("unknown field " + here() + " of '" + std::string(def.kind) + "'");
                    return nullptr;
                }
                if (def.fields[static_cast<std::size_t>(*index)].token) {
                    fail("a token field in " + name);
                    return nullptr;
                }
                advance();
                aggregate.event = std::move(*event);
                aggregate.event_field = static_cast<std::size_t>(*index);
            } else {
                if (name == "sum") {
                    fail("sum takes an event field, got " + here());
                    return nullptr;
                }
                std::optional<Sample> sample = parseSample(false);
                if (!sample.has_value()) return nullptr;
                if (sampleIsToken(*sample)) {
                    fail("a token field in " + name);
                    return nullptr;
                }
                aggregate.sample = std::move(*sample);
            }
        }
        if (!expectWord("during")) return nullptr;
        std::optional<Window> window = parseWindow();
        if (!window.has_value()) return nullptr;
        aggregate.window = *window;
        if (!expectPunct(")")) return nullptr;
        auto node = std::make_unique<Expr>();
        node->node = std::move(aggregate);
        return node;
    }

    std::vector<Token> m_tokens;
    std::size_t m_pos = 0;
    int m_record_depth = 0;
    std::string m_error;
};

/// \brief Parses one expectation text; the tree or an error message.
[[nodiscard]] std::variant<Expectation, std::string> parseOne(std::string_view text) {
    std::variant<std::vector<Token>, std::string> lexed = lex(text);
    if (std::holds_alternative<std::string>(lexed)) return std::get<std::string>(lexed);
    Parser parser(std::move(std::get<std::vector<Token>>(lexed)));
    std::optional<Expectation> parsed = parser.parseExpectation();
    if (!parsed.has_value()) return parser.error();
    return std::move(*parsed);
}

// ---- trace ----------------------------------------------------------------------------------

struct Line {
    std::string id;
    std::vector<std::string> fields;
};

struct TraceEvent {
    std::size_t kind = 0;
    std::vector<std::string> fields;
};

struct Record {
    std::int64_t ms = 0;
    std::vector<Line> agents;
    std::vector<Line> deployables;
    std::vector<Line> flags;
    std::vector<TraceEvent> events;
};

/// \brief Splits `line` at spaces, dropping empty pieces.
[[nodiscard]] std::vector<std::string> splitWords(std::string_view line) {
    std::vector<std::string> words;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
        std::size_t j = i;
        while (j < line.size() && line[j] != ' ' && line[j] != '\t' && line[j] != '\r') ++j;
        if (j > i) words.emplace_back(line.substr(i, j - i));
        i = j;
    }
    return words;
}

/// \brief Reads appendTrace text into records (see the file comment of scene_expect.hpp).
[[nodiscard]] std::vector<Record> readTrace(std::string_view trace) {
    std::vector<Record> records;
    std::size_t start = 0;
    while (start < trace.size()) {
        std::size_t end = trace.find('\n', start);
        if (end == std::string_view::npos) end = trace.size();
        std::vector<std::string> words = splitWords(trace.substr(start, end - start));
        start = end + 1;
        if (words.empty()) continue;
        std::string const& head = words[0];
        if (head == "tick") {
            if (words.size() < 2) continue;
            std::int64_t ns = 0;
            std::from_chars(words[1].data(), words[1].data() + words[1].size(), ns);
            records.push_back(Record{
                .ms = ns / 1'000'000, .agents = {}, .deployables = {}, .flags = {}, .events = {}});
            continue;
        }
        if (records.empty()) continue;
        Record& record = records.back();
        if ((head == "agent" || head == "deployable" || head == "flag") && words.size() >= 2) {
            Line line{.id = words[1], .fields = {words.begin() + 2, words.end()}};
            if (head == "agent") record.agents.push_back(std::move(line));
            if (head == "deployable") record.deployables.push_back(std::move(line));
            if (head == "flag") record.flags.push_back(std::move(line));
        } else if (head == "event" && words.size() >= 2) {
            std::optional<std::size_t> const kind = findEventKind(words[1]);
            if (kind.has_value()) {
                record.events.push_back(
                    TraceEvent{.kind = *kind, .fields = {words.begin() + 2, words.end()}});
            }
        }
    }
    return records;
}

// ---- evaluation -----------------------------------------------------------------------------

/// \brief A present value: a number or a text (token field or word).
struct Value {
    double number = 0.0;
    std::string text;
};

/// \brief Parses `text` as a number; nullopt when it is not one.
[[nodiscard]] std::optional<double> toNumber(std::string const& text) {
    double value = 0.0;
    auto const [end, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (ec != std::errc{} || end != text.data() + text.size()) return std::nullopt;
    return value;
}

/// \brief Evaluates parsed expectations over the records of one trace.
class Evaluator {
   public:
    /// \brief An evaluator over `records` (readTrace output).
    explicit Evaluator(std::vector<Record> const& records) : m_records(records) {}

    /// \brief Evaluates `expectation` into `result`'s verdict and detail.
    void run(Expectation const& expectation, ExpectResult* result) {
        m_error.clear();
        m_absent.clear();
        m_current = std::nullopt;
        if (m_records.empty()) {
            setError("empty trace");
        }
        std::string detail;
        bool holds = false;
        if (m_error.empty()) {
            if (expectation.quantifier == Quantifier::k_none) {
                holds = relationHolds(expectation.relation, &detail);
            } else {
                holds = quantified(expectation, &detail);
            }
        }
        if (!m_error.empty()) {
            result->verdict = ExpectVerdict::k_error;
            result->detail = m_error;
            return;
        }
        result->verdict = holds ? ExpectVerdict::k_pass : ExpectVerdict::k_fail;
        result->detail =
            holds ? std::string() : (detail.empty() ? std::string("does not hold") : detail);
    }

   private:
    /// \brief Records `message` as the evaluation error when none is set yet.
    void setError(std::string message) {
        if (m_error.empty()) m_error = std::move(message);
    }

    /// \brief Resolves `time` to ms.
    [[nodiscard]] std::int64_t resolve(TimeRef const& time) const {
        switch (time.anchor) {
            case TimeRef::Anchor::k_start:
                return m_records.front().ms;
            case TimeRef::Anchor::k_end:
                return m_records.back().ms;
            case TimeRef::Anchor::k_ms:
                return time.ms;
        }
        return time.ms;
    }

    /// \brief The indices of the records `window` selects; an error when none or reversed.
    [[nodiscard]] std::vector<std::size_t> select(Window const& window) {
        std::vector<std::size_t> selected;
        if (m_records.empty()) {
            setError("empty trace");
            return selected;
        }
        std::int64_t const from = resolve(window.from);
        std::int64_t const to = resolve(window.to);
        if (from > to) {
            setError("window " + std::to_string(from) + ".." + std::to_string(to) +
                     " ms is reversed");
            return selected;
        }
        for (std::size_t i = 0; i < m_records.size(); ++i) {
            if (m_records[i].ms >= from && m_records[i].ms <= to) selected.push_back(i);
        }
        if (selected.empty()) {
            setError("window " + std::to_string(from) + ".." + std::to_string(to) +
                     " ms selects no record");
        }
        return selected;
    }

    /// \brief The record at `ms`, or nullopt with an error.
    [[nodiscard]] std::optional<std::size_t> recordAt(std::int64_t ms) {
        for (std::size_t i = 0; i < m_records.size(); ++i) {
            if (m_records[i].ms == ms) return i;
        }
        setError("no trace record at " + std::to_string(ms) + " ms");
        return std::nullopt;
    }

    /// \brief Reads `sample` at record `index`; nullopt when the subject or the number is absent.
    [[nodiscard]] std::optional<Value> readSample(Sample const& sample, std::size_t index) {
        Record const& record = m_records[index];
        std::vector<Line> const& lines = sample.subject == SubjectKind::k_agent ? record.agents
                                         : sample.subject == SubjectKind::k_deployable
                                             ? record.deployables
                                             : record.flags;
        auto const found = std::ranges::find(lines, sample.id, &Line::id);
        std::string const at = " at " + std::to_string(record.ms) + " ms";
        if (found == lines.end()) {
            noteAbsent(sample.name + " absent" + at);
            return std::nullopt;
        }
        std::vector<std::string> const& fields = found->fields;
        if (sample.field < 0) {
            std::optional<double> const vx = fields.size() > 4 ? toNumber(fields[4]) : std::nullopt;
            std::optional<double> const vy = fields.size() > 5 ? toNumber(fields[5]) : std::nullopt;
            std::optional<double> const vz = fields.size() > 6 ? toNumber(fields[6]) : std::nullopt;
            if (!vx || !vy || !vz) {
                noteAbsent(sample.name + " unreadable" + at);
                return std::nullopt;
            }
            double const squared =
                (*vx * *vx) + (*vy * *vy) + (sample.field == k_field_speed ? *vz * *vz : 0.0);
            return Value{.number = std::sqrt(squared), .text = {}};
        }
        auto const field = static_cast<std::size_t>(sample.field);
        if (field >= fields.size()) {
            noteAbsent(sample.name + " missing" + at);
            return std::nullopt;
        }
        if (subjectFields(sample.subject)[field].token)
            return Value{.number = 0.0, .text = fields[field]};
        std::optional<double> const number = toNumber(fields[field]);
        if (!number) {
            noteAbsent(sample.name + " not a number" + at);
            return std::nullopt;
        }
        return Value{.number = *number, .text = {}};
    }

    /// \brief Records why a value is absent when no reason is set yet.
    void noteAbsent(std::string message) {
        if (m_absent.empty()) m_absent = std::move(message);
    }

    /// \brief Whether `event` matches `selection` (kind and every filter by exact text).
    [[nodiscard]] static bool matches(TraceEvent const& event, EventSel const& selection) {
        if (event.kind != selection.kind) return false;
        return std::ranges::all_of(selection.filters, [&](auto const& filter) {
            return filter.first < event.fields.size() &&
                   event.fields[filter.first] == filter.second;
        });
    }

    /// \brief Evaluates an expression; nullopt when absent.
    [[nodiscard]] std::optional<Value> eval(Expr const& expr) {
        return std::visit([&](auto const& node) { return evalNode(node); }, expr.node);
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(NumberLit const& node) {
        return Value{.number = node.value, .text = {}};
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(WordLit const& node) {
        return Value{.number = 0.0, .text = node.text};
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(Sample const& node) {
        std::optional<std::size_t> index;
        if (node.at.has_value()) {
            index = recordAt(resolve(*node.at));
        } else {
            index = m_current;
        }
        if (!index.has_value()) return std::nullopt;
        return readSample(node, *index);
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(Negate const& node) {
        std::optional<Value> operand = eval(*node.operand);
        if (!operand) return std::nullopt;
        operand->number = -operand->number;
        return operand;
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(Binary const& node) {
        std::optional<Value> const lhs = eval(*node.lhs);
        std::optional<Value> const rhs = eval(*node.rhs);
        if (!lhs || !rhs) return std::nullopt;
        switch (node.op) {
            case '+':
                return Value{.number = lhs->number + rhs->number, .text = {}};
            case '-':
                return Value{.number = lhs->number - rhs->number, .text = {}};
            case '*':
                return Value{.number = lhs->number * rhs->number, .text = {}};
            default:
                if (rhs->number == 0.0) {
                    noteAbsent("division by zero");
                    return std::nullopt;
                }
                return Value{.number = lhs->number / rhs->number, .text = {}};
        }
    }

    /// \brief Evaluates one node kind; nullopt when absent.
    std::optional<Value> evalNode(Aggregate const& node) {
        std::vector<std::size_t> const selected = select(node.window);
        if (!m_error.empty()) return std::nullopt;
        std::optional<std::size_t> const saved = m_current;
        std::optional<double> result;
        bool const is_min = node.op == AggOp::k_min;
        auto take = [&](double value) {
            if (!result) {
                result = value;
            } else {
                result = is_min ? std::min(*result, value) : std::max(*result, value);
            }
        };
        switch (node.op) {
            case AggOp::k_count:
            case AggOp::k_sum: {
                double total = 0.0;
                for (std::size_t const index : selected) {
                    for (TraceEvent const& event : m_records[index].events) {
                        if (!matches(event, *node.event)) continue;
                        if (node.op == AggOp::k_count) {
                            total += 1.0;
                        } else if (std::optional<double> const value =
                                       *node.event_field < event.fields.size()
                                           ? toNumber(event.fields[*node.event_field])
                                           : std::nullopt) {
                            total += *value;
                        }
                    }
                }
                return Value{.number = total, .text = {}};
            }
            case AggOp::k_min:
            case AggOp::k_max:
                for (std::size_t const index : selected) {
                    if (node.sample.has_value()) {
                        std::string const kept = m_absent;
                        std::optional<Value> const value = readSample(*node.sample, index);
                        m_absent = kept;
                        if (value) take(value->number);
                        continue;
                    }
                    for (TraceEvent const& event : m_records[index].events) {
                        if (!matches(event, *node.event) ||
                            *node.event_field >= event.fields.size())
                            continue;
                        if (std::optional<double> const value =
                                toNumber(event.fields[*node.event_field])) {
                            take(*value);
                        }
                    }
                }
                if (!result) noteAbsent(std::string(is_min ? "min" : "max") + " over nothing");
                return result ? std::optional<Value>(Value{.number = *result, .text = {}})
                              : std::nullopt;
            case AggOp::k_first:
            case AggOp::k_last: {
                std::vector<std::size_t> order = selected;
                if (node.op == AggOp::k_last) std::ranges::reverse(order);
                for (std::size_t const index : order) {
                    bool hit = false;
                    if (node.event.has_value()) {
                        hit = std::ranges::any_of(
                            m_records[index].events,
                            [&](TraceEvent const& event) { return matches(event, *node.event); });
                    } else {
                        m_current = index;
                        std::string const kept = m_absent;
                        std::string ignored;
                        hit = relationHolds(*node.relation, &ignored);
                        m_absent = kept;
                        m_current = saved;
                        if (!m_error.empty()) return std::nullopt;
                    }
                    if (hit) {
                        return Value{.number = static_cast<double>(m_records[index].ms),
                                     .text = {}};
                    }
                }
                noteAbsent(std::string(node.op == AggOp::k_first ? "first" : "last") +
                           " found no match");
                return std::nullopt;
            }
        }
        return std::nullopt;
    }

    /// \brief Whether `relation` holds at the current record; `detail` says why not.
    bool relationHolds(Relation const& relation, std::string* detail) {
        m_absent.clear();
        std::optional<Value> const lhs = eval(*relation.lhs);
        std::optional<Value> const rhs = eval(*relation.rhs);
        std::optional<Value> high;
        if (relation.cmp == Cmp::k_band) high = eval(*relation.high);
        if (!m_error.empty()) return false;
        if (!lhs || !rhs || (relation.cmp == Cmp::k_band && !high)) {
            *detail = m_absent.empty() ? std::string("an operand is absent") : m_absent;
            return false;
        }
        bool const text = relation.lhs->type != ValueType::k_number;
        auto show = [&](Value const& value) {
            return text ? value.text : formatNumber(value.number);
        };
        bool holds = false;
        if (text) {
            holds = (lhs->text == rhs->text) == (relation.cmp == Cmp::k_eq);
        } else {
            double const a = lhs->number;
            double const b = rhs->number;
            switch (relation.cmp) {
                case Cmp::k_lt:
                    holds = a < b;
                    break;
                case Cmp::k_le:
                    holds = a <= b;
                    break;
                case Cmp::k_gt:
                    holds = a > b;
                    break;
                case Cmp::k_ge:
                    holds = a >= b;
                    break;
                case Cmp::k_eq:
                    holds = a == b;
                    break;
                case Cmp::k_ne:
                    holds = a != b;
                    break;
                case Cmp::k_band:
                    holds = a >= b && a <= high->number;
                    break;
            }
        }
        if (!holds) {
            *detail = relation.cmp == Cmp::k_band
                          ? show(*lhs) + " not in [" + show(*rhs) + ", " + show(*high) + "]"
                          : "left " + show(*lhs) + ", right " + show(*rhs);
        }
        return holds;
    }

    /// \brief Evaluates an always/never/ever expectation.
    bool quantified(Expectation const& expectation, std::string* detail) {
        std::vector<std::size_t> const selected = select(*expectation.window);
        if (!m_error.empty()) return false;
        for (std::size_t const index : selected) {
            m_current = index;
            std::string why;
            bool const holds = relationHolds(expectation.relation, &why);
            m_current = std::nullopt;
            if (!m_error.empty()) return false;
            std::string const at = std::to_string(m_records[index].ms) + " ms";
            if (expectation.quantifier == Quantifier::k_always && !holds) {
                *detail = "not at " + at + ": " + why;
                return false;
            }
            if (expectation.quantifier == Quantifier::k_never && holds) {
                *detail = "holds at " + at;
                return false;
            }
            if (expectation.quantifier == Quantifier::k_ever && holds) return true;
        }
        if (expectation.quantifier == Quantifier::k_ever) {
            *detail = "holds at no record of the window";
            return false;
        }
        return true;
    }

    std::vector<Record> const& m_records;
    std::optional<std::size_t> m_current;
    std::string m_error;
    std::string m_absent;
};

/// \brief Removes trailing spaces, tabs and carriage returns.
[[nodiscard]] std::string_view trimRight(std::string_view text) {
    while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    return text;
}

}  // namespace

std::variant<ExpectArgs, std::string> splitExpectArgs(std::vector<std::string_view> const& args) {
    ExpectArgs result;
    bool have_path = false;
    bool have_tag = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        std::string_view const arg = args[i];
        if (arg != "--expect" && arg != "--expect-tag") {
            result.rest.push_back(arg);
            continue;
        }
        bool const is_path = arg == "--expect";
        if (i + 1 >= args.size()) return "'" + std::string(arg) + "' needs a value";
        if (is_path ? have_path : have_tag) return std::string(arg) + " given twice";
        std::string_view const value = args[++i];
        if (is_path) {
            have_path = true;
            result.path = std::string(value);
        } else {
            if (!isTag(value)) return "invalid --expect-tag '" + std::string(value) + "'";
            have_tag = true;
            result.tag = std::string(value);
        }
    }
    if (have_tag && !have_path) return std::string("--expect-tag needs --expect");
    return result;
}

std::size_t ExpectationSet::size() const { return m_lines.size(); }

std::variant<ExpectationSet, ExpectParseError> parseExpectations(std::string_view file_text,
                                                                 std::string_view tag) {
    ExpectationSet set;
    std::size_t start = 0;
    int number = 0;
    bool tagged_found = false;
    while (start < file_text.size()) {
        std::size_t end = file_text.find('\n', start);
        if (end == std::string_view::npos) end = file_text.size();
        std::string_view const line = file_text.substr(start, end - start);
        start = end + 1;
        ++number;
        std::string_view line_tag;
        std::string_view body;
        if (line.starts_with("# expect: ")) {
            body = line.substr(10);
        } else if (line.starts_with("# expect[")) {
            std::size_t const close = line.find(']');
            std::string_view const inside =
                close == std::string_view::npos ? std::string_view() : line.substr(9, close - 9);
            if (close == std::string_view::npos || !isTag(inside) ||
                line.substr(close + 1, 2) != ": ") {
                return ExpectParseError{.line = number,
                                        .message = "malformed '# expect[<tag>]: ' prefix"};
            }
            line_tag = inside;
            body = line.substr(close + 3);
        } else {
            continue;
        }
        std::string const text(trimRight(body));
        std::variant<Expectation, std::string> parsed = parseOne(text);
        if (std::holds_alternative<std::string>(parsed)) {
            return ExpectParseError{.line = number, .message = std::get<std::string>(parsed)};
        }
        if (tag.empty() ? line_tag.empty() : line_tag == tag) tagged_found = true;
        if (line_tag.empty() || (!tag.empty() && line_tag == tag)) {
            set.m_lines.push_back(ExpectationSet::Line{.number = number, .text = text});
        }
    }
    if (!tagged_found) {
        std::string const message = tag.empty() ? std::string("no '# expect:' line")
                                                : "no '# expect[" + std::string(tag) + "]:' line";
        return ExpectParseError{.line = 0, .message = message};
    }
    return set;
}

std::vector<ExpectResult> evaluateExpectations(ExpectationSet const& set, std::string_view trace) {
    std::vector<Record> const records = readTrace(trace);
    Evaluator evaluator(records);
    std::vector<ExpectResult> results;
    results.reserve(set.m_lines.size());
    for (ExpectationSet::Line const& line : set.m_lines) {
        ExpectResult result{
            .line = line.number, .text = line.text, .verdict = ExpectVerdict::k_pass, .detail = {}};
        std::variant<Expectation, std::string> parsed = parseOne(line.text);
        if (std::holds_alternative<std::string>(parsed)) {
            result.verdict = ExpectVerdict::k_error;
            result.detail = std::get<std::string>(parsed);
        } else {
            evaluator.run(std::get<Expectation>(parsed), &result);
        }
        results.push_back(std::move(result));
    }
    return results;
}

std::string formatExpectResult(std::string_view path, ExpectResult const& result) {
    std::string out =
        "scene_trace: " + std::string(path) + ":" + std::to_string(result.line) + ": ";
    switch (result.verdict) {
        case ExpectVerdict::k_pass:
            return out + "pass: " + result.text;
        case ExpectVerdict::k_fail:
            return out + "FAIL: " + result.text + " (" + result.detail + ")";
        case ExpectVerdict::k_error:
            return out + "ERROR: " + result.text + " (" + result.detail + ")";
    }
    return out;
}

}  // namespace unbound::tools
