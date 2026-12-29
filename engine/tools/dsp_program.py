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


def fields(step):
    """A step's fields, by the names of dsp.cpp's Step's, from its four words."""
    w0, w1, w2, w3 = step
    wide = {"tra": w0 >> 9 & 0x7F, "twa": w0 >> 1 & 0x7F, "ysel": w1 >> 13 & 3, "ira": w1 >> 7 & 0x3F,
            "iwa": w1 >> 1 & 0x1F, "ewa": w2 >> 8 & 15, "shift": w2 >> 4 & 3, "masa": w3 >> 9 & 0x3F}
    bits = {"twt": w0 >> 8, "xsel": w1 >> 15, "iwt": w1 >> 6, "table": w2 >> 15, "mwt": w2 >> 14, "mrd": w2 >> 13,
            "ewt": w2 >> 12, "adrl": w2 >> 7, "frcl": w2 >> 6, "yrl": w2 >> 3, "negb": w2 >> 2, "zero": w2 >> 1,
            "bsel": w2, "nofl": w3 >> 15, "adreb": w3 >> 8, "nxadr": w3 >> 7}
    return wide | {name: value & 1 for name, value in bits.items()}


def kept(steps):
    """The temporaries and the mems that a later sample reads as this one leaves them.

    A temporary is one address further on in each sample, until a sample writes there. The mems stay where they are."""
    early, written = set(), set()
    mems_early, mems_written = set(), set()
    for s in steps:
        if s["iwt"]:
            mems_written.add(s["iwa"])
        if s["ira"] < 0x20 and s["ira"] not in mems_written:
            mems_early.add(s["ira"])
        if s["tra"] not in written:
            early.add(s["tra"])
        if s["twt"]:
            written.add(s["twa"])
    temps = set()
    for a in written:
        for k in range(1, 129):
            at = (a + k) % 128
            if at in early:
                temps.add(a)
            if at in early or at in written:
                break
    return temps, mems_written & mems_early


def step_code(i, s, written, mems_written):
    """One step's C++. written and mems_written are what the steps before it wrote, and it adds its own."""
    out = []
    if s["iwt"]:
        out.append(f"m{s['iwa']} = memval;")
        mems_written.add(s["iwa"])
    ira = s["ira"]
    if ira < 0x20:
        inputs = f"m{ira}" if ira in mems_written else f"mems_[{ira}]"
    else:
        inputs = f"mixs[{ira - 0x20}]" if ira < 0x30 else "0"
    temp = f"t{s['tra']}" if s["tra"] in written else f"temps[{s['tra']}]"
    if s["twt"] or s["frcl"] or s["mwt"] or s["ewt"] or (s["adrl"] and s["shift"] == 3):
        doubled = "sign26(acc) * 2" if s["shift"] in (1, 2) else "sign26(acc)"
        out.append(f"shifted = {'clamp24' if s['shift'] < 2 else 'sign24'}({doubled});")
    b = "0" if s["zero"] else "acc" if s["bsel"] else temp
    x = inputs if s["xsel"] else temp
    y = ("sign13(frc)", f"coef_[{i}]", "sign13(yreg >> 11)", "yreg >> 4 & 0xfff")[s["ysel"]]
    out.append(f"acc = sum({x}, {y}, {b}, {'true' if s['negb'] else 'false'});")
    if s["yrl"]:
        out.append(f"yreg = {inputs};")
    if s["twt"]:
        out.append(f"t{s['twa']} = shifted;")
        written.add(s["twa"])
    if s["frcl"]:
        out.append("frc = shifted & 0xfff;" if s["shift"] == 3 else "frc = shifted >> 11 & 0x1fff;")
    if s["mwt"] or s["mrd"]:
        parts = [f"madrs_[{s['masa']}]"] + ([] if s["table"] else ["dec"]) + \
            (["(adrs & 0xfff)"] if s["adreb"] else []) + (["1U"] if s["nxadr"] else [])
        out.append(f"at = ({' + '.join(parts)}) & {'(RING - 1)' if s['table'] else 'mask'};")
        if s["mrd"]:
            out.append("memval = sign24(ring[at] << 8);" if s["nofl"] else "memval = unpack(ring[at]);")
        if s["mwt"]:
            out.append("ring[at] = static_cast<uint16_t>(shifted >> 8);" if s["nofl"] else
                       "ring[at] = pack(shifted);")
    if s["adrl"]:
        out.append(f"adrs = static_cast<uint32_t>({'shifted >> 12 & 0xfff' if s['shift'] == 3 else inputs + ' >> 16'});")
    if s["ewt"]:
        out.append(f"outputs[{s['ewa']}] += shifted >> 8;")
    return "    /* %d */ " % i + " ".join(out)


def code(image):
    """The C++ for the steps' bytes. what one step leaves for another of the same sample is a variable, so only what
    a later sample reads is stored."""
    steps = [fields([word(image, 16 * i + 4 * j) & 0xFFFF for j in range(4)]) for i in range(128)]
    temps, mems = kept(steps)
    written, mems_written = set(), set()
    body = [step_code(i, s, written, mems_written) for i, s in enumerate(steps)]
    names = [f"t{n}" for n in sorted(written)] + [f"m{n}" for n in sorted(mems_written)]
    lines = ["/* engine/tools/dsp_program.py made this from the disc's sound banks */",
             "const uint8_t KNOWN_STEPS[%d] = {%s};" % (STEPS_BYTES, ",".join(str(b) for b in image)),
             "}  // namespace", "void Dsp::run_known(int32_t outputs[16])", "{",
             "    int32_t acc = 0, frc = 0, yreg = 0, memval = 0, shifted = 0, mixs[16];",
             "    uint32_t adrs = 0, at = 0;", "    const uint32_t dec = dec_, mask = ring_mask_;",
             "    uint16_t *const ring = ring_;", "    const int32_t *const temps = temp_ + (dec & 127);"]
    lines += [f"    int32_t {name} = 0;" for name in names]
    lines += ["    for (int i = 0; i < 16; i++) {",
              "        int32_t m = mixs_[i];",
              "        mixs[i] = (m > 0x7ffff ? 0x7ffff : m < -0x80000 ? -0x80000 : m) * 16;", "    }"]
    lines += body
    lines += [f"    keep({n}, t{n});" for n in sorted(temps)] + [f"    mems_[{n}] = m{n};" for n in sorted(mems)]
    lines += ["    " + " ".join(f"(void){name};" for name in ["acc", "frc", "yreg", "memval", "shifted", "adrs", "at",
                                                               "mask", "ring", "temps", *names]),
              "    dec_--;", "    memset(mixs_, 0, sizeof mixs_);", "}", "namespace {"]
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
