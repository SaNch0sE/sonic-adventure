"""The port's own text in each language: translations/CODE.json, for the menus and messages and for the guide.

    translations.py            check them all, and make engine/sa1/words_table.h and the guide's pages
    translations.py new CODE   start translations/CODE.json, with the English to translate in it

docs/vita/translations.md tells how to add a language. en.json has every text; another's menus give a text in "en" and
its translation in "to", and one left empty or out stays English. A list is a text of several lines.
"""
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FOLDER = ROOT / 'translations'
TABLE = ROOT / 'engine/sa1/words_table.h'
# the Vita's languages: its numbers for each (SCE_SYSTEM_PARAM_LANG_*), and the game's own for those it has
VITA = {'ja': (0,), 'en': (1, 18), 'fr': (2,), 'es': (3,), 'de': (4,), 'it': (5,), 'nl': (6,), 'pt': (7, 17), 'ru': (8,),
        'ko': (9,), 'zh-Hant': (10,), 'zh-Hans': (11,), 'fi': (12,), 'sv': (13,), 'da': (14,), 'no': (15,), 'pl': (16,),
        'tr': (19,)}
GAME = {'ja': 0, 'en': 1, 'de': 2, 'fr': 3, 'es': 4, 'it': 5}


class Wrong(SystemExit):
    pass


def text(value):
    return '\n'.join(value) if isinstance(value, list) else value


def parts(words):
    """what printf fills in, which a translation has to keep in the same order: another one can stop the game"""
    return re.findall(r'%[-+ #0-9.]*[a-zA-Z%]', words)


def load():
    """each language's file by its code, English first: menus as {English: translation}, and a guide with no gaps"""
    english = json.loads((FOLDER / 'en.json').read_text(encoding='utf-8'))
    found = {'en': {**english, 'menus': {text(t): text(t) for t in english['menus']}}}
    taken = {number: 'en' for number in english['vita']}
    for path in sorted(FOLDER.glob('*.json')):
        code = path.stem
        if code == 'en':
            continue
        try:
            language = json.loads(path.read_text(encoding='utf-8'))
        except ValueError as error:
            raise Wrong(f'{path.name}: not whole JSON: {error}')
        menus = {}
        for row in language.get('menus', []):
            en, to = text(row['en']), text(row.get('to', ''))
            if en not in found['en']['menus']:
                raise Wrong(f'{path.name}: en.json has no such text: {en!r}')
            if en in menus:
                raise Wrong(f'{path.name}: twice: {en!r}')
            if to and parts(to) != parts(en):
                raise Wrong(f'{path.name}: {to!r} has to keep {" ".join(parts(en))}, in that order')
            menus[en] = to
        for number in language['vita']:
            if number in taken:
                raise Wrong(f'{path.name}: {taken[number]}.json has the Vita\'s language {number} already')
            taken[number] = code
        guide = language.get('guide')
        for name in guide or {}:
            if name not in english['guide']:
                raise Wrong(f'{path.name}: the guide has no {name!r}')
            if isinstance(guide[name], list) != isinstance(english['guide'][name], list) or (
                    isinstance(guide[name], list) and len(guide[name]) != len(english['guide'][name])):
                raise Wrong(f'{path.name}: the guide\'s {name!r} needs as many parts as in en.json')
        found[code] = {**language, 'menus': menus, 'guide': {**english['guide'], **guide} if guide else None}
    return found


def folders(languages):
    """where the Vita looks for each language's guide: English beside the folders, another in one for each number"""
    return [(f'{number:02d}' if code != 'en' else '', language) for code, language in languages.items() if language['guide']
            for number in (language['vita'] if code != 'en' else (0,))]


def quoted(words):
    return '"' + words.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"' if words else 'NULL'


def table(languages):
    """words_table.h: the languages, and a row for each text"""
    lines = ['/* made by engine/tools/translations.py from translations/: change those, not this */',
             f'#define LANGUAGES {len(languages)}',
             '/* a language: its file\'s name, the Vita\'s numbers for it, and the game\'s own */',
             'static const struct language {', '    const char *name;', '    int vita[2], game;', '} languages[LANGUAGES] = {']
    for code, language in languages.items():
        first, second = (*language['vita'], -1)[:2]
        lines.append(f'    {{"{code}", {{{first}, {second}}}, {language.get("game", GAME["en"])}}},')
    lines += ['};', 'static const char *const rows[][LANGUAGES] = {']
    for english in languages['en']['menus']:
        cells = [quoted(language['menus'].get(english)) for language in languages.values()]
        one = '    {' + ', '.join(cells) + '},'
        lines += [one] if len(one) <= 118 else ['    {' + ',\n     '.join(cells) + '},']
    return '\n'.join([*lines, '};', ''])


def write(value, indent=0):
    """JSON with a short list or row on one line"""
    one = json.dumps(value, ensure_ascii=False)
    if not isinstance(value, (list, dict)) or (len(one) + indent <= 118 and not (isinstance(value, dict) and indent < 4)):
        return one
    pad, ends = ' ' * (indent + 2), '{}' if isinstance(value, dict) else '[]'
    rows = ([f'{json.dumps(name, ensure_ascii=False)}: {write(part, indent + 2)}' for name, part in value.items()]
            if isinstance(value, dict) else [write(part, indent + 2) for part in value])
    return ends[0] + '\n' + ',\n'.join(pad + row for row in rows) + '\n' + ' ' * indent + ends[1]


def new(code):
    path = FOLDER / f'{code}.json'
    if path.exists():
        raise Wrong(f'{path.name} is there already')
    if code not in VITA:
        raise Wrong(f'the Vita has no language {code}. it has {" ".join(VITA)}')
    english = json.loads((FOLDER / 'en.json').read_text(encoding='utf-8'))
    start = {'language': '', 'by': '', 'vita': list(VITA[code])}
    if code in GAME:
        start['game'] = GAME[code]
    start['menus'] = [{'en': words, 'to': ''} for words in english['menus']]
    path.write_text(write({**start, 'guide': english['guide']}) + '\n', encoding='utf-8')
    print(f'{path.relative_to(ROOT)} is ready to translate')


def main():
    if sys.argv[1:2] == ['new'] and len(sys.argv) == 3:
        return new(sys.argv[2])
    if len(sys.argv) > 1:
        raise SystemExit(__doc__)
    languages = load()
    TABLE.write_text(table(languages), encoding='utf-8')
    for code, language in languages.items():
        missing = sum(not language['menus'].get(words) for words in languages['en']['menus'])
        print(f'{code}: {len(languages["en"]["menus"]) - missing} menu texts, {missing} in English; '
              f'{"its own" if language["guide"] else "the English"} guide')
    try:
        import manual
    except ImportError:
        print('the guide needs Pillow (pip install pillow). without it, send the .json alone: the pages can be drawn later')
        return None
    return manual.make(ROOT / 'engine/vita/manual')


if __name__ == '__main__':
    main()
