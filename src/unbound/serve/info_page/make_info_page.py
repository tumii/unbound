#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Builds the unbound info page: one self-contained HTML file (home, gameplay, equipment, stats,
engine, visuals, story, the original design sheets with their accepted deviations, about, developer
blog) and a C++ header that embeds it for the config server's GET /info. With a query string containing `embedded`, the
page hides its wordmark; the bytes served are the same.

Inputs:
  --template   info_page.html, the page with its <!--__NAME__--> markers
  --timeline   timeline.json, the developer blog: a list of {date, title, body, tags}
  --logo-hpp   logo_svg.hpp, whose shield mark is the home page and whose word mark is the wordmark
  --stats      the JSON printed by //tools/info_stats: {global, suits, weapons} from the game's own
               tables; the equipment tab and every number marker are filled from it.
               `global.game_version` must match [0-9]{4}[A-Z], else exit 1 with "stats:
               game_version must be YYCWA".
  --pictures   any number of .webp files; each is embedded as a data: URI at its PICTURE_<STEM>
               marker
  --design     the design sheets (*.csv) and deviation notes (deviation-*.md), in any order
  --background the background docs (world.md, suit.md, core.md, deep.md, merc.md): the story tab
               quotes each file's `## Summary` verbatim and draws its `## Colours` table as swatches
Outputs:
  --out-html   the standalone page
  --out-hpp    the header holding `k_info_page_html`

A deviation note names its sheet in backticks on its `CSV:` line and pins the row either by a
quoted fragment of the row's text (optionally led by `key:` naming the row's first cell) or by
`column \\`key\\``. `--strict` exits 1 when a note pins no row.

Page shape:
- `nav.tabs` holds exactly nine links, in this order of data-page: gameplay, equipment, stats,
  engine, visuals, story, design, about, blog; each href is `#<data-page>`; the design link
  reads "a 2013 original", every other link reads its data-page; only the blog link carries
  class `push`.
- One `section.page` per page, id `page-<name>` for home, gameplay, equipment, stats, engine,
  visuals, story, design, about, blog; no other element has class `page`.
- `header.top .bar` holds one `span#game-version` as the next element after `a.wordmark`; its
  text is the stats JSON's `global.game_version`.
- `page-home` holds one `div.home-mark` containing the `k_logo_mark_svg` SVG, and no text.
- `page-stats` holds, in this order, `stats-suits` (the suit table: `table.stats` whose head
  row has one column per suit), `stats-damage` (`.graph-viewer` and `script#weapon-graph-data`)
  and `stats-weapon-table` (`table.weapon-table`). `page-equipment` holds no `table`, no
  `.graph-viewer` and no `#weapon-graph-data`.
- The grenade note links `#stats/weapon-table`.
- `page-design`'s `h2` reads "A 2013 Original".
- `page-about` holds `section#about-game` with `h3` "About the game" and
  `section#about-author` with `h3` "About the author", each followed by three `p`.
- Each of `story-core`, `story-deep`, `story-merc` holds one `figure.concept` with one `img`
  whose src starts with `data:image/webp;base64,` and whose title is "AI-generated, non-final
  concept art", and a `figcaption` with the same text.
- `engine-windows` holds no `.badge`; `engine-browser` holds one `.badge.planned`.
  `visuals-colours` holds one `.badge.partial` and no `.badge.planned`.
- No element id or `#equipment/weapon-` link is made from a HIDDEN_WEAPONS row's card slug,
  and the row's display name appears nowhere on the page.

Every build checks the weapon schedule against the emitted times to kill: a mismatch, or a
graph-data ValueError, prints its message (for a schedule mismatch naming weapon and suit) to
stderr and exits 1, writing no output.

