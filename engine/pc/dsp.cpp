/* the AICA's DSP, from its registers' documented fields and what each does. a
 * step multiplies and adds into a 26-bit accumulator. what it writes is the
 * accumulator the step before left, shifted to 24 bits. that goes to a
 * temporary, the ring, an output, frc or adrs. temporaries and, without TABLE,
 * the ring are addressed from a count that falls by one a sample. so a fixed
 * address is a fixed delay. unless NOFL is set, the ring keeps a word as a
 * 16-bit float. it holds a sign, four bits of shift and 11 of mantissa. a word
 * read from the ring waits in memval until a later step's IWT copies it to
 * mems_ */
#include "dsp.h"

#include <string.h>

/* the Vita's own instructions for a step's sum and its hold to 24 bits, which
 * GCC doesn't find in the plain form */
#if defined __ARM_FEATURE_DSP && defined __ARM_FEATURE_SAT
#include <arm_acle.h>
#define PC_DSP_ARM 1
#else
#define PC_DSP_ARM 0
#endif

namespace pc {
namespace {

uint32_t read32(const uint8_t *at)
{
    return uint32_t{at[0]} | uint32_t{at[1]} << 8 | uint32_t{at[2]} << 16 |
           uint32_t{at[3]} << 24;
}

/* x's low bits, as many as bits, sign-extended */
int32_t sign(int32_t x, int bits)
{
    uint32_t m = 1U << (bits - 1);
    uint32_t v = static_cast<uint32_t>(x) & ((m << 1) - 1);

    return static_cast<int32_t>((v ^ m) - m);
}

inline int32_t clamp24(int32_t x)
{
#if PC_DSP_ARM
    return __ssat(x, 24);
#else
    return x > 0x7fffff ? 0x7fffff : x < -0x800000 ? -0x800000 : x;
#endif
}

/* the low 24 bits, sign-extended */
inline int32_t sign24(int32_t x)
{
    return static_cast<int32_t>(static_cast<uint32_t>(x) << 8) >> 8;
}

/* 24 bits to the ring's float. the shift counts the bits below the sign
 * that repeat it, at most 12. the bit that ends a shorter run is implied
 * and left out. the mantissa is the next 11 bits */
inline uint16_t pack(int32_t x)
{
    x = sign24(x);
    uint32_t v = static_cast<uint32_t>(x);
    /* the bits that differ from the sign, below it */
    uint32_t unlike = (v ^ static_cast<uint32_t>(x >> 31)) & 0x7fffff;
    /* a run past 12 counts as 12, by the bit set here */
    uint32_t shift =
        static_cast<uint32_t>(__builtin_clz(unlike | 1U << 10)) - 9;
    uint32_t mantissa = v >> (shift < 12 ? 11 - shift : 0) & 0x7ff;

    return static_cast<uint16_t>((v >> 31) << 15 | shift << 11 | mantissa);
}

/* what a word's top five bits, its sign and shift, make of its mantissa: they
 * add to it, here in 256ths, and then shift it up, by the low byte. under a
 * shift of 12 the implied bit below the sign is its opposite, and from 12 it
 * repeats the sign, with the mantissa where a shift of 11 has it */
constexpr int32_t SCALES[32] = {
#define PC_DSP_SCALES(low, high)                                             \
    (low) * 256 + 11, (low) * 256 + 10, (low) * 256 + 9, (low) * 256 + 8,    \
        (low) * 256 + 7, (low) * 256 + 6, (low) * 256 + 5, (low) * 256 + 4,  \
        (low) * 256 + 3, (low) * 256 + 2, (low) * 256 + 1, (low) * 256,      \
        (high) * 256, (high) * 256, (high) * 256, (high) * 256
    PC_DSP_SCALES(0x800, 0), PC_DSP_SCALES(-0x1000, -0x800)
#undef PC_DSP_SCALES
};

inline int32_t unpack(uint16_t w)
{
    const int32_t scale = SCALES[w >> 11];

    return ((scale >> 8) + (w & 0x7ff)) * (1 << (scale & 0xff));
}

/* the low 26 bits, sign-extended */
inline int32_t sign26(int32_t x)
{
    return static_cast<int32_t>(static_cast<uint32_t>(x) << 6) >> 6;
}

/* the low 13 bits, sign-extended */
inline int32_t sign13(int32_t x)
{
    return static_cast<int32_t>(static_cast<uint32_t>(x) << 19) >> 19;
}

/* a step's multiply and add, of 24 bits by 13. only the sum's low 26 bits
 * count, and those above are left as they fall, as nothing comes down from
 * them */
inline int32_t sum(int32_t x, int32_t y, int32_t b, bool negb)
{
    const int32_t add =
        negb ? static_cast<int32_t>(0U - static_cast<uint32_t>(b)) : b;
#if PC_DSP_ARM
    return __smlawb(x * 16, y, add); /* add + (x * 16 * y >> 16) */
#else
    return static_cast<int32_t>(
        static_cast<uint32_t>(static_cast<int64_t>(x) * y >> 12) +
        static_cast<uint32_t>(add));
#endif
}

/* the disc's own program as straight code, where the build made it */
#ifdef PC_DSP_PROGRAM
#include PC_DSP_PROGRAM
#endif

} // namespace

void Dsp::load(const uint8_t *image, uint32_t words)
{
    for (uint32_t i = 0; i < 128; i++) {
        set_coefficient(i, static_cast<int16_t>(read32(image + 4 * i)));
    }
    for (uint32_t i = 0; i < 64; i++) {
        madrs_[i] = static_cast<uint16_t>(read32(image + 0x200 + 4 * i));
    }
    for (uint32_t i = 0; i < 128; i++) {
        const uint8_t *at = image + 0x400 + 16 * i;
        uint32_t w0 = read32(at) & 0xffff, w1 = read32(at + 4) & 0xffff;
        uint32_t w2 = read32(at + 8) & 0xffff, w3 = read32(at + 12) & 0xffff;
        Step &s = steps_[i];

        s.tra = w0 >> 9 & 0x7f;
        s.twt = w0 >> 8 & 1;
        s.twa = w0 >> 1 & 0x7f;
        s.xsel = w1 >> 15 & 1;
        s.ysel = w1 >> 13 & 3;
        s.ira = w1 >> 7 & 0x3f;
        s.iwt = w1 >> 6 & 1;
        s.iwa = w1 >> 1 & 0x1f;
        s.table = w2 >> 15 & 1;
        s.mwt = w2 >> 14 & 1;
        s.mrd = w2 >> 13 & 1;
        s.ewt = w2 >> 12 & 1;
        s.ewa = w2 >> 8 & 15;
        s.adrl = w2 >> 7 & 1;
        s.frcl = w2 >> 6 & 1;
        s.shift = w2 >> 4 & 3;
        s.yrl = w2 >> 3 & 1;
        s.negb = w2 >> 2 & 1;
        s.zero = w2 >> 1 & 1;
        s.bsel = w2 & 1;
        s.nofl = w3 >> 15 & 1;
        s.masa = w3 >> 9 & 0x3f;
        s.adreb = w3 >> 8 & 1;
        s.nxadr = w3 >> 7 & 1;
    }
    uint32_t size = RING_LEAST;

    while (size < words && size < RING) {
        size <<= 1;
    }
    ring_mask_ = size - 1;
    memset(temp_, 0, sizeof temp_);
    memset(mems_, 0, sizeof mems_);
    memset(mixs_, 0, sizeof mixs_);
    /* silence in the ring's float is pack(0), 0x6000. a word of 0 reads as
     * half the most, by its implied bit */
    for (uint16_t &w : ring_) {
        w = pack(0);
    }
    dec_ = quiet_ = 0;
    plan();
#ifdef PC_DSP_PROGRAM
    known_ = memcmp(image + 0x400, KNOWN_STEPS, sizeof KNOWN_STEPS) == 0;
#endif
    running_ = true;
}

void Dsp::set_coefficient(uint32_t step, int16_t value)
{
    coef_[step & 127] = static_cast<int16_t>(value >> 3);
}

void Dsp::send(uint32_t input, int32_t sample)
{
    /* mixs_ holds 20 bits: a 16-bit sample from bit 4 */
    if (running_) {
        mixs_[input & 15] += sample * 16;
    }
}

/* the steps that leave a trace. each step writes the accumulator, which only
 * the next can read: so a step that does nothing else, and whose sum the
 * next leaves unread, is left out */
void Dsp::plan()
{
    bool wanted = false; /* the next step reads the accumulator */
    Op back[128];
    uint32_t count = 0;

    for (uint32_t i = 128; i-- != 0;) {
        const Step &s = steps_[i];
        Op op{};

        op.s = s;
        op.at = static_cast<uint8_t>(i);
        op.sums = wanted;
        op.shifts =
            s.twt || s.frcl || s.mwt || s.ewt || (s.adrl && s.shift == 3);
        op.reads = s.yrl || (s.adrl && s.shift != 3) || (wanted && s.xsel);
        wanted = op.shifts || (op.sums && !s.zero && s.bsel);
        if (op.sums || op.shifts || op.reads || s.iwt || s.mrd || s.adrl) {
            back[count++] = op;
        }
    }
    op_count_ = count;
    for (uint32_t i = 0; i < count; i++) {
        ops_[i] = back[count - 1 - i];
    }
}

void Dsp::send_all(const int32_t samples[16])
{
    if (running_) {
        for (uint32_t i = 0; i < 16; i++) {
            mixs_[i] += samples[i] * 16;
        }
    }
}

void Dsp::run(int32_t outputs[16])
{
    int32_t sent = 0;
    uint32_t loud = 0;

    if (!running_) {
        memset(outputs, 0, 16 * sizeof outputs[0]);
        return;
    }
    for (int32_t m : mixs_) {
        sent |= m;
    }
    if (sent) {
        quiet_ = 0;
    } else if (resting()) {
        memset(outputs, 0, 16 * sizeof outputs[0]);
        return;
    }
    step(outputs);
    for (uint32_t i = 0; i < 16; i++) {
        loud |= static_cast<uint32_t>(outputs[i] + REST_LEVEL) >
                2 * REST_LEVEL;
    }
    quiet_ = sent || loud ? 0 : quiet_ + 1;
}

void Dsp::step(int32_t outputs[16])
{
    int32_t acc = 0, frc = 0, yreg = 0, memval = 0;
    uint32_t adrs = 0;

    memset(outputs, 0, 16 * sizeof outputs[0]);
#ifdef PC_DSP_PROGRAM
    if (known_) {
        run_known(outputs);
        return;
    }
#endif
    for (uint32_t n = 0; n < op_count_; n++) {
        const Op &op = ops_[n];
        const Step &s = op.s;
        int32_t inputs = 0, shifted = 0;

        if (!op.reads) {
        } else if (s.ira < 0x20) {
            inputs = mems_[s.ira];
        } else if (s.ira < 0x30) {
            int32_t m = mixs_[s.ira - 0x20];

            m = m > 0x7ffff ? 0x7ffff : m < -0x80000 ? -0x80000 : m;
            inputs = m * 16;
        }
        if (s.iwt) {
            mems_[s.iwa] = memval;
            if (s.ira == s.iwa) {
                inputs = memval;
            }
        }
        /* the accumulator the step before left, doubled under SHIFT 1 and 2
         * but not 3. SHIFT 0 and 1 hold it to 24 bits, and 2 and 3 wrap it */
        if (op.shifts) {
            shifted = s.shift == 1 || s.shift == 2 ? acc * 2 : acc;
            shifted = s.shift < 2 ? clamp24(shifted) : sign(shifted, 24);
        }
        if (op.sums) {
            int32_t temp = temp_[(s.tra + dec_) & 127];
            int32_t b = s.zero ? 0 : s.bsel ? acc : temp;
            int32_t x = s.xsel ? inputs : temp;
            int32_t y;

            if (s.negb) {
                b = -b;
            }
            switch (s.ysel) {
            case 0:
                y = frc;
                break;
            case 1:
                y = coef_[op.at];
                break;
            case 2:
                y = yreg >> 11 & 0x1fff;
                break;
            default:
                y = yreg >> 4 & 0xfff;
                break;
            }
            y = sign(y, 13);
            acc = sign(
                static_cast<int32_t>(static_cast<int64_t>(x) * y >> 12) + b,
                26);
        }
        if (s.yrl) {
            yreg = inputs;
        }
        if (s.twt) {
            temp_[(s.twa + dec_) & 127] = shifted;
        }
        if (s.frcl) {
            frc = s.shift == 3 ? shifted & 0xfff : shifted >> 11 & 0x1fff;
        }
        if (s.mrd || s.mwt) {
            uint32_t address = madrs_[s.masa];

            if (!s.table) {
                address += dec_;
            }
            if (s.adreb) {
                address += adrs & 0xfff;
            }
            address += s.nxadr;
            address &= s.table ? RING - 1 : ring_mask_;
            if (s.mrd) {
                memval = s.nofl ? sign(ring_[address] << 8, 24)
                                : unpack(ring_[address]);
            }
            if (s.mwt) {
                ring_[address] = s.nofl ? static_cast<uint16_t>(shifted >> 8)
                                        : pack(shifted);
            }
        }
        if (s.adrl) {
            adrs = static_cast<uint32_t>(s.shift == 3 ? shifted >> 12 & 0xfff
                                                      : inputs >> 16);
        }
        if (s.ewt) {
            outputs[s.ewa] += shifted >> 8;
        }
    }
    dec_--;
    memset(mixs_, 0, sizeof mixs_);
}

} // namespace pc
