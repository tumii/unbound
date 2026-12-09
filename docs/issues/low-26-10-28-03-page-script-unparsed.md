# Embedded page scripts are never parsed

Area: serve, tools
Where: `src/unbound/serve/config_page/embed_html.py`, `src/unbound/serve/info_page/make_info_page.py`, `src/unbound/serve/config_server_test.cc`

No step in the build or the suite parses the inline `<script>` of the configure page or the info page: the tests search the served HTML for substrings, and no JavaScript engine is installed in the dev environment. A syntax error (a stray `}` left by an edit reached review this way) disables the whole page and shows up only when a person opens `./play --configure`.

Wanted: a hermetic parse of each embedded script at build or test time (for example a pinned JS parser as a Bazel tool, or the browser panel's own engine in a smoke), failing on a syntax error.

Done when a syntax error in either page script fails `tools/run_tests.sh`.

Decided (plan-sized): QuickJS as a hermetic `cc_binary` tool parses each embedded script.
