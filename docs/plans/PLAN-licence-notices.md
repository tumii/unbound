# PLAN-licence-notices: every package carries its licence and its libraries' notices

Status: ready
Pair: normal
Backlog source: none; developer decision 2026-12-22 on ISSUE 26-12-22-05 ("we must strictly adhere to licensing rules")
Concept sources: none
Owner of the plan: planner + developer.

## Goal

The client and server packages carry the project's licence and the notice of every third-party work inside them, and the repository carries the notice of every work it vendors. A test fails when a new library arrives without a notice. The converted Tribes maps stay an open decision that blocks a public release; this plan writes that down where a release is made.

## Scope

- In: `LICENSE.md` and one `THIRD-PARTY-NOTICES.txt` in the Windows zip, the Linux tar and the server tar; the missing licence texts below `third_party/`; the completeness test; the correction of `LICENSE.md`; a pointer in the three package READMEs; a new issue for the converted maps. Closes ISSUE 26-12-22-05.
- Out:
  - Which maps the packages ship, and whether the converted maps stay in the public repository (developer: decide later). No map, map group or zip content changes.
  - The classic and raw map zips get no licence file: what they may hold is that same decision. The raw zips already hold each photo sky's `LICENSE.txt`.
  - An in-game or in-panel licence page; licences of build and test tools that ship in no package (googletest, QuickJS, Bazel rules).

## Current state

- `dist/BUILD.bazel`: `:data` is the OS-independent half of both client packages (`:unbound_windows_zip`, `:unbound_linux_tar`, and `:data_zip` for `:layout_test`); the server tar has its own `:server_*` rules. No licence file is named anywhere; the link `# ISSUE 26-12-22-05` stands above `:linux_bin`. The comments above `:unbound_linux_tar` and `:unbound_server_linux_tar` list the exact entries, and `layout_test.py`, `linux_layout_test.py` and `server_layout_test.py` pin them.
- Linked third-party targets, by `bazel query 'kind("cc_library|cc_import|cmake", deps(//src/unbound/app:main + //src/unbound/app:server_main + //src/unbound/world:map_compile))' --noimplicit_deps --notool_deps` (2026-12-22): `//third_party/json:json`, `//third_party/sdl3:sdl3_linux`, `//third_party/stb:stb_image`, `:stb_image_write`, `@fmt`, `@imgui` (4 targets), `@miniupnpc`, `@mp-units`, `@sdl3_windows` (2 targets), `@rules_cc//:link_extra_lib` (empty).
- Licence texts at hand: `@fmt//:LICENSE` (exported by its BUILD file), `LICENSE.txt` in `@imgui`, `LICENSE` in `@miniupnpc`, `LICENSE.md` in `@mp-units` (not exported by our overlays `third_party/<x>/BUILD.<x>.bazel`).
- `third_party/json/json.hpp` (3.11.3) names its licence only by `SPDX-License-Identifier: MIT` lines: the public repository distributes it without the MIT text. `third_party/stb/*.h` end with their own two-licence text.
- `@imgui` compiles in two fonts with their own notices (`imgui_draw.cpp`, "Default font data"): ProggyClean, MIT, (c) 2004, 2005 Tristan Grimmer; ProggyForever, MIT, (c) 2026 Disco Hello, (c) 2019, 2023 Tristan Grimmer.
- SDL 3.4.14 (zlib licence) compiles in code under other licences; the list is in Design 3.
- Assets in the packages: the stand-in voices, synthesized with Kokoro-82M (Apache-2.0 weights, `sounds/voice/README.md`); Poly Haven photo skies (CC0) baked into `ubdev_rolling_hills`, `ubdev_ski_school` and `dangerous_crossing_t2`.
- `LICENSE.md` puts everything outside `third_party/` under the author's CC BY-NC 4.0. That is wrong for the maps converted from Tribes game files (`maps/tools/README.md`, "Source data"), for `maps/tools/darkstar_volume.py` (MIT, (c) 2025-2026 shadoh420, notice in the file) and for the CC0 skies.

## Design

