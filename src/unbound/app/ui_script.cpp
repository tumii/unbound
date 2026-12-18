/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/ui_script.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <charconv>
#include <set>
#include <string>
#include <tuple>
#include <utility>

namespace unbound::app {

namespace {

constexpr int k_min_size = 64;
constexpr int k_max_width = 7680;
constexpr int k_max_height = 4320;
constexpr std::int64_t k_max_look_counts = 100'000;
constexpr std::array<std::string_view, 3> k_button_names{"left", "middle", "right"};

/// \brief Whether `c` is ASCII whitespace.
bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

/// \brief `text` without leading and trailing ASCII whitespace.
std::string_view trim(std::string_view text) {
    while (!text.empty() && isSpace(text.front())) text.remove_prefix(1);
    while (!text.empty() && isSpace(text.back())) text.remove_suffix(1);
    return text;
}

/// \brief The first whitespace-separated word of `text` (which starts with no whitespace) and
///   the rest after the word and its following whitespace.
std::pair<std::string_view, std::string_view> splitWord(std::string_view text) {
    std::size_t end = 0;
    while (end < text.size() && !isSpace(text[end])) ++end;
    std::string_view rest = text.substr(end);
    while (!rest.empty() && isSpace(rest.front())) rest.remove_prefix(1);
    return {text.substr(0, end), rest};
}

/// \brief The whitespace-separated words of `text`.
std::vector<std::string_view> splitWords(std::string_view text) {
    std::vector<std::string_view> words;
    while (!text.empty()) {
        auto const [word, rest] = splitWord(text);
        words.push_back(word);
        text = rest;
    }
    return words;
}

/// \brief The number in `token` when it is a whole decimal integer in [lo, hi]; a leading `-`
///   only when `allow_minus`; nullopt otherwise.
std::optional<std::int64_t> parseNumber(std::string_view token, std::int64_t lo, std::int64_t hi,
                                        bool allow_minus) {
    if (token.empty() || (token.front() == '-' && !allow_minus)) return std::nullopt;
    std::int64_t value = 0;
    auto const [end, ec] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (ec != std::errc{} || end != token.data() + token.size()) return std::nullopt;
    if (value < lo || value > hi) return std::nullopt;
    return value;
}

/// \brief The button `token` names, nullopt for anything but left/middle/right.
std::optional<UiScriptButton> parseButton(std::string_view token) {
    for (std::size_t i = 0; i < k_button_names.size(); ++i) {
        if (token == k_button_names[i]) return static_cast<UiScriptButton>(i);
    }
    return std::nullopt;
}

/// \brief The UTF-8 code points of `text`, each as its own string: a lead byte with the
///   continuation bytes (10xxxxxx) that follow it.
std::vector<std::string> codePoints(std::string_view text) {
    std::vector<std::string> points;
    for (char const c : text) {
        bool const continuation = (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
        if (continuation && !points.empty()) {
            points.back().push_back(c);
        } else {
            points.emplace_back(1, c);
        }
    }
    return points;
}

/// \brief The parser's running state while it walks the lines.
struct ParseState {
    UiScript script;
    std::int64_t t = 0;
    float x = 0;
    float y = 0;
    std::array<bool, 3> buttons{};
    std::set<int> keys;
    bool sized = false;
    bool quit = false;
};

/// \brief One command's parse: the error text without its line prefix, empty on success.
class CommandParser {
   public:
    CommandParser(ParseState* state,
                  std::function<std::optional<int>(std::string_view)> const& key_code)
        : m_s(*state), m_key_code(key_code) {}

    /// \brief Parses the command `word` with the argument text `rest` into the state.
    std::string run(std::string_view word, std::string_view rest) {
        m_cmd = std::string(word);
        std::vector<std::string_view> const args = splitWords(rest);
        if (word == "size") return size(args);
        if (word == "wait") return wait(args);
        if (word == "move") return glide(args, false);
        if (word == "drag") return glide(args, true);
        if (word == "down" || word == "up") return press(args, word == "down");
        if (word == "click") return click(args);
        if (word == "key") return key(rest, true);
        if (word == "keydown" || word == "keyup") return key(rest, false);
        if (word == "type") return type(rest);
        if (word == "look") return look(args);
        if (word == "mark") return mark(rest);
        if (word == "quit") return quit(args);
        return "unknown command '" + m_cmd + "'";
    }

   private:
    std::string wrongCount() const { return m_cmd + ": wrong number of arguments"; }
    std::string invalid(std::string_view what, std::string_view token) const {
        return m_cmd + ": invalid " + std::string(what) + " '" + std::string(token) + "'";
    }
    std::string alreadyDown(std::string_view name) const {
        return m_cmd + ": " + std::string(name) + " is already down";
    }
    std::string notDown(std::string_view name) const {
        return m_cmd + ": " + std::string(name) + " is not down";
    }

    /// \brief Appends a button edge at `at_ms`.
    void buttonEdge(std::int64_t at_ms, UiScriptButton button, bool down) {
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_button;
        edge.at_ms = at_ms;
        edge.down = down;
        edge.button = button;
        m_s.script.edges.push_back(std::move(edge));
    }

    /// \brief Appends a key edge at `at_ms`.
    void keyEdge(std::int64_t at_ms, int scancode, bool down) {
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_key;
        edge.at_ms = at_ms;
        edge.down = down;
        edge.scancode = scancode;
        m_s.script.edges.push_back(std::move(edge));
    }

    std::string size(std::vector<std::string_view> const& args) {
        if (args.size() != 2) return wrongCount();
        std::optional<std::int64_t> const w = parseNumber(args[0], k_min_size, k_max_width, false);
        if (!w) return invalid("width", args[0]);
        std::optional<std::int64_t> const h = parseNumber(args[1], k_min_size, k_max_height, false);
        if (!h) return invalid("height", args[1]);
        m_s.script.width = static_cast<int>(*w);
        m_s.script.height = static_cast<int>(*h);
        m_s.x = static_cast<float>(m_s.script.width / 2);
        m_s.y = static_cast<float>(m_s.script.height / 2);
        return {};
    }

    std::string wait(std::vector<std::string_view> const& args) {
        if (args.size() != 1) return wrongCount();
        std::optional<std::int64_t> const ms =
            parseNumber(args[0], 0, k_ui_script_max_step_ms, false);
        if (!ms) return invalid("ms", args[0]);
        m_s.t += *ms;
        return {};
    }

    std::string glide(std::vector<std::string_view> const& args, bool drag) {
        if (args.size() != 3 && args.size() != 4) return wrongCount();
        std::optional<std::int64_t> const x = parseNumber(args[0], 0, m_s.script.width - 1, false);
        if (!x) return invalid("x", args[0]);
        std::optional<std::int64_t> const y = parseNumber(args[1], 0, m_s.script.height - 1, false);
        if (!y) return invalid("y", args[1]);
        std::optional<std::int64_t> const ms =
            parseNumber(args[2], 0, k_ui_script_max_step_ms, false);
        if (!ms) return invalid("ms", args[2]);
        bool eased = true;
        UiScriptButton button = UiScriptButton::k_left;
        if (args.size() == 4) {
            if (drag) {
                std::optional<UiScriptButton> const parsed = parseButton(args[3]);
                if (!parsed) return invalid("button", args[3]);
                button = *parsed;
            } else {
                if (args[3] != "linear") return invalid("ease", args[3]);
                eased = false;
            }
        }
        auto const index = static_cast<std::size_t>(button);
        if (drag && m_s.buttons[index]) return alreadyDown(k_button_names[index]);
        if (drag) buttonEdge(m_s.t, button, true);
        UiScriptGlide g;
        g.start_ms = m_s.t;
        g.duration_ms = *ms;
        g.x0 = m_s.x;
        g.y0 = m_s.y;
        g.x1 = static_cast<float>(*x);
        g.y1 = static_cast<float>(*y);
        g.eased = eased;
        m_s.script.glides.push_back(g);
        m_s.x = g.x1;
        m_s.y = g.y1;
        m_s.t += *ms;
        if (drag) buttonEdge(m_s.t, button, false);
        return {};
    }

    std::string press(std::vector<std::string_view> const& args, bool down) {
        if (args.size() > 1) return wrongCount();
        UiScriptButton button = UiScriptButton::k_left;
        if (args.size() == 1) {
            std::optional<UiScriptButton> const parsed = parseButton(args[0]);
            if (!parsed) return invalid("button", args[0]);
            button = *parsed;
        }
        auto const index = static_cast<std::size_t>(button);
        if (down && m_s.buttons[index]) return alreadyDown(k_button_names[index]);
        if (!down && !m_s.buttons[index]) return notDown(k_button_names[index]);
        m_s.buttons[index] = down;
        buttonEdge(m_s.t, button, down);
        return {};
    }

    std::string click(std::vector<std::string_view> const& args) {
        if (args.size() > 1) return wrongCount();
        UiScriptButton button = UiScriptButton::k_left;
        if (args.size() == 1) {
            std::optional<UiScriptButton> const parsed = parseButton(args[0]);
            if (!parsed) return invalid("button", args[0]);
            button = *parsed;
        }
        auto const index = static_cast<std::size_t>(button);
        if (m_s.buttons[index]) return alreadyDown(k_button_names[index]);
        buttonEdge(m_s.t, button, true);
        buttonEdge(m_s.t + k_ui_script_tap_ms, button, false);
        m_s.t += k_ui_script_tap_ms;
        return {};
    }

    std::string key(std::string_view name, bool tap) {
        if (name.empty()) return wrongCount();
        std::optional<int> const code = m_key_code(name);
        if (!code) return m_cmd + ": unknown key '" + std::string(name) + "'";
        bool const held = m_s.keys.contains(*code);
        if (tap) {
            if (held) return alreadyDown(name);
            keyEdge(m_s.t, *code, true);
            keyEdge(m_s.t + k_ui_script_tap_ms, *code, false);
            m_s.t += k_ui_script_tap_ms;
            return {};
        }
        bool const down = m_cmd == "keydown";
        if (down && held) return alreadyDown(name);
        if (!down && !held) return notDown(name);
        if (down) {
            m_s.keys.insert(*code);
        } else {
            m_s.keys.erase(*code);
        }
        keyEdge(m_s.t, *code, down);
        return {};
    }

    std::string type(std::string_view text) {
        if (text.empty()) return wrongCount();
        std::vector<std::string> const points = codePoints(text);
        for (std::size_t i = 0; i < points.size(); ++i) {
            UiScriptEdge edge;
            edge.kind = UiScriptEdge::Kind::k_text;
            edge.at_ms = m_s.t + static_cast<std::int64_t>(i) * k_ui_script_type_step_ms;
            edge.text = points[i];
            m_s.script.edges.push_back(std::move(edge));
        }
        m_s.t += static_cast<std::int64_t>(points.size()) * k_ui_script_type_step_ms;
        return {};
    }

    std::string look(std::vector<std::string_view> const& args) {
        if (args.size() != 3) return wrongCount();
        std::optional<std::int64_t> const dx =
            parseNumber(args[0], -k_max_look_counts, k_max_look_counts, true);
        if (!dx) return invalid("dx", args[0]);
        std::optional<std::int64_t> const dy =
            parseNumber(args[1], -k_max_look_counts, k_max_look_counts, true);
        if (!dy) return invalid("dy", args[1]);
        std::optional<std::int64_t> const ms =
            parseNumber(args[2], 1, k_ui_script_max_step_ms, false);
        if (!ms) return invalid("ms", args[2]);
        UiScriptLook l;
        l.start_ms = m_s.t;
        l.duration_ms = *ms;
        l.dx = static_cast<float>(*dx);
        l.dy = static_cast<float>(*dy);
        m_s.script.looks.push_back(l);
        m_s.t += *ms;
        return {};
    }

    std::string mark(std::string_view text) {
        if (text.empty()) return wrongCount();
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_mark;
        edge.at_ms = m_s.t;
        edge.text = std::string(text);
        m_s.script.edges.push_back(std::move(edge));
        return {};
    }

    std::string quit(std::vector<std::string_view> const& args) {
        if (!args.empty()) return wrongCount();
        m_s.quit = true;
        return {};
    }

    ParseState& m_s;
    std::function<std::optional<int>(std::string_view)> const& m_key_code;
    std::string m_cmd;
};

/// \brief A failed parse with "line <n>: <message>".
UiScriptParse failure(std::size_t line, std::string const& message) {
    return UiScriptParse{std::nullopt, "line " + std::to_string(line) + ": " + message};
}

/// \brief 3s^2 - 2s^3.
double smoothstep(double s) { return s * s * (3.0 - 2.0 * s); }

}  // namespace

UiScriptParse parseUiScript(std::string_view text,
                            std::function<std::optional<int>(std::string_view)> const& key_code) {
    ParseState state;
    CommandParser parser(&state, key_code);
    std::size_t line_number = 0;
    while (!text.empty()) {
        ++line_number;
        std::size_t const newline = text.find('\n');
        std::string_view line = text.substr(0, newline);
        text = newline == std::string_view::npos ? std::string_view() : text.substr(newline + 1);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        line = trim(line);
        if (line.empty() || line.front() == '#') continue;
        auto const [word, rest] = splitWord(line);
        if (state.quit) return failure(line_number, "nothing may follow quit");
        if (!state.sized && word != "size") {
            return failure(line_number, "the script must start with size W H");
        }
        if (state.sized && word == "size") {
            return failure(line_number, "size may appear only once, first");
        }
        std::string const error = parser.run(word, rest);
        if (!error.empty()) return failure(line_number, error);
        state.sized = true;
    }
    if (!state.sized) return failure(1, "the script must start with size W H");
    UiScript& script = state.script;
    script.length_ms = state.t;
    for (std::size_t i = 0; i < state.buttons.size(); ++i) {
        if (!state.buttons[i]) continue;
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_button;
        edge.at_ms = state.t;
        edge.button = static_cast<UiScriptButton>(i);
        script.edges.push_back(std::move(edge));
    }
    for (int const code : state.keys) {
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_key;
        edge.at_ms = state.t;
        edge.scancode = code;
        script.edges.push_back(std::move(edge));
    }
    if (state.quit) {
        UiScriptEdge edge;
        edge.kind = UiScriptEdge::Kind::k_quit;
        edge.at_ms = state.t;
        script.edges.push_back(std::move(edge));
    }
    return UiScriptParse{std::move(state.script), {}};
}

UiScriptPlayer::UiScriptPlayer(UiScript script) : m_script(std::move(script)) {}

std::pair<float, float> UiScriptPlayer::cursorAt(std::int64_t t_ms) const {
    auto const x = static_cast<float>(m_script.width / 2);
    auto const y = static_cast<float>(m_script.height / 2);
    UiScriptGlide const* current = nullptr;
    for (UiScriptGlide const& glide : m_script.glides) {
        if (glide.start_ms > t_ms) break;
        current = &glide;
    }
    if (current == nullptr) return {x, y};
    if (t_ms >= current->start_ms + current->duration_ms) return {current->x1, current->y1};
    double s =
        static_cast<double>(t_ms - current->start_ms) / static_cast<double>(current->duration_ms);
    if (current->eased) s = smoothstep(s);
    return {static_cast<float>(current->x0 + (current->x1 - current->x0) * s),
            static_cast<float>(current->y0 + (current->y1 - current->y0) * s)};
}

UiScriptFrame UiScriptPlayer::advance(std::int64_t elapsed_ms) {
    assert(elapsed_ms >= 0);
    assert(!m_previous_ms || elapsed_ms >= *m_previous_ms);
    UiScriptFrame frame;
    std::tie(frame.cursor_x, frame.cursor_y) = cursorAt(elapsed_ms);
    frame.finished = elapsed_ms >= m_script.length_ms;
    if (m_done) {
        m_previous_ms = elapsed_ms;
        return frame;
    }
    std::int64_t const from = m_previous_ms.value_or(0);
    for (UiScriptLook const& look : m_script.looks) {
        std::int64_t const lo = std::max(from, look.start_ms);
        std::int64_t const hi = std::min(elapsed_ms, look.start_ms + look.duration_ms);
        if (hi <= lo) continue;
        double const share = static_cast<double>(hi - lo) / static_cast<double>(look.duration_ms);
        frame.look_dx += static_cast<float>(look.dx * share);
        frame.look_dy += static_cast<float>(look.dy * share);
    }
    while (m_next_edge < m_script.edges.size() && m_script.edges[m_next_edge].at_ms <= elapsed_ms) {
        UiScriptEdge const& edge = m_script.edges[m_next_edge++];
        auto const [x, y] = cursorAt(edge.at_ms);
        if (edge.kind == UiScriptEdge::Kind::k_button) {
            std::uint32_t const bit = 1U << static_cast<unsigned>(edge.button);
            m_buttons = edge.down ? (m_buttons | bit) : (m_buttons & ~bit);
        } else if (edge.kind == UiScriptEdge::Kind::k_key) {
            auto const it = std::lower_bound(m_held_keys.begin(), m_held_keys.end(), edge.scancode);
            bool const present = it != m_held_keys.end() && *it == edge.scancode;
            if (edge.down && !present) m_held_keys.insert(it, edge.scancode);
            if (!edge.down && present) m_held_keys.erase(it);
        } else if (edge.kind == UiScriptEdge::Kind::k_quit) {
            frame.quit = true;
        }
        frame.edges.push_back(UiScriptFrame::Timed{edge, x, y});
    }
    frame.buttons = m_buttons;
    frame.held_keys = m_held_keys;
    m_previous_ms = elapsed_ms;
    m_done = frame.finished;
    return frame;
}

}  // namespace unbound::app
