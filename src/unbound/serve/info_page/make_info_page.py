#!/usr/bin/env python3
"""Builds the unbound info page: one self-contained HTML file (gameplay, equipment, engine, visuals,
story, the original design sheets with their accepted deviations, developer blog) and a C++ header
that embeds it for the config server's GET /info. With a query string containing `embedded`, the
page hides its wordmark; the bytes served are the same.

Inputs:
  --template   info_page.html, the page with its <!--__NAME__--> markers
  --timeline   timeline.json, the developer blog: a list of {date, title, body, tags}
  --logo-hpp   logo_svg.hpp, whose raw SVG string becomes the landing logo
  --stats      the JSON printed by //tools/info_stats: {global, suits, weapons} from the game's own
               tables; the equipment tab and every number marker are filled from it
  --design     the design sheets (*.csv) and deviation notes (deviation-*.md), in any order
Outputs:
  --out-html   the standalone page
  --out-hpp    the header holding `k_info_page_html`

A deviation note names its sheet in backticks on its `CSV:` line and pins the row either by a
quoted fragment of the row's text (optionally led by `key:` naming the row's first cell) or by
`column \\`key\\``. `--strict` exits 1 when a note pins no row.

A sheet listed in COLUMN_BANDS continues, from the row whose first cell is the listed text, as
side-by-side sections: each non-empty cell of that row starts a band of columns that runs to the
next one, and every band is rendered as a section of its own.
"""
import argparse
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


def render_section(sheet, section, deviations, matched):
    """One section as HTML: its title, then headings, notes and tables in file order. A row a
    deviation pins carries a marker that opens the deviation's text below it. Returns the HTML and
    the [(deviation, note id)] of every pinned row."""
    rows = section['rows']
    width = max((max((i for i, c in enumerate(r) if c), default=0) for r in rows), default=0) + 1
    out = []
    pinned = []
    table_open = False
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
            tds.append(f'<{tag}>{cell_html(cell)}</{tag}>')
        if lead:
            tds[0] = tds[0].replace('>', f'><span class="margin-note">{esc(lead)}</span> ', 1)
        marks = []
        for hit in hits:
            matched.setdefault(hit['id'], set()).add(sheet)
            note_id = f'dev-{hit["id"]}-{section["key"]}'
            pinned.append((hit, note_id))
            marks.append(f'<button type="button" class="dev-mark" data-note="{note_id}" '
                         f'aria-expanded="false" title="{esc(hit["title"])}">deviation</button>')
        if marks:
            tds[0] = tds[0].replace('>', '>' + ''.join(marks), 1)
        cls = ' class="deviated"' if hits else ''
        out.append(f'<tr{cls}>{"".join(tds)}</tr>')
        for hit in hits:
            note_id = f'dev-{hit["id"]}-{section["key"]}'
            out.append(f'<tr class="deviation-row" id="{note_id}" hidden>'
                       f'<td colspan="{width - 1}">{deviation_html(hit)}</td></tr>')
    if table_open:
        out.append('</tbody></table></div>')
    cls = 'sheet sub' if section['sub'] else 'sheet'
    head = [f'<section class="{cls}" id="sheet-{section["key"]}">',
            f'<h3>{esc(section["label"])}</h3>']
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
            cls = ' class="sub"' if section['sub'] else ''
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
        'SHEET_COUNT': str(len(order)),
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
    """Which equipment group a weapon row belongs to; None for rows the page does not show."""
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


def per_shot(w):
    """One direct hit: `6 × 42` for a multi-pellet row, `impact + blast` (with the sticky delay)
    for an exploding row, `impact + shock` for the shock lance, else the impact."""
    if w['payload'] == 'shock' and w['category'] == 'melee':
        return f'{w["impact_hp"]} + shock'
    if w['pellets'] > 1 and w['impact_hp']:
        return f'{w["pellets"]}&nbsp;&times;&nbsp;{w["impact_hp"]}'
    if w['blast_hp'] > 0 and w['impact_hp']:
        delay = f' ({number(w["blast_delay_s"])}&nbsp;s)' if w['blast_delay_s'] > 0 else ''
        return f'{w["impact_hp"]} + {w["blast_hp"]}{delay}'
    return str(w['impact_hp']) if w['impact_hp'] else ''


def ttk(index):
    """The time-to-kill cell for the suit at `index`: `0.67 s (2)`, `(2)` without a time, else
    blank."""
    def cell(w):
        seconds, hits = w['ttk_s'][index], w['to_kill'][index]
        if seconds >= 0:
            return f'{seconds:.2f}&nbsp;s ({hits})'
        return f'({hits})' if hits > 0 else ''
    return cell


def knockback(w):
    """The direct hit's push plus the blast's, whichever are non-zero."""
    parts = [number(v, 0) for v in (w['hit_impulse'], w['blast_push']) if v > 0]
    return ' + '.join(parts) + '&nbsp;N&middot;s' if parts else ''


