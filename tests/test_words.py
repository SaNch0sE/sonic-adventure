"""The port's own words in its languages (translations/): each text the code asks for is in en.json, each one there has its
use, and the files that tools/translations.py makes are the ones it would make now."""
import json
import re
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'engine/tools'))
import translations  # noqa: E402

STRING = r'"(?:[^"\\]|\\.)*"'
# the letters seen in the panel's font on a Vita. a new language's letters have to be looked at there, then added
LETTERS = set('ÀÂÇÈÉÊËÎÏÔÙÛÜŒàâçèéêëîïôùûüœÄÖäößÁÍÓÚÑáíóúñ¿¡’')
LINES, ROOM = 9, 45  # of the system's dialog


def text(literals):
    """C string literals, one after another, as the text they are"""
    return ''.join(part[1:-1] for part in re.findall(STRING, literals)).replace('\\n', '\n').replace('\\"', '"')


def asked():
    """each text in tr("...") or TR("..."), with the macros of strings that stand among them in its file"""
    found = {}
    for path in sorted((ROOT / 'engine').glob('*/*.c')):
        source = path.read_text()
        if 'words.h"' not in source:
            continue
        source = source.replace('\\\n', ' ')
        macros = dict(re.findall(r'^#define (\w+) ((?:' + STRING + r'|\w+|[ ])+)$', source, re.M))
        for _ in range(3):
            macros = {name: re.sub(STRING + r'|\b[A-Z_]{4,}\b', lambda m: macros.get(m[0], m[0]), value)
                      for name, value in macros.items()}
        for part in re.findall(r'\b(?:tr|TR)\(((?:' + STRING + r'|[A-Z_]{4,}|\s)+)\)', source):
            full = re.sub(STRING + r'|\b[A-Z_]{4,}\b', lambda m: macros.get(m[0], m[0]), part)
            if '"' in full:
                found.setdefault(text(full), path.name)
    return found


NAMED = {'Automatic: previous save', 'Before switching', 'Backup %d'}  # words_backup's
LANGUAGES = translations.load()
ENGLISH = LANGUAGES['en']['menus']
OTHERS = [(code, english, words) for code, language in LANGUAGES.items() if code != 'en'
          for english, words in language['menus'].items() if words]


def high(words):
    return sum(max(1, -(-len(line) // ROOM)) for line in words.split('\n'))


class Words(unittest.TestCase):
    def test_en_json_has_each_text_the_code_asks_for_and_no_other(self):
        self.assertGreater(len(asked()), 80)
        self.assertEqual([f'{name}: {words}' for words, name in asked().items() if words not in ENGLISH], [])
        self.assertEqual(sorted(set(ENGLISH) - set(asked()) - NAMED), [])

    def test_the_table_is_the_one_the_tool_makes(self):
        self.assertEqual(translations.TABLE.read_text(encoding='utf-8'), translations.table(LANGUAGES),
                         'run engine/tools/translations.py')

    def test_the_names_of_backups_are_the_ones_the_port_gives_them(self):
        source = ''.join((ROOT / 'engine/native' / name).read_text() for name in ('backups.c', 'native.h'))
        for name in NAMED:
            self.assertIn(f'"{name}"', source)

    def test_a_translation_keeps_paths_and_has_letters_the_font_has(self):
        for code, english, words in OTHERS:
            with self.subTest(code, words=words):
                for kept in re.findall(r'(?:ux0:|ur0:|github\.com)[\w./]*\w', english):
                    self.assertIn(kept, words)
                self.assertEqual({c for c in words if ord(c) > 126} - LETTERS, set())

    def test_a_message_fits_the_systems_dialog(self):
        for code, english, words in OTHERS:
            if '\n\n' in english:
                with self.subTest(code, words=words):
                    self.assertLessEqual(high(words), max(LINES, high(english)))

    def test_the_loading_screen_has_every_letter(self):
        glyphs = set(re.findall(r"\{'(.)', \{", (ROOT / 'engine/vita/loading.c').read_text())) | {' '}
        for code, english, words in OTHERS:
            if english == 'LOADING GAME DATA':
                self.assertEqual(set(words) - glyphs, set(), code)


class Files(unittest.TestCase):
    """what the tool makes of a contributor's file"""
    def setUp(self):
        self.held = tempfile.TemporaryDirectory()
        self.addCleanup(self.held.cleanup)
        folder = Path(self.held.name)
        (folder / 'en.json').write_text((translations.FOLDER / 'en.json').read_text(encoding='utf-8'), encoding='utf-8')
        for name, value in (('FOLDER', folder), ('ROOT', folder)):
            patch = mock.patch.object(translations, name, value)
            patch.start()
            self.addCleanup(patch.stop)
        with mock.patch('builtins.print'):
            translations.new('it')
        self.path = folder / 'it.json'
        self.file = json.loads(self.path.read_text(encoding='utf-8'))

    def put(self, english, words, **more):
        for row in self.file['menus']:
            if translations.text(row['en']) == english:
                row['to'] = words
        self.path.write_text(json.dumps({**self.file, **more}), encoding='utf-8')
        return translations.load()

    def test_a_new_file_has_every_text_and_stays_english_till_translated(self):
        self.assertEqual((self.file['vita'], self.file['game'], len(self.file['menus'])), ([5], 5, len(ENGLISH)))
        made = self.put('Saves', 'Copie')
        self.assertIn('{"Saves", "Copie"}', translations.table(made))
        self.assertIn('{"Display", NULL}', translations.table(made))
        self.assertIn('{"it", {5, -1}, 5}', translations.table(made))

    def test_a_file_that_could_stop_the_game_or_hide_another_is_refused(self):
        for wrong in (lambda: self.put('Deleted: %.60s', 'Cancellato: %d'), lambda: self.put('Deleted: %.60s', 'Cancellato'),
                      lambda: self.put('Saves', 'Copie', vita=[18]), lambda: self.put('Saves', 'Copie', menus=[{'en': 'Nothing', 'to': 'x'}]),
                      lambda: self.put('Saves', 'Copie', guide={'titles': ['one']}), lambda: self.put('Saves', 'Copie', guide={'x': ''})):
            with self.assertRaises(translations.Wrong) as said:
                wrong()
            self.assertIn('it.json', str(said.exception))
            self.path.write_text(json.dumps(self.file), encoding='utf-8')

    def test_a_file_without_a_guide_leaves_the_vita_the_english_one(self):
        self.file.pop('guide')
        made = self.put('Saves', 'Copie')
        self.assertEqual([folder for folder, _ in translations.folders(made)], [''])
        self.file['guide'] = {'since': 'Dalla versione 0.1.8'}
        guide = dict(translations.folders(self.put('Saves', 'Copie')))['05']['guide']
        self.assertEqual((guide['since'], guide['pause']), ('Dalla versione 0.1.8', 'Pause'))


if __name__ == '__main__':
    unittest.main()
