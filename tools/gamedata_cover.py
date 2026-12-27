"""How much of the disc's data in a Vita link a recipe could copy straight from the disc: of the bytes the full link
and the stand-in link differ in, how many lie in a symbol the image's symbols.txt places, and of those, how many equal
the image's own byte at the same offset into the symbol.

    REGION=eu python3 tools/gamedata_cover.py FULL.elf STAND_IN.elf [--nm NM]

A measurement for the recipe's design, not a build step.
"""

import argparse
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from gamedata_diff import sections, symbols  # noqa: E402
import config  # noqa: E402
from tool import content  # noqa: E402

MASK = 0x1fffffff


def image_of(section):
    """The config name of the image whose data the link's section holds."""
    if section.startswith('sa1_data_'):
        return section[len('sa1_data_'):]
    return '1st_read'


def image_path(name):
    if name == '1st_read':
        return Path('orig/1ST_READ.BIN')
    return Path('build/gen/img') / f'{name.upper()}.BIN'


def main(argv):
    parser = argparse.ArgumentParser(prog='gamedata_cover', description=__doc__.split('\n\n')[0])
    parser.add_argument('full')
    parser.add_argument('stand_in')
    parser.add_argument('--nm', default='arm-vita-eabi-nm')
    args = parser.parse_args(argv)
    full, heads = sections(args.full)
    stand, _ = sections(args.stand_in)
    rows = symbols(args.nm, args.full)
    images = {}
    bodies = {}
    for listing in Path('build/gen').rglob('bodies.txt'):
        for line in listing.read_text().splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[1].startswith('0x'):
                bodies.setdefault(parts[0], set()).add(int(parts[1], 16) & MASK)

    def load(name):
        if name not in images:
            conf = config.Config(name)
            places = {}
            for address, symbol in conf.disc_symbols():
                places.setdefault(symbol, address & MASK)
            path = image_path(name)
            images[name] = (conf.base & MASK, content(path) if path.exists() else None, places)
        return images[name]

    totals = Counter()
    unplaced = Counter()
    for section, (address, offset, size) in sorted(heads.items(), key=lambda kv: kv[1][0]):
        a = full[offset:offset + size]
        b = stand[offset:offset + size]
        if a == b:
            continue
        name = image_of(section)
        if not image_path(name).exists():
            totals['no image'] += sum(x != y for x, y in zip(a, b))
            continue
        base, payload, places = load(name)
        inside = [r for r in rows if address <= r[0] < address + size]
        covered = bytearray(size)
        for at, length, symbol in inside:
            start = at - address
            diff = [i for i in range(start, min(start + length, size)) if a[i] != b[i]]
            if not diff:
                continue
            for i in diff:
                covered[i] = 1
            place = places.get(symbol)
            if place is None and len(bodies.get(symbol, ())) == 1:
                place, = bodies[symbol]
            if place is None and symbol.startswith('dat_'):
                place = int(symbol[4:], 16) & MASK
            if place is None or payload is None:
                totals['unplaced'] += len(diff)
                unplaced[symbol] += len(diff)
                continue
            disc = place - base
            same = sum(1 for i in diff if 0 <= disc + i - start < len(payload) and payload[disc + i - start] == a[i])
            totals['equal'] += same
            totals['other'] += len(diff) - same
        loose = sum(1 for i in range(size) if a[i] != b[i] and not covered[i])
        totals['no symbol'] += loose
    whole = sum(totals.values())
    for key in ('equal', 'other', 'unplaced', 'no symbol', 'no image'):
        print(f'{key:10s} {totals[key]:9d}  {100 * totals[key] / whole:5.1f}%')
    print('most unplaced:', unplaced.most_common(12))


if __name__ == '__main__':
    main(sys.argv[1:])
