"""Write the skeleton of the disc's bodies: each .inc and each image's content.c of build/gen as text, with every number but zero 1 and every name kept,
under OUT. text.inc and values.inc take build/stub's, whose placeholders already hold no byte of the disc.

    python3 tools/skeleton.py OUT
"""
import argparse
import re
import sys
from pathlib import Path

from tool import fail

# a number no identifier holds: a float in hex or decimal, or an integer, with its suffix
NUMBER = re.compile(r'(?<![\w.])(?:0[xX][0-9a-fA-F]*\.?[0-9a-fA-F]*(?:[pP][-+]?\d+)?|\d+\.?\d*(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?)[uUlLfF]*(?![\w.])')
STRING = re.compile(r'"(?:[^"\\]|\\.)*"')


def one(match):
    # zero stays zero, so a null pointer stays one and each table keeps its pattern of zeros; any other number is 1
    digits = match.group(0).rstrip('uUlLfF')
    try:
        value = float.fromhex(digits) if digits[:2].lower() == '0x' and ('.' in digits or 'p' in digits.lower()) \
            else (int(digits, 0) if digits[:2].lower() == '0x' or digits.isdigit() and not digits.startswith('0')
                  or digits == '0' else float(digits) if not digits.isdigit() else int(digits, 8))
    except ValueError:
        value = 1
    return match.group(0) if value == 0 else '1'


def skeleton(text):
    # strings keep their length as spaces, so a char array keeps its size
    def blank(match):
        return '"' + ' ' * (len(bytes(match.group(0)[1:-1], 'utf-8').decode('unicode_escape').encode('latin-1'))) + '"'
    out, at = [], 0
    for match in STRING.finditer(text):
        out.append(NUMBER.sub(one, text[at:match.start()]))
        out.append(blank(match))
        at = match.end()
    out.append(NUMBER.sub(one, text[at:]))
    return ''.join(out)


# a text's whole definition, over the lines a backslash continues
DEFINE = re.compile(r'^#define (TEXT_\d+) ((?:.*\\\n)*.*)$', re.M)


ZEROS = re.compile(r'(?:\s|\\\n)*(?:"(?:\\0|\\x00|\\000)*"(?:\s|\\\n)*)+')


def texts(real, stub):
    """stub's placeholders, but each text equal to an earlier one in the file takes that one's placeholder, so the
    compiler shares the same texts as it does the real ones. only which texts are equal passes from real"""
    placeholders = dict(DEFINE.findall(stub))
    first, out = {}, []
    for name, value in DEFINE.findall(real):
        placeholder = placeholders[first.setdefault(value, name)]
        if ZEROS.fullmatch(value):
            # a text of zero bytes alone stays zero bytes, so it lands in .bss as the real one does
            placeholder = re.sub(r'^"\\x[0-9a-fA-F]{2}', '"\\\\0', placeholder)
        out.append(f'#define {name} {placeholder}')
    return '\n'.join(out) + '\n'


def initializers(text):
    """text, a C file, with skeleton() applied to each top-level initializer alone, from its = to its ;, so every
    declaration, and the size of each array, stays as it is"""
    out, at, depth, i, n = [], 0, 0, 0, len(text)
    start = None
    while i < n:
        c = text[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == '\\' else 1
            i = j + 1
            continue
        if c == '/' and text.startswith('/*', i):
            i = text.index('*/', i) + 2
            continue
        if c in '{(':
            depth += 1
        elif c in '})':
            depth -= 1
        elif c == '=' and depth == 0 and start is None:
            out.append(text[at:i + 1])
            start = i + 1
        elif c == ';' and depth == 0 and start is not None:
            out.append(skeleton(text[start:i]))
            at, start = i, None
        i += 1
    out.append(text[at:])
    return ''.join(out)


def main(argv):
    parser = argparse.ArgumentParser(prog='skeleton', description=__doc__.split('\n\n')[0])
    parser.add_argument('out', metavar='OUT', type=Path)
    out, written = parser.parse_args(argv).out, 0
    if not Path('build/gen').is_dir():
        fail('build/gen: No such file or directory')
    for source in Path('build/gen').rglob('*.inc'):
        target = out / source.relative_to('build/gen')
        target.parent.mkdir(parents=True, exist_ok=True)
        stub = Path('build/stub') / source.relative_to('build/gen')
        if source.name == 'text.inc':
            target.write_text(texts(source.read_text(errors='surrogateescape'), stub.read_text(errors='surrogateescape')),
                              errors='surrogateescape')
        elif source.name == 'values.inc':
            target.write_text(NUMBER.sub(one, source.read_text()))
        else:
            target.write_text(skeleton(source.read_text()))
        written += 1
    for source in Path('build/gen').glob('*/content.c'):
        target = out / source.relative_to('build/gen')
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(initializers(source.read_text(errors='surrogateescape')), errors='surrogateescape')
        written += 1
    print(f'{written} includes and contents under {out}')


if __name__ == '__main__':
    main(sys.argv[1:])
