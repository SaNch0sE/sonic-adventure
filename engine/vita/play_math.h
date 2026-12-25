/* play math on the Vita: the names of engine/numeric/play_math.h, as the VFP does them under the game's FPSCR, toward
 * zero with tiny numbers as zero. each compile of the slice's host C and of asm.c takes this header in the library's
 * place, so the matrix routines hold no call.
 *
 * its bits are the library's (engine/tests/vita_math.c, and on the console engine/vita/runner.c, math=1). FMAC, FIPR
 * and FTRV round once on the SH-4, and the VFP has no such instruction, so they work in doubles: a product of two
 * floats is exact in one, and cutting a sum to a double and then to a float cuts it as once */
#ifndef PLAY_MATH_H
#define PLAY_MATH_H
#include <stdint.h>

/* the library's words of the first half turn's sines, to nearest, which engine/vita/sine.c holds */
extern const uint32_t vita_sines[0x8000];

#define PM static inline __attribute__((always_inline, unused))
PM float pm_float(uint32_t bits)
{
    union {
        uint32_t bits;
        float value;
    } u = {bits};

    return u.value;
}

PM float sa_fadd(float a, float b) { return a + b; }
PM float sa_fsub(float a, float b) { return a - b; }
PM float sa_fmul(float a, float b) { return a * b; }
PM float sa_fdiv(float a, float b) { return a / b; }
PM int32_t sa_fcmp_gt(float a, float b) { return a > b; }
PM int32_t sa_fcmp_eq(float a, float b) { return a == b; }
PM float sa_fmac(float f0, float fm, float fn) { return (float)((double)f0 * (double)fm + (double)fn); }

PM float sa_fsqrt(float a)
{
    float root;

#ifdef __arm__
    __asm__("vsqrt.f32 %0, %1" : "=t"(root) : "t"(a));
#else
    __asm__("sqrtss %1, %0" : "=x"(root) : "x"(a));
#endif
    return root;
}

/* VCVT saturates as FTRC does, but for a NaN, which gives FTRC's H'80000000 */
PM int32_t sa_ftrc(float a)
{
#ifndef __arm__
    return a != a ? INT32_MIN : a >= 2147483648.0F ? INT32_MAX : a < -2147483648.0F ? INT32_MIN : (int32_t)a;
#else
    float held;
    int32_t value;

    __asm__("vcvt.s32.f32 %0, %1" : "=t"(held) : "t"(a));
    __asm__("vmov %0, %1" : "=r"(value) : "t"(held));
    return a != a ? INT32_MIN : value;
#endif
}

PM float sa_float(int32_t i)
{
#ifndef __arm__
    return (float)i;
#else
    float value;

    __asm__("vmov %0, %1\n\tvcvt.f32.s32 %0, %0" : "=t"(value) : "r"(i));
    return value;
#endif
}

PM float sa_fipr(const float a[4], const float b[4])
{
    return (float)((double)a[0] * (double)b[0] + (double)a[1] * (double)b[1] + (double)a[2] * (double)b[2] +
                   (double)a[3] * (double)b[3]);
}

PM void sa_ftrv(const float m[16], const float v[4], float out[4])
{
    const double x = v[0], y = v[1], z = v[2], w = v[3];
    const float a = (float)((double)m[0] * x + (double)m[4] * y + (double)m[8] * z + (double)m[12] * w);
    const float b = (float)((double)m[1] * x + (double)m[5] * y + (double)m[9] * z + (double)m[13] * w);
    const float c = (float)((double)m[2] * x + (double)m[6] * y + (double)m[10] * z + (double)m[14] * w);
    const float d = (float)((double)m[3] * x + (double)m[7] * y + (double)m[11] * z + (double)m[15] * w);

    out[0] = a, out[1] = b, out[2] = c, out[3] = d;
}

PM void sa_fsca(uint32_t angle, float out[2])
{
    const uint32_t quarter = angle + 0x4000;

    out[0] = pm_float(vita_sines[angle & 0x7fff] ^ (angle & 0x8000) << 16);
    out[1] = pm_float(vita_sines[quarter & 0x7fff] ^ (quarter & 0x8000) << 16);
}

PM float sa_fsrra(float a) { return 1.0F / sa_fsqrt(a); }
#undef PM
#endif
