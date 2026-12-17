#!/usr/bin/env python3
"""Hold two captures together by what their pictures show.

captures.py A B [--plain]

Each draw is read with its mesh, materials, shade, view and palettes in place
of their ids, which follow the order a writer met them in. A shape's number,
thing, counts as the order it first came in. --plain leaves out what names a
draw for a reader that blends pictures or keeps the act's scene: its instance,
thing and nth, the tasks' lives, and the scene. Exits 1 at the first picture
that differs."""
import hashlib
import struct
import sys

TASKS = {3, 4}
SCENES = {78, 79, 80, 81}


def digest(data):
    return hashlib.blake2b(data, digest_size=12).digest()


def pictures(path, plain):
    with open(path, 'rb') as file:
        data = memoryview(file.read())
    named = {kind: {} for kind in ('mesh', 'texture', 'material', 'list', 'shade', 'view')}
    lights, things = {}, {}
    palettes = b''
    inside = False
    picture = None
    at = 0

    def texture(name):
        return named['texture'].get(name, b'none') if name != 0xffffffff else b'none'

    while at < len(data):
        kind, size = struct.unpack_from('<HH', data, at)
        record = bytes(data[at:at + size])
        at += size
        word = struct.unpack_from('<I', record, 4)[0] if size >= 8 else 0
        if kind == 78:
            inside = True
        if kind in SCENES or kind in TASKS:
            if not plain:
                yield (kind, record if kind in SCENES else b'')
            inside = inside and kind != 79
        elif kind == 66:
            named['mesh'][word] = digest(record[8:])
        elif kind == 67:
            named['texture'][word] = digest(record[8:])
        elif kind == 77:
            named['texture'][word] = digest(named['texture'][word] + record[8:])
        elif kind == 68:
            named['material'][word] = digest(texture(struct.unpack_from('<I', record, 8)[0]) + record[12:])
        elif kind == 71:
            ids = struct.unpack_from('<%dI' % ((size - 12) // 4), record, 12)
            named['list'][word] = digest(b''.join(named['material'][i] for i in ids))
        elif kind == 25:
            lights[word] = digest(record[8:])
        elif kind == 19:
            named['shade'][word] = digest(record[8:] + lights.pop(word, b''))
        elif kind == 69:
            palettes = digest(record[8:])
        elif kind == 27:
            named['view'][word] = digest(record[8:])
        elif kind == 70:
            named['view'] = {}
            # its palettes' id, 12 bytes of colors and flags after it
            picture = [record[4:-16], record[-12:], palettes]
        elif kind == 17:
            mesh, materials, instance = struct.unpack_from('<III', record, 4)
            shade, = struct.unpack_from('<I', record, 28)
            thing, nth = struct.unpack_from('<II', record, 84)
            thing = things.setdefault(thing, len(things))
            draw = (named['mesh'][mesh], named['list'][materials], named['shade'][shade],
                    named['view'].get(record[80], b''), palettes, record[16:28], record[32:80],
                    None if plain else (instance, thing, nth))
            if not inside:
                picture.append(draw)
            elif not plain:
                yield (kind, draw)
        elif kind in (72, 74):
            view = 69 if kind == 74 else None
            rest = bytearray(record[8:])
            if plain:
                rest[0:4] = bytes(4)
            view = named['view'].get(record[view], b'') if view else b''
            picture.append((kind, texture(word), bytes(rest), view))
        elif kind == 73:
            picture.append(record[4:])
            yield (kind, picture)
        elif kind not in (64, 75, 76):
            sys.exit('captures.py: a record of kind %d in %s' % (kind, path))


def main():
    plain = '--plain' in sys.argv
    paths = [a for a in sys.argv[1:] if a != '--plain']
    if len(paths) != 2:
        sys.exit(__doc__)
    count = draws = 0
    one, two = (pictures(path, plain) for path in paths)
    while True:
        a, b = next(one, None), next(two, None)
        if a is None and b is None:
            break
        if a != b:
            where = next((i for i, (x, y) in enumerate(zip(a[1], b[1])) if x != y), 'its end') if a and b else 'the end'
            sys.exit('captures.py: they part at item %d, kind %s, place %s' % (count, a and a[0], where))
        count += 1
        draws += len(a[1]) if a[0] == 73 else 0
    print('captures.py: the same, %d items, %d parts of pictures' % (count, draws))


if __name__ == '__main__':
    main()
