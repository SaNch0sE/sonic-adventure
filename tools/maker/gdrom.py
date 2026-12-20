"""Read files from a Dreamcast GD-ROM image given by its .gdi: the tracks the .gdi lists, each of raw 2352-byte or
plain 2048-byte sectors, and the ISO 9660 file system of the high-density area, which starts at sector 45000. A
file's sectors are absolute, so each is read from the track that holds it.
"""

import struct
from pathlib import Path

SECTOR = 2048
HIGH_DENSITY = 45000


class Track:
    def __init__(self, number, start, kind, size, path):
        self.number, self.start, self.kind, self.size, self.path = number, start, kind, size, path
        self.count = path.stat().st_size // size

    def holds(self, sector):
        return self.kind == 4 and self.start <= sector < self.start + self.count

    def offset(self, sector):
        # a raw sector's 2048 bytes of data follow its 16 of sync and header
        return (sector - self.start) * self.size + (16 if self.size == 2352 else 0)


class Disc:
    def __init__(self, gdi):
        gdi = Path(gdi)
        lines = [line.split() for line in gdi.read_text().splitlines() if line.strip()]
        count = int(lines[0][0])
        self.tracks = []
        for row in lines[1:1 + count]:
            # number, first sector, kind (4 data, 0 audio), sector size, file (maybe in quotes), offset
            text = ' '.join(row)
            if '"' in text:
                name = text.split('"')[1]
                head = text.split('"')[0].split()
            else:
                name, head = row[4], row[:4]
            self.tracks.append(Track(int(head[0]), int(head[1]), int(head[2]), int(head[3]), gdi.parent / name))
        self.files = {}
        self._walk()

    def sectors(self, first, count):
        """count sectors' data from first on, each from the track that holds it."""
        out = bytearray()
        sector = first
        while sector < first + count:
            track = next((t for t in self.tracks if t.holds(sector)), None)
            if track is None:
                raise ValueError(f'sector {sector} lies in no data track')
            run = min(first + count, track.start + track.count) - sector
            with open(track.path, 'rb') as f:
                if track.size == SECTOR:
                    f.seek(track.offset(sector))
                    out += f.read(run * SECTOR)
                else:
                    for k in range(run):
                        f.seek(track.offset(sector + k))
                        out += f.read(SECTOR)
            sector += run
        return bytes(out)

    def _walk(self):
        volume = self.sectors(HIGH_DENSITY + 16, 1)
        if volume[1:6] != b'CD001':
            raise ValueError('no ISO 9660 volume at sector 45016')
        root = volume[156:156 + 34]
        self._directory(struct.unpack_from('<I', root, 2)[0], struct.unpack_from('<I', root, 10)[0], '')

    def _directory(self, sector, size, prefix):
        data = self.sectors(sector, (size + SECTOR - 1) // SECTOR)
        at = 0
        while at < size:
            length = data[at]
            if length == 0:
                # records don't cross a sector: the rest of this one is empty
                at = (at // SECTOR + 1) * SECTOR
                continue
            first, = struct.unpack_from('<I', data, at + 2)
            bytes_, = struct.unpack_from('<I', data, at + 10)
            flags = data[at + 25]
            name_length = data[at + 32]
            name = data[at + 33:at + 33 + name_length]
            at += length
            if name in (b'\0', b'\1'):
                continue
            name = name.decode('ascii').split(';')[0]
            if flags & 2:
                self._directory(first, bytes_, prefix + name + '/')
            else:
                self.files[(prefix + name).upper()] = (first, bytes_)

    def read(self, path):
        """The file at path, upper case or not, as the disc holds it."""
        first, size = self.files[path.upper()]
        return self.sectors(first, (size + SECTOR - 1) // SECTOR)[:size]

    def ip(self):
        """The boot header, IP.BIN, the high-density area's first sector."""
        return self.sectors(HIGH_DENSITY, 1)
