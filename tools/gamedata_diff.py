"""Compare two Vita links of the slice, the full one and one built with stand-ins for the disc's data, and say where
their bytes differ: each section's count of differing bytes, and the symbols the differences fall in.

    python3 tools/gamedata_diff.py FULL.elf STAND_IN.elf [--nm NM] [--show N]

Both must lay out alike: the same sections at the same addresses and sizes. The tool fails where they don't, naming
the first section that differs, since then no byte comparison means anything.
"""

import argparse
import struct
import subprocess
import sys
from bisect import bisect_right

from tool import content, fail


def sections(path):
    """Each allocated section with bytes in the file: name -> (address, offset, size)."""
    data = content(path)
    if data[:4] != b'\x7fELF' or data[4] != 1:
        fail(f'{path}: no 32-bit ELF')
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from('<HHH', data, 0x2e)
    heads = [struct.unpack_from('<IIIIIIIIII', data, shoff + i * shentsize) for i in range(shnum)]
    names = heads[shstrndx]

    def name(at):
        start = names[4] + at
        return data[start:data.index(b'\0', start)].decode()

    out = {}
    for h in heads:
        kind, flags, address, offset, size = h[1], h[2], h[3], h[4], h[5]
        if flags & 2 and kind != 8:  # SHF_ALLOC, not NOBITS
            out[name(h[0])] = (address, offset, size)
    return data, out


def symbols(nm, path):
    """Sorted (address, size, name) of the link's sized symbols."""
    rows = []
    try:
        listed = subprocess.run([nm, '-S', '-n', path], capture_output=True, text=True, check=True).stdout
    except OSError as error:
        fail(f"{nm}: can't run it: {error.strerror}")
    for line in listed.splitlines():
        parts = line.split()
        if len(parts) == 4:
            rows.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
    return rows


def main(argv):
    parser = argparse.ArgumentParser(prog='gamedata_diff', description=__doc__.split('\n\n')[0])
    parser.add_argument('full')
    parser.add_argument('stand_in')
    parser.add_argument('--nm', default='arm-vita-eabi-nm')
    parser.add_argument('--show', type=int, default=20)
    args = parser.parse_args(argv)
    full, full_sections = sections(args.full)
    stand, stand_sections = sections(args.stand_in)
    if full_sections.keys() != stand_sections.keys():
        fail(f'the sections differ: {sorted(full_sections.keys() ^ stand_sections.keys())}')
    for name in full_sections:
        a, b = full_sections[name], stand_sections[name]
        if (a[0], a[2]) != (b[0], b[2]):
            fail(f'{name}: at {a[0]:#x}, {a[2]} bytes in the full link; at {b[0]:#x}, {b[2]} in the stand-in\'s')
    rows = symbols(args.nm, args.full)
    starts = [r[0] for r in rows]
    for name, (address, offset, size) in sorted(full_sections.items(), key=lambda kv: kv[1][0]):
        x = full[offset:offset + size]
        y = stand[stand_sections[name][1]:stand_sections[name][1] + size]
        if x == y:
            continue
        differing, touched, runs = 0, {}, 0
        i = 0
        while i < size:
            if x[i] == y[i]:
                i += 1
                continue
            j = i
            while j < size and x[j] != y[j]:
                j += 1
            runs += 1
            differing += j - i
            at = bisect_right(starts, address + i) - 1
            symbol = rows[at][2] if at >= 0 and address + i < rows[at][0] + max(rows[at][1], 1) else '(no symbol)'
            touched[symbol] = touched.get(symbol, 0) + j - i
            i = j
        print(f'{name}: {differing} bytes differ in {runs} runs, over {len(touched)} symbols')
        for symbol, count in sorted(touched.items(), key=lambda kv: -kv[1])[:args.show]:
            print(f'    {count:8d}  {symbol}')


if __name__ == '__main__':
    main(sys.argv[1:])
