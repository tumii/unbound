#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

r"""The PLAYTEST.md pass of check_docs_refs.py: names a step uses must exist, expectations must be absolute.

check_playtest's docstring states the rules in full (kinds, regular expressions, scopes,
exemptions); load_catalog builds the names it checks against from the tree.
"""

import re
from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class CommandWord:
    """One chat command word: a k_command_words row or a k_rule_settings key.

    forcible: valid after /force. votable: valid after /vote. A rule-setting key has both set.
    """
    name: str
    forcible: bool
    votable: bool


@dataclass(frozen=True)
class Catalog:
    """Every name the pass checks against. Built by load_catalog; tests build it directly.

    issue_ids: 'YY-MM-DD-NN' ids of docs/issues/.
    tracked_files: repo-relative '/'-separated paths of tracked files (no directories; the pass
      derives directory prefixes and the top-level directory set from them).
    map_stems: the map catalogue in ascending order.
    internal_maps: the internal stems (a name that is no stem has no effect).
    input_keys: the keys of configs/default.input.cfg.
    function_keys: the F<n> words of docs/KEYS.md and configs/default.input.cfg.
    commands: CommandWord by lower-case name.
    """
    issue_ids: frozenset[str]
    tracked_files: frozenset[str]
    map_stems: tuple[str, ...]
    internal_maps: frozenset[str]
    input_keys: frozenset[str]
    function_keys: frozenset[str]
    commands: Mapping[str, CommandWord]


@dataclass(frozen=True, order=True)
class Finding:
    """One violation.

    line: 1-based line number in the checked text.
    kind: one of 'heading', 'step', 'layout', 'reference', 'issue', 'path', 'map', 'command',
      'key', 'relative'.
    message: free text that contains the offending token verbatim (the step ID, issue id, path,
      map argument, command word, key name or phrase as written).
    """
    line: int
    kind: str
    message: str


_STEP = re.compile(r'^- (P-([A-Z]+)-(\d+)) ')
_AREA = re.compile(r'[A-Z]+')
_REFERENCE = re.compile(r'(?<![\w-])P-([A-Z]+)-(\d+)((?:/\d+)*)(?!\w)')
_ISSUE = re.compile(r'(?<![\d-])\d\d-\d\d-\d\d-\d\d(?![\d-])')
_LABEL = re.compile(r'(?<![\w@/:])//([A-Za-z0-9_/.-]*)')
_MAP_OPTION = re.compile(r'(?:--map|map_path)(?:\s*=\s*|\s+)([^\s`,;)]+)')
_COMMAND_SPAN = re.compile(r'^[/\\!][A-Za-z]')
_BIND_KEY = re.compile(r'\bbind_[a-z0-9_]*[a-z0-9]\b')
_FUNCTION_KEY = re.compile(r'\bF\d{1,2}\b')
_QUOTED = re.compile(r'"[^"]*"')
_RELATIVE = re.compile(
    r'\b(as before|than before|previous build|before this plan|before this change)\b',
    re.IGNORECASE)
_PLACEHOLDER_PATH = set('<>*{}$')
_PLACEHOLDER_MAP_ARGUMENT = set('<>[]|')
_PLACEHOLDER_MAP_OPTION = set('<>$*')
_ASCII_SPACE = ' \t\r\n\v\f'


def _ascii_lower(text):
    return ''.join(chr(ord(c) + 32) if 'A' <= c <= 'Z' else c for c in text)


def match_map_names(names: Sequence[str], needle: str) -> list[str]:
    """The names a chat command's map argument matches; mirrors matchMapNames
    (src/unbound/world/chat_command.hpp). Pure.

    Empty needle: all names, in input order. A name equal to the needle ignoring ASCII case:
    that name alone (the first such name), even when it is a substring of others. Else every name
    containing the needle ignoring ASCII case, in input order; none gives [].
    """
    if not needle:
        return list(names)
    lowered = _ascii_lower(needle)
    for name in names:
        if _ascii_lower(name) == lowered:
            return [name]
    return [name for name in names if lowered in _ascii_lower(name)]


def parse_internal_map_list(text: str) -> list[str]:
    """The stems of an internal-maps manifest; mirrors parseInternalMapList
    (src/unbound/world/map_catalog.hpp). Pure.

    Lines end at '\\n'; '#' and everything after it is a comment; the rest is trimmed of ASCII
    whitespace (space, \\t, \\r, \\v, \\f); an empty remainder is skipped; duplicates are dropped,
    first-occurrence order kept.
    """
    stems = []
    for line in text.split('\n'):
        stem = line.split('#', 1)[0].strip(_ASCII_SPACE)
        if stem and stem not in stems:
            stems.append(stem)
    return stems


