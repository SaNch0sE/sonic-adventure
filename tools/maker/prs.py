"""PRS decompression: LZ77 with control bits interleaved with the data, taken from the low end of a control byte read
whenever a bit is needed and none is left. Each item is one of

    1 b        the byte b
    00 x y b   copy 2x+y+2 bytes from 256-b back
    01 w       copy (w&7)+2 bytes from 8192-(w>>3) back, w a little-endian word
    01 w n     the same with w&7 0: copy n+1 bytes
    01 0       the end

A copy can overlap the bytes it writes.
"""


def decompress(src):
    out = bytearray()
    pos = 0
    control = 0
    left = 0
    end = len(src)

    def bit():
        nonlocal control, left, pos
        if left == 0:
            if pos >= end:
                raise ValueError('PRS: the data ends in its control bits')
            control = src[pos]
            pos += 1
            left = 8
        b = control & 1
        control >>= 1
        left -= 1
        return b

    while True:
        if bit():
            out.append(src[pos])
            pos += 1
            continue
        if bit():
            w = src[pos] | src[pos + 1] << 8
            pos += 2
            if w == 0:
                return bytes(out)
            back = 8192 - (w >> 3)
            length = w & 7
            if length:
                length += 2
            else:
                length = src[pos] + 1
                pos += 1
        else:
            length = (bit() << 1 | bit()) + 2
            back = 256 - src[pos]
            pos += 1
        start = len(out) - back
        if start < 0:
            raise ValueError('PRS: a copy from before the start')
        if back >= length:
            out += out[start:start + length]
        else:
            for k in range(length):
                out.append(out[start + k])
