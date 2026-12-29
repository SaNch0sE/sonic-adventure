/* the AICA's DSP: a program of 128 steps, run once a sample on what the
 * channels send. the mix adds its outputs. its registers are the AICA's own:
 * 128 coefficients, 64 memory addresses and 128 steps of four 16-bit words. an
 * fx bank, SFPB, holds each program as an image of them. the ring, a delay
 * line, holds 16-bit words */
#ifndef PC_DSP_H
#define PC_DSP_H
#include <stdint.h>

namespace pc {

class Dsp {
public:
    /* the ring's least words, 8K, and its most, 64K */
    static constexpr uint32_t RING_LEAST = 1U << 13;
    static constexpr uint32_t RING = 1U << 16;
    /* the bytes of an SFPB program's image of the registers */
    static constexpr uint32_t IMAGE = 0xc00;

    /* load the registers from an image of IMAGE bytes. the coefficients start
     * at 0, the addresses at 0x200 and the steps at 0x400. each register is
     * the low half of a little-endian 32-bit word. the ring holds words,
     * rounded up to a power of two from RING_LEAST, and at most RING. the
     * temporaries, memory and ring start silent, and the DSP runs */
    void load(const uint8_t *image, uint32_t words);
    void stop() { running_ = false; }
    bool running() const { return running_; }
    /* step's coefficient as its AICA register holds it, 13 bits from bit 3 */
    void set_coefficient(uint32_t step, int16_t value);
    int16_t coefficient(uint32_t step) const { return coef_[step & 127]; }
    /* add a channel's sample, in 16-bit units, to the program's input */
    void send(uint32_t input, int32_t sample);
    /* all its inputs at once, summed as sends would be */
    void send_all(const int32_t samples[16]);
    /* run the program over what was sent since the last run. it writes its 16
     * outputs in 16-bit units, or 0s where it isn't running */
    void run(int32_t outputs[16]);
    /* the program is long and runs 44,100 times a second, so it rests while
     * it has nothing to do: nothing has been sent, and no output has passed
     * REST_LEVEL, for longer than the ring takes to come round. by then all
     * it holds is the steps' own rounding, which circles for good. it gives
     * 0s at rest, and the next sample sent wakes it */
    static constexpr int32_t REST_LEVEL = 2;
    bool resting() const { return rests && quiet_ > ring_mask_; }
    bool rests = true;

private:
    struct Step {
        uint8_t tra, twt, twa, xsel, ysel, ira, iwt, iwa;
        uint8_t table, mwt, mrd, ewt, ewa, adrl, frcl, shift, yrl, negb;
        uint8_t zero, bsel, nofl, masa, adreb, nxadr;
    };

    /* a step the run carries out, and what of it counts */
    struct Op {
        Step s;
        uint8_t at; /* the step's number */
        bool reads; /* its inputs are used */
        bool shifts; /* the shifted accumulator is used */
        bool sums; /* the accumulator it leaves is used */
    };

    void plan();
    void step(int32_t outputs[16]);
    void run_known(int32_t outputs[16]); /* only with PC_DSP_PROGRAM */
    void keep(uint32_t temporary, int32_t value)
    {
        const uint32_t at = (temporary + dec_) & 127;

        temp_[at] = temp_[at + 128] = value;
    }

    Step steps_[128] = {};
    Op ops_[128] = {};
    uint32_t op_count_ = 0;
    int16_t coef_[128] = {}; /* their 13 bits */
    uint16_t madrs_[64] = {};
    /* the 128 temporaries, and for run_known the same again, so that 128 from
     * any place lie in a row */
    int32_t temp_[256] = {};
    int32_t mems_[32] = {};
    int32_t mixs_[16] = {};
    uint16_t ring_[RING] = {};
    uint32_t ring_mask_ = RING - 1;
    uint32_t dec_ = 0;
    uint32_t quiet_ = 0; /* the samples nothing was sent nor heard */
    bool running_ = false;
    bool known_ = false; /* its steps are PC_DSP_PROGRAM's */
};

} // namespace pc
#endif
