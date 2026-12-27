"""The gamedata recipe: how to rebuild the disc's data in a Vita link built with stand-ins, from the disc's own images.

    REGION=eu python3 tools/recipe.py make FULL.elf STAND_IN.elf RECIPE
    REGION=eu python3 tools/recipe.py check RECIPE STAND_IN.elf FULL.elf
    REGION=eu python3 tools/recipe.py bake RECIPE STAND_IN.elf GAMEDATA

bake reads the disc's images as check does and writes GAMEDATA, what engine/vita/gamedata.c loads into the stand-in
program at its start, little-endian:
    'SAGB', version 1, the link addresses of gamedata_text_anchor and gamedata_data_anchor, the link range of the
    read-only segment and of the writable one (start, end), pointer count, run count, then
    per pointer: link address, link-time value
    per run: link address, length, then its bytes, padded to 4

make compares the full link and the stand-in link, which lay out alike, and writes RECIPE: for each run of bytes the
two differ in, the image and the offset in it to copy them from, and for each pointer word that differs, the word's
link-time value. The recipe holds addresses, offsets and lengths alone: no byte of the disc. check applies the recipe
to the stand-in link's sections, reading the images from the disc's files, and says where the result differs from the
full link, which is nowhere when the recipe is whole.

RECIPE, little-endian:
    'SARC', version 1, image count, copy count, pointer count, then
    per image: its name's length (1 byte) and name, as images.py names its file, and its size
    per copy: link address, image index, image offset, length (4 bytes each)
    per pointer: link address, link-time value (4 bytes each)
"""

import argparse
import re
import struct
import sys
from bisect import bisect_right
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from gamedata_diff import sections  # noqa: E402
import config  # noqa: E402
from tool import content, fail  # noqa: E402

MASK = 0x1fffffff
R_ARM_ABS32 = 2
R_ARM_TARGET1 = 38


def image_of(section):
    """The image whose data the link's section holds: sa1_data_NAME holds NAME's, and every other section
    1ST_READ.BIN's."""
    return section[len('sa1_data_'):] if section.startswith('sa1_data_') else '1st_read'


def image_file(name):
    return '1ST_READ.BIN' if name == '1st_read' else f'{name.upper()}.BIN'


def image_bytes(name):
    """An image, uncompressed: 1ST_READ.BIN as the disc holds it, the others as make pc decompresses them."""
    path = Path('orig/1ST_READ.BIN') if name == '1st_read' else Path('build/gen/img') / image_file(name)
    if not path.exists():
        # an image no gen/ range reads: make pc never decompressed it
        path = Path('build/gamedata/img') / image_file(name)
        if not path.exists():
            import subprocess
            path.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(['build/prskit', 'decompress', f'orig/SONICAD/{name.upper()}.PRS', str(path)], check=True)
    return bytes(content(path))


def pointer_words(path):
    """The link addresses of every word an ABS32 relocation writes in an allocated section."""
    data = content(path)
    shoff, = struct.unpack_from('<I', data, 0x20)
    shentsize, shnum, _ = struct.unpack_from('<HHH', data, 0x2e)
    heads = [struct.unpack_from('<IIIIIIIIII', data, shoff + i * shentsize) for i in range(shnum)]
    words = set()
    for h in heads:
        if h[1] != 9:  # SHT_REL
            continue
        target = heads[h[7]]
        if not target[2] & 2:
            continue
        for at in range(h[4], h[4] + h[5], 8):
            offset, info = struct.unpack_from('<II', data, at)
            if info & 0xff in (R_ARM_ABS32, R_ARM_TARGET1):
                words.add(offset if target[3] == 0 or offset >= target[3] else target[3] + offset)
    return words


def places():
    """name -> its address in its image, masked, from every image's symbols.txt and every bodies.txt, where one
    address alone goes by the name."""
    found = {}
    for listing in Path('build/gen').rglob('bodies.txt'):
        for line in listing.read_text().splitlines():
            parts = line.split()
            if len(parts) >= 3 and parts[1].startswith('0x'):
                found.setdefault(parts[0], set()).add(int(parts[1], 16) & MASK)
    return found


