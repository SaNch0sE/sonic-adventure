#!/usr/bin/env python3
"""What the PlayStation Vita's build of the native slice changes in the game's C.

vita.py convert FILE.ll... rewrites each int's conversion to a float, in the IR clang writes, as the one instruction the
Vita has for it.

vita.py names ELF writes the linked program's names to stdout, a line to each: T for code or D for data, its offset from
its segment's start and its size in hex, and the name. engine/vita/runner.c reads them in the symbol table's place, as
symbols.c does on a PC: task.c's own objects come first.

The Vita gives a program no page at the console's own addresses past main RAM, so hardware() moves each the slice
reaches to a window of WINDOW bytes past the 16 MB at 0x8c000000, which engine/vita/memory.c maps with them:

  0x8d000000  the store queues, 4 MB. a list's write pointer starts at 0 each frame, and the window keeps its offset
  0x8d400000  the store queues' QACR registers, from 0xff000000, and the timers, from 0xffd80000, at 0x100
  0x8d410000  the system bus and the PVR, 64 KB from 0xa05f0000

Nothing reads a vertex back, and the registers hold what was last written, as the PC's domain does."""
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# an event's first words, whose name shim.c makes of the file's
EVENT_HEAD = re.compile(r'ev[0-9a-f]{4}_head')
WINDOW = 0x420000
OPAQUE_GLOBAL = re.compile(r'^(@[\w.$"-]+ = (?:(?:internal|dso_local|hidden|local_unnamed_addr|unnamed_addr) )*)global (?!.*\bexternal\b)', re.M)
OPAQUE_STRING = re.compile(r'^(@\.str[\w.$"-]* = )private unnamed_addr (?:constant|global) ', re.M)
OPAQUE_CONSTANT = re.compile(r'^(@(?!\.str)[\w.$"-]+ = (?:(?:internal|private|dso_local|hidden|local_unnamed_addr|unnamed_addr) )*)constant ', re.M)
CONVERT = re.compile(
    r'^(\s*%[\w.$-]+ = )(?:tail )?call float @llvm\.experimental\.constrained\.([su])itofp\.f32\.i(1|8|16|32)\('
    r'i\d+ (?:noundef )?([^,]+), metadata !"[^"]*", metadata !"[^"]*"\)[^\n]*$', re.M)
MOVES = (
    # the offset a queue's address keeps, beside the queues' base on either side of it
    (re.compile(r'0x03ffffff(UL)?(\)\s*\|\s*)0xe0000000'), r'0x003fffff\1\g<2>0x8d000000'),
    (re.compile(r'0xe0000000(UL)?(\s*\|\s*\((?:[^()]|\([^()]*\))*?&\s*)0x03ffffff'), r'0x8d000000\1\g<2>0x003fffff'),
    # a register is a constant address something is read or written through
    (re.compile(r'(?<=\*\))0xff0000([0-9a-f]{2})\b'), r'0x8d4000\1'),
    (re.compile(r'(?<=\*\))0xffd800([0-9a-f]{2})\b'), r'0x8d4001\1'),
    (re.compile(r'(?<=\*\))0xa05f([0-9a-f]{4})\b'), r'0x8d41\1'),
    # no code is loaded, so the cache's call needs no uncached view
    (re.compile(r'0xa0000000 \| (?=\(Uint32\)syCacheICI_P2_)'), ''),
)


def hardware(text):
    """text, preprocessed C, with the console's hardware in the window"""
    for pattern, replacement in MOVES:
        text = pattern.sub(replacement, text)
    return text


def convert(text):
    """text, clang's IR, with each conversion to a float as VCVT, which rounds as FPSCR says. clang's strict mode
    takes a subtraction of doubles for it, several times as slow"""
    count = 0

    def one(match):
        nonlocal count
        into, sign, bits, value = match.groups()
        widen = ''
        if bits != '32':
            count += 1
            name = f'%vcvt.wide.{count}'
            widen = f'  {name} = {"sext" if sign == "s" else "zext"} i{bits} {value} to i32\n'
            value = name
        return (f'{widen}{into}call float asm "vmov $0, $1\\0Avcvt.f32.{sign}32 $0, $0", "=t,r"(i32 {value})')
    text = CONVERT.sub(one, text)
    if os.environ.get('GAMEDATA_OPAQUE'):
        # experiment: no global's first value may be read as known, so that the disc's data reaches no code
        text = OPAQUE_GLOBAL.sub(r'\1externally_initialized global ', text)
        text = OPAQUE_STRING.sub(r'\1private externally_initialized global ', text)
        text = OPAQUE_CONSTANT.sub(lambda m: m.group(1).replace('private ', 'internal ').replace('unnamed_addr ', '')
                                   + 'externally_initialized global ', text)
    return text


def names(elf):
    """elf's functions, and the objects the host's C spells, as runner.c reads them: the disc's data alone is 390,000
    names that nothing asks for"""
    spelled = set()
    for source in ROOT.glob('engine/*/*.c'):
        spelled.update(re.findall(r'"([A-Za-z_]\w*)"', source.read_text(errors='replace')))
    image = Path(elf).read_bytes()
    half = lambda at: int.from_bytes(image[at:at + 2], 'little')  # noqa: E731
    word = lambda at: int.from_bytes(image[at:at + 4], 'little')  # noqa: E731
    heads = [word(28) + i * 32 for i in range(half(44))]
    spans = [(word(h + 8), word(h + 20)) for h in heads if word(h) == 1][:2]
    sections = [word(32) + i * 40 for i in range(half(48))]
    first, rest = [], []
    for s in sections:
        if word(s + 4) != 2:
            continue
        strings = word(sections[word(s + 24)] + 16)
        in_task = False
        for at in range(word(s + 16), word(s + 16) + word(s + 20), 16):
            start = strings + word(at)
            name = image[start:image.index(b'\0', start)].decode()
            value, size, kind = word(at + 4), word(at + 8), image[at + 12] & 15
            if kind == 4:
                in_task = name == 'task.c'
            elif (kind == 2 or kind == 1 and (name in spelled or EVENT_HEAD.fullmatch(name))) and value and name:
                value -= kind == 2 and value & 1
                for code, (base, held) in zip('TD', spans):
                    if base <= value < base + held:
                        (first if in_task and kind == 1 else rest).append(f'{code} {value - base:x} {size:x} {name}')
    return first + rest


def main():
    if len(sys.argv) == 3 and sys.argv[1] == 'names':
        # The Vita reads names.txt in binary mode and splits only on LF.
        # Windows text output would leave a trailing CR on every symbol.
        sys.stdout.buffer.write(('\n'.join(names(sys.argv[2])) + '\n').encode('utf-8'))
        return
    if len(sys.argv) < 3 or sys.argv[1] != 'convert':
        sys.exit(__doc__)
    for name in sys.argv[2:]:
        path = Path(name)
        path.write_text(convert(path.read_text(errors='surrogateescape')), errors='surrogateescape')


if __name__ == '__main__':
    main()