def parse_command_table(grammar_text: str, settings_text: str) -> dict[str, CommandWord]:
    """The chat command words from the texts of command_grammar.hpp and rule_settings.hpp. Pure.

    Rows of k_command_words: '{"<name>", BareUse::<id>, <bool>, <bool>, <bool>' with any
    whitespace (newlines included) between tokens; the first bool is forcible, the second votable.
    Rows of k_rule_settings: '{"<key>", RuleSettingKind::<id>,'; each gives forcible=votable=True.
    Rows are read only between a declaration 'std::array<CommandWord, N> k_command_words' (resp.
    'std::array<RuleSetting, N> k_rule_settings') and the next '}};'.
    Raises ValueError naming the table when its declaration is missing or the rows read differ in
    number from N.
    """
    words = {}
    row = re.compile(
        r'\{\s*"([^"]+)"\s*,\s*BareUse::\w+\s*,\s*(true|false)\s*,\s*(true|false)\s*,'
        r'\s*(?:true|false)')
    for name in _table_rows(grammar_text, 'CommandWord', 'k_command_words', row):
        words[name[0]] = CommandWord(name[0], name[1] == 'true', name[2] == 'true')
    row = re.compile(r'\{\s*"([^"]+)"\s*,\s*RuleSettingKind::\w+\s*,')
    for name in _table_rows(settings_text, 'RuleSetting', 'k_rule_settings', row):
        words[name[0]] = CommandWord(name[0], True, True)
    return words


def _table_rows(text, element, table, row):
    declaration = re.search(
        r'std::array<\s*' + element + r'\s*,\s*(\d+)\s*>\s+' + table + r'\b', text)
    if declaration is None:
        raise ValueError(f'cannot read {table}: declaration not found')
    end = text.find('}};', declaration.end())
    body = text[declaration.end():end if end >= 0 else len(text)]
    rows = [m.groups() for m in row.finditer(body)]
    if len(rows) != int(declaration.group(1)):
        raise ValueError(
            f'cannot read {table}: declared size {declaration.group(1)}, read {len(rows)} rows')
    return rows


def load_catalog(root: Path, tracked_files: Iterable[str], issue_ids: Iterable[str]) -> Catalog:
    """The catalogue of the tree at `root`. Reads files under root only; runs no git and no Bazel.

    map_stems: the sorted stems S with 'maps/S_source/S.json' in tracked_files.
    internal_maps: parse_internal_map_list(root/maps/internal_maps.txt); a missing file gives none.
    input_keys: the text before the first '=' (stripped) of every line of
      root/configs/default.input.cfg that holds '=' and does not start with '#' after leading
      space.
    function_keys: every \\bF\\d{1,2}\\b word of root/docs/KEYS.md and
      root/configs/default.input.cfg.
    commands: parse_command_table(root/src/unbound/world/command_grammar.hpp,
      root/unbound/game/rule_settings.hpp).
    \\pre root/configs/default.input.cfg, root/docs/KEYS.md and both table headers exist
      (FileNotFoundError otherwise).
    Raises ValueError from parse_command_table.
    """
    root = Path(root)
    tracked = frozenset(tracked_files)
    stems = sorted({m.group('s') for m in (
        re.fullmatch(r'maps/(?P<s>[^/]+)_source/(?P=s)\.json', name) for name in tracked) if m})
    internal_path = root / 'maps' / 'internal_maps.txt'
    internal = (parse_internal_map_list(internal_path.read_text(encoding='utf-8'))
                if internal_path.is_file() else [])
    input_text = (root / 'configs' / 'default.input.cfg').read_text(encoding='utf-8')
    keys_text = (root / 'docs' / 'KEYS.md').read_text(encoding='utf-8')
    input_keys = set()
    for line in input_text.split('\n'):
        stripped = line.lstrip()
        if '=' in stripped and not stripped.startswith('#'):
            input_keys.add(stripped.split('=', 1)[0].strip())
    function_keys = set(_FUNCTION_KEY.findall(input_text)) | set(_FUNCTION_KEY.findall(keys_text))
    commands = parse_command_table(
        (root / 'src' / 'unbound' / 'world' / 'command_grammar.hpp').read_text(encoding='utf-8'),
        (root / 'unbound' / 'game' / 'rule_settings.hpp').read_text(encoding='utf-8'))
    return Catalog(frozenset(issue_ids), tracked, tuple(stems), frozenset(internal),
                   frozenset(input_keys), frozenset(function_keys), commands)