def make(full_path, stand_path, out):
    full, heads = sections(full_path)
    stand, _ = sections(stand_path)
    pointers = pointer_words(full_path)
    named = places()
    from gamedata_diff import symbols
    import os
    rows = symbols(os.environ.get('NM', 'arm-vita-eabi-nm'), full_path)
    starts = [r[0] for r in rows]
    names, sizes, copies, words, missing = [], [], [], [], []
    image_index = {}
    for section, (address, offset, size) in sorted(heads.items(), key=lambda kv: kv[1][0]):
        a = full[offset:offset + size]
        b = stand[offset:offset + size]
        if a == b:
            continue
        name = image_of(section)
        image = image_bytes(name)
        conf = config.Config(name)
        base = conf.base & MASK
        symbol_places = {}
        for at, symbol in conf.disc_symbols():
            symbol_places.setdefault(symbol, at & MASK)
        if name not in image_index:
            image_index[name] = len(names)
            names.append(name)
            sizes.append(len(image))
        index = image_index[name]

        def anchor(i):
            """The image offset of the link's byte at section offset i, from the symbol it lies in, or None."""
            k = bisect_right(starts, address + i) - 1
            if k < 0 or not rows[k][0] <= address + i < rows[k][0] + rows[k][1]:
                return None
            symbol = rows[k][2]
            place = symbol_places.get(symbol)
            if place is None and len(named.get(symbol, ())) == 1:
                place, = named[symbol]
            if place is None and re.match(r'dat_[0-9a-f]{8}', symbol):
                place = int(symbol[4:12], 16) & MASK
            if place is None:
                return None
            return place - base + (address + i - rows[k][0])

        def is_pointer(i):
            return address + (i & ~3) in pointers

        delta = None  # section offset minus image offset of the last run
        i = 0
        while i < size:
            if a[i] == b[i]:
                i += 1
                continue
            if is_pointer(i):
                at = i & ~3
                words.append((address + at, struct.unpack_from('<I', a, at)[0]))
                i = at + 4
                continue
            # the stretch to copy: up to the next pointer word
            end = i
            while end < size and not is_pointer(end):
                end += 1
            candidates = []
            for there in (anchor(i), None if delta is None else i - delta):
                if there is not None and 0 <= there < len(image) and image[there] == a[i]:
                    candidates.append(there)
            if not candidates:
                for length in (64, 16, 4, 1):
                    piece = a[i:min(end, i + length)]
                    found = image.find(piece)
                    if found >= 0:
                        candidates.append(found)
                        break
            if not candidates:
                missing.append((section, address + i))
                i += 1
                continue
            there = candidates[0]
            j = i
            while j < end and there + j - i < len(image) and image[there + j - i] == a[j]:
                j += 1
            # trim the run's tail back to its last differing byte
            last = j
            while last > i and a[last - 1] == b[last - 1]:
                last -= 1
            copies.append((address + i, index, there, last - i))
            delta = i - there
            i = j
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sIIII', b'SARC', 1, len(names), len(copies), len(words)))
        for name, size in zip(names, sizes):
            encoded = image_file(name).encode()
            f.write(struct.pack('<B', len(encoded)) + encoded + struct.pack('<I', size))
        for row in copies:
            f.write(struct.pack('<IIII', *row))
        for row in words:
            f.write(struct.pack('<II', *row))
    copied = sum(r[3] for r in copies)
    print(f'{out}: {len(names)} images, {len(copies)} copies of {copied} bytes, {len(words)} pointers, '
          f'{len(missing)} bytes found nowhere')
    for section, at in missing[:20]:
        print(f'  nowhere: {section} {at:#x}')


def read(path):
    data = content(path)
    magic, version, count, copy_count, word_count = struct.unpack_from('<4sIIII', data)
    if magic != b'SARC' or version != 1:
        fail(f'{path}: no recipe')
    at = 20
    images = []
    for _ in range(count):
        length = data[at]
        name = data[at + 1:at + 1 + length].decode()
        size, = struct.unpack_from('<I', data, at + 1 + length)
        images.append((name, size))
        at += 5 + length
    copies = [struct.unpack_from('<IIII', data, at + 16 * k) for k in range(copy_count)]
    at += 16 * copy_count
    words = [struct.unpack_from('<II', data, at + 8 * k) for k in range(word_count)]
    return images, copies, words