A sheet listed in COLUMN_BANDS continues, from the row whose first cell is the listed text, as
side-by-side sections: each non-empty cell of that row starts a band of columns that runs to the
next one, and every band is rendered as a section of its own.
"""
import argparse
import base64
import csv
import html
import json
import pathlib
import re
import sys

RAW_DELIMITER = 'INFO'
SHEET_ORDER = (
    'core features', 'fluff', 'gameplay', 'movement', 'gunplay', 'loadout', 'netcode', 'hud',
    'menus', 'spectating', 'gametypes', 'progression', 'armors - public summary',
    'weapons - public summary', 'numbers - armors', 'numbers - weapons')
COLUMN_BANDS = {'numbers - weapons': 'grenades / the "arm-slot"'}
NOT_PLANNED_TAG = 'currently not planned to be adopted'
# Parts of the sheets the game does not plan to adopt, drawn greyed with NOT_PLANNED_TAG.
# Rows: a data row whose first cell after the margin that is not a slot label `(...)` equals a
# listed name, or starts with it followed by ` (`. Headings: a heading and every row up to the
# next heading. Sections: a whole section, by its label.
NOT_PLANNED_ROWS = {
    'numbers - weapons': ('beamgun', 'blaster', 'energy rifle', 'unstable matter gun'),
    'weapons - public summary': ('beamgun', 'blaster', 'energy rifle', 'unstable matter gun'),
}
NOT_PLANNED_HEADINGS = {'loadout': ('packs',)}
NOT_PLANNED_SECTIONS = {'numbers - weapons': ('pack',)}
SLOT_LABEL = re.compile(r'\([^()]{1,20}\)')
SIZE_LABELS = {'small': 'S', 'medium': 'M', 'large': 'L'}


def esc(text):
    return html.escape(text, quote=True)


def slug(text):
    return re.sub(r'[^a-z0-9]+', '-', text.lower()).strip('-')


def sheet_name(path):
    """`unbound - numbers - armors.csv` -> `numbers - armors`."""
    stem = pathlib.Path(path).stem
    return stem[len('unbound - '):] if stem.startswith('unbound - ') else stem


def normalise(text):
    """Lower case, brackets dropped, whitespace collapsed: `2[s]` and `2s` compare equal."""
    return ' '.join(re.sub(r'[\[\]]', '', text).lower().split())


def number(value, digits=2):
    """`value` with at most `digits` decimals and no trailing zeros: 3.0 -> `3`, 1.7333 -> `1.73`."""
    text = f'{value:.{digits}f}'
    if '.' in text:
        text = text.rstrip('0').rstrip('.')
    return '0' if text == '-0' else text


def read_sheet(path):
    with open(path, newline='', encoding='utf-8') as handle:
        return [[cell.strip() for cell in row] for row in csv.reader(handle)]


def parse_deviation(path):
    text = pathlib.Path(path).read_text(encoding='utf-8')
    title = next((line[2:].strip() for line in text.splitlines() if line.startswith('# ')),
                 pathlib.Path(path).stem)
    fields = {}
    for line in text.splitlines():
        match = re.match(r'^(CSV|Code|Why|Confirmed by the developer):\s*(.*)$', line)
        if match:
            fields[match.group(1)] = match.group(2).strip()
    csv_line = fields.get('CSV', '')
    head, _, tail = csv_line.partition('—')
    sheets = [sheet_name(name) for name in re.findall(r'`([^`]+\.csv)`', head)]
    quote = re.search(r'"([^"]+)"', tail)
    pin = {'key': None, 'fragment': None}
    if quote:
        pin['fragment'] = quote.group(1)
        lead = tail[:quote.start()].strip().rstrip(':').strip()
        if lead and ' ' not in lead:
            pin['key'] = lead
    else:
        column = re.search(r'column\s+`([^`]+)`', tail)
        if column:
            pin['key'] = column.group(1)
            pin['exact_key'] = True
    return {
        'id': pathlib.Path(path).stem,
        'title': title,
        'sheets': sheets,
        'pin': pin,
        'csv': csv_line,
        'code': fields.get('Code', ''),
        'why': fields.get('Why', ''),
        'confirmed': fields.get('Confirmed by the developer', ''),
    }


def row_pinned(row, pin):
    cells = [cell for cell in row if cell]
    if not cells:
        return False
    key_cell = row[1] if len(row) > 1 else ''
    if pin.get('exact_key'):
        return normalise(key_cell) == normalise(pin['key'])
    if pin['fragment'] is None:
        return False
    if pin['key'] and normalise(pin['key']) not in normalise(key_cell):
        return False
    fragment = normalise(pin['fragment'])
    joined = normalise(': '.join(cells))
    return fragment in joined or any(fragment in normalise(cell) for cell in cells)


def classify(row):
    """'blank', 'heading', 'note' (one long cell) or 'data'."""
    cells = [(index, cell) for index, cell in enumerate(row) if cell]
    if not cells:
        return 'blank'
    if len(cells) == 1:
        return 'note' if len(cells[0][1]) > 60 else 'heading'
    return 'data'


def cell_html(text):
    return '<br>'.join(esc(line) for line in text.strip().split('\n'))


def inline_html(text):
    """Escaped text with `backtick` spans as <code>."""
    return re.sub(r'`([^`]+)`', r'<code>\1</code>', esc(text))


def deviation_html(deviation):
    parts = [f'<strong>{esc(deviation["title"])}</strong>']
    if deviation['code']:
        parts.append('<span class="dev-field">in the game:</span> ' + inline_html(deviation['code']))
    if deviation['why']:
        parts.append(f'<span class="dev-field">why:</span> {inline_html(deviation["why"])}')
    if deviation['confirmed']:
        parts.append(
            f'<span class="dev-field">confirmed by the developer:</span> '
            f'{inline_html(deviation["confirmed"])}')
    return '<div class="dev-note">' + '<br>'.join(parts) + '</div>'


def split_sheet(name, rows):
    """The sheet as sections: [{key, label, title, rows, sub}], the whole sheet first.
    Rows 1-3 are the banner (blank, "tumi's unbound", the sheet's own title); the title becomes
    the first section's subtitle. A COLUMN_BANDS sheet ends its first section at the band row and
    adds one `sub` section per band, each band's rows led by an empty margin cell."""
    title = name
    body = rows
    banner = [r for r in rows[:4] if any(r)]
    if len(banner) >= 2:
        title = next(c for c in banner[1] if c)
        body = rows[rows.index(banner[1]) + 1:]
    sections = [{'key': slug(name), 'label': name, 'title': title, 'rows': body, 'sub': False}]
    band_text = COLUMN_BANDS.get(name)
    if band_text is None:
        return sections
    at = next((i for i, row in enumerate(body) if len(row) > 1 and row[1] == band_text), None)
    if at is None:
        sys.exit(f'{name}: no row starts with {band_text!r} (COLUMN_BANDS)')
    starts = [i for i, cell in enumerate(body[at]) if cell]
    sections[0]['rows'] = body[:at]
    for index, start in enumerate(starts):
        end = starts[index + 1] if index + 1 < len(starts) else None
        label = body[at][start]
        sections.append({
            'key': f'{slug(name)}-{slug(label)}',
            'label': label,
            'title': label,
            'rows': [[''] + row[start:end] for row in body[at + 1:]],
            'sub': True,
        })
    return sections


def not_planned_tag():
    return f'<span class="np-tag">{NOT_PLANNED_TAG}</span>'


def row_not_planned(sheet, row):
    """Whether a data row names one of NOT_PLANNED_ROWS[sheet]: its first cell after the margin
    that is neither empty nor a slot label `(...)` equals a listed name or starts with it
    followed by ` (`."""
    names = NOT_PLANNED_ROWS.get(sheet, ())
    text = next((c for c in row[1:] if c and not SLOT_LABEL.fullmatch(c)), '')
    text = normalise(text)
    return any(text == name or text.startswith(name + ' (') for name in names)


def render_section(sheet, section, deviations, matched):
    """One section as HTML: its title, then headings, notes and tables in file order. A row a
    deviation pins carries a marker that opens the deviation's text below it. A section, heading
    block or row the NOT_PLANNED tables name is drawn greyed with NOT_PLANNED_TAG. A cell that is
    only a slot label `(...)` gets class `slot`; a cell after the head followed only by empty cells
    spans them. Returns the HTML and the [(deviation, note id)] of
    every pinned row."""
    rows = section['rows']
    width = max((max((i for i, c in enumerate(r) if c), default=0) for r in rows), default=0) + 1
    out = []
    pinned = []
    table_open = False
    block_open = False
    for row in rows:
        kind = classify(row)
        if kind != 'data' and table_open:
            out.append('</tbody></table></div>')
            table_open = False
        if kind == 'blank':
            continue
        if kind == 'heading':
            text = next(c for c in row if c)
            if text in ('...', '.'):
                continue
            if block_open:
                out.append('</div>')
                block_open = False
            if text in NOT_PLANNED_HEADINGS.get(sheet, ()):
                out.append(f'<div class="not-planned"><h4>{cell_html(text)} {not_planned_tag()}</h4>')
                block_open = True
                continue
            out.append(f'<h4>{cell_html(text)}</h4>')
            continue
        if kind == 'note':
            out.append(f'<p class="sheet-note">{cell_html(next(c for c in row if c))}</p>')
            continue
        if not table_open:
            out.append('<div class="table-wrap"><table><tbody>')
            table_open = True
        hits = [d for d in deviations if sheet in d['sheets'] and row_pinned(row, d['pin'])]
        cells = (row + [''] * width)[:width]
        lead = cells[0]
        tds = []
        for index, cell in enumerate(cells[1:], start=1):
            tag = 'th' if index == 1 else 'td'
            cls = ' class="slot"' if tag == 'td' and SLOT_LABEL.fullmatch(cell) else ''
            tds.append(f'<{tag}{cls}>{cell_html(cell)}</{tag}>')
        last = max((i for i, c in enumerate(cells[1:]) if c), default=0)
        if 0 < last < len(tds) - 1:
            span = len(tds) - last
            tds[last] = tds[last].replace('<td', f'<td colspan="{span}"', 1)
            del tds[last + 1:]
        if lead:
            tds[0] = tds[0].replace('>', f'><span class="margin-note">{esc(lead)}</span> ', 1)
        not_planned = row_not_planned(sheet, row)
        if not_planned:
            # The tag goes into the cell that names the row, so an empty head cell keeps its width.
            at = next((i for i, c in enumerate(cells[1:]) if c and not SLOT_LABEL.fullmatch(c)), 0)
            at = min(at, len(tds) - 1)
            tds[at] = tds[at].replace('>', '>' + not_planned_tag(), 1)
        marks = []
        for hit in hits:
            matched.setdefault(hit['id'], set()).add(sheet)
            note_id = f'dev-{hit["id"]}-{section["key"]}'
            pinned.append((hit, note_id))
            marks.append(f'<button type="button" class="dev-mark" data-note="{note_id}" '
                         f'aria-expanded="false" title="{esc(hit["title"])}">deviation</button>')
        if marks:
            tds[0] = tds[0].replace('>', '>' + ''.join(marks), 1)
        classes = (['deviated'] if hits else []) + (['not-planned'] if not_planned else [])
        cls = f' class="{" ".join(classes)}"' if classes else ''
        out.append(f'<tr{cls}>{"".join(tds)}</tr>')
        for hit in hits:
            note_id = f'dev-{hit["id"]}-{section["key"]}'
            out.append(f'<tr class="deviation-row" id="{note_id}" hidden>'
                       f'<td colspan="{width - 1}">{deviation_html(hit)}</td></tr>')
    if table_open:
        out.append('</tbody></table></div>')
    if block_open:
        out.append('</div>')
    cls = 'sheet sub' if section['sub'] else 'sheet'
    tag = ''
    if section['label'] in NOT_PLANNED_SECTIONS.get(sheet, ()):
        cls += ' not-planned'
        tag = ' ' + not_planned_tag()
    head = [f'<section class="{cls}" id="sheet-{section["key"]}">',
            f'<h3>{esc(section["label"])}{tag}</h3>']
    if section['title'] != section['label']:
        head.append(f'<p class="sheet-title">{esc(section["title"])}</p>')
    return '\n'.join(head + out + ['</section>']), pinned


def render_design(sheet_paths, deviation_paths, strict):
    deviations = [parse_deviation(p) for p in sorted(deviation_paths)]
    sheets = {sheet_name(p): read_sheet(p) for p in sheet_paths}
    order = [n for n in SHEET_ORDER if n in sheets] + sorted(n for n in sheets
                                                             if n not in SHEET_ORDER)
    matched = {}
    sections = []
    toc = []
    for name in order:
        for section in split_sheet(name, sheets[name]):
            body, pinned = render_section(name, section, deviations, matched)
            sections.append(body)
            marks = ''.join(
                f'<a class="dev-dot" href="#design/deviation/{note_id}" '
                f'title="deviation: {esc(d["title"])}" aria-label="deviation: {esc(d["title"])}"></a>'
                for d, note_id in pinned)
            classes = (['sub'] if section['sub'] else []) + (
                ['not-planned'] if section['label'] in NOT_PLANNED_SECTIONS.get(name, ()) else [])
            cls = f' class="{" ".join(classes)}"' if classes else ''
            toc.append(f'<div class="toc-item"><a{cls} href="#design/{section["key"]}" '
                       f'data-target="sheet-{section["key"]}">{esc(section["label"])}</a>'
                       f'{marks}</div>')
    unmatched = [d for d in deviations if d['id'] not in matched]
    if unmatched and strict:
        for d in unmatched:
            print(f'{d["id"]}: pins no row of {", ".join(d["sheets"]) or "any sheet"}',
                  file=sys.stderr)
        sys.exit(1)
    return {
        'DESIGN_TOC': '\n'.join(toc),
        'DESIGN_SHEETS': '\n'.join(sections),
    }


def stat_link(stat, label):
    return f'<a href="#equipment/stat-{stat}">{label}</a>'


def render_suit_table(suits, shield):
    """The suit comparison: one row per stat, one column per suit; row heads link to the stat."""
    def row(head, values):
        return f'<tr><th>{head}</th>' + ''.join(f'<td>{v}</td>' for v in values) + '</tr>'

    def slots(s):
        sizes = [f'{s["slots"][k]}&times;{SIZE_LABELS[k]}' for k in ('small', 'medium', 'large')
                 if s['slots'][k]]
        return ' + '.join([f'{s["slots"]["sidearm"]}&times;sidearm'] + sizes)

    rows = [
        row(stat_link('hitpoints', 'Hitpoints'), [str(s['armor']) for s in suits]),
        row(stat_link('shield', 'Shield'), [str(shield)] * len(suits)),
        row(stat_link('hitpoints', 'Damage reduction'),
            [str(s['armor_damage_reduction']) for s in suits]),
        row(stat_link('energy', 'Energy'), [str(s['energy']) for s in suits]),
        row(stat_link('energy', 'Energy regen'), [f'{s["energy_regen_per_s"]}/s' for s in suits]),
        row(stat_link('energy', 'Dash cost'),
            [f'{s["dash_energy"]} ({number(100 * s["dash_energy"] / s["energy"], 0)}&nbsp;%)'
             for s in suits]),
        row(stat_link('energy', 'Overcharge'),
            [f'{number(s["dash_overcharge_s"])}&nbsp;s' for s in suits]),
        row(stat_link('thrust', 'Thrusters'), [str(s['thrusters']) for s in suits]),
        row(stat_link('thrust', 'Jet acceleration'),
            [f'{number(s["thrust_m_s2"], 1)}&nbsp;m/s&sup2;' for s in suits]),
        row(stat_link('thrust', 'Thrust / weight'),
            [number(s['thrust_to_weight']) for s in suits]),
        row(stat_link('thrust', 'Level dash'),
            [f'{number(s["dash_kmh"], 0)}&nbsp;km/h' for s in suits]),
        row(stat_link('size', 'Height'), [f'{number(s["height_m"])}&nbsp;m' for s in suits]),
        row(stat_link('size', 'Width'), [f'{number(2 * s["radius_m"])}&nbsp;m' for s in suits]),
        row(stat_link('size', 'Weight'), [f'{number(s["mass_kg"], 0)}&nbsp;kg' for s in suits]),
        row(stat_link('size', 'Air drag'),
            [f'{number(s["air_drag_relative"])}&times;' for s in suits]),
        row(stat_link('slots', 'Weapon slots'), [slots(s) for s in suits]),
        row(stat_link('slots', 'Grenades'), [str(s['grenades']) for s in suits]),
    ]
    head = '<tr><th></th>' + ''.join(
        f'<th><a href="#equipment/suit-{s["name"]}">{esc(s["display_name"])}</a></th>'
        for s in suits) + '</tr>'
    return ('<div class="table-wrap"><table class="stats"><thead>' + head + '</thead><tbody>' +
            ''.join(rows) + '</tbody></table></div>')


def suit_summary(suit):
    return (f'{number(suit["mass_kg"], 0)}&nbsp;kg &middot; {suit["armor"]}&nbsp;hitpoints &middot; '
            f'{suit["energy"]}&nbsp;energy &middot; {suit["thrusters"]}&nbsp;thrusters &middot; '
            f'{suit["grenades"]}&nbsp;grenades')


def weapon_group(weapon):
    """Which equipment group a weapon row belongs to: 'melee', 'sidearm', 'sized', 'deployable',
    'grenade' or 'arm'; None for rows the page does not show."""
    if weapon['family'] == 'flag':
        return None
    if weapon['category'] == 'melee':
        return 'melee'
    if weapon['category'] == 'sidearm':
        return 'sidearm'
    if weapon['category'] in SIZE_LABELS:
        return 'sized'
    if weapon['payload'] in ('protector', 'marker'):
        return 'deployable'
    if weapon['projectile'] in ('grenade', 'mine'):
        return 'grenade'
    return 'arm'


DASH = '&ndash;'


def ttk(index):
    """The time-to-kill cell for the suit at `index`: `0.67 s (2)`, `(2)` without a time, else
    &ndash;."""
    def cell(w):
        seconds, hits = w['ttk_s'][index], w['to_kill'][index]
        if seconds >= 0:
            return f'{seconds:.2f}&nbsp;s ({hits})'
        return f'({hits})' if hits > 0 else DASH
    return cell


def family_title(rows):
    """The title of a weapon family: the first row's display_name, with a trailing size suffix
    (' S', ' M', ' L') stripped only when `rows` holds more than one row; a single row keeps its
    name unchanged."""
    name = rows[0]['display_name']
    return re.sub(r' [SML]$', '', name) if len(rows) > 1 else name


def weapon_traits(weapon):
    parts = []
    if weapon['projectile'] != 'none':
        parts.append(weapon['projectile_display'])
    if weapon['behavior'] != 'none':
        parts.append(weapon['behavior_display'].lower())
    if weapon['payload'] != 'none':
        parts.append(weapon['payload_display'].lower() + ' payload')
    if weapon['automatic']:
        parts.append('automatic')
    return ' &middot; '.join(esc(p) for p in parts)


def card_slug(weapon):
    """The anchor of a weapon's card: slug of its name for a sidearm (each sidearm has a card of
    its own, also when its family has sized rows), else slug of its family. `weapon_card` ids
    read `equipment-weapon-<card_slug>`, and `weapon_row` links `#equipment/weapon-<card_slug>`."""
    return slug(weapon['name'] if weapon_group(weapon) == 'sidearm' else weapon['family'])


def weapon_card(rows):
    """One weapon family: picture stub, title and traits."""
    title = family_title(rows)
    return (f'<article class="card weapon" id="equipment-weapon-{card_slug(rows[0])}">'
            f'<div class="shot stub small"><span>picture: {esc(title)}</span></div>'
            f'<h4>{esc(title)}</h4><p class="traits">{weapon_traits(rows[0])}</p></article>')


def render_weapon_group(weapons, group):
    """The cards of one `weapon_group` value ('melee', 'sidearm', 'sized', 'deployable', 'grenade'
    or 'arm'): one card per family among the rows of that group, in first-row order."""
    families = {}
    for weapon in weapons:
        if weapon_group(weapon) == group:
            families.setdefault(weapon['family'], []).append(weapon)
    return '<div class="weapons">' + ''.join(weapon_card(r) for r in families.values()) + '</div>'


def grenade_note(weapons):
    """The sentence under the grenade cards: launch speed of the first thrown row and the throw
    interval of the first row of the arm's throwables."""
    rows = [w for w in weapons if weapon_group(w) == 'grenade']
    thrown = [w for w in rows if w['speed_kmh']]
    speed = (f'thrown at {number(thrown[0]["speed_kmh"], 0)}&nbsp;km/h on top of your own velocity, '
             if thrown else '')
    cooldown = f'one every {number(rows[0]["cooldown_s"])}&nbsp;s' if rows else ''
    return (f'<p class="dim">Every grenade is {speed}{cooldown}; the payload rows of the '
            f'<a href="#stats/weapon-table">weapon table</a> give their numbers.</p>')


SIDEARM_ROWS = {'thumper': 'grenade_launcher', 'pistol': 'chaingun'}
# The stats tab's family order: graph_rows lists these families' rows first, in this order (the
# viewer matrix and the weapon table's graphed part); a graphed family not named here follows in
# first-appearance order.
LEAD_FAMILIES = ('disc_launcher', 'chaingun', 'grenade_launcher', 'imploder', 'shuriken_launcher',
                 'impaler', 'mortar', 'revolver', 'shotgun')
GRAPH_COLUMNS = ('SA', 'S', 'M', 'L')


def graph_column(weapon):
    """The matrix column of a weapon: 'SA' for category 'sidearm', else its SIZE_LABELS label."""
    return 'SA' if weapon['category'] == 'sidearm' else SIZE_LABELS[weapon['category']]


def graphed_weapons(weapons):
    """The weapons the viewer draws: `graphed` rows outside the flag family, in input order."""
    return [w for w in weapons if w['graphed'] and w['family'] != 'flag']


def graph_rows(weapons):
    """Matrix rows for the graphed weapons (`graphed` true, family not 'flag'): list of
    (title, {column: weapon}) with columns among 'SA', 'S', 'M', 'L' ('SA' for category
    'sidearm', else the SIZE_LABELS label of the category). A weapon is keyed by its family; a
    sidearm whose name or family is a SIDEARM_ROWS key is keyed by that key's value instead, so it
    joins that family's row; any other sidearm gets a row of its own. Row order: the rows of
    LEAD_FAMILIES first, in that order, then the remaining rows in first-appearance order in
    `weapons` of their non-sidearm weapons (a row without any at its sidearm's position). The
    title is `family_title` of the row's non-sidearm weapons, or the sidearm's display name for a
    row without any.
    Raises ValueError when a SIDEARM_ROWS key names no graphed weapon's name or family, or a
    value or a LEAD_FAMILIES entry names no graphed weapon's family."""
    shown = graphed_weapons(weapons)
    names = {w['name'] for w in shown} | {w['family'] for w in shown}
    families = {w['family'] for w in shown}
    for sidearm, family in SIDEARM_ROWS.items():
        if sidearm not in names:
            raise ValueError(f'SIDEARM_ROWS: {sidearm!r} names no graphed weapon')
        if family not in families:
            raise ValueError(f'SIDEARM_ROWS: {family!r} names no graphed weapon family')
    for family in LEAD_FAMILIES:
        if family not in families:
            raise ValueError(f'LEAD_FAMILIES: {family!r} names no graphed weapon family')
    rows = {}
    sized_at = {}
    sidearm_at = {}
    for index, w in enumerate(shown):
        key = w['family']
        if w['category'] == 'sidearm':
            key = SIDEARM_ROWS.get(w['name'], SIDEARM_ROWS.get(w['family'], key))
            sidearm_at.setdefault(key, index)
        else:
            sized_at.setdefault(key, index)
        rows.setdefault(key, {})[graph_column(w)] = w
    lead = list(LEAD_FAMILIES)
    rest = sorted((key for key in rows if key not in lead),
                  key=lambda key: sized_at.get(key, sidearm_at.get(key)))
    result = []
    for key in lead + rest:
        cells = rows[key]
        sized = [cells[c] for c in GRAPH_COLUMNS[1:] if c in cells]
        title = family_title(sized) if sized else cells['SA']['display_name']
        result.append((title, cells))
    return result


def graph_marked(weapons):
    """Names of the graphed weapons drawn with o marks, as a set. Walking `graph_rows(weapons)` in
    row order (columns SA, S, M, L within a row), a weapon whose (color, column) pair an earlier
    weapon of the walk already has is marked; the first weapon with a pair is not.
    Raises ValueError naming the three weapons when a third weapon repeats a pair, since marks
    separate only two lines. Raises what graph_rows raises."""
    seen = {}
    marked = set()
    for _, cells in graph_rows(weapons):
        for column in GRAPH_COLUMNS:
            w = cells.get(column)
            if w is None:
                continue
            earlier = seen.setdefault((w['color'], column), [])
            if len(earlier) == 2:
                raise ValueError(f'{earlier[0]}, {earlier[1]} and {w["name"]} share colour '
                                 f'{w["color"]} and column {column}; o marks separate only two')
            if earlier:
                marked.add(w['name'])
            earlier.append(w['name'])
    return marked


def shot_tick(shot_ticks, k):
    """The tick shot `k` leaves on, from one period of the schedule: `shot_ticks[k % N] +
    (k // N) * (shot_ticks[N] - shot_ticks[0])` with N = len(shot_ticks) - 1 >= 1."""
    period = len(shot_ticks) - 1
    return shot_ticks[k % period] + (k // period) * (shot_ticks[period] - shot_ticks[0])


def take_instances(pools, damage, count, reduction):
    """Applies `count` separate instances of `damage` to `pools`, a [shield, armor] list, in place:
    each goes to the shield first; what overflows loses `reduction`, at least 0, and comes off
    armor, which may fall below 0."""
    for _ in range(count):
        absorbed = min(pools[0], damage)
        pools[0] -= absorbed
        if damage > absorbed:
            pools[1] -= max(0, damage - absorbed - reduction)


def pattern_ttk(weapon, suit, shield, tick_s):
    """Seconds until `weapon` (every projectile hits, distance 0) kills `suit` from full `shield`
    and full `suit['armor']`: shot k (on shot_tick(weapon['shot_ticks'], k)) deals `pellets`
    separate impacts of impact_hp impact_delay_ticks after its tick and, when blast_hp > 0,
    `pellets` separate blasts of blast_hp blast_delay_ticks after those, impacts first within a
    tick. Each instance goes to the shield first; what overflows loses
    suit['armor_damage_reduction'], at least 0, and comes off armor. The walk has no cut-off: the
    result is the first event tick on which armor reaches 0, times tick_s; None when no instance
    exceeds the reduction, or the schedule has fewer than two entries or does not advance (its last
    entry not after its first)."""
    schedule = weapon['shot_ticks']
    pellets = weapon['pellets']
    impact = weapon['impact_hp']
    blast = weapon['blast_hp']
    reduction = suit['armor_damage_reduction']
    if (pellets <= 0 or max(impact, blast) <= reduction or len(schedule) < 2
            or schedule[-1] <= schedule[0]):
        return None
    impact_delay = weapon['impact_delay_ticks']
    blast_delay = weapon['blast_delay_ticks']
    pools = [shield, suit['armor']]
    pending = {}
    k = 0
    while True:
        impact_tick = shot_tick(schedule, k) + impact_delay
        for tick in sorted(t for t in pending if t < impact_tick):
            impacts, blasts = pending.pop(tick)
            take_instances(pools, impact, impacts, reduction)
            take_instances(pools, blast, blasts, reduction)
            if pools[1] <= 0:
                return tick * tick_s
        pending.setdefault(impact_tick, [0, 0])[0] += pellets
        if blast > 0:
            pending.setdefault(impact_tick + blast_delay, [0, 0])[1] += pellets
        k += 1


HIDDEN_WEAPONS = frozenset({'ball_launcher'})
"""Weapon row names the page never shows: dev tools, not player equipment."""


def page_stats(stats):
    """`stats` as the page shows it: a new dict with the same keys, where 'weapons' is a new list
    holding the rows of stats['weapons'] whose 'name' is not in HIDDEN_WEAPONS, in input order;
    every other key maps to the same object as in `stats`. `stats` is not changed. A stats dict
    without a hidden row gives an equal dict."""
    shown = dict(stats)
    shown['weapons'] = [w for w in stats['weapons'] if w['name'] not in HIDDEN_WEAPONS]
    return shown


def check_graph_data(stats):
    """Raises ValueError naming weapon and suit when pattern_ttk of a graphed weapon differs
    from its ttk_s entry by more than tick_s / 2 (a negative ttk_s entry means no time and is
    consistent only with None); returns None otherwise."""
    tick_s = stats['global']['tick_s']
    for w in graphed_weapons(stats['weapons']):
        for index, suit in enumerate(stats['suits']):
            expected = w['ttk_s'][index]
            got = pattern_ttk(w, suit, stats['global']['shield'], tick_s)
            if expected < 0 and got is None:
                continue
            if got is None or expected < 0 or abs(got - expected) > tick_s / 2:
                raise ValueError(f'{w["name"]} vs {suit["name"]}: the shot schedule gives a time '
                                 f'to kill of {got} s, info_stats {expected} s')
    return None


def render_graph_matrix(weapons):
    """The viewer's check-mark matrix: head row SA S M L (buttons toggling their column), one row
    per `graph_rows` entry (a head button toggling its row), each filled cell a checkbox with
    `data-weapon` = name and title and aria-label = display name, labelled by a swatch in the
    weapon's colour and its column's line style, with class `marked` added for a weapon in
    `graph_marked(weapons)`; the M column starts checked. Raises what graph_marked raises."""
    head = ''.join(f'<th><button type="button" class="matrix-col" data-col="{c}">{c}</button></th>'
                   for c in GRAPH_COLUMNS)
    marked = graph_marked(weapons)
    body = []
    for title, cells in graph_rows(weapons):
        tds = []
        for column in GRAPH_COLUMNS:
            w = cells.get(column)
            if w is None:
                tds.append('<td></td>')
                continue
            name = esc(w['display_name'])
            checked = ' checked' if column == 'M' else ''
            mark = ' marked' if w['name'] in marked else ''
            tds.append(f'<td><label title="{name}"><input type="checkbox" '
                       f'data-weapon="{esc(w["name"])}" data-col="{column}" title="{name}" '
                       f'aria-label="{name}"{checked}><span class="swatch line-{column.lower()}{mark}" '
                       f'style="color:{esc(w["color"])}"></span></label></td>')
        body.append(f'<tr><th><button type="button" class="matrix-row">{esc(title)}</button></th>'
                    f'{"".join(tds)}</tr>')
    return (f'<table class="graph-matrix"><thead><tr><th></th>{head}</tr></thead>'
            f'<tbody>{"".join(body)}</tbody></table>')


def render_graph_suit_toggles(suits):
    """The viewer's suit line toggles: `<p class="graph-suits">suit lines` followed by one
    `<label><input type="checkbox" data-suit="{name}" checked> {display_name}</label>` per suit,
    in the order of `suits`, each name and display name escaped, then `</p>`. Every box starts
    checked."""
    boxes = ''.join(f'<label><input type="checkbox" data-suit="{esc(s["name"])}" checked> '
                    f'{esc(s["display_name"])}</label>' for s in suits)
    return f'<p class="graph-suits">suit lines{boxes}</p>'


# ISSUE 26-11-03-05 Info page: the viewer's impact_delay_ticks read is untested
def graph_json(stats):
    """The viewer's data as a JSON string, graphed weapons only, with '</' written as '<\\/':
    {tick_s, full_falloff_fraction, shield, suits: [{name, display_name, kill_hp, armor,
    armor_damage_reduction}], weapons: [{name, display_name, column, color, shot_ticks, pellets,
    impact_hp, blast_hp, impact_delay_ticks, blast_delay_ticks, blast_radius_m, marked}]}. `marked`
    is true exactly for the names in `graph_marked(stats['weapons'])`, else false. Raises what
    graph_marked raises."""
    g = stats['global']
    marked = graph_marked(stats['weapons'])
    data = {
        'tick_s': g['tick_s'],
        'full_falloff_fraction': g['full_falloff_fraction'],
        'shield': g['shield'],
        'suits': [{'name': s['name'], 'display_name': s['display_name'], 'kill_hp': s['kill_hp'],
                   'armor': s['armor'], 'armor_damage_reduction': s['armor_damage_reduction']}
                  for s in stats['suits']],
        'weapons': [{'name': w['name'], 'display_name': w['display_name'],
                     'column': graph_column(w), 'color': w['color'],
                     'shot_ticks': w['shot_ticks'], 'pellets': w['pellets'],
                     'impact_hp': w['impact_hp'], 'blast_hp': w['blast_hp'],
                     'impact_delay_ticks': w['impact_delay_ticks'],
                     'blast_delay_ticks': w['blast_delay_ticks'],
                     'blast_radius_m': w['blast_radius_m'],
                     'marked': w['name'] in marked}
                    for w in graphed_weapons(stats['weapons'])],
    }
    return json.dumps(data, separators=(',', ':')).replace('</', '<\\/')


TABLE_CATEGORIES = {'sidearm': 'SA', 'small': 'S', 'medium': 'M', 'large': 'L', 'arm': 'Arm',
                    'melee': 'Melee'}
TABLE_GROUPS = ('melee', 'arm')


ABSENT_READOUT_NOTES = {'boom_blaster': 'push damage per part, falls with distance flown',
                        'shock_baton': 'damage follows target energy',
                        'speed_lance': 'damage grows with closing speed',
                        'buckler': 'no damage, blocks frontal hits for energy',
                        'grapple': 'no damage or push, a movement rope'}
MELEE_NO_DPS_NOTE = 'no DpS: hits only within reach'
POUCH_NO_DPS_NOTE = 'no DpS or time: the pouch decides'


def weapon_notes(w):
    """The Notes cell of a weapon row, comma-separated in this order, each only when it applies:
    `+ shock` (payload shock: the DpP cell leaves out the energy-dependent shock term, as the
    loadout's blast line does), N pellets (pellets > 1), automatic, spin-up, magazine and reload,
    arms after (arm_delay_s > 0), bouncy, sticky (with the blast delay when fuse_after_impact_s >
    0), only arm slot (category arm), ignores shield (category melee, except the buckler, which deals no
    damage), then what explains an absent readout: the pouch per suit and its refill for a row with
    pouch_shots, and a fixed reason for boom_blaster (its parts deal their push damage, which falls
    with distance flown), shock_baton (damage follows target energy) and buckler (no damage, blocks
    frontal hits for energy), speed_lance (damage grows with closing speed) and grapple (no damage
    or push, a movement rope), with `no DpS: hits only within reach` before that reason for a
    melee row other than the buckler whose dps is 0 (the sustained DpS model covers slot weapons
    only). Impact behaviour has no note."""
    notes = []
    if w['payload'] == 'shock':
        notes.append('+ shock')
    if w['pellets'] > 1:
        notes.append(f'{w["pellets"]} pellets')
    if w['automatic']:
        notes.append('automatic')
    if w['spinup_s'] > 0:
        notes.append(f'spin-up {number(w["spinup_s"])}&nbsp;s')
    if w['magazine'] > 0:
        notes.append(f'magazine {w["magazine"]} / {number(w["reload_s"])}&nbsp;s reload')
    if w['arm_delay_s'] > 0:
        notes.append(f'arms after {number(w["arm_delay_s"])}&nbsp;s')
    if w['behavior'] == 'bouncy':
        notes.append('bouncy')
    if w['behavior'] == 'sticky':
        fuse = w['fuse_after_impact_s']
        notes.append(f'sticky, blast after {number(fuse)}&nbsp;s' if fuse > 0 else 'sticky')
    if w['category'] == 'arm':
        notes.append('only arm slot')
    if w['category'] == 'melee' and w['name'] != 'buckler':
        notes.append('ignores shield')
    if w['pouch_shots']:
        pouch = '/'.join(str(shots) for shots in w['pouch_shots'])
        notes.append(f'pouch {pouch} shots')
        notes.append(f'{number(w["pouch_refill_s"])}&nbsp;s refill per shot')
        notes.append(POUCH_NO_DPS_NOTE)
    if w['category'] == 'melee' and w['name'] != 'buckler' and not w['dps']:
        notes.append(MELEE_NO_DPS_NOTE)
    if w['name'] in ABSENT_READOUT_NOTES:
        notes.append(ABSENT_READOUT_NOTES[w['name']])
    return ', '.join(notes)


def value_range(values, digits, unit=''):
    """One cell for the values of several rows: blank when all are 0, the value when they agree,
    else `min–max`."""
    low, high = min(values), max(values)
    if low == 0 and high == 0:
        return ''
    if low == high:
        return number(low, digits) + unit
    return f'{number(low, digits)}&ndash;{number(high, digits)}{unit}'


def table_row(cells):
    """One table row with `cells` (HTML, already escaped) as its `<td>`s in order."""
    return '<tr>' + ''.join(f'<td>{c}</td>' for c in cells) + '</tr>'


def weapon_row(w, suit_count):
    """One weapon's row of the unified table, with one TTK cell for each of `suit_count` suits; a
    cell without a value reads &ndash;, Notes excepted."""
    name = f'<a href="#equipment/weapon-{card_slug(w)}">{esc(w["display_name"])}</a>'
    per_projectile = w['impact_hp'] + w['blast_hp']
    force = w['hit_impulse'] + w['blast_push']
    cells = [name, TABLE_CATEGORIES.get(w['category'], esc(w['category'])),
             number(w['dps'], 0) if w['dps'] else DASH,
             number(w['splash_dps'], 0) if w['splash_dps'] else DASH]
    cells += [ttk(i)(w) for i in range(suit_count)]
    cells += [
        f'{number(w["speed_kmh"], 0)}&nbsp;km/h' if w['speed_kmh'] else DASH,
        f'{number(w["blast_radius_m"], 1)}&nbsp;m' if w['blast_radius_m'] else DASH,
        f'{number(1 / w["cooldown_s"], 1)}/s' if w['cooldown_s'] else DASH,
        str(per_projectile) if per_projectile else DASH,
        f'{number(force, 0)}&nbsp;N&middot;s' if force else DASH,
        weapon_notes(w),
    ]
    return table_row(cells)


def payload_row(rows, suit_count):
    """One grenade/mine payload's row of the unified table, merged over every chassis in `rows`:
    Cat Arm; R, RoF, DpP (blast_hp) and FpP (blast_push) as `value_range`, every cell without a
    value &ndash;; Notes `+ shock` for the shock payload, then `no damage or push` for the rubber
    payload or else `no DpS or time: the pouch decides` (DpS, Splash and TTK are &ndash; for every
    payload: the sustained DpS and time-to-kill models cover slot weapons only, and the arm pouch
    paces the throws), then `grenade: <chassis>; mine: <chassis>` from behavior_display."""
    first = rows[0]
    rates = [1 / w['cooldown_s'] if w['cooldown_s'] else 0 for w in rows]
    notes = ['+ shock'] if first['payload'] == 'shock' else []
    notes.append('no damage or push' if first['payload'] == 'rubber' else POUCH_NO_DPS_NOTE)
    chassis = []
    for kind in ('grenade', 'mine'):
        names = [esc(w['behavior_display']) for w in rows if w['projectile'] == kind]
        if names:
            chassis.append(f'{kind}: {", ".join(dict.fromkeys(names))}')
    if chassis:
        notes.append('; '.join(chassis))
    cells = [f'{esc(first["payload_display"])} payload', 'Arm', DASH, DASH]
    cells += [DASH] * suit_count
    cells += [
        DASH,
        value_range([w['blast_radius_m'] for w in rows], 1, '&nbsp;m') or DASH,
        value_range(rates, 1, '/s') or DASH,
        value_range([w['blast_hp'] for w in rows], 0) or DASH,
        value_range([w['blast_push'] for w in rows], 0, '&nbsp;N&middot;s') or DASH,
        ', '.join(notes),
    ]
    return table_row(cells)


def weapon_table(weapons, suits):
    """The unified weapon table HTML: header Name, Cat, DpS, Splash, one `TTK <initial>` per suit of
    `suits` (the first letter of its display_name, in order; L, M, H for the game's suits), V, R,
    RoF, DpP, FpP, Notes. One row per shown weapon outside the grenade and deployable groups, in
    this order: the `graph_rows` rows in matrix order, each as its SA, S, M, L weapons; then the
    remaining sidearm and sized weapons in input order (unclustered sidearms, sized rows the
    viewer does not draw); then melee, then arm, each in input order. Then one row per
    grenade/mine payload named '<payload_display> payload', merged over every chassis carrying it
    (`min–max` where they disagree). A cell without a value reads &ndash;; Notes says why when a
    whole readout is absent. `ttk` gives `0.67 s (2)`, `(2)` without a time, else &ndash;.
    Raises ValueError as `graph_rows` does."""
    initials = [s['display_name'][0] for s in suits]
    heads = (['Name', 'Cat', 'DpS', 'Splash'] + [f'TTK {i}' for i in initials] +
             ['V', 'R', 'RoF', 'DpP', 'FpP', 'Notes'])
    body = []
    placed = set()
    for _, cells in graph_rows(weapons):
        for column in GRAPH_COLUMNS:
            if column in cells:
                body.append(weapon_row(cells[column], len(initials)))
                placed.add(cells[column]['name'])
    body += [weapon_row(w, len(initials)) for w in weapons
             if weapon_group(w) in ('sidearm', 'sized') and w['name'] not in placed]
    for group in TABLE_GROUPS:
        body += [weapon_row(w, len(initials)) for w in weapons if weapon_group(w) == group]
    payloads = {}
    for w in weapons:
        if weapon_group(w) == 'grenade':
            payloads.setdefault(w['payload'], []).append(w)
    body += [payload_row(rows, len(initials)) for rows in payloads.values()]
    head = ''.join(f'<th>{h}</th>' for h in heads)
    return (f'<div class="table-wrap"><table class="stats compact weapon-table"><thead><tr>{head}'
            f'</tr></thead><tbody>{"".join(body)}</tbody></table></div>')


def render_stats(stats):
    g = stats['global']
    suits = stats['suits']
    weapons = stats['weapons']
    if not re.fullmatch(r'[0-9]{4}[A-Z]', g['game_version']):
        raise ValueError(f"stats: game_version must be YYCWA, got {g['game_version']!r}")
    values = {
        'GAME_VERSION': esc(g['game_version']),
        'SHIELD': str(g['shield']),
        'SHIELD_REGEN_DELAY': number(g['shield_regen_delay_s']),
        'JET_ENERGY': str(g['jet_energy_per_s']),
        'GROUND_EFFECT_RANGE': number(g['jet_ground_effect_range_m']),
        'SKI_LAYER': number(g['ski_layer_m'] * 100, 0),
        'SKI_MIN_SPEED': number(g['ski_min_speed_kmh'], 0),
        'RUN_TOP_SPEED': number(g['run_top_speed_kmh'], 0),
        'SUIT_TABLE': render_suit_table(suits, g['shield']),
        'WEAPONS_MELEE': render_weapon_group(weapons, 'melee'),
        'WEAPONS_SIDEARM': render_weapon_group(weapons, 'sidearm'),
        'WEAPONS_SIZED': render_weapon_group(weapons, 'sized'),
        'WEAPONS_ARM': render_weapon_group(weapons, 'arm'),
        'WEAPONS_DEPLOYABLE': render_weapon_group(weapons, 'deployable'),
        'GRENADE_NOTE': grenade_note(weapons),
        'WEAPON_GRAPH_MATRIX': render_graph_matrix(weapons),
        'WEAPON_GRAPH_SUITS': render_graph_suit_toggles(suits),
        'WEAPON_GRAPH_DATA': graph_json(stats),
        'WEAPON_TABLE': weapon_table(weapons, suits),
    }
    for suit in suits:
        values[f'SUIT_{suit["name"].upper()}'] = suit_summary(suit)
    return values


def render_timeline(entries):
    entries = sorted(entries, key=lambda e: e['date'], reverse=True)
    out = []
    current_month = None
    for entry in entries:
        month = entry['date'][:7]
        if month != current_month:
            if current_month is not None:
                out.append('</ol>')
            out.append(f'<h3 class="month" data-month="{esc(month)}"></h3><ol class="timeline">')
            current_month = month
        tags = ''.join(f'<span class="tag">{esc(t)}</span>' for t in entry.get('tags', []))
        body = ''.join(f'<p>{esc(p)}</p>' for p in entry['body'].split('\n\n'))
        out.append(f'<li><time datetime="{esc(entry["date"])}">{esc(entry["date"])}</time>'
                   f'<div class="entry"><h4>{esc(entry["title"])}</h4>{tags}{body}</div></li>')
    if current_month is not None:
        out.append('</ol>')
    return {'TIMELINE': '\n'.join(out)}


def md_inline_html(text):
    """Escaped markdown text with `code` spans and **bold** spans as HTML."""
    out = inline_html(text)
    return re.sub(r'\*\*([^*]+)\*\*', r'<strong>\1</strong>', out)


def md_sections(text):
    """`## Heading` -> the lines under it, up to the next `## ` heading."""
    sections = {}
    current = None
    for line in text.splitlines():
        if line.startswith('## '):
            current = line[3:].strip()
            sections[current] = []
        elif current is not None:
            sections[current].append(line)
    return sections


def background_colours(path, lines):
    """The `| Role | Colour | Hex |` rows of a `## Colours` table as swatch HTML. Raises
    ValueError naming `path` for a row whose hex is not `#RRGGBB` or a table with no rows."""
    swatches = []
    for line in lines:
        cells = [cell.strip() for cell in line.strip().strip('|').split('|')]
        if not line.startswith('|') or len(cells) != 3 or cells[0] == 'Role' or \
                set(cells[0]) <= set('-:'):
            continue
        role, colour, hex_value = cells[0], cells[1], cells[2].strip('`')
        if not re.fullmatch(r'#[0-9A-Fa-f]{6}', hex_value):
            raise ValueError(f'{path}: colour {colour!r} has no #RRGGBB hex: {cells[2]!r}')
        swatches.append(f'<span class="swatch"><i style="background:{hex_value}"></i>'
                        f'{esc(colour.lower())} &middot; {esc(role.lower())}</span>')
    if not swatches:
        raise ValueError(f'{path}: the Colours table has no rows')
    return '<div class="swatches">' + ''.join(swatches) + '</div>'


def render_background(paths):
    """The story tab's text from the background docs (`world.md`, `suit.md`, `core.md`, ...).
    Each file's `## Summary` becomes `STORY_<STEM>` (one <p> per paragraph, lines joined); a
    `## Colours` table headed `| Role | Colour | Hex |` becomes `STORY_<STEM>_COLOURS`; a
    `## Colours` section without that header (the shared colour roles in `suit.md`) gives no
    swatches. Raises ValueError naming a file that has no `## Summary` or an empty one."""
    values = {}
    for path in paths:
        name = pathlib.Path(path).stem.upper()
        sections = md_sections(pathlib.Path(path).read_text(encoding='utf-8'))
        paragraphs = [' '.join(block.split()) for block in
                      '\n'.join(sections.get('Summary', [])).split('\n\n') if block.strip()]
        if not paragraphs:
            raise ValueError(f'{path}: no ## Summary text')
        values[f'STORY_{name}'] = ''.join(f'<p>{md_inline_html(p)}</p>' for p in paragraphs)
        if any(re.match(r'^\|\s*Role\s*\|\s*Colour\s*\|\s*Hex\s*\|\s*$', line)
               for line in sections.get('Colours', [])):
            values[f'STORY_{name}_COLOURS'] = background_colours(path, sections['Colours'])
    return values


def picture_values(paths):
    """The template values of the page's pictures, one per path: key `PICTURE_<STEM>` with STEM
    the file stem upper-cased (`story_core.webp` -> `PICTURE_STORY_CORE`), value
    `data:image/webp;base64,` followed by the file's bytes in standard base64 (RFC 4648 alphabet,
    `=` padding, no line breaks). An empty `paths` gives {}.
    Raises ValueError naming the path when its suffix is not `.webp`, when its stem does not
    match `[a-z][a-z_]*` (the marker grammar `<!--__[A-Z_]+__-->` has no digits), or when its
    stem repeats the stem of an earlier path."""
    values = {}
    for path in paths:
        file = pathlib.Path(path)
        if file.suffix != '.webp':
            raise ValueError(f'{path}: a picture must be a .webp file')
        if not re.fullmatch(r'[a-z][a-z_]*', file.stem):
            raise ValueError(f'{path}: a picture stem must match [a-z][a-z_]*')
        key = f'PICTURE_{file.stem.upper()}'
        if key in values:
            raise ValueError(f'{path}: repeats the stem of an earlier picture')
        values[key] = ('data:image/webp;base64,'
                       + base64.b64encode(file.read_bytes()).decode('ascii'))
    return values


def logo_svg(hpp_path, name):
    text = pathlib.Path(hpp_path).read_text(encoding='utf-8')
    match = re.search(re.escape(name) + r' =\s*R"SVG\((.*?)\)SVG"', text, re.S)
    if not match:
        sys.exit(f'{hpp_path}: no {name} R"SVG(...)SVG" literal')
    return match.group(1)


def fill(template, values):
    def replace(match):
        name = match.group(1)
        if name not in values:
            sys.exit(f'template marker __{name}__ has no value')
        return values[name]
    page = re.sub(r'<!--__([A-Z_]+)__-->', replace, template)
    left = re.findall(r'__[A-Z_]+__', page)
    if left:
        sys.exit(f'unfilled markers: {sorted(set(left))}')
    return page


def header(page):
    if f'){RAW_DELIMITER}"' in page:
        sys.exit(f'page contains the raw-string terminator ){RAW_DELIMITER}"')
    return ('// Generated by make_info_page.py at build time -- do not edit.\n'
            '#pragma once\n\n'
            'namespace unbound {\n\n'
            '/// \\brief The info page (home, gameplay, equipment, stats, engine, visuals, story, the\n'
            '///   original design sheets with their accepted deviations, about, developer blog) as one\n'
            '///   self-contained HTML document.\n'
            f'inline constexpr char const* k_info_page_html = R"{RAW_DELIMITER}({page}'
            f'){RAW_DELIMITER}";\n\n'
            '}  // namespace unbound\n')


def build(args):
    template = pathlib.Path(args.template).read_text(encoding='utf-8')
    timeline = json.loads(pathlib.Path(args.timeline).read_text(encoding='utf-8'))
    stats = json.loads(pathlib.Path(args.stats).read_text(encoding='utf-8'))
    sheets = [p for p in args.design if p.endswith('.csv')]
    notes = [p for p in args.design if pathlib.Path(p).name.startswith('deviation-')]
    values = {'LOGO_MARK_SVG': logo_svg(args.logo_hpp, 'k_logo_mark_svg'),
              'LOGO_WORD_SVG': logo_svg(args.logo_hpp, 'k_logo_word_svg')}
    stats = page_stats(stats)
    pictures = picture_values(args.pictures)
    for key in pictures:
        if f'<!--__{key}__-->' not in template:
            stem = key[len('PICTURE_'):].lower()
            raise ValueError(f'picture {stem} has no marker in the template')
    check_graph_data(stats)
    values.update(render_stats(stats))
    values.update(render_design(sheets, notes, args.strict))
    values.update(render_timeline(timeline))
    values.update(render_background(args.background))
    values.update(pictures)
    return fill(template, values)


def main(argv=None):
    """Parses the command line (`argv`, default sys.argv), builds the page and writes the requested
    outputs. Returns 0; returns 1 with the message on stderr and no output written when `build`
    raises ValueError: a schedule or graph-data error (naming weapon and suit for a schedule
    mismatch), a background doc without a summary or with a malformed colour row, or a
    `--strict` failure raised that way.
    `--pictures` takes any number of `.webp` paths (none when absent); each becomes the
    value of its `PICTURE_<STEM>` marker (picture_values). A picture whose marker does not occur in
    the template raises ValueError "picture <stem> has no marker in the template", so main returns
    1 with that message on stderr and writes no output; so does every error picture_values
    raises. The weapon rows are page_stats of --stats before anything is rendered or checked, so
    no card, table row or graph entry exists for a HIDDEN_WEAPONS row. The logo inputs are
    `k_logo_mark_svg` (the home page) and `k_logo_word_svg` (the wordmark) of --logo-hpp; a
    missing literal exits with a message naming it."""
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--template', required=True)
    parser.add_argument('--timeline', required=True)
    parser.add_argument('--logo-hpp', required=True)
    parser.add_argument('--stats', required=True)
    parser.add_argument('--design', nargs='+', required=True)
    parser.add_argument('--background', nargs='+', required=True)
    parser.add_argument('--pictures', nargs='*', default=[])
    parser.add_argument('--out-html')
    parser.add_argument('--out-hpp')
    parser.add_argument('--strict', action='store_true')
    args = parser.parse_args(argv)
    try:
        page = build(args)
    except ValueError as error:
        print(error, file=sys.stderr)
        return 1
    if args.out_html:
        pathlib.Path(args.out_html).write_text(page, encoding='utf-8')
    if args.out_hpp:
        pathlib.Path(args.out_hpp).write_text(header(page), encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