WEAPON_COLUMNS = (
    ('dps', lambda w: number(w['dps'], 0) if w['dps'] else ''),
    ('per shot', per_shot),
    ('TTK L', ttk(0)),
    ('TTK M', ttk(1)),
    ('TTK H', ttk(2)),
    ('slot', lambda w: SIZE_LABELS.get(w['category'], w['category'])),
    ('fire rate', lambda w: f'{number(1 / w["cooldown_s"], 1)}/s' if w['cooldown_s'] else ''),
    ('velocity', lambda w: f'{number(w["speed_kmh"], 0)}&nbsp;km/h' if w['speed_kmh'] else ''),
    ('magazine', lambda w: f'{w["magazine"]} / {number(w["reload_s"])}&nbsp;s'
     if w['magazine'] else ''),
    ('spin-up', lambda w: f'{number(w["spinup_s"])}&nbsp;s' if w['spinup_s'] else ''),
    ('blast', lambda w: f'{number(w["blast_radius_m"], 1)}&nbsp;m' if w['blast_radius_m'] else ''),
    ('knockback', knockback),
)


def family_title(rows):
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


def weapon_card(rows):
    """One weapon family: picture stub, traits, and a size table with only the columns any of its
    rows fills."""
    columns = [(head, value) for head, value in WEAPON_COLUMNS
               if any(value(w) for w in rows) and (head != 'slot' or len(rows) > 1)]
    table = ''
    if columns:
        head = ''.join(f'<th>{h}</th>' for h, _ in columns)
        body = ''.join('<tr>' + ''.join(f'<td>{value(w)}</td>' for _, value in columns) + '</tr>'
                       for w in rows)
        table = (f'<div class="table-wrap"><table class="stats compact"><thead><tr>{head}</tr>'
                 f'</thead><tbody>{body}</tbody></table></div>')
    title = family_title(rows)
    return (f'<article class="card weapon" id="equipment-weapon-{slug(rows[0]["family"])}">'
            f'<div class="shot stub small"><span>picture: {esc(title)}</span></div>'
            f'<h4>{esc(title)}</h4><p class="traits">{weapon_traits(rows[0])}</p>{table}</article>')


def render_weapon_group(weapons, group):
    families = {}
    for weapon in weapons:
        if weapon_group(weapon) == group:
            families.setdefault(weapon['family'], []).append(weapon)
    return '<div class="weapons">' + ''.join(weapon_card(r) for r in families.values()) + '</div>'


def render_grenades(weapons):
    """The arm's throwables as a chassis x payload matrix, then their shared numbers."""
    rows = [w for w in weapons if weapon_group(w) == 'grenade']
    chassis = list(dict.fromkeys(w['behavior'] for w in rows))
    payloads = list(dict.fromkeys(w['payload'] for w in rows))
    by_key = {(w['behavior'], w['payload']): w for w in rows}
    display = {w['behavior']: w['behavior_display'] for w in rows}
    display.update({w['payload']: w['payload_display'] for w in rows})
    head = '<tr><th>chassis \\ payload</th>' + ''.join(
        f'<th>{esc(display[p])}</th>' for p in payloads) + '</tr>'
    body = []
    for c in chassis:
        cells = []
        for p in payloads:
            w = by_key.get((c, p))
            if w is None:
                cells.append('<td class="dim">&ndash;</td>')
                continue
            blast = f'{number(w["blast_radius_m"], 1)}&nbsp;m' if w['blast_radius_m'] else ''
            damage = ''
            if w['payload'] != 'rubber':
                shock = ' + shock' if w['payload'] == 'shock' else ''
                damage = f' &middot; {w["blast_hp"]}&nbsp;dmg{shock}'
            cells.append(f'<td>{blast}{damage}</td>')
        body.append(f'<tr><th>{esc(display[c])}</th>{"".join(cells)}</tr>')
    thrown = [w for w in rows if w['speed_kmh']]
    speed = (f'thrown at {number(thrown[0]["speed_kmh"], 0)}&nbsp;km/h on top of your own velocity, '
             if thrown else '')
    cooldown = f'one every {number(rows[0]["cooldown_s"])}&nbsp;s' if rows else ''
    return (f'<div class="table-wrap"><table class="stats"><thead>{head}</thead><tbody>'
            f'{"".join(body)}</tbody></table></div>'
            f'<p class="dim">Every grenade is {speed}{cooldown}; the cells give blast radius and '
            f'blast-centre damage.</p>')


def render_stats(stats):
    g = stats['global']
    suits = stats['suits']
    weapons = stats['weapons']
    values = {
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
        'GRENADES': render_grenades(weapons),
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
    return {'TIMELINE': '\n'.join(out), 'MILESTONE_COUNT': str(len(entries))}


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
            '/// \\brief The info page (gameplay, equipment, engine, visuals, story, the original\n'
            '///   design sheets with their accepted deviations, developer blog) as one\n'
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
    values = {'LOGO_SVG': logo_svg(args.logo_hpp, 'k_logo_svg'),
              'LOGO_WORD_SVG': logo_svg(args.logo_hpp, 'k_logo_word_svg')}
    values.update(render_stats(stats))
    values.update(render_design(sheets, notes, args.strict))
    values.update(render_timeline(timeline))
    return fill(template, values)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--template', required=True)
    parser.add_argument('--timeline', required=True)
    parser.add_argument('--logo-hpp', required=True)
    parser.add_argument('--stats', required=True)
    parser.add_argument('--design', nargs='+', required=True)
    parser.add_argument('--out-html')
    parser.add_argument('--out-hpp')
    parser.add_argument('--strict', action='store_true')
    args = parser.parse_args(argv)
    page = build(args)
    if args.out_html:
        pathlib.Path(args.out_html).write_text(page, encoding='utf-8')
    if args.out_hpp:
        pathlib.Path(args.out_hpp).write_text(header(page), encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
