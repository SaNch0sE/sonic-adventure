#!/usr/bin/env python3
"""The DSP's program on the disc, as C++ that runs it, for engine/pc/dsp.cpp to include.

dsp_program.py OUT FILE.MLT... reads the sound banks' SFPB programs. Every bank of the game's holds the same steps, so
they can be laid out as straight code, where the interpreter looks at each step's fields for each sample. The file gives
KNOWN_STEPS, the steps' bytes, which Dsp::load compares with an image's, and Dsp::run_known, which does what Dsp::run
does. It comes from the disc, so it stays in build/. Banks of two programs are an error: one would run unnoticed as slow
as before."""
import struct
import sys

STEPS, STEPS_BYTES, IMAGE = 0x400, 0x800, 0xC00


def word(data, at):
    return struct.unpack_from("<I", data, at)[0]


def programs(data):
    """Each SFPB program's steps in a multi unit's bytes."""
    if data[:4] != b"SMLT":
        return
    for i in range(word(data, 8)):
        record = 0x20 + 0x20 * i
        at, size = word(data, record + 16), word(data, record + 20)
        if not 0 < size <= len(data) - at or data[at:at + 4] != b"SFPB":
            continue
        bank = data[at:at + size]
        for k in range(word(bank, 12)):
            entry = word(bank, 16 + 4 * k)
            image = word(bank, entry + 0x24)
            if image and image + IMAGE <= len(bank):
                yield bank[image + STEPS:image + IMAGE]


def step_code(i, w0, w1, w2, w3):
    """One step's C++. its names are dsp.cpp's Step's."""
    def bit(w, n):
        return w >> n & 1

    out = []
    ira, iwa, shift = w1 >> 7 & 0x3F, w1 >> 1 & 0x1F, w2 >> 4 & 3
    if bit(w1, 6):
        out.append(f"mems[{iwa}] = memval;")
    if ira < 0x20:
        out.append(f"inputs = mems[{ira}];")
    elif ira < 0x30:
        out.append(f"inputs = mixs[{ira - 0x20}];")
    else:
        out.append("inputs = 0;")
    out.append(f"temp = temp_[({w0 >> 9 & 0x7F} + dec_) & 127];")
    doubled = "acc * 2" if shift in (1, 2) else "acc"
    out.append(f"shifted = {'clamp24' if shift < 2 else 'sign24'}({doubled});")
    b = "0" if bit(w2, 1) else "acc" if bit(w2, 0) else "temp"
    x = "inputs" if bit(w1, 15) else "temp"
    y = ("frc", f"coef_[{i}] >> 3", "yreg >> 11 & 0x1fff", "yreg >> 4 & 0xfff")[w1 >> 13 & 3]
    out.append(f"acc = sum({x}, {y}, {'-' if bit(w2, 2) else ''}{b});")
    if bit(w2, 3):
        out.append("yreg = inputs;")
    if bit(w0, 8):
        out.append(f"temp_[({w0 >> 1 & 0x7F} + dec_) & 127] = shifted;")
    if bit(w2, 6):
        out.append("frc = shifted & 0xfff;" if shift == 3 else "frc = shifted >> 11 & 0x1fff;")
    table, mwt, mrd, nofl = bit(w2, 15), bit(w2, 14), bit(w2, 13), bit(w3, 15)
    if mwt or mrd:
        parts = [f"madrs_[{w3 >> 9 & 0x3F}]"] + ([] if table else ["dec_"]) + (["(adrs & 0xfff)"] if bit(w3, 8) else []) + \
            (["1U"] if bit(w3, 7) else [])
        out.append(f"at = ({' + '.join(parts)}) & {'(RING - 1)' if table else 'ring_mask_'};")
        if mrd:
            out.append("memval = sign24(ring_[at] << 8);" if nofl else "memval = unpack(ring_[at]);")
        if mwt:
            out.append("ring_[at] = static_cast<uint16_t>(shifted >> 8);" if nofl else "ring_[at] = pack(shifted);")
    if bit(w2, 7):
        out.append(f"adrs = static_cast<uint32_t>({'shifted >> 12 & 0xfff' if shift == 3 else 'inputs >> 16'});")
    if bit(w2, 12):
        out.append(f"heard[{w2 >> 8 & 15}] += shifted >> 8;")
    return "    /* %d */ " % i + " ".join(out)


def code(steps):
    lines = ["/* engine/tools/dsp_program.py made this from the disc's sound banks */",
             "const uint8_t KNOWN_STEPS[%d] = {%s};" % (STEPS_BYTES, ",".join(str(b) for b in steps)),
             "}  // namespace", "void Dsp::run_known(int32_t outputs[16])", "{",
             "    int32_t acc = 0, frc = 0, yreg = 0, memval = 0, inputs, temp, shifted;",
             "    int32_t mems[32], mixs[16], heard[16] = {};", "    uint32_t adrs = 0, at;", "    (void)at, (void)adrs;",
             "    memcpy(mems, mems_, sizeof mems);",
             "    for (int i = 0; i < 16; i++) {",
             "        int32_t m = mixs_[i];",
             "        mixs[i] = (m > 0x7ffff ? 0x7ffff : m < -0x80000 ? -0x80000 : m) * 16;", "    }"]
    for i in range(128):
        lines.append(step_code(i, *(word(steps, 16 * i + 4 * j) & 0xFFFF for j in range(4))))
    lines += ["    (void)acc, (void)yreg, (void)frc, (void)shifted, (void)memval, (void)inputs, (void)temp;",
              "    memcpy(mems_, mems, sizeof mems);", "    memcpy(outputs, heard, sizeof heard);", "    dec_--;",
              "    memset(mixs_, 0, sizeof mixs_);", "}", "namespace {"]
    return "\n".join(lines) + "\n"


def main(out, files):
    found = set()
    for name in files:
        with open(name, "rb") as f:
            found.update(programs(f.read()))
    if len(found) != 1:
        sys.exit(f"dsp_program.py: {len(files)} files hold {len(found)} different programs, not 1")
    with open(out, "w") as f:
        f.write(code(found.pop()))


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
