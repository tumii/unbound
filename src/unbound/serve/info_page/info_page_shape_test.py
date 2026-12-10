# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Tests the generated info page against the "Page shape" paragraph of make_info_page.py's module
docstring, reading the built info.html with html.parser."""

import html.parser
import json
import os
import re
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_info_page as m  # noqa: E402

VOID = {'area', 'base', 'br', 'col', 'embed', 'hr', 'img', 'input', 'link', 'meta', 'source',
        'track', 'wbr'}
CONCEPT = 'AI-generated, non-final concept art'


def generated(name):
    """The path of `name`, a file of //src/unbound/serve in the runfiles."""
    return os.path.join(os.environ['TEST_SRCDIR'], os.environ['TEST_WORKSPACE'], 'src', 'unbound',
                        'serve', name)


class Node:
    def __init__(self, tag, attrs, parent):
        self.tag, self.attrs, self.parent = tag, dict(attrs), parent
        self.children = []  # Nodes and text strings, in document order

    @property
    def classes(self):
        return (self.attrs.get('class') or '').split()

    def elements(self):
        return [c for c in self.children if isinstance(c, Node)]

    def walk(self):
        for child in self.elements():
            yield child
            yield from child.walk()

    def find_all(self, tag=None, cls=None):
        return [n for n in self.walk()
                if (tag is None or n.tag == tag) and (cls is None or cls in n.classes)]

    def by_id(self, ident):
        found = [n for n in self.walk() if n.attrs.get('id') == ident]
        return found[0] if len(found) == 1 else None

    def text(self, skip=()):
        out = []
        for child in self.children:
            if isinstance(child, Node):
                if child.tag not in skip:
                    out.append(child.text(skip))
            else:
                out.append(child)
        return ''.join(out)


