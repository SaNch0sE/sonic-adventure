/* how many results of engine/vita/play_math.h differ from play math's library, whose bits the PC's game has, and by how
 * many of the last place at most. this source alone is compiled without the header, and reads it under other names, as
 * a static function would hide the library's of the same name from the linker too. returns how many differ. a PC runs it
 * too, as engine/tests/vita_math.c */
#include <stdio.h>
#include <string.h>

#include "native.h"
#define sa_fadd vita_fadd
#define sa_fsub vita_fsub
#define sa_fmul vita_fmul
#define sa_fdiv vita_fdiv
#define sa_fcmp_gt vita_fcmp_gt
#define sa_fcmp_eq vita_fcmp_eq
#define sa_fmac vita_fmac
#define sa_fsqrt vita_fsqrt
#define sa_ftrc vita_ftrc
#define sa_float vita_float
#define sa_fipr vita_fipr
#define sa_ftrv vita_ftrv
#define sa_fsca vita_fsca
#define sa_fsrra vita_fsrra
#include "play_math.h"
#undef sa_fadd
#undef sa_fsub
#undef sa_fmul
#undef sa_fdiv
#undef sa_fcmp_gt
#undef sa_fcmp_eq
#undef sa_fmac
#undef sa_fsqrt
#undef sa_ftrc
#undef sa_float
#undef sa_fipr
#undef sa_ftrv
#undef sa_fsca
#undef sa_fsrra
#undef PLAY_MATH_H
#include "../numeric/play_math.h"

#define INPUTS 4096
static uint32_t seed = 1;

/* a float of either sign from about 2^-10 to 2^11 */
static float some(void)
{
    seed = seed * 1664525 + 1013904223;
    return pm_float((seed & 0x807fffff) | (117 + (seed >> 24) % 21) << 23);
}

static int differ_all;
static struct {
    const char *name;
    int count, differ;
    uint32_t most;
} tally;

static void hold(float a, float b)
{
    uint32_t x, y, apart;

    memcpy(&x, &a, 4), memcpy(&y, &b, 4);
    apart = x > y ? x - y : y - x;
    tally.count++;
    tally.differ += apart != 0;
    tally.most = apart > tally.most ? apart : tally.most;
}

static void tell(const char *name)
{
    uint32_t game = native_fpu_host();

    fprintf(stderr, "math: %-5s %6d results, %5d differ, by %u at most\n", name, tally.count, tally.differ,
            (unsigned)tally.most);
    native_fpu_game(game);
    differ_all += tally.differ;
    memset(&tally, 0, sizeof tally);
}

#define EACH for (int i = 0; i < INPUTS; i++)
int vita_math_check(void);
int vita_math_check(void)
{
    differ_all = 0;
    EACH { float a = some(), b = some(); hold(vita_fadd(a, b), sa_fadd(a, b)); } tell("fadd");
    EACH { float a = some(), b = some(); hold(vita_fmul(a, b), sa_fmul(a, b)); } tell("fmul");
    EACH { float a = some(), b = some(); hold(vita_fdiv(a, b), sa_fdiv(a, b)); } tell("fdiv");
    EACH { float a = some(), b = some(), c = some(); hold(vita_fmac(a, b, c), sa_fmac(a, b, c)); } tell("fmac");
    EACH { float a = some(); a = a < 0 ? -a : a; hold(vita_fsqrt(a), sa_fsqrt(a)); } tell("fsqrt");
    EACH { float a = some(); a = a < 0 ? -a : a; hold(vita_fsrra(a), sa_fsrra(a)); } tell("fsrra");
    EACH { float a = some() * 64.0F; hold((float)(vita_ftrc(a) != sa_ftrc(a)), 0.0F); } tell("ftrc");
    EACH { int32_t a = (int32_t)(seed = seed * 1664525 + 1013904223); hold(vita_float(a), sa_float(a)); } tell("float");
    for (uint32_t i = 0; i < 65536; i += 16) {
        float a[2], b[2];

        vita_fsca(i, a), sa_fsca(i, b);
        hold(a[0], b[0]), hold(a[1], b[1]);
    }
    tell("fsca");
    EACH {
        float a[4], b[4];

        for (int j = 0; j < 4; j++) a[j] = some(), b[j] = some();
        hold(vita_fipr(a, b), sa_fipr(a, b));
    }
    tell("fipr");
    EACH {
        float m[16], v[4], a[4], b[4];

        for (int j = 0; j < 16; j++) m[j] = some();
        for (int j = 0; j < 4; j++) v[j] = some();
        vita_ftrv(m, v, a), sa_ftrv(m, v, b);
        for (int j = 0; j < 4; j++) hold(a[j], b[j]);
    }
    tell("ftrv");
    return differ_all;
}