def check(recipe, stand_path, full_path):
    images, copies, words = read(recipe)
    stand, heads = sections(stand_path)
    full, _ = sections(full_path)
    out = bytearray(stand)
    spans = sorted((address, offset, size) for address, offset, size in heads.values())
    starts = [s[0] for s in spans]

    def file_offset(address, length):
        k = bisect_right(starts, address) - 1
        start, offset, size = spans[k]
        if not start <= address and address + length <= start + size:
            fail(f'{address:#x}+{length} lies in no section')
        return offset + address - start

    loaded = {}
    for name, size in images:
        stem = name[:-4].lower() if name != '1ST_READ.BIN' else '1st_read'
        image = image_bytes(stem)
        if len(image) != size:
            fail(f'{name}: {len(image)} bytes, where the recipe has {size}')
        loaded[len(loaded)] = image
    for address, index, there, length in copies:
        at = file_offset(address, length)
        out[at:at + length] = loaded[index][there:there + length]
    for address, value in words:
        at = file_offset(address, 4)
        struct.pack_into('<I', out, at, value)
    differ = 0
    for address, offset, size in spans:
        a = full[offset:offset + size]
        c = out[offset:offset + size]
        if a != c:
            n = sum(x != y for x, y in zip(a, c))
            differ += n
            first = next(i for i in range(size) if a[i] != c[i])
            print(f'  {address:#x}: {n} bytes differ, first at {address + first:#x}')
    print(f'{recipe}: {len(copies)} copies, {len(words)} pointers; {differ} bytes differ from the full link')
    return differ


def segments(path):
    """The (start, end) link ranges of the ELF's two PT_LOAD segments, in address order."""
    data = Path(path).read_bytes()
    phoff, = struct.unpack_from('<I', data, 0x1c)
    phentsize, phnum = struct.unpack_from('<HH', data, 0x2a)
    loads = []
    for k in range(phnum):
        kind, _, vaddr, _, _, memsz, _, _ = struct.unpack_from('<IIIIIIII', data, phoff + k * phentsize)
        if kind == 1:
            loads.append((vaddr, vaddr + memsz))
    if len(loads) != 2:
        fail(f'{path}: {len(loads)} loaded segments, where the loader takes 2')
    return sorted(loads)


def bake(recipe, stand_path, out):
    import os
    from gamedata_diff import symbols
    images, copies, words = read(recipe)
    anchors = {name: at for at, _, name in symbols(os.environ.get('NM', 'arm-vita-eabi-nm'), stand_path)
               if name in ('gamedata_text_anchor', 'gamedata_data_anchor')}
    if len(anchors) != 2:
        fail(f'{stand_path}: no gamedata anchors')
    (text_lo, text_hi), (data_lo, data_hi) = segments(stand_path)
    loaded = []
    for name, size in images:
        image = image_bytes(name[:-4].lower() if name != '1ST_READ.BIN' else '1st_read')
        if len(image) != size:
            fail(f'{name}: {len(image)} bytes, where the recipe has {size}')
        loaded.append(image)
    # copies that meet join into one run
    runs = []
    for address, index, there, length in sorted(copies):
        piece = loaded[index][there:there + length]
        if runs and runs[-1][0] + len(runs[-1][1]) == address:
            runs[-1][1].extend(piece)
        else:
            runs.append((address, bytearray(piece)))
    with open(out, 'wb') as f:
        f.write(struct.pack('<4sIIIIIIIII', b'SAGB', 1, anchors['gamedata_text_anchor'],
                            anchors['gamedata_data_anchor'], text_lo, text_hi, data_lo, data_hi, len(words), len(runs)))
        for row in sorted(words):
            f.write(struct.pack('<II', *row))
        for address, piece in runs:
            f.write(struct.pack('<II', address, len(piece)) + piece + bytes(-len(piece) % 4))
    print(f'{out}: {len(runs)} runs of {sum(len(p) for _, p in runs)} bytes, {len(words)} pointers')


def main(argv):
    parser = argparse.ArgumentParser(prog='recipe', description=__doc__.split('\n\n')[0])
    modes = parser.add_subparsers(dest='mode', required=True, metavar='MODE')
    for mode, files, told in (('make', ('full', 'stand_in', 'recipe'), 'write the recipe from the two links'),
                              ('check', ('recipe', 'stand_in', 'full'), 'apply it, and fail where a byte differs'),
                              ('bake', ('recipe', 'stand_in', 'gamedata'), "write the program's data file")):
        taken = modes.add_parser(mode, help=told, prog='recipe',
                                 usage=' '.join(('recipe', mode, *(name.upper() for name in files))))
        for name in files:
            taken.add_argument(name, metavar=name.upper())
    args = parser.parse_args(argv)
    if args.mode == 'make':
        make(args.full, args.stand_in, args.recipe)
    elif args.mode == 'bake':
        bake(args.recipe, args.stand_in, args.gamedata)
    elif check(args.recipe, args.stand_in, args.full):
        sys.exit(1)


if __name__ == '__main__':
    main(sys.argv[1:])