def _spans(line):
    pieces = line.split('`')
    if len(pieces) % 2 == 0:
        pieces = pieces[:-1]
    return pieces[1::2]


def _path_findings(line, tops_re, catalog, prefixes):
    found = []
    for match in (tops_re.finditer(line) if tops_re else ()):
        token = match.group(0)
        if token.startswith('./'):
            token = token[2:]
        token = token.rstrip('.:')
        token = re.sub(r':\d+$', '', token)
        token = token.rstrip('/')
        if _PLACEHOLDER_PATH & set(token) or token == 'configs/active.cfg':
            continue
        stem = re.fullmatch(r'maps/(.+)\.map\.ubd', token)
        if (token in catalog.tracked_files or token in prefixes or
                (stem and stem.group(1) in catalog.map_stems)):
            continue
        found.append(f'path does not exist in a fresh checkout: {token}')
    for match in _LABEL.finditer(line):
        label = match.group(1)
        if label.endswith('...'):
            label = label[:-3]
        package = label.strip('/')
        base = package + '/' if package else ''
        if (base + 'BUILD.bazel') not in catalog.tracked_files and \
                (base + 'BUILD') not in catalog.tracked_files:
            found.append(f'Bazel package does not exist: //{match.group(1)}')
    return found


def _map_option_findings(line, catalog):
    found = []
    for match in _MAP_OPTION.finditer(line):
        value = match.group(1).rstrip('.')
        if _PLACEHOLDER_MAP_OPTION & set(value) or not value:
            continue
        if value == 'flat' and match.group(0).startswith('--map'):
            continue
        path = value if value.endswith('.map.ubd') else f'maps/{value}.map.ubd'
        if path.startswith('./'):
            path = path[2:]
        stem = re.fullmatch(r'maps/([^/]+)\.map\.ubd', path)
        if (stem and stem.group(1) in catalog.map_stems) or path in catalog.tracked_files:
            continue
        found.append(f'map option names no map a fresh checkout builds: {value}')
    return found


def _command_findings(span, catalog):
    """Returns (command findings, map findings) of one command span."""
    words = span.split()
    name = _ascii_lower(words[0][1:])
    arguments = words[1:]
    if name in ('vote', 'force'):
        if not arguments:
            return [], []
        if _PLACEHOLDER_MAP_ARGUMENT & set(arguments[0]):
            return [], []
        second = _ascii_lower(arguments[0])
        word = catalog.commands.get(second)
        allowed = word is not None and (word.votable if name == 'vote' else word.forcible)
        if not allowed:
            return [f'/{name} does not take: {arguments[0]}'], []
        name, arguments = second, arguments[1:]
    elif name not in catalog.commands:
        return [f'unknown chat command: {words[0]}'], []
    map_found = []
    if name in ('map', 'mode', 'dev_test_map'):
        index = 1 if name == 'mode' else 0
        if index < len(arguments) and not _PLACEHOLDER_MAP_ARGUMENT & set(arguments[index]):
            map_found = _map_argument_findings(name, arguments[index], catalog)
    return [], map_found


def _map_argument_findings(name, argument, catalog):
    internal = [s for s in catalog.map_stems if s in catalog.internal_maps]
    if name == 'dev_test_map':
        matches = match_map_names(catalog.map_stems, argument)
        if len(matches) == 1 and matches[0] in catalog.internal_maps:
            return []
        if len(matches) == 1:
            return [f'/dev_test_map takes an internal map, {argument} is listed (use /force map)']
        return [f'/dev_test_map {argument} matches {len(matches)} maps: {", ".join(matches)}']
    listed = [s for s in catalog.map_stems if s not in catalog.internal_maps]
    matches = match_map_names(listed, argument)
    if len(matches) == 1:
        return []
    if not matches:
        if len(match_map_names(internal, argument)) == 1:
            return [f'internal map, use /dev_test_map: {argument}']
        return [f'no listed map matches: {argument}']
    return [f'map argument {argument} matches several maps: {", ".join(matches)}']


