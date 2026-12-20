"""Write an image's game data for the Vita's port as a data file, with no C: each definition's bytes as the image holds
them, and where each of its pointers points, by name.

    python3 tools/gamedata.py IMAGE OUT TABLE

IMAGE is an image's file, uncompressed, as tools/content.py takes it. The tool runs content.py's writer over it, as
make does, and writes:

- OUT, the data: the definitions, then the texts the content copies, in the writer's order, each its bytes and its
  relocations, and nothing else;
- TABLE, C that names the same definitions and the names they point to outside, in the same order, as tables of
  addresses. it holds no byte of the image.

A pointer's relocation names its definition or name and a byte offset into it. a null pointer and a number outside
RAM take none: their bytes are already the word. The program sets each other pointer to the address of what the
relocation names, plus the offset.

OUT, little-endian words: 'SAGD', the version, the count of definitions and of names outside; then for each definition
its size, its count of relocations, its bytes padded to a word, and each relocation as its offset, what it names (the
definition's index, or the name's index with the top bit set) and the offset into that.
"""

import argparse
import struct
import sys
from bisect import bisect_right
from pathlib import Path

import content
from cdata import EmitError, Items, payload
from content import BLOBS, Blob, Config, Content, Providers, keyed
from data import GEN_SECTIONS, definitions
from images import FIRST
from items import ReadError
from layout import LayoutError
from tool import fail, publish

MAGIC, VERSION, OUTSIDE = b'SAGD', 1, 0x80000000


class Recorder(Content):
    """Content, keeping each pointer word's address and its value."""

    def __init__(self, *args):
        super().__init__(*args)
        self.pointers = {}

    def ref(self, address, pointee):
        written = super().ref(address, pointee)
        self.pointers[address] = (self.word(address), written)
        return written


def gamedata(path, out, table_path, symbol):
    config = Config(Path(path).stem.lower())
    rows = sorted((low, high, section) for source, section, low, high in config.placements
                  if source.startswith('gen/'))
    if not rows:
        fail(f'{config.splits}: no gen/ range, so no content')
    image = config.image(path)
    keys = keyed(image) if config.name == FIRST else {}
    ranges = [(low, high) for low, high, _ in rows]
    names = config.names
    providers = Providers(config)
    items = [Blob(item) if item.kind in BLOBS else item for item in definitions(config, image)]
    named = {address: name for address, name in names.items() if any(low <= address < high for low, high in ranges)}
    writer = Recorder(Items(image, items, ranges, named), names,
                      [(low, high, GEN_SECTIONS[section][1]) for low, high, section in rows], keys, providers)
    writer.source('', config.declarations.headers(items))

    # the definitions in address order, then the copied texts: (address, end, C name, bytes)
    defined = [(item.start, item.end, writer.name(item.start), payload(image, item.start, item.end))
               for item in writer.items]
    copies = [(value, value + len(copied) + 1, f'dat_{value:08x}', copied + b'\0')
              for value, (_, _, copied) in sorted(writer.copies.items())]
    starts = [start for start, _, _, _ in defined]
    copied_at = {start: len(defined) + i for i, (start, _, _, _) in enumerate(copies)}

    outside, outside_index = [], {}
    relocations = [[] for _ in defined]
    for address, (value, written) in sorted(writer.pointers.items()):
        index = bisect_right(starts, address) - 1
        item_start = defined[index][0]
        if value == 0:
            continue
        if value in copied_at:
            target, offset = copied_at[value], 0
        else:
            at = bisect_right(starts, value) - 1
            if at >= 0 and value < defined[at][1]:
                target, offset = at, value - defined[at][0]
            elif written.startswith('\1'):
                name = written[1:written.index('\2')]
                if name not in outside_index:
                    outside_index[name] = len(outside)
                    outside.append(name)
                target, offset = OUTSIDE | outside_index[name], value - writer.uses[name][0]
            else:
                continue  # a number outside RAM: its bytes are the word
        relocations[index].append((address - item_start, target, offset))

    blob = bytearray(MAGIC + struct.pack('<III', VERSION, len(defined) + len(copies), len(outside)))
    for (start, end, _, data), relocated in zip(defined + copies, relocations + [[] for _ in copies]):
        blob += struct.pack('<II', end - start, len(relocated))
        blob += data + b'\0' * (-len(data) % 4)
        for at, target, offset in relocated:
            blob += struct.pack('<IIi', at, target, offset)
    publish(Path(out), bytes(blob))

    def outside_address(name):
        ctype, array = writer.extern(name)
        return f'(void *){name}' if ctype == 'code' or array else f'(void *)&{name}'

    lines = [f'/* {Path(path).name}\'s definitions and the names they point to, in {Path(out).name}\'s order, as '
             'tools/gamedata.py writes them: their addresses only */',
             f'struct gamedata_item {{ void *at; unsigned size; }};',
             f'const struct gamedata_item {symbol}_items[] = {{']
    lines += [f'    {{(void *)&{name}, {end - start}}},' for start, end, name, _ in defined + copies]
    lines += ['};', f'void *const {symbol}_outside[] = {{']
    lines += [f'    {outside_address(name)},' for name in outside] or ['    0,']
    lines += ['};', f'const unsigned {symbol}_counts[2] = {{{len(defined) + len(copies)}, {len(outside)}}};', '']
    publish(Path(table_path), '\n'.join(lines))
    relocated = sum(map(len, relocations))
    print(f'{Path(path).name}: {len(defined)} definitions and {len(copies)} copied texts, {len(blob)} bytes, '
          f'{relocated} pointers relocated, {len(outside)} names outside')


def main(argv):
    parser = argparse.ArgumentParser(prog='gamedata', description=__doc__.split('\n\n')[0])
    parser.add_argument('image')
    parser.add_argument('out')
    parser.add_argument('table')
    parser.add_argument('--symbol', default='gamedata')
    args = parser.parse_args(argv)
    try:
        gamedata(args.image, args.out, args.table, args.symbol)
    except (LayoutError, EmitError, ReadError) as error:
        fail(error)


if __name__ == '__main__':
    main(sys.argv[1:])
