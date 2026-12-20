"""The game's images from the disc, uncompressed: 1ST_READ.BIN as the disc holds it, and each other image from its
.PRS file, wherever on the disc it lies."""

from prs import decompress


def read_image(disc, name):
    """name as the recipe gives it, such as 1ST_READ.BIN or ADV00.BIN."""
    if name.upper() == '1ST_READ.BIN':
        return disc.read('1ST_READ.BIN')
    stem = name.rsplit('.', 1)[0].upper()
    for path in disc.files:
        if path == stem + '.PRS' or path.endswith('/' + stem + '.PRS'):
            return decompress(disc.read(path))
    raise KeyError(f'{stem}.PRS is on no folder of the disc')