class Tree(html.parser.HTMLParser):
    """A tolerant element tree: void and self-closed elements take no children, and an end tag
    closes up to its nearest open match."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.root = Node('#root', [], None)
        self._open = [self.root]

    def handle_starttag(self, tag, attrs):
        node = Node(tag, attrs, self._open[-1])
        self._open[-1].children.append(node)
        if tag not in VOID:
            self._open.append(node)

    def handle_startendtag(self, tag, attrs):
        self._open[-1].children.append(Node(tag, attrs, self._open[-1]))

    def handle_endtag(self, tag):
        for i in range(len(self._open) - 1, 0, -1):
            if self._open[i].tag == tag:
                del self._open[i:]
                return

    def handle_data(self, data):
        self._open[-1].children.append(data)


def setUpModule():
    global PAGE, ROOT, STATS, MARK
    with open(generated('info.html'), encoding='utf-8') as f:
        PAGE = f.read()
    tree = Tree()
    tree.feed(PAGE)
    ROOT = tree.root
    with open(generated('info_stats.json'), encoding='utf-8') as f:
        STATS = json.load(f)
    with open(generated('logo_svg.hpp'), encoding='utf-8') as f:
        MARK = re.search(r'k_logo_mark_svg =\s*R"SVG\((.*?)\)SVG"', f.read(), re.S).group(1)


def section(ident):
    node = ROOT.by_id(ident)
    assert node is not None, f'no single element with id {ident}'
    return node


def squash(text):
    return ' '.join(text.split())


class NavTest(unittest.TestCase):
    ORDER = ['gameplay', 'equipment', 'stats', 'engine', 'visuals', 'story', 'design', 'about',
             'blog']

    def links(self):
        navs = [n for n in ROOT.find_all('nav') if 'tabs' in n.classes]
        self.assertEqual(len(navs), 1)
        return navs[0].find_all('a')

    def test_nine_links_in_order(self):
        self.assertEqual([a.attrs.get('data-page') for a in self.links()], self.ORDER)

    def test_each_href_is_the_hash_of_its_page(self):
        for a in self.links():
            self.assertEqual(a.attrs.get('href'), '#' + a.attrs['data-page'])

    def test_design_reads_a_2013_original_and_every_other_link_its_page(self):
        for a in self.links():
            page = a.attrs['data-page']
            want = 'a 2013 original' if page == 'design' else page
            self.assertEqual(squash(a.text()), want, page)

    def test_only_the_blog_link_is_pushed(self):
        pushed = [a.attrs['data-page'] for a in self.links() if 'push' in a.classes]
        self.assertEqual(pushed, ['blog'])


class GameVersionTest(unittest.TestCase):
    def bar(self):
        headers = [n for n in ROOT.find_all('header') if 'top' in n.classes]
        self.assertEqual(len(headers), 1)
        bars = headers[0].find_all(cls='bar')
        self.assertEqual(len(bars), 1)
        return bars[0]

    def test_one_version_span_directly_after_the_wordmark(self):
        bar = self.bar()
        spans = [n for n in bar.walk() if n.attrs.get('id') == 'game-version']
        self.assertEqual(len(spans), 1)
        self.assertEqual(spans[0].tag, 'span')
        siblings = spans[0].parent.elements()
        at = siblings.index(spans[0])
        self.assertGreater(at, 0)
        before = siblings[at - 1]
        self.assertEqual((before.tag, 'wordmark' in before.classes), ('a', True))

    def test_version_text_is_the_stats_game_version(self):
        span = section('game-version')
        self.assertEqual(span.text().strip(), STATS['global']['game_version'])


class PagesTest(unittest.TestCase):
    NAMES = ['home', 'gameplay', 'equipment', 'stats', 'engine', 'visuals', 'story', 'design',
             'about', 'blog']

    def test_one_section_per_page_and_nothing_else_has_class_page(self):
        pages = ROOT.find_all(cls='page')
        self.assertTrue(all(n.tag == 'section' for n in pages))
        self.assertEqual(sorted(n.attrs.get('id') for n in pages),
                         sorted(f'page-{n}' for n in self.NAMES))


class HomeTest(unittest.TestCase):
    def test_home_holds_one_mark_with_the_logo_mark_and_no_text(self):
        home = section('page-home')
        marks = home.find_all('div', 'home-mark')
        self.assertEqual(len(marks), 1)
        start = PAGE.index('id="page-home"')
        self.assertIn(MARK, PAGE[start:PAGE.index('</section>', start)])
        self.assertEqual(home.text(skip=('svg',)).strip(), '')
        self.assertEqual([n.tag for n in home.walk() if n.tag in ('h1', 'h2', 'p', 'a')], [])


class StatsTest(unittest.TestCase):
    def test_suits_damage_and_weapon_table_in_order(self):
        stats = section('page-stats')
        order = [n.attrs.get('id') for n in stats.walk()
                 if n.attrs.get('id') in ('stats-suits', 'stats-damage', 'stats-weapon-table')]
        self.assertEqual(order, ['stats-suits', 'stats-damage', 'stats-weapon-table'])

    def test_the_suit_table_has_a_head_column_per_suit(self):
        tables = section('stats-suits').find_all('table', 'stats')
        self.assertEqual(len(tables), 1)
        head = [squash(c.text()) for c in tables[0].find_all('tr')[0].elements()
                if c.tag in ('th', 'td')]
        for suit in STATS['suits']:
            self.assertEqual(head.count(suit['display_name']), 1, head)
        self.assertLessEqual(len(head) - len(STATS['suits']), 1, head)

    def test_damage_holds_the_viewer_and_its_data(self):
        damage = section('stats-damage')
        self.assertTrue(damage.find_all(cls='graph-viewer'))
        self.assertEqual([n.tag for n in damage.walk()
                          if n.attrs.get('id') == 'weapon-graph-data'], ['script'])

    def test_weapon_table_holds_the_weapon_table(self):
        self.assertEqual(len(section('stats-weapon-table').find_all('table', 'weapon-table')), 1)

    def test_equipment_holds_no_table_viewer_or_graph_data(self):
        equipment = section('page-equipment')
        self.assertEqual(equipment.find_all('table'), [])
        self.assertEqual(equipment.find_all(cls='graph-viewer'), [])
        self.assertEqual([n for n in equipment.walk()
                          if n.attrs.get('id') == 'weapon-graph-data'], [])

    def test_the_grenade_note_links_the_stats_weapon_table(self):
        hrefs = [a.attrs.get('href') for a in ROOT.find_all('a')]
        self.assertIn('#stats/weapon-table', hrefs)
        self.assertNotIn('#equipment/weapon-table', hrefs)


class LabelsTest(unittest.TestCase):
    def test_design_heading(self):
        self.assertEqual([squash(h.text()) for h in section('page-design').find_all('h2')][:1],
                         ['A 2013 Original'])

    def test_about_has_two_chapters_of_three_paragraphs(self):
        about = section('page-about')
        for ident, title in (('about-game', 'About the game'),
                             ('about-author', 'About the author')):
            chapter = about.by_id(ident)
            self.assertIsNotNone(chapter, ident)
            self.assertEqual(chapter.tag, 'section')
            kids = chapter.elements()
            self.assertEqual(kids[0].tag, 'h3', ident)
            self.assertEqual(squash(kids[0].text()), title)
            self.assertEqual([k.tag for k in kids[1:]], ['p', 'p', 'p'], ident)

    def test_badges(self):
        def badges(ident, kind=None):
            return [b for b in section(ident).find_all(cls='badge')
                    if kind is None or kind in b.classes]
        self.assertEqual(badges('engine-windows'), [])
        self.assertEqual(len(badges('engine-browser', 'planned')), 1)
        self.assertEqual(len(badges('visuals-colours', 'partial')), 1)
        self.assertEqual(badges('visuals-colours', 'planned'), [])


class ConceptArtTest(unittest.TestCase):
    def test_each_faction_card_holds_one_concept_figure(self):
        for faction in ('core', 'deep', 'merc'):
            figures = section(f'story-{faction}').find_all('figure', 'concept')
            self.assertEqual(len(figures), 1, faction)
            imgs = figures[0].find_all('img')
            self.assertEqual(len(imgs), 1, faction)
            self.assertTrue(imgs[0].attrs.get('src', '').startswith('data:image/webp;base64,'))
            self.assertEqual(imgs[0].attrs.get('title'), CONCEPT)
            captions = figures[0].find_all('figcaption')
            self.assertEqual([squash(c.text()) for c in captions], [CONCEPT])


class HiddenWeaponsTest(unittest.TestCase):
    def test_no_id_link_or_name_of_a_hidden_row(self):
        ids = {n.attrs.get('id') for n in ROOT.walk()}
        hrefs = {a.attrs.get('href') for a in ROOT.find_all('a')}
        for row in STATS['weapons']:
            if row['name'] not in m.HIDDEN_WEAPONS:
                continue
            with self.subTest(row['name']):
                card = m.card_slug(row)
                self.assertNotIn(f'equipment-weapon-{card}', ids)
                self.assertNotIn(f'#equipment/weapon-{card}', hrefs)
                self.assertNotIn(row['display_name'], PAGE)


if __name__ == '__main__':
    unittest.main()
