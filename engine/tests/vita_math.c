/* engine/vita/play_math.h against play math's library, on a PC whose FPU rounds as the Vita's does in the game: the same
 * bits from each operation. FMAC, FIPR and FTRV round once on the SH-4, and a floor's edge under a player can hang on
 * the last bit: with two roundings Amy fell through the Egg Carrier's as E-102 let her go */
#include <fenv.h>

int vita_math_check(void);

int main(void)
{
    fesetround(FE_TOWARDZERO);
    return vita_math_check() ? 1 : 0;
}