1. **Two files per package**, at the root of `unbound/` and `unbound-server/`: `LICENSE.md` (the repository's, byte for byte) and `THIRD-PARTY-NOTICES.txt`. All packages get the same notices file. The server links fewer libraries than it names; the file's first paragraph says so.
2. **`THIRD-PARTY-NOTICES.txt` is generated** by a genrule from the licence files themselves, so a library update brings its text along. New package `dist/notices/`:
   - `components.bzl`: `COMPONENTS`, a list of `(key, title, [labels])`. `key` is the repository or `third_party` directory name: `fmt`, `imgui`, `json`, `miniupnpc`, `mp-units`, `sdl3`, `stb`, plus the key `assets`. This list is the only place a component is named.
   - `gen_notices.py` (a `py_binary`, as `serve`'s generators are, because a Windows host has no bare `python3`): writes the intro, a list of the titles, then per component a rule of 80 `=`, the title, a rule, and its files' text in order. UTF-8, LF line ends, no trailing blanks changed.
   - `ASSETS.txt`: the voices (Kokoro-82M by hexgrad, Apache-2.0 weights; the clips are its output, trimmed and normalized) and the two Poly Haven skies (name, CC0 1.0, URL, as in the maps' `LICENSE.txt` files).
3. **Texts added below `third_party/`:**
   - `json/LICENSE.MIT`: the MIT text with the copyright lines `json.hpp` states: Niels Lohmann 2013-2023, Björn Hoehrmann 2008-2009, Florian Loitsch 2009, Evan Nemerson 2016-2021, The Abseil Authors 2018.
   - `stb/LICENSE`: the closing two-licence comment of `stb_image_write.h`, verbatim.
   - `imgui/FONTS-LICENSE.txt`: the two font notices above, each followed by the MIT text.
   - `sdl3/NOTICES.txt`: written by hand from the SDL 3.4.14 sources, first line `Notices of SDL 3.4.14 and the code it contains.` SDL's own `LICENSE.txt` comes first, copied in rather than read from `@sdl3_src`: exporting it would change that repository's file set, which is the input of the SDL build, and make every machine rebuild SDL. Then, each verbatim from the named file below `@sdl3_src` (`$(bazel info output_base)/external/+http_archive+sdl3_src/`):

     | Part | Take the text from |
     |---|---|
     | Valve controller code (zlib) | `src/joystick/controller_type.h` |
     | Other authors under SDL's zlib text (Katharine Chui, Simon Wood, Michal Malý, Mitchell Cairns, Collabora) | names from the files' heads; the text once |
     | hidapi: the BSD-style licence is chosen of its three | `src/hidapi/LICENSE-bsd.txt`, and one line stating the choice |
     | yuv2rgb (BSD) | `src/video/yuv2rgb/LICENSE` |
     | libm (Sun Microsystems) | `src/libm/k_cos.c` |
     | keysym table (X.Org, Red Hat, Oracle) | `src/events/imKStoUCS.c` |
     | EDID parser (Red Hat) | `src/video/x11/edid-parse.c` |
     | XSETTINGS client (Red Hat, Igalia) | `src/video/x11/xsettings-client.c` |
     | Khronos headers: Vulkan, EGL, video codecs (Apache-2.0), OpenGL ES (MIT) | the copyright lines below `src/video/khronos/`, LunarG and Valve included |
     | Direct3D headers (Microsoft, MIT) | `src/video/directx/d3d12.h` |
     | Wayland protocols | every distinct copyright line and every distinct licence text of `wayland-protocols/*.xml` |
     | miniz, stb_image (public domain) | one line each |

     The Apache-2.0 text appears once at the end, copied from `$(bazel info output_base)/external/rules_cc+/LICENSE`. Not compiled into our builds, so left out: `src/video/openvr/` (`SDL_OPENVR` defaults to OFF) and the qnx, android, ios and netbsd parts.
   - To find a notice the table misses, run `grep -rhIiE "copyright *(\(c\)|©|[12][0-9]{3})"` over `src`, `include/SDL3` and `wayland-protocols`, without the left-out folders. Every author it prints other than Sam Lantinga is in `NOTICES.txt`.
   - `MODULE.bazel`, comment above `sdl3_src`: raising the version means reviewing `third_party/sdl3/NOTICES.txt`.
4. **Overlay exports:** `exports_files` for the licence file in `BUILD.imgui.bazel`, `BUILD.miniupnpc.bazel` and `BUILD.mp-units.bazel`; in `third_party/{imgui,json,sdl3,stb}/BUILD.bazel` for the new files; `LICENSE.md` from the root `BUILD.bazel`.
5. **`dist/BUILD.bazel`:** `:data_licences` (prefix `unbound`, in `:data`) and `:server_licences` (prefix `unbound-server`, in `:unbound_server_linux_tar`), mode as the other data files. The entry lists in the target comments name the two files. The issue link goes.
6. **Completeness test** `//dist/notices:components_test`:
   - a `genquery` `:linked_libraries` with the query of "Current state" as its expression, the three binaries as `scope` and `opts = ["--noimplicit_deps", "--notool_deps"]`;
   - the test maps each label to a key and fails, naming the label, when a key is not in `COMPONENTS`. Rule: `//third_party/<x>...` gives `<x>`; an external label gives its repository name without `@`, without Bazel's module and extension parts (`fmt+` gives `fmt`, `+http_archive+imgui` gives `imgui`); `sdl3_src` and `sdl3_windows` give `sdl3`; `rules_cc` and labels below `//src` and `//unbound` are skipped.
   - `bazel query` gives the list above; that `genquery` gives the same was not run. Build it alone first (Sequencing 3). If Bazel 9.3.0 refuses it, leave out the genquery and its test, state the reason in the commit message, and file an issue (low, area dist, "No test notices a library without a licence notice"); the rest of the plan stands.
7. **`LICENSE.md`**, after the paragraph on commercial use, a section "Not covered by this licence":
   - the maps converted from the game files of Starsiege: Tribes, Tribes 2 and Tribes: Ascend, sources and baked files: `maps/t1_*`, `maps/t2_*`, `maps/ta_*` and every `maps/*_t1*`, `*_t2*`, `*_ta*`. Their terrain and layout come from those games and belong to their owners. This licence grants no rights to them, and the author claims none.
   - the photo skies named by a `LICENSE.txt` beside them (CC0 1.0, Poly Haven);
   - files whose own header names another licence (for example `maps/tools/darkstar_volume.py`, MIT).

   Its last line gains: the packages list the notices in `THIRD-PARTY-NOTICES.txt`. `README.md`, "License": append "Maps converted from the Tribes games are not covered."
8. **Package READMEs** (`README.txt`, `README-linux.txt`, `README-server.txt`), last section in each file's own style: `Licences. LICENSE.md is the game's licence. THIRD-PARTY-NOTICES.txt names the libraries and other works in this package and their terms.`
9. **The open decision** becomes an issue file, severity `high`, area `dist`, with the day's next free ID and this content, and is linked as `# ISSUE <id> ...` above `:classic_t1_maps` in `dist/BUILD.bazel` and in the header comment of `.github/workflows/release.yml` ("The draft must not be published before ISSUE <id> is decided"):

   > **Decide: may the packages ship maps converted from the Tribes games?** The terrain of the `t1_`, `t2_` and `ta_` maps is taken sample by sample from the game files, and the nine remakes in `//maps:default` (`arx_novena_ta`, `dangerous_crossing_t1/t2/ta`, `katabatic_t2/ta`, `raindance_t1/t2/ta`) derive from it. The repository records no permission. They are in the classic zips, the raw zips, the client and server packages and the public repository. Options: leave them out of the packages; ship no map but let players convert them from their own install, as `tools/voice/import_t2_voices.py` does for voices; keep only the remakes; ask the owners. The planner recommends the first until a permission exists.
   > Done when the developer has decided for the packages and for the repository. **Blocks publishing any release.**

### Public API sketch

No C++ API. Contracts the tests rest on:

```python
"""gen_notices.py --out FILE [--component TITLE FILE [FILE ...]]...

Writes the notices file: an introduction, the titles in the given order, then for each component a
line of 80 '=', its title on a line of its own, a second such line, and the contents of its files in
order. File contents appear unchanged except that CRLF becomes LF. Exit 2, and no output file, when
a component has no file, a file is missing, is empty or is not UTF-8, or a title is given twice."""
```

`:unbound_linux_tar`, `:unbound_windows_zip`, `:data_zip`: exactly the present entries plus `unbound/LICENSE.md` (the bytes of the repository's) and `unbound/THIRD-PARTY-NOTICES.txt` (the bytes of `//dist/notices:third_party_notices`). `:unbound_server_linux_tar`: the same two below `unbound-server/`.

### Blast radius

No header changes. `//dist:data` has 7 dependents, all in `//dist`. The overlay BUILD edits refetch imgui (116 dependents), miniupnpc and mp-units once; their compile inputs keep their contents, so compiled results should come from the cache. `third_party/json/BUILD.bazel` gets an export only. New files: about 9; changed: about 16, most by a line or two, in `dist/`, `third_party/` and the root. No `src/` file changes. About 80 coder turns, a third of them on `sdl3/NOTICES.txt`.

### Derived data

None: baked maps, hashes and versions are untouched.

## Acceptance criteria

1. Each client package and the server package holds exactly its present entries plus the two files.
2. `THIRD-PARTY-NOTICES.txt` holds, in full, the licence text of each of the seven library components and the assets part, and each text of Design 3's table.
3. Every copyright holder the grep of Design 3 prints is in `third_party/sdl3/NOTICES.txt`.
4. `components_test` is green, and red when a component is removed from `COMPONENTS` (or Design 6's fallback was taken and its issue exists).
5. `LICENSE.md` no longer claims the converted maps, the CC0 skies or files with a licence of their own.
6. The new issue file exists and is linked in `dist/BUILD.bazel` and `release.yml`; ISSUE 26-12-22-05's file and link are gone.
7. No map group, and no content of a classic or raw zip, changes.

## Test contract

- `gen_notices.py` (`//dist/notices:gen_notices_test`): one component with one file; several with several files (order, headings, contents); CRLF input; each exit-2 case (no file for a component, missing, empty, not UTF-8, title twice) leaves no output file.
- Layout tests: the expected sets grow by the two entries; the bytes of both equal their sources, for the client tar, the data zip and the server tar.
- The built notices file holds the text of every file `COMPONENTS` names (compare contents, not chosen phrases).
- `components_test`: the label rule for each form in Design 6, an unknown repository (fails and names the label), and the real query.
- Smoke: `//dist:linux_layout_test` on the real tar.
- Not to be tested: the wording of the introduction, of `ASSETS.txt` or of `LICENSE.md`; the number of components.

## Playtest steps

None of its own. P-MAP-141 (`tools/package-linux.sh`) and P-MAP-142 (the Windows zip) stay as they are; the Windows zip takes the same `:data` the Linux tests check.

## Sequencing

1. Texts below `third_party/`, exports, the `MODULE.bazel` comment.
2. `dist/notices/`: generator, `ASSETS.txt`, `COMPONENTS`, the genrule.
3. The genquery, built alone; then `components_test`, or the fallback.
4. `dist/BUILD.bazel`, the READMEs; the old issue's file and link go.
5. `LICENSE.md`, `README.md`, the new issue and its two links.

Layout tests are red between step 4 and the tester's update of the expected sets; the coder leaves them to the tester and says so in the commit message. Runs beside `PLAN-editor-ask-before-loss` (disjoint files).

## Out of scope / follow-ups

- What happens to the converted maps: the new issue; a plan follows the developer's decision.
- A licence page in the configure panel.

## Not established

The planner is not a lawyer: the list of notices was read from the sources, not reviewed by one. The genquery and the cache behaviour after the overlay edits were not run.

## Open questions

None for this plan. The maps decision is the new issue and blocks a public release, not this plan.