def check_playtest(text: str, catalog: Catalog) -> list[Finding]:
    r"""The findings of the PLAYTEST rules over `text`, sorted by (line, kind, message), identical
    findings collapsed. Pure. Empty for a text that breaks no rule (an empty text included).

    The text is read line by line, numbered from 1. A line whose stripped text starts with three
    backticks toggles a fenced block; the fence lines and the lines inside a fence are "code
    lines". Backtick spans are the pieces at odd indexes (1, 3, ...) of ``line.split('`')`` for a
    non-code line; when the line holds an odd number of backticks, the last piece is not a span.
    Each finding is (line, kind, message); the message contains the offending token verbatim.
    In the table, `\|` inside a regular expression or a character list is the Markdown escape of
    a plain `|`; the regular expressions are Python `re` syntax, matched with re.search or
    re.finditer per line (the `relative` one with re.IGNORECASE).

    | Kind | Rule | Applies to |
    |---|---|---|
    | heading | A line starting `## ` whose first word is not `[A-Z]+`, or whose first word an
      earlier `## ` heading already used. Either way the line opens a section whose area is its
      first word. | non-code lines |
    | step | A step line is `^- (P-([A-Z]+)-(\d+)) ` (column 0). Its ID occurs on no earlier step
      line; its area equals the first word of the nearest `## ` heading above; a step line before
      any heading is a finding. | non-code lines |
    | layout | A column-0 line starting `- ` that is not a step line; and, after the first step
      line of a section (until the next `## `), a non-blank line that is not a step line and does
      not start with whitespace. | non-code lines |
    | reference | Every match of `(?<![\w-])P-([A-Z]+)-(\d+)((?:/\d+)*)(?!\w)` names the step
      `P-<A>-<N>`, and each `/<M>` continuation names `P-<A>-<M>`; each must be a step line's ID
      somewhere in the text. | lines after the first `## ` heading |
    | issue | Every match of `(?<![\d-])\d\d-\d\d-\d\d-\d\d(?![\d-])` is in
      `catalog.issue_ids`. | all lines |
    | path | A token matching ``(?<![^\s`("'=\[])(?:\./)?(<top>)/[^\s`"'()\[\],;]*``, where `<top>`
      is a first component of a tracked file that has a `/`, not starting with `.`; the token is
      the match without its optional leading `./`; strip trailing `.` and `:`, then a trailing
      `:<digits>` line suffix, then a trailing `/`. Skipped when it contains any of `<>*{}$` or
      equals `configs/active.cfg`. Valid when it is a tracked file, a proper directory prefix of
      one, or `maps/<stem>.map.ubd` with `<stem>` in `catalog.map_stems`. Bazel labels: every
      match of `(?<![\w@/:])//([A-Za-z0-9_/.-]*)`: the package is the group with a trailing
      `/...` and `/` removed; valid when `<package>/BUILD.bazel` or `<package>/BUILD` (root:
      `BUILD.bazel` or `BUILD`) is tracked. | all lines |
    | map | In a command span (see `command`) after preamble removal: `map` takes its 1st
      argument, `mode` its 2nd (when present), `dev_test_map` its 1st. An argument holding any of
      `<>[]\|` is skipped. `map`/`mode`: `match_map_names(listed, arg)` must give exactly one
      stem, `listed` = `catalog.map_stems` minus `catalog.internal_maps` in catalogue order; none
      with exactly one internal match is the finding "internal map, use /dev_test_map"; several
      name them. `dev_test_map`: `match_map_names(map_stems, arg)` must give exactly one stem and
      it must be internal. And on every line: each match of
      `(?:--map\|map_path)(?:\s*=\s*\|\s+)([^\s`,;)]+)` whose value, after trailing `.`
      characters are stripped (a sentence-ending period is no part of it; an empty value is
      skipped), holds none of `<>$*`: `flat`
      after `--map` is valid; otherwise `p` = the value if it ends in `.map.ubd` else
      `maps/<value>.map.ubd`, minus a leading `./`; valid when `p` is `maps/<stem>.map.ubd` with
      `<stem>` in `map_stems`, or `p` is a tracked file. | command spans; all lines for `--map`
      and `map_path` |
    | command | A command span is a backtick span whose stripped text starts with `/`, `\` or
      `!` followed by an ASCII letter and whose first word has no other `/`. Its words are split
      on whitespace; the name is the first word without its prefix, lower-cased. When the name is
      `vote` or `force` and a second word follows (one holding any of `<>[]\|` is a placeholder and is
      skipped): that word (lower-cased) must be a
      `catalog.commands` entry with `votable` (after `vote`) or `forcible` (after `force`) set,
      and it becomes the name with the remaining words as arguments. Otherwise the name must be a
      `catalog.commands` key; a bare `vote` or `force` is valid. | non-code lines |
    | key | Every `\bbind_[a-z0-9_]*[a-z0-9]\b` is in `catalog.input_keys`. Every `\bF\d{1,2}\b`
      outside `"..."` pairs on the line is in `catalog.function_keys`. | non-code lines |
    | relative | Every case-insensitive `\b(as before\|than before\|previous build\|before this
      plan\|before this change)\b`. | all lines |

    Exemptions: step references in the file preamble (lines before the first `## ` heading) are
    not checked, all other checks apply to it; only tokens whose first component is a tracked
    top-level directory are paths, so `generated/`, `replays/`, `bazel-bin/`, `$TMPDIR/...`,
    `~/...` and `./play` are never checked; commands are checked in backtick spans only and a
    span whose first word holds a second `/` is a path; rule-setting keys are
    `catalog.commands` entries with forcible and votable set; internal maps are valid values of
    `--map` and `map_path`.
    """
    prefixes = set()
    for name in catalog.tracked_files:
        parts = name.split('/')
        for i in range(1, len(parts)):
            prefixes.add('/'.join(parts[:i]))
    tops = sorted({n.split('/')[0] for n in catalog.tracked_files
                   if '/' in n and not n.startswith('.')})
    tops_re = None
    if tops:
        tops_re = re.compile(
            r'''(?<![^\s`("'=\[])(?:\./)?(?:''' + '|'.join(re.escape(t) for t in tops) +
            r''')/[^\s`"'()\[\],;]*''')
    lines = text.split('\n')
    codes = []
    in_fence = False
    for line in lines:
        if line.strip().startswith('```'):
            codes.append(True)
            in_fence = not in_fence
        else:
            codes.append(in_fence)
    step_ids = set()
    first_heading = None
    for index, line in enumerate(lines):
        if codes[index]:
            continue
        if first_heading is None and line.startswith('## '):
            first_heading = index
        step = _STEP.match(line)
        if step:
            step_ids.add(step.group(1))

    found = set()

    def add(number, kind, message):
        found.add(Finding(number, kind, message))

    area = None
    seen_areas = set()
    seen_steps = set()
    section_has_step = False
    for index, line in enumerate(lines):
        number = index + 1
        code = codes[index]
        if not code:
            if line.startswith('## '):
                words = line[3:].split()
                word = words[0] if words else ''
                if not _AREA.fullmatch(word):
                    add(number, 'heading', f'heading area is not upper-case letters: {word}')
                elif word in seen_areas:
                    add(number, 'heading', f'heading area used twice: {word}')
                seen_areas.add(word)
                area = word
                section_has_step = False
            else:
                step = _STEP.match(line)
                if step:
                    step_id = step.group(1)
                    if step_id in seen_steps:
                        add(number, 'step', f'step ID used twice: {step_id}')
                    seen_steps.add(step_id)
                    if area is None:
                        add(number, 'step', f'step before any heading: {step_id}')
                    elif step.group(2) != area:
                        add(number, 'step', f'step {step_id} is under the heading {area}')
                    section_has_step = True
                elif line.startswith('- '):
                    add(number, 'layout', f'bullet at column 0 that is no step: {line[:60]}')
                elif section_has_step and line.strip() and not line[0].isspace():
                    add(number, 'layout', f'unindented line inside a section: {line[:60]}')
        if first_heading is not None and index >= first_heading:
            for match in _REFERENCE.finditer(line):
                area_name = match.group(1)
                ids = [f'P-{area_name}-{match.group(2)}']
                ids += [f'P-{area_name}-{m}' for m in match.group(3).split('/') if m]
                for ref in ids:
                    if ref not in step_ids:
                        add(number, 'reference', f'no step {ref}')
        for match in _ISSUE.finditer(line):
            if match.group(0) not in catalog.issue_ids:
                add(number, 'issue', f'no issue file for {match.group(0)}')
        for message in _path_findings(line, tops_re, catalog, prefixes):
            add(number, 'path', message)
        for message in _map_option_findings(line, catalog):
            add(number, 'map', message)
        for match in _RELATIVE.finditer(line):
            add(number, 'relative', f'relative expectation: {match.group(0)}')
        if code:
            continue
        for span in _spans(line):
            stripped = span.strip()
            if not _COMMAND_SPAN.match(stripped) or '/' in stripped.split()[0][1:]:
                continue
            command_found, map_found = _command_findings(stripped, catalog)
            for message in command_found:
                add(number, 'command', message)
            for message in map_found:
                add(number, 'map', message)
        for match in _BIND_KEY.finditer(line):
            if match.group(0) not in catalog.input_keys:
                add(number, 'key', f'unknown key binding: {match.group(0)}')
        for match in _FUNCTION_KEY.finditer(_QUOTED.sub('', line)):
            if match.group(0) not in catalog.function_keys:
                add(number, 'key', f'function key not in KEYS.md: {match.group(0)}')
    return sorted(found)
