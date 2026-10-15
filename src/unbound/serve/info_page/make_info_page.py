#!/usr/bin/env python3
"""Builds the unbound info page: one self-contained HTML file (landing, developer blog, design
sheets with their accepted deviations, features) and a C++ header that embeds it for the config
server's GET /info.

Inputs:
  --template   info_page.html, the page with its <!--__NAME__--> markers
  --timeline   timeline.json, the developer blog: a list of {date, title, body, tags}
  --logo-hpp   logo_svg.hpp, whose raw SVG string becomes the landing logo
  --design     the design sheets (*.csv) and deviation notes (deviation-*.md), in any order
Outputs:
  --out-html   the standalone page
  --out-hpp    the header holding `k_info_page_html`

A deviation note names its sheet in backticks on its `CSV:` line and pins the row either by a
quoted fragment of the row's text (optionally led by `key:` naming the row's first cell) or by
`column \\`key\\``. `--strict` exits 1 when a note pins no row.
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
    return '<br>'.join(esc(line) for line in text.split('\n'))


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


def render_sheet(name, rows, deviations, matched):
    """One sheet as a <section>: its title, then headings, notes and tables in file order."""
    width = max((max((i for i, c in enumerate(r) if c), default=0) for r in rows), default=0) + 1
    out = []
    title = name
    body_rows = rows
    # Rows 1-3 are the banner: blank, "tumi's unbound", the sheet's own title.
    banner = [r for r in rows[:4] if any(r)]
    if len(banner) >= 2:
        title = next(c for c in banner[1] if c)
        body_rows = rows[rows.index(banner[1]) + 1:]
    sheet_devs = [d for d in deviations if name in d['sheets']]
    table_open = False
    for row in body_rows:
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
        hits = [d for d in sheet_devs if row_pinned(row, d['pin'])]
        for hit in hits:
            matched.setdefault(hit['id'], set()).add(name)
        cls = ' class="deviated"' if hits else ''
        cells = (row + [''] * width)[:width]
        # The first column holds only stray margin notes ("emp?"); show it only when it has one.
        lead = cells[0]
        tds = []
        for index, cell in enumerate(cells[1:], start=1):
            tag = 'th' if index == 1 else 'td'
            tds.append(f'<{tag}>{cell_html(cell)}</{tag}>')
        if lead:
            tds[0] = tds[0].replace('>', f'><span class="margin-note">{esc(lead)}</span> ', 1)
        out.append(f'<tr{cls}>{"".join(tds)}</tr>')
        if hits:
            notes = ''.join(deviation_html(d) for d in hits)
            out.append(f'<tr class="deviation-row"><td colspan="{width - 1}">'
                       f'<span class="badge deviated">deviated</span>{notes}</td></tr>')
    if table_open:
        out.append('</tbody></table></div>')
    count = sum(1 for sheets in matched.values() if name in sheets)
    badge = (f' <span class="badge deviated">{count} deviation{"s" if count != 1 else ""}</span>'
             if count else '')
    head = [f'<section class="sheet" id="sheet-{slug(name)}" data-sheet="{esc(name)}">',
            f'<h3>{esc(name)}{badge}</h3>']
    if title != name:
        head.append(f'<p class="sheet-title">{esc(title)}</p>')
    return '\n'.join(head + out + ['</section>'])


def render_design(sheet_paths, deviation_paths, strict):
    deviations = [parse_deviation(p) for p in sorted(deviation_paths)]
    sheets = {sheet_name(p): read_sheet(p) for p in sheet_paths}
    order = [n for n in SHEET_ORDER if n in sheets] + sorted(n for n in sheets
                                                             if n not in SHEET_ORDER)
    matched = {}  # deviation id -> the sheets where it pinned a row
    sections = [render_sheet(name, sheets[name], deviations, matched) for name in order]
    unmatched = [d for d in deviations if d['id'] not in matched]
    if unmatched and strict:
        for d in unmatched:
            print(f'{d["id"]}: pins no row of {", ".join(d["sheets"]) or "any sheet"}',
                  file=sys.stderr)
        sys.exit(1)
    toc = []
    for name in order:
        count = sum(1 for sheets in matched.values() if name in sheets)
        mark = f' <span class="dot" title="{count} deviation(s)"></span>' if count else ''
        toc.append(f'<a href="#design/{slug(name)}" data-target="sheet-{slug(name)}">'
                   f'{esc(name)}{mark}</a>')
    summary = ['<ul class="deviation-list">']
    for d in deviations:
        where = ', '.join(f'<a href="#design/{slug(s)}" data-target="sheet-{slug(s)}">{esc(s)}</a>'
                          for s in d['sheets'] if s in matched.get(d['id'], ())) or esc(
                              ', '.join(d['sheets']))
        flag = '' if d['id'] in matched else ' <span class="badge">not pinned to a row</span>'
        summary.append(f'<li><strong>{esc(d["title"])}</strong> &mdash; {where}{flag}'
                       f'<br><span class="dim">{inline_html(d["why"])}</span></li>')
    summary.append('</ul>')
    return {
        'DESIGN_TOC': '\n'.join(toc),
        'DESIGN_SHEETS': '\n'.join(sections),
        'DEVIATION_LIST': '\n'.join(summary),
        'DEVIATION_COUNT': str(len(deviations)),
        'SHEET_COUNT': str(len(order)),
    }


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


def logo_svg(hpp_path):
    text = pathlib.Path(hpp_path).read_text(encoding='utf-8')
    match = re.search(r'R"SVG\((.*?)\)SVG"', text, re.S)
    if not match:
        sys.exit(f'{hpp_path}: no R"SVG(...)SVG" literal')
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
            '/// \\brief The info page (landing, developer blog, design sheets with their\n'
            '///   accepted deviations, features) as one self-contained HTML document.\n'
            f'inline constexpr char const* k_info_page_html = R"{RAW_DELIMITER}({page}'
            f'){RAW_DELIMITER}";\n\n'
            '}  // namespace unbound\n')


def build(args):
    template = pathlib.Path(args.template).read_text(encoding='utf-8')
    timeline = json.loads(pathlib.Path(args.timeline).read_text(encoding='utf-8'))
    sheets = [p for p in args.design if p.endswith('.csv')]
    notes = [p for p in args.design if pathlib.Path(p).name.startswith('deviation-')]
    values = {'LOGO_SVG': logo_svg(args.logo_hpp)}
    values.update(render_design(sheets, notes, args.strict))
    values.update(render_timeline(timeline))
    return fill(template, values)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--template', required=True)
    parser.add_argument('--timeline', required=True)
    parser.add_argument('--logo-hpp', required=True)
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
