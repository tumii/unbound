/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// Compile-checks the scripts of JavaScript and HTML files with QuickJS, without running them.
///
/// Usage: `js_check FILE...`
///
/// - A path ending in `.js` is one classic script starting at line 1. A path ending in `.html`
///   or `.htm` contributes its inlineScripts(). Each script is compiled and never run: classic
///   and module scripts through `JS_Eval` with `JS_EVAL_FLAG_COMPILE_ONLY`, JSON through
///   `JS_ParseJSON`.
/// - A failing script prints one stdout line, `<path>:<line>:<col>: <message>`. `<message>` is
///   the error converted to a string; `<line>:<col>` is the first `<path>:<line>:<col>` found in
///   the error's stack, both as file positions. When the stack holds none, the line is
///   `<path>: <message>`.
/// - After all files, stdout ends with `js_check: <n> scripts, <f> failed`. The exit code is 0
///   when f is 0, else 1.
/// - Exit code 2, with a line on stderr and no summary: no arguments, an unreadable file, or a
///   path with another extension. Files before the offending one may already have printed their
///   error lines.

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "quickjs.h"
#include "tools/js_check/html_scripts.hpp"

namespace {

using unbound::tools::PageScript;
using unbound::tools::ScriptKind;

/// \brief Whether `s` ends with `suffix`.
bool endsWith(std::string_view s, std::string_view suffix) {
    return s.size() >= suffix.size() && s.substr(s.size() - suffix.size()) == suffix;
}

/// \brief The `<line>:<col>` that follows the first occurrence of `path:` in `stack`.
/// \detail Returns an empty string when `stack` holds no `path:<digits>:<digits>`.
std::string stackPosition(std::string const& stack, std::string const& path) {
    std::string const needle = path + ":";
    std::size_t pos = 0;
    while ((pos = stack.find(needle, pos)) != std::string::npos) {
        std::size_t i = pos + needle.size();
        std::size_t const line_begin = i;
        while (i < stack.size() && stack[i] >= '0' && stack[i] <= '9') ++i;
        if (i > line_begin && i < stack.size() && stack[i] == ':') {
            std::size_t const col_begin = ++i;
            while (i < stack.size() && stack[i] >= '0' && stack[i] <= '9') ++i;
            if (i > col_begin) return stack.substr(line_begin, i - line_begin);
        }
        pos += needle.size();
    }
    return {};
}

/// \brief Converts a JS value to a std::string, or `fallback` when it has no string form.
std::string toText(JSContext* ctx, JSValue value, char const* fallback) {
    char const* const text = JS_ToCString(ctx, value);
    if (text == nullptr) return fallback;
    std::string out = text;
    JS_FreeCString(ctx, text);
    return out;
}

/// \brief Compiles (never runs) one script and prints its error line on failure.
/// \detail The script is compiled behind `first_line - 1` newlines, so the engine's lines are
///   the file's lines. Returns true when the script compiles or parses.
bool check(std::string const& path, PageScript const& script) {
    JSRuntime* const rt = JS_NewRuntime();
    JSContext* const ctx = JS_NewContext(rt);
    std::string const source = std::string(script.first_line - 1, '\n') + script.text;
    JSValue result;
    if (script.kind == ScriptKind::k_json) {
        result = JS_ParseJSON(ctx, source.c_str(), source.size(), path.c_str());
    } else {
        int const flags =
            (script.kind == ScriptKind::k_module ? JS_EVAL_TYPE_MODULE : JS_EVAL_TYPE_GLOBAL) |
            JS_EVAL_FLAG_COMPILE_ONLY;
        result = JS_Eval(ctx, source.c_str(), source.size(), path.c_str(), flags);
    }
    bool ok = true;
    if (JS_IsException(result)) {
        ok = false;
        JSValue const error = JS_GetException(ctx);
        std::string const message = toText(ctx, error, "error");
        JSValue const stack = JS_GetPropertyStr(ctx, error, "stack");
        std::string const position = stackPosition(toText(ctx, stack, ""), path);
        if (position.empty()) {
            std::printf("%s: %s\n", path.c_str(), message.c_str());
        } else {
            std::printf("%s:%s: %s\n", path.c_str(), position.c_str(), message.c_str());
        }
        JS_FreeValue(ctx, stack);
        JS_FreeValue(ctx, error);
    }
    JS_FreeValue(ctx, result);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return ok;
}

}  // namespace

/// \brief Entry point; see the file comment for the command-line contract and exit codes.
int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: js_check FILE.js|FILE.html...\n");
        return 2;
    }
    int failures = 0;
    int scripts = 0;
    for (int i = 1; i < argc; ++i) {
        std::string const path = argv[i];
        std::ifstream in(path, std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "js_check: cannot read %s\n", path.c_str());
            return 2;
        }
        std::ostringstream buffer;
        buffer << in.rdbuf();
        std::string const text = buffer.str();
        std::vector<PageScript> list;
        if (endsWith(path, ".js")) {
            list.push_back(
                PageScript{.kind = ScriptKind::k_classic, .first_line = 1, .text = text});
        } else if (endsWith(path, ".html") || endsWith(path, ".htm")) {
            list = unbound::tools::inlineScripts(text);
        } else {
            std::fprintf(stderr, "js_check: %s is neither .js nor .html\n", path.c_str());
            return 2;
        }
        for (PageScript const& script : list) {
            ++scripts;
            if (!check(path, script)) ++failures;
        }
    }
    std::printf("js_check: %d scripts, %d failed\n", scripts, failures);
    return failures == 0 ? 0 : 1;
}
