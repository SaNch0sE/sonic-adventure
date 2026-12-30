#!/usr/bin/env python3
"""The letters the port draws over the game: engine/sa1/hud_font.h, from Open Sans (OFL).

    hud_font.py    make it again

It holds each letter of ASCII and of the languages in translations/, at two sizes, a byte of cover to a pixel. The code
that draws with it, hud_page.c, needs no font of the machine it runs on, so the PC's pages are the Vita's pixel for pixel."""
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / 'engine/sa1/hud_font.h'
SIZES = (13, 17)


def letters():
    """ASCII, and every other letter of a language whose menus are translated"""
    found = {chr(c) for c in range(32, 127)}
    for path in sorted((ROOT / 'translations').glob('*.json')):
        for entry in json.loads(path.read_text(encoding='utf-8')).get('menus', []):
            text = entry.get('to', '') if isinstance(entry, dict) else entry
            found.update(''.join(text) if isinstance(text, list) else text)
    return sorted(c for c in found if 32 <= ord(c) < 0x250)


def font_file():
    said = subprocess.run(['fc-match', '-f', '%{family}\n%{file}\n%{index}', 'Open Sans:semibold'], capture_output=True,
                          text=True, check=True).stdout.split('\n')
    if 'Open Sans' not in said[0]:
        sys.exit(f'hud_font: no Open Sans here, only {said[0]}')
    return said[1], int(said[2]) & 0xffff


def main():
    from PIL import Image, ImageDraw, ImageFont
    path, index = font_file()
    chars = letters()
    out = ['/* made by engine/tools/hud_font.py from Open Sans SemiBold (SIL Open Font License 1.1). not to be edited */',
           'static const struct hud_letter {', '    uint16_t code;', '    int8_t left, top;', '    uint8_t width, height, step;',
           '    uint32_t at;', f'}} hud_letters[{len(SIZES)}][{len(chars)}] = {{']
    cover = bytearray()
    lines = []
    for size in SIZES:
        font = ImageFont.truetype(path, size, index)
        try:
            font.set_variation_by_name('SemiBold')
        except (OSError, ValueError):
            pass  # a file of that weight alone
        ascent, descent = font.getmetrics()
        lines.append((ascent, ascent + descent))
        out.append('    {')
        for c in chars:
            box = font.getbbox(c)
            w, h = box[2] - box[0], box[3] - box[1]
            image = Image.new('L', (max(w, 1), max(h, 1)))
            ImageDraw.Draw(image).text((-box[0], -box[1]), c, 255, font)
            step = round(font.getlength(c))
            out.append(f'        {{{ord(c)}, {box[0]}, {box[1]}, {w}, {h}, {step}, {len(cover)}}},')
            if w and h:
                cover += image.tobytes()
        out.append('    },')
    out += ['};', f'static const uint8_t hud_ascent[] = {{{", ".join(str(a) for a, _ in lines)}}};',
            f'static const uint8_t hud_cover[{len(cover)}] = {{']
    out += ['    ' + ', '.join(str(b) for b in cover[i:i + 24]) + ',' for i in range(0, len(cover), 24)]
    OUT.write_text('\n'.join(out) + '\n};\n', encoding='utf-8')
    print(f'hud_font: {len(chars)} letters at {len(SIZES)} sizes, {len(cover)} bytes')


if __name__ == '__main__':
    main()
